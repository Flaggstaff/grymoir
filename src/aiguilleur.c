/* GrymoiR : l'aiguilleur de « grym servir --sessions » (grammaire 3.18, docs/v2.md, § 11 ; 8 novembre 2026).
 *
 * Plusieurs navigateurs sur une application. L'aiguilleur écoute sur 127.0.0.1 ; chaque visiteur, entré par l'adresse
 * affichée (son jeton), reçoit un cookie de session, et sa propre session : un processus « grym servir » ordinaire, sur
 * un port interne, lancé pour lui. L'aiguilleur lui passe chaque requête, en récrivant ce que la session vérifie (son
 * hôte, son origine, son cookie), et rend la réponse telle quelle. La machine virtuelle ne change pas : chaque session
 * croit servir un seul navigateur. Toutes partagent la base du programme, que SQLite arbitre ; un champ changé par une
 * autre session pendant une question est un conflit (§ 16.6), et chacun se connecte (§ 16.20).
 *
 * Un processus par requête transmise : une réponse lente (un document, une transcription) n'arrête pas les autres
 * visiteurs. Le père seul lance et arrête les sessions ; il lit les en-têtes de chaque requête (cinq secondes au plus),
 * puis confie le corps et la réponse à un fils.
 *
 * Une session inactive (aucune requête) pendant la durée choisie s'arrête ; sa base est déjà validée, puisqu'elle
 * attendait une réponse (§ 17). Une session terminée (le programme est allé au bout) renaît à la visite suivante.
 *
 * Sur les trois systèmes : sous Windows (8 novembre 2026), les sessions partent par CreateProcessW, chaque requête
 * dans un fil d'exécution ; éprouvé sous Wine (les mêmes essais que sous Linux). */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "aiguilleur.h"
#include "veilleur.h"
#include "empreinte.h"
#include "texte.h"
#include "chrome.h"
#include "tls.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <stdint.h>
#include <time.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

/* ---------- La plateforme (8 novembre 2026 : Windows aussi) ----------
 * Une prise est un entier (Windows : un SOCKET rangé dans un int, comme tls.c le fait déjà). Une session est un
 * processus (POSIX : son pid ; Windows : sa poignée) et un tube, sa sortie. Une requête transmise part dans un processus
 * fils (POSIX : fork) ou dans un fil d'exécution (Windows), qui ne touche à rien de commun. */
#ifdef _WIN32
typedef HANDLE Proc;
typedef HANDLE Tube;
#define TUBE_NUL NULL
static volatile LONG arreter = 0;
static BOOL WINAPI sur_ctrl(DWORD t) { (void)t; arreter = 1; return TRUE; }
static long prise_lire(int f, void *b, size_t n) { return recv((SOCKET)f, (char *)b, (int)n, 0); }
static long prise_envoyer(int f, const char *d, size_t n) { return send((SOCKET)f, d, (int)n, 0); }
static void prise_fermer(int f) { closesocket((SOCKET)f); }
static void prise_delai(int f, int secondes) {
    DWORD ms = (DWORD)secondes * 1000;
    setsockopt((SOCKET)f, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof ms);
}
static int prise_valide(int f) { return (SOCKET)f != INVALID_SOCKET && f != -1; }
#else
typedef pid_t Proc;
typedef int Tube;
#define TUBE_NUL (-1)
static volatile sig_atomic_t arreter = 0;
static void sur_signal(int n) { (void)n; arreter = 1; }
static long prise_lire(int f, void *b, size_t n) {
    for (;;) {
        ssize_t r = read(f, b, n);
        if (r < 0 && errno == EINTR) continue;
        return (long)r;
    }
}
static long prise_envoyer(int f, const char *d, size_t n) {
    for (;;) {
        ssize_t e = write(f, d, n);
        if (e < 0 && errno == EINTR) continue;
        return (long)e;
    }
}
static void prise_fermer(int f) { close(f); }
static void prise_delai(int f, int secondes) {
    struct timeval t = { secondes, 0 };
    setsockopt(f, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof t);
}
static int prise_valide(int f) { return f >= 0; }
#endif

/* MAX_FREINS : 64 adresses jusqu'à la 3.59 ; derrière un frontal (3.60) les adresses sont celles d'internet, et une table
 * courte oublierait l'adresse freinée dès que soixante-quatre autres passent. */
enum { MAX_SESSIONS = 32, MAX_ENTETES = 65536, MAX_CORPS = 64 * 1024 * 1024, MAX_FREINS = 1024 };

typedef struct {
    char visiteur[33];   /* le cookie du visiteur ; vide : place libre */
    Proc pid;            /* la session ; 0 : terminée, à relancer à la prochaine visite */
    int port;            /* son port interne */
    char jeton[33];      /* son jeton : l'aiguilleur le présente pour le visiteur */
    Tube sortie;         /* sa sortie standard, lue et recopiée ; TUBE_NUL */
    time_t derniere;     /* sa dernière requête */
    uint32_t ip;         /* --public : l'adresse de sa dernière requête, à qui ses essais de connexion se comptent */
    int connecte;        /* --public : son visiteur est connecté ; le frein des essais ne le touche plus */
    char ligne[160];     /* --public : la ligne de sa sortie en cours de lecture (les marques tiennent sur une ligne) */
    size_t nligne;
} Session;

/* Une connexion d'un navigateur : en clair sur 127.0.0.1, en TLS sur le réseau (§ 12). */
typedef struct {
    int fd;
    TlsConnexion *tls;
} Flux;

static long flux_lire(Flux *f, void *b, size_t n) {
    return f->tls ? tls_lire(f->tls, b, n) : prise_lire(f->fd, b, n);
}

static int tout_ecrire(int f, const char *d, size_t n);

static int flux_ecrire(Flux *f, const char *d, size_t n) {
    return f->tls ? tls_ecrire(f->tls, d, n) : tout_ecrire(f->fd, d, n);
}

typedef struct {
    const char *grym, *programme;
    const char *base, *ecriture;   /* passés aux sessions, ou NULL */
    int ecoute, port;
    char jeton[33];          /* celui de l'adresse affichée */
    char hote[32], origine[48];
    TlsServeur *tls;         /* --reseau : le chiffrement ; NULL sur 127.0.0.1 */
    struct { uint32_t ip; time_t debut; int echecs, nouveaux, connexions; } freins[MAX_FREINS];   /* par adresse */
    const AiguilleurPublic *pub;   /* --public (3.60) : derrière un frontal ; NULL sinon */
    char **hotes, **origines;   /* --reseau : les noms du certificat, avec le port ; « https://… » */
    size_t nb_hotes;
    Session s[MAX_SESSIONS];
    int inactivite;          /* en secondes */
    int avec_veilleur;       /* le programme a des échéances : son veilleur (3.53) */
    VeilleurFils veilleur;
    time_t relance_veilleur; /* 0, ou quand le relancer */
} Aiguilleur;

static void recopier(Aiguilleur *a, Session *s, const char *b, size_t n);
static void ligne_de_session(Aiguilleur *a, Session *s);

static int hex_aleatoire(char *hex) {
    unsigned char o[16];
    if (!aleatoire_systeme(o, sizeof o)) return 0;
    for (int k = 0; k < 16; k++) snprintf(hex + 2 * k, 3, "%02x", o[k]);
    return 1;
}

/* Comparaison en temps constant, comme serveur.c. */
static int meme(const char *a, size_t na, const char *b) {
    const size_t nb = strlen(b);
    unsigned d = (unsigned)(na ^ nb);
    for (size_t k = 0; k < nb; k++) d |= (unsigned)((k < na ? (unsigned char)a[k] : 0) ^ (unsigned char)b[k]);
    return d == 0;
}

static int tout_ecrire(int f, const char *d, size_t n) {
    while (n) {
        long e = prise_envoyer(f, d, n);
        if (e <= 0) return 0;
        d += e;
        n -= (size_t)e;
    }
    return 1;
}

static void repondre_simple(Flux *f, const char *statut, const char *entetes, const char *texte) {
    char *r = grym_formater("HTTP/1.1 %s\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\n"
                            "X-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: same-origin\r\n"
                            "%sContent-Length: %lu\r\nConnection: close\r\n\r\n%s", statut, entetes ? entetes : "",
                            (unsigned long)strlen(texte), texte);
    flux_ecrire(f, r, strlen(r));
    free(r);
}

static void refuser(Flux *f, const char *pourquoi) {
    char *p = grym_formater("<!doctype html><meta charset=\"utf-8\"><title>GrymoiR</title><p>%s</p>", pourquoi);
    repondre_simple(f, "403 Forbidden", NULL, p);
    free(p);
}

/* La valeur d'un en-tête (nom en minuscules, suivi de « : »), sans les espaces de tête ; NULL. Dans e, jusqu'à fin. */
static const char *entete(const char *e, const char *nom, size_t *longueur) {
    const size_t ln = strlen(nom);
    for (const char *l = strstr(e, "\r\n"); l && l[2] && !(l[2] == '\r' && l[3] == '\n'); l = strstr(l + 2, "\r\n")) {
        const char *d = l + 2;
        size_t k = 0;
        while (k < ln && d[k] && (d[k] | 0x20) == nom[k]) k++;
        if (k == ln && d[k] == ':') {
            d += ln + 1;
            while (*d == ' ' || *d == '\t') d++;
            const char *f = strstr(d, "\r\n");
            *longueur = (size_t)(f - d);
            return d;
        }
    }
    return NULL;
}

/* Le cookie « grym_aiguilleur » de la requête, ou NULL. */
static const char *cookie_visiteur(const char *e, size_t *n) {
    size_t lc = 0;
    const char *c = entete(e, "cookie", &lc);
    const char *nom = "grym_aiguilleur=";
    for (size_t k = 0; c && k + strlen(nom) <= lc; k++)
        if ((k == 0 || c[k - 1] == ' ' || c[k - 1] == ';') && strncmp(c + k, nom, strlen(nom)) == 0) {
            const char *v = c + k + strlen(nom);
            size_t l = 0;
            while (v + l < c + lc && v[l] != ';') l++;
            *n = l;
            return v;
        }
    return NULL;
}

/* Lit les en-têtes (jusqu'à la ligne vide), cinq secondes au plus ; NULL si la requête ne vient pas. Le surplus
 * (le début du corps) reste dans *lu, après *taille_entetes octets. */
static char *lire_entetes(Flux *f, size_t *lu, size_t *taille_entetes) {
    char *b = grym_allouer(MAX_ENTETES + 1);
    size_t n = 0;
    while (n < MAX_ENTETES) {
        long r = flux_lire(f, b + n, MAX_ENTETES - n);
        if (r <= 0) break;
        n += (size_t)r;
        b[n] = 0;
        char *fin = strstr(b, "\r\n\r\n");
        if (fin) {
            *lu = n;
            *taille_entetes = (size_t)(fin - b) + 4;
            return b;
        }
    }
    free(b);
    return NULL;
}

#ifdef _WIN32
/* Windows : « grym.exe servir programme --sans-navigateur … », lancé par CreateProcessW, sa sortie dans un tube ; le
 * même exécutable que l'aiguilleur (GetModuleFileNameW). Les arguments se citent selon les règles de la bibliothèque C
 * de Microsoft : entre guillemets, chaque guillemet et les barres obliques inverses qui le précèdent doublés. */
static void citer(Chaine *c, const char *x) {
    chaine_ajouter(c, " \"");
    size_t barres = 0;
    for (const char *p = x; *p; p++) {
        char u[2] = { *p, 0 };
        if (*p == '\\') { barres++; chaine_ajouter(c, u); continue; }
        if (*p == '"') { for (size_t k = 0; k <= barres; k++) chaine_ajouter(c, "\\"); }
        barres = 0;
        chaine_ajouter(c, u);
    }
    for (size_t k = 0; k < barres; k++) chaine_ajouter(c, "\\");
    chaine_ajouter(c, "\"");
}

static wchar_t *large(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = grym_allouer((size_t)(n > 0 ? n : 1) * sizeof *w);
    if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) w[0] = 0;
    return w;
}

static int lancer_session(Aiguilleur *a, Session *s) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE lire = NULL, ecrire = NULL;
    if (!CreatePipe(&lire, &ecrire, &sa, 0)) return 0;
    SetHandleInformation(lire, HANDLE_FLAG_INHERIT, 0);   /* le bout lu reste à l'aiguilleur */
    wchar_t exe[4096];
    DWORD le = GetModuleFileNameW(NULL, exe, 4096);
    if (le == 0 || le >= 4096) { CloseHandle(lire); CloseHandle(ecrire); return 0; }
    Chaine c = {0};
    chaine_ajouter(&c, "grym");
    citer(&c, "servir");
    citer(&c, a->programme);
    citer(&c, "--sans-navigateur");
    if (a->base) { citer(&c, "--base"); citer(&c, a->base); }
    if (a->ecriture) { citer(&c, "--ecriture"); citer(&c, a->ecriture); }
    wchar_t *ligne_cmd = large(c.d);
    free(c.d);
    STARTUPINFOW si;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = ecrire;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof pi);
    /* 3.60 : la session publique seule reçoit GRYM_PUBLIC (le veilleur, lancé par le même processus, ne l'a pas) */
    if (a->pub) SetEnvironmentVariableA("GRYM_PUBLIC", "1");
    const BOOL ok = CreateProcessW(exe, ligne_cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    if (a->pub) SetEnvironmentVariableA("GRYM_PUBLIC", NULL);
    free(ligne_cmd);
    CloseHandle(ecrire);
    if (!ok) { CloseHandle(lire); return 0; }
    CloseHandle(pi.hThread);
    /* la première ligne d'adresse, dix secondes au plus */
    char ligne[4096];
    size_t n = 0;
    int trouve = 0;
    const time_t debut = time(NULL);
    while (!trouve && n < sizeof ligne - 1 && time(NULL) - debut < 10) {
        DWORD dispo = 0, lu = 0;
        if (!PeekNamedPipe(lire, NULL, 0, NULL, &dispo, NULL)) break;
        if (!dispo) { Sleep(50); continue; }
        if (!ReadFile(lire, ligne + n, (DWORD)(sizeof ligne - 1 - n), &lu, NULL) || !lu) break;
        n += lu;
        ligne[n] = 0;
        const char *h = strstr(ligne, "http://127.0.0.1:");
        const char *j = h ? strstr(h, "/?jeton=") : NULL;
        if (j && strlen(j + 8) >= 32) {
            s->port = atoi(h + 17);
            memcpy(s->jeton, j + 8, 32);
            s->jeton[32] = 0;
            trouve = s->port > 0;
        }
    }
    if (!trouve) {
        TerminateProcess(pi.hProcess, 1);
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hProcess);
        CloseHandle(lire);
        return 0;
    }
    s->pid = pi.hProcess;
    s->sortie = lire;
    s->derniere = time(NULL);
    s->connecte = 0;
    s->nligne = 0;
    return 1;
}

static void arreter_session(Session *s) {
    if (s->pid != 0) {
        TerminateProcess(s->pid, 0);
        WaitForSingleObject(s->pid, 5000);
        CloseHandle(s->pid);
    }
    if (s->sortie != TUBE_NUL) CloseHandle(s->sortie);
    s->pid = 0;
    s->sortie = TUBE_NUL;
}

#else
/* Lance la session d'un visiteur : « grym servir programme --sans-navigateur », son adresse lue sur sa sortie. */
static int lancer_session(Aiguilleur *a, Session *s) {
    int t[2];
    if (pipe(t) != 0) return 0;
    pid_t p = fork();
    if (p < 0) { close(t[0]); close(t[1]); return 0; }
    if (p == 0) {
        dup2(t[1], STDOUT_FILENO);
        close(t[0]);
        close(t[1]);
        close(a->ecoute);
        setenv("GRYM_SESSION", "1", 1);   /* « le service à plusieurs postes » (3.18) */
        if (a->pub) setenv("GRYM_PUBLIC", "1", 1);   /* 3.60 : pas de premier compte, les essais de connexion se disent */
        const char *argv[10];
        int n = 0;
        argv[n++] = a->grym;
        argv[n++] = "servir";
        argv[n++] = a->programme;
        argv[n++] = "--sans-navigateur";
        if (a->base) { argv[n++] = "--base"; argv[n++] = a->base; }
        if (a->ecriture) { argv[n++] = "--ecriture"; argv[n++] = a->ecriture; }
        argv[n] = NULL;
        execvp(a->grym, (char *const *)argv);
        _exit(127);
    }
    close(t[1]);
    /* la première ligne d'adresse : « http://127.0.0.1:PORT/?jeton=JETON », dix secondes au plus */
    char ligne[4096];
    size_t n = 0;
    int trouve = 0;
    const time_t debut = time(NULL);
    while (!trouve && n < sizeof ligne - 1 && time(NULL) - debut < 10) {
        struct pollfd q = { t[0], POLLIN, 0 };
        if (poll(&q, 1, 500) <= 0) continue;
        ssize_t r = read(t[0], ligne + n, sizeof ligne - 1 - n);
        if (r <= 0) break;
        n += (size_t)r;
        ligne[n] = 0;
        const char *h = strstr(ligne, "http://127.0.0.1:");
        const char *j = h ? strstr(h, "/?jeton=") : NULL;
        if (j && strlen(j + 8) >= 32) {
            s->port = atoi(h + 17);
            memcpy(s->jeton, j + 8, 32);
            s->jeton[32] = 0;
            trouve = s->port > 0;
        }
    }
    if (!trouve) {
        kill(p, SIGTERM);
        waitpid(p, NULL, 0);
        close(t[0]);
        return 0;
    }
    fcntl(t[0], F_SETFD, FD_CLOEXEC);
    s->pid = p;
    s->sortie = t[0];
    s->derniere = time(NULL);
    s->connecte = 0;
    s->nligne = 0;
    return 1;
}

static void arreter_session(Session *s) {
    if (s->pid != 0) {
        kill(s->pid, SIGTERM);
        waitpid(s->pid, NULL, 0);
    }
    if (s->sortie != TUBE_NUL) close(s->sortie);
    s->pid = 0;
    s->sortie = TUBE_NUL;
}

#endif

/* Fils : lit le reste du corps, transmet la requête récrite à la session, rend sa réponse au navigateur. */
static void transmettre(const Session *s, Flux *f, char *e, size_t lu, size_t te) {
    size_t lcl = 0;
    const char *cl = entete(e, "content-length", &lcl);
    const unsigned long corps = cl ? strtoul(cl, NULL, 10) : 0;
    if (corps > MAX_CORPS) { repondre_simple(f, "413 Payload Too Large", NULL, "Trop gros."); return; }
    int c = (int)socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in ad;
    memset(&ad, 0, sizeof ad);
    ad.sin_family = AF_INET;
    ad.sin_addr.s_addr = htonl(0x7F000001);
    ad.sin_port = htons((unsigned short)s->port);
    if (!prise_valide(c) || connect(c, (struct sockaddr *)&ad, sizeof ad) != 0) {
        repondre_simple(f, "502 Bad Gateway", NULL, "La session ne répond pas : recharge la page.");
        if (prise_valide(c)) prise_fermer(c);
        return;
    }
    /* la ligne de requête, puis les en-têtes, sans ceux que la session vérifie ; puis les siens */
    Chaine r = {0};
    const char *fl = strstr(e, "\r\n");
    char *premiere = grym_allouer((size_t)(fl - e) + 1);
    memcpy(premiere, e, (size_t)(fl - e));
    premiere[fl - e] = 0;
    chaine_ajouter(&r, premiere);
    free(premiere);
    chaine_ajouter(&r, "\r\n");
    int origine = 0;
    for (const char *l = fl + 2; l < e + te - 2;) {
        const char *fin = strstr(l, "\r\n");
        const size_t n = (size_t)(fin - l);
        char *x = grym_allouer(n + 1);
        memcpy(x, l, n);
        x[n] = 0;
        char *deux = strchr(x, ':');
        int garder = 1;
        if (deux) {
            for (char *p = x; p < deux; p++) *p = (char)(*p >= 'A' && *p <= 'Z' ? *p + 32 : *p);
            *deux = 0;
            if (!strcmp(x, "host") || !strcmp(x, "cookie") || !strcmp(x, "referer") || !strcmp(x, "connection")) garder = 0;
            if (!strcmp(x, "origin")) { garder = 0; origine = 1; }
            *deux = ':';
            if (garder) memcpy(x, l, (size_t)(deux - x));   /* le nom tel qu'il était */
        }
        if (garder) { chaine_ajouter(&r, x); chaine_ajouter(&r, "\r\n"); }
        free(x);
        l = fin + 2;
    }
    char *siens = grym_formater("Host: 127.0.0.1:%d\r\nCookie: grym_%d=%s\r\nConnection: close\r\n\r\n", s->port,
                                s->port, s->jeton);
    chaine_ajouter(&r, siens);
    free(siens);
    if (origine) {
        char *o = grym_formater("Origin: http://127.0.0.1:%d\r\n\r\n", s->port);
        r.n -= 2;   /* l'origine avant la ligne vide */
        r.d[r.n] = 0;
        chaine_ajouter(&r, o);
        free(o);
    }
    int ok = tout_ecrire(c, r.d, r.n) && tout_ecrire(c, e + te, lu - te);
    free(r.d);
    /* le reste du corps, puis la réponse */
    prise_delai(f->fd, 30);
    char tampon[65536];
    for (unsigned long reste = corps > lu - te ? corps - (lu - te) : 0; ok && reste;) {
        long n = flux_lire(f, tampon, reste < sizeof tampon ? reste : sizeof tampon);
        if (n <= 0) { ok = 0; break; }
        ok = tout_ecrire(c, tampon, (size_t)n);
        reste -= (unsigned long)n;
    }
    for (;;) {
        long n = prise_lire(c, tampon, sizeof tampon);
        if (n <= 0) break;
        if (!flux_ecrire(f, tampon, (size_t)n)) break;
    }
    prise_fermer(c);
}

static Session *session_de(Aiguilleur *a, const char *v, size_t n) {
    if (!v || n != 32) return NULL;
    for (int k = 0; k < MAX_SESSIONS; k++)
        if (a->s[k].visiteur[0] && meme(v, n, a->s[k].visiteur)) return &a->s[k];
    return NULL;
}

/* Le veilleur du programme (3.53) : ramassé avant les sessions (POSIX : waitpid(-1) le prendrait sinon) ; mort en échec,
 * relancé 30 s plus tard ; fini avec succès (plus rien à veiller, ou un autre veilleur tient la base), laissé tel quel. */
static void surveiller_veilleur(Aiguilleur *a) {
    if (!a->avec_veilleur) return;
    int code = 0;
    const time_t t = time(NULL);
    if (veilleur_fils_termine(&a->veilleur, &code)) {
        if (code == 0) a->avec_veilleur = 0;
        else {
            printf("Le veilleur s'est arrêté (code %d) : il repart dans 30 s.\n", code);
            fflush(stdout);
            a->relance_veilleur = t + 30;
        }
    }
    if (a->relance_veilleur && t >= a->relance_veilleur) {
        a->relance_veilleur = 0;
        if (!veilleur_fils_lancer(&a->veilleur, a->grym, a->programme, a->base, a->ecriture)) a->relance_veilleur = t + 30;
    }
}

/* Recopie ce que les sessions écrivent (leurs messages, leurs erreurs) ; ferme les sessions terminées. (« veiller »
 * jusqu'à la 3.52 : renommée, le veilleur des échéances étant autre chose.) */
static void surveiller_sessions(Aiguilleur *a) {
    surveiller_veilleur(a);
    char b[4096];
#ifdef _WIN32
    for (int k = 0; k < MAX_SESSIONS; k++) {
        Session *s = &a->s[k];
        for (DWORD dispo = 0, lu = 0; s->sortie != TUBE_NUL;) {
            if (!PeekNamedPipe(s->sortie, NULL, 0, NULL, &dispo, NULL)) { CloseHandle(s->sortie); s->sortie = TUBE_NUL; break; }
            if (!dispo) break;
            if (!ReadFile(s->sortie, b, sizeof b, &lu, NULL) || !lu) { CloseHandle(s->sortie); s->sortie = TUBE_NUL; break; }
            recopier(a, s, b, lu);
        }
        if (s->pid != 0 && WaitForSingleObject(s->pid, 0) == WAIT_OBJECT_0) {   /* la session est finie */
            CloseHandle(s->pid);
            s->pid = 0;
            if (s->sortie != TUBE_NUL) { CloseHandle(s->sortie); s->sortie = TUBE_NUL; }
        }
    }
    fflush(stdout);
#else
    for (int k = 0; k < MAX_SESSIONS; k++) {
        Session *s = &a->s[k];
        if (s->sortie < 0) continue;
        struct pollfd q = { s->sortie, POLLIN, 0 };
        while (poll(&q, 1, 0) > 0) {
            ssize_t n = read(s->sortie, b, sizeof b);
            if (n <= 0) { if (s->nligne) ligne_de_session(a, s); close(s->sortie); s->sortie = -1; break; }
            recopier(a, s, b, (size_t)n);
        }
    }
    fflush(stdout);
    for (pid_t p; (p = waitpid(-1, NULL, WNOHANG)) > 0;)
        for (int k = 0; k < MAX_SESSIONS; k++)
            if (a->s[k].pid == p) {
                a->s[k].pid = 0;
                if (a->s[k].sortie >= 0) { close(a->s[k].sortie); a->s[k].sortie = -1; }
            }
#endif
    const time_t maintenant = time(NULL);
    for (int k = 0; k < MAX_SESSIONS; k++)
        if (a->s[k].pid != 0 && maintenant - a->s[k].derniere > a->inactivite) {
            printf("Session %.6s… arrêtée : inactive depuis %d min.\n", a->s[k].visiteur, a->inactivite / 60);
            arreter_session(&a->s[k]);
        }
}

static int parmi(const char *x, size_t n, char *const *liste, size_t nb, const char *seul) {
    if (!x) return 0;
    if (!liste) return n == strlen(seul) && strncmp(x, seul, n) == 0;
    for (size_t k = 0; k < nb; k++)
        if (n == strlen(liste[k]) && strncmp(x, liste[k], n) == 0) return 1;
    return 0;
}

/* Le frein d'une adresse (8 novembre 2026) : dix jetons faux en dix minutes, ou dix nouveaux visiteurs en dix minutes,
 * et l'adresse attend la fin de la fenêtre. Un poste du cabinet n'en approche jamais ; un essai de mots de passe par
 * sessions neuves (chacune donnant cinq essais au programme) s'y heurte. La table oublie l'adresse la plus ancienne. */
enum { FENETRE = 600, LIMITE = 10 };

/* quoi : 0 les nouveaux visiteurs, 1 les jetons faux, 2 les essais de connexion refusés (--public, 3.60). */
static int *frein(Aiguilleur *a, uint32_t ip, int quoi) {
    const time_t t = time(NULL);
    int k, vieux = 0;
    for (k = 0; k < MAX_FREINS; k++) {
        if (a->freins[k].ip == ip && a->freins[k].debut) break;
        if (a->freins[k].debut < a->freins[vieux].debut) vieux = k;
    }
    if (k == MAX_FREINS) {
        k = vieux;
        a->freins[k].ip = ip;
        a->freins[k].debut = t;
        a->freins[k].echecs = a->freins[k].nouveaux = a->freins[k].connexions = 0;
    }
    if (t - a->freins[k].debut > FENETRE) {
        a->freins[k].debut = t;
        a->freins[k].echecs = a->freins[k].nouveaux = a->freins[k].connexions = 0;
    }
    return quoi == 2 ? &a->freins[k].connexions : quoi == 1 ? &a->freins[k].echecs : &a->freins[k].nouveaux;
}

/* ---------- Derrière un frontal (« --public », 3.60, grammaire § 24.11) ---------- */

int aiguilleur_ipv4(const char *s, size_t n, unsigned long *ip) {
    unsigned long v = 0;
    size_t k = 0;
    for (int partie = 0; partie < 4; partie++) {
        if (partie && (k >= n || s[k++] != '.')) return 0;
        unsigned long x = 0;
        size_t chiffres = 0;
        while (k < n && s[k] >= '0' && s[k] <= '9' && chiffres < 3) { x = x * 10 + (unsigned long)(s[k++] - '0'); chiffres++; }
        if (!chiffres || x > 255) return 0;
        v = (v << 8) | x;
    }
    if (k != n) return 0;
    *ip = v;
    return 1;
}

/* Une adresse IPv6 écrite (« 2001:db8::1 ») : ses huit groupes, « :: » déplié. Sans zone ni crochets ; la forme
 * « ::ffff:1.2.3.4 » est lue par l'appelant. */
static int ipv6(const char *s, size_t n, unsigned g[8]) {
    unsigned avant[8], apres[8];
    int na = 0, np = 0, double_vu = 0;
    size_t k = 0;
    if (n >= 2 && s[0] == ':' && s[1] == ':') { double_vu = 1; k = 2; }
    while (k < n) {
        unsigned x = 0;
        size_t chiffres = 0;
        for (; k < n && chiffres < 4; k++, chiffres++) {
            const char c = s[k];
            if (c >= '0' && c <= '9') x = x * 16 + (unsigned)(c - '0');
            else if ((c | 0x20) >= 'a' && (c | 0x20) <= 'f') x = x * 16 + (unsigned)((c | 0x20) - 'a' + 10);
            else break;
        }
        if (!chiffres || na + np >= 8) return 0;
        if (double_vu) apres[np++] = x; else avant[na++] = x;
        if (k == n) break;
        if (s[k] != ':') return 0;
        k++;
        if (k < n && s[k] == ':') {
            if (double_vu) return 0;
            double_vu = 1;
            k++;
        } else if (k == n) return 0;   /* un seul « : » en fin */
    }
    if (double_vu ? na + np > 7 : na != 8) return 0;
    for (int q = 0; q < 8; q++) g[q] = q < na ? avant[q] : q >= 8 - np ? apres[q - (8 - np)] : 0;
    return 1;
}

/* L'adresse du visiteur. Hors --public, ou quand la requête ne vient pas du frontal déclaré : celle du pair, la seule
 * qui ne se falsifie pas. Venue du frontal : la dernière adresse du dernier « X-Forwarded-For », celle que le frontal a
 * vue lui-même et ajoutée ; ce qui précède, le visiteur a pu l'écrire. Une adresse IPv6 se compte par réseau (ses 64
 * premiers bits : un abonné en reçoit autant d'adresses qu'il veut), rangée dans 240.0.0.0/4, que personne n'habite.
 * Un en-tête absent ou illisible : l'adresse du frontal lui-même. */
static uint32_t adresse_visiteur(const Aiguilleur *a, const char *e, uint32_t pair) {
    if (!a->pub || pair != (uint32_t)a->pub->frontal) return pair;
    const char *v = NULL;
    size_t n = 0;
    const char *nom = "x-forwarded-for";
    const size_t ln = strlen(nom);
    for (const char *l = strstr(e, "\r\n"); l && l[2] && !(l[2] == '\r' && l[3] == '\n'); l = strstr(l + 2, "\r\n")) {
        const char *d = l + 2;
        size_t k = 0;
        while (k < ln && d[k] && (d[k] | 0x20) == nom[k]) k++;
        if (k == ln && d[k] == ':') {
            v = d + ln + 1;
            n = (size_t)(strstr(v, "\r\n") - v);
        }
    }
    if (!v) return pair;
    for (size_t k = n; k > 0; k--)
        if (v[k - 1] == ',') { v += k; n -= k; break; }
    while (n && (*v == ' ' || *v == '\t')) { v++; n--; }
    while (n && (v[n - 1] == ' ' || v[n - 1] == '\t')) n--;
    unsigned long ip4 = 0;
    if (aiguilleur_ipv4(v, n, &ip4)) return (uint32_t)ip4;
    if (n > 7 && v[0] == ':' && v[1] == ':' && (v[2] | 0x20) == 'f' && (v[3] | 0x20) == 'f' && (v[4] | 0x20) == 'f'
        && (v[5] | 0x20) == 'f' && v[6] == ':' && aiguilleur_ipv4(v + 7, n - 7, &ip4))
        return (uint32_t)ip4;
    unsigned g[8];
    if (!ipv6(v, n, g)) return pair;
    uint32_t h = 2166136261u;   /* FNV-1a des quatre premiers groupes */
    for (int q = 0; q < 4; q++) {
        h = (h ^ (g[q] >> 8)) * 16777619u;
        h = (h ^ (g[q] & 0xFF)) * 16777619u;
    }
    return 0xF0000000u | (h & 0x0FFFFFFFu);
}

/* Ce qu'une session publique dit à l'aiguilleur sur sa sortie (vm.c, « connecter ») : une ligne par essai de connexion. */
#define MARQUE_REFUS "[grym-public] refus"
#define MARQUE_CONNECTE "[grym-public] connecté"

static void ligne_de_session(Aiguilleur *a, Session *s) {
    size_t n = s->nligne;
    const int finie = n && s->ligne[n - 1] == '\n';
    if (finie) n--;
    const size_t lr = strlen(MARQUE_REFUS), lc = strlen(MARQUE_CONNECTE);
    size_t garde = n;
    if (finie && n >= lr && memcmp(s->ligne + n - lr, MARQUE_REFUS, lr) == 0) {
        ++*frein(a, s->ip, 2);
        garde = n - lr;
    } else if (finie && n >= lc && memcmp(s->ligne + n - lc, MARQUE_CONNECTE, lc) == 0) {
        s->connecte = 1;
        garde = n - lc;
    }
    if (garde == n) fwrite(s->ligne, 1, s->nligne, stdout);   /* une ligne ordinaire, telle quelle */
    else if (garde) { fwrite(s->ligne, 1, garde, stdout); fputc('\n', stdout); }
    s->nligne = 0;
}

/* Recopie la sortie d'une session dans le terminal ; en public, ligne par ligne, sans ses marques. */
static void recopier(Aiguilleur *a, Session *s, const char *b, size_t n) {
    if (!a->pub) { fwrite(b, 1, n, stdout); return; }
    for (size_t k = 0; k < n; k++) {
        s->ligne[s->nligne++] = b[k];
        if (b[k] == '\n' || s->nligne == sizeof s->ligne) ligne_de_session(a, s);
    }
}

/* Toutes les places sont prises par des sessions qui tournent : en public, une page, pas une ligne de texte. Le thème de
 * l'application n'est connu que d'une session : cette page a le sien, sobre, clair ou sombre selon le navigateur. */
static void repondre_plein(Flux *f) {
    repondre_simple(f, "503 Service Unavailable", "Retry-After: 120\r\n",
                    "<!doctype html><html lang=\"fr\"><meta charset=\"utf-8\">"
                    "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
                    "<title>Le site est plein</title>"
                    "<style>body{font-family:system-ui,sans-serif;max-width:32rem;margin:20vh auto;padding:0 1.5rem;"
                    "line-height:1.5;color:#1f2328;background:#fbfbf9}h1{font-size:1.6rem}"
                    "@media(prefers-color-scheme:dark){body{color:#e6e6e3;background:#161719}}</style>"
                    "<h1>Le site est plein</h1>"
                    "<p>Toutes les places du site sont prises. Réessaie dans deux minutes : une place se libère dès "
                    "qu'un visiteur s'en va.</p></html>");
}

#ifdef _WIN32
typedef struct {
    Session session;
    Flux flux;
    char *e;
    size_t lu, te;
} Confie;

static DWORD WINAPI transmettre_fil(LPVOID p) {
    Confie *x = p;
    transmettre(&x->session, &x->flux, x->e, x->lu, x->te);
    tls_fermer(x->flux.tls, 1);
    prise_fermer(x->flux.fd);
    free(x->e);
    free(x);
    return 0;
}
#endif

/* Une place pour un nouveau visiteur, son cookie, et le renvoi à « / » ; 0 quand toutes les places sont prises par des
 * sessions qui tournent, ou sans générateur aléatoire (la réponse est alors faite). */
static int placer(Aiguilleur *a, Flux *f, uint32_t ip) {
    Session *s = NULL;
    for (int k = 0; k < MAX_SESSIONS && !s; k++)
        if (!a->s[k].visiteur[0]) s = &a->s[k];
    if (!s) {
        /* plus de place libre : la place d'un visiteur dont la session ne tourne plus, le plus anciennement vu, est
         * reprise. Avant (28 novembre 2026), une place ne se libérait jamais : au 33e visiteur depuis le lancement,
         * 503 jusqu'au redémarrage, alors qu'un navigateur fermé perd son cookie et revient en nouveau visiteur. Le
         * visiteur délogé, s'il revient avec son ancien cookie, est renvoyé à l'adresse affichée (en public : il
         * reçoit une place neuve). */
        surveiller_sessions(a);   /* les sessions qui viennent de finir */
        for (int k = 0; k < MAX_SESSIONS; k++)
            if (a->s[k].pid == 0 && (!s || a->s[k].derniere < s->derniere)) s = &a->s[k];
        if (s) {
            printf("Visiteur %.6s… : sa place, inoccupée, est reprise.\n", s->visiteur);
            if (s->sortie != TUBE_NUL) arreter_session(s);
        }
    }
    if (!s) {
        if (a->pub) repondre_plein(f);
        else /* l'aiguilleur n'a pas encore de session, donc pas de langue de session : la langue de départ de l'interface, le français */
        repondre_simple(f, "503 Service Unavailable", NULL, chrome(LANGUE_FRANCAIS, CH_TROP_DE_SESSIONS));
        return 0;
    }
    if (!hex_aleatoire(s->visiteur)) { s->visiteur[0] = 0; refuser(f, "Aucun générateur aléatoire."); return 0; }
    s->pid = 0;
    s->sortie = TUBE_NUL;
    s->derniere = time(NULL);   /* vu à l'instant : sa place n'est pas la première reprise */
    s->ip = ip;
    s->connecte = 0;
    s->nligne = 0;
    char *c = grym_formater("Set-Cookie: grym_aiguilleur=%s; HttpOnly; SameSite=Strict; Path=/%s\r\nLocation: /\r\n",
                            s->visiteur, a->tls || (a->pub && a->pub->cookie_secure) ? "; Secure" : "");
    repondre_simple(f, "303 See Other", c, "");
    free(c);
    printf("Nouveau visiteur %.6s….\n", s->visiteur);
    fflush(stdout);
    return 1;
}

static void accueillir(Aiguilleur *a, int fd, uint32_t pair) {
    Flux flux = { fd, NULL }, *f = &flux;
    prise_delai(fd, 5);   /* la poignée de main et les en-têtes : 5 s au plus */
    if (a->tls) {
        char *pb = NULL;
        flux.tls = tls_accepter(a->tls, fd, &pb);
        if (!flux.tls) { free(pb); prise_fermer(fd); return; }   /* un navigateur en clair, un balayage du réseau */
    }
    size_t lu = 0, te = 0;
    char *e = lire_entetes(f, &lu, &te);
    if (!e) { tls_fermer(flux.tls, 0); prise_fermer(fd); return; }
    size_t lh = 0, lo = 0, lv = 0;
    const char *h = entete(e, "host", &lh), *o = entete(e, "origin", &lo);
    const char *v = cookie_visiteur(e, &lv);
    const int post = strncmp(e, "POST ", 5) == 0;
    /* les mêmes gardes que serveur.c : l'hôte attendu (pas de DNS rebinding), l'origine d'un envoi ; sur le réseau,
     * les noms du certificat seulement (§ 12) */
    if (!parmi(h, lh, a->hotes, a->nb_hotes, a->hote)) { refuser(f, "Nom d'hôte inattendu."); goto fin; }
    if (post && !parmi(o, lo, a->origines, a->nb_hotes, a->origine)) { refuser(f, "Origine inattendue."); goto fin; }
    const uint32_t ip = adresse_visiteur(a, e, pair);   /* --public : celle que le frontal a vue ; sinon le pair */
    Session *s = session_de(a, v, lv);
    if (a->pub) {
        /* 3.60 : pas de jeton d'adresse ; l'adresse publique suffit, la connexion du programme fait le reste. Une
         * adresse qui a épuisé ses essais de connexion attend, sauf ses visiteurs déjà connectés. */
        if (*frein(a, ip, 2) >= LIMITE && !(s && s->connecte)) {
            repondre_simple(f, "429 Too Many Requests", "Retry-After: 600\r\n",
                            "Trop d'essais de connexion depuis cette adresse : attends dix minutes.");
            goto fin;
        }
        if (!s) {
            if (strncmp(e, "GET ", 4) != 0) { refuser(f, "Accès refusé : ouvre d'abord la page du site."); goto fin; }
            if (*frein(a, ip, 0) >= LIMITE) {
                repondre_simple(f, "429 Too Many Requests", "Retry-After: 600\r\n",
                                "Trop de visites depuis cette adresse : attends dix minutes.");
                goto fin;
            }
            ++*frein(a, ip, 0);
            placer(a, f, ip);
            goto fin;
        }
        s->ip = ip;
    }
    if (!a->pub && s && strncmp(e, "GET /?jeton=", 12) == 0) {
        /* un visiteur connu rouvre l'adresse à jeton (un marque-page, l'icône d'un écran d'accueil) : avec le bon jeton,
         * il retourne à sa session, sans nouveau cookie ; avant (28 novembre 2026), la requête partait telle quelle à la
         * session, qui comparait ce jeton au sien et répondait 403 */
        const char *j = e + 12, *fj = strchr(j, ' ');
        if (fj && meme(j, (size_t)(fj - j), a->jeton)) repondre_simple(f, "303 See Other", "Location: /\r\n", "");
        else refuser(f, "Accès refusé : ouvre l'adresse affichée dans le terminal.");
        goto fin;
    }
    if (!a->pub && !s && strncmp(e, "GET /?jeton=", 12) == 0) {
        /* un nouveau visiteur, avec le jeton de l'adresse affichée : sa session, son cookie */
        const char *j = e + 12, *fj = strchr(j, ' ');
        if (*frein(a, ip, 1) >= LIMITE || *frein(a, ip, 0) >= LIMITE) {
            repondre_simple(f, "429 Too Many Requests", "Retry-After: 600\r\n",
                            "Trop d'essais depuis ce poste : attends dix minutes.");
            goto fin;
        }
        if (!fj || !meme(j, (size_t)(fj - j), a->jeton)) {
            ++*frein(a, ip, 1);
            refuser(f, "Accès refusé : ouvre l'adresse affichée dans le terminal.");
            goto fin;
        }
        ++*frein(a, ip, 0);
        placer(a, f, ip);
        goto fin;
    }
    if (!s) { refuser(f, "Accès refusé : ouvre l'adresse affichée dans le terminal."); goto fin; }
    if (s->pid == 0) {   /* première visite, ou session terminée ou arrêtée : elle (re)naît */
        if (!lancer_session(a, s)) {
            repondre_simple(f, "502 Bad Gateway", NULL, "La session ne démarre pas : vois le terminal de l'aiguilleur.");
            goto fin;
        }
        printf("Session %.6s… : port interne %d.\n", s->visiteur, s->port);
        fflush(stdout);
    }
    s->derniere = time(NULL);
#ifdef _WIN32
    /* un fil d'exécution reprend la connexion, son chiffrement et la requête ; il ne lit de la session que son port et
     * son jeton, recopiés */
    Confie *x = grym_allouer(sizeof *x);
    x->session = *s;
    x->flux = flux;
    x->e = e;
    x->lu = lu;
    x->te = te;
    HANDLE fil = CreateThread(NULL, 0, transmettre_fil, x, 0, NULL);
    if (!fil) {
        free(x);
        repondre_simple(f, "503 Service Unavailable", NULL, "Plus de fil d'exécution disponible.");
    } else {
        CloseHandle(fil);
        return;   /* le fil ferme la connexion et libère la requête */
    }
#else
    pid_t p = fork();
    if (p == 0) {
        close(a->ecoute);
        signal(SIGINT, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        transmettre(s, f, e, lu, te);
        tls_fermer(flux.tls, 1);
        _exit(0);
    }
    if (p < 0) repondre_simple(f, "503 Service Unavailable", NULL, "Plus de processus disponible.");
    else {   /* le fils a sa copie de la connexion chiffrée : le père oublie la sienne, sans rien envoyer */
        tls_fermer(flux.tls, 0);
        flux.tls = NULL;
    }
#endif
fin:
    free(e);
    if (flux.tls) tls_fermer(flux.tls, 1);
    prise_fermer(fd);
}

int aiguilleur_servir(const char *grym, const char *programme, int port, int navigateur, int inactivite,
                      const char *reseau, const char *base, const char *ecriture, void (*ouvrir)(const char *adresse),
                      int avec_veilleur, const AiguilleurPublic *en_public) {
    static Aiguilleur a;   /* 3.60 : la table des freins a grandi ; hors de la pile */
    memset(&a, 0, sizeof a);
    a.pub = reseau ? NULL : en_public;
    a.base = base;
    a.ecriture = ecriture;
    char **noms = NULL;
    size_t nb_noms = 0;
    if (reseau) {   /* § 12 : le certificat du serveur, ses noms ; écoute sur toutes les adresses, en TLS seulement */
        char *pb = NULL;
        a.tls = tls_serveur_creer(reseau, &pb);
        if (a.tls && !tls_noms(reseau, &noms, &nb_noms, &pb)) { tls_serveur_detruire(a.tls); a.tls = NULL; }
        if (!a.tls) { fprintf(stderr, "%s\n", pb); free(pb); return EXIT_FAILURE; }
        if (!port) port = 8443;
    }
    a.grym = grym;
    a.programme = programme;
    a.inactivite = inactivite > 0 ? inactivite * 60 : 30 * 60;
    for (int k = 0; k < MAX_SESSIONS; k++) a.s[k].sortie = TUBE_NUL;
#ifdef _WIN32
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w) != 0) { fputs("Réseau indisponible (WSAStartup).\n", stderr); return EXIT_FAILURE; }
    SetEnvironmentVariableA("GRYM_SESSION", "1");   /* hérité par les sessions : « le service à plusieurs postes » */
#endif
    if (!hex_aleatoire(a.jeton)) { fputs("Aucun générateur aléatoire du système : pas de jeton.\n", stderr); return EXIT_FAILURE; }
    if (reseau) {
        /* 8 novembre 2026 : sur le réseau, le jeton se garde dans le dossier des certificats (« jeton », lisible par son
         * seul propriétaire) : l'adresse des postes reste la même d'un matin à l'autre, un marque-page suffit. Effacer
         * le fichier en donne un neuf, et retire l'accès à tous les marque-pages. */
        char *chemin = grym_formater("%s/jeton", reseau);
        FILE *fj = fopen(chemin, "r");
        char lu[64] = "";
        if (fj) {
            if (!fgets(lu, sizeof lu, fj)) lu[0] = 0;
            fclose(fj);
        }
        size_t n = 0;
        while (n < 32 && ((lu[n] >= '0' && lu[n] <= '9') || (lu[n] >= 'a' && lu[n] <= 'f'))) n++;
        if (n == 32) memcpy(a.jeton, lu, 32);
        else if ((fj = fopen(chemin, "w")) != NULL) {
#ifndef _WIN32
            fchmod(fileno(fj), 0600);
#endif
            fprintf(fj, "%s\n", a.jeton);
            fclose(fj);
        }
        free(chemin);
    }
    {   /* 3.66 : l'adresse d'accueil, héritée par chaque session (son manifeste, pour l'écran d'accueil d'un téléphone) :
         * l'adresse à jeton, ou « / » derrière --public, où il n'y a pas de jeton */
        char accueil[48];
        snprintf(accueil, sizeof accueil, a.pub ? "/" : "/?jeton=%s", a.jeton);
#ifdef _WIN32
        SetEnvironmentVariableA("GRYM_ACCUEIL", accueil);
#else
        setenv("GRYM_ACCUEIL", accueil, 1);
#endif
    }
    a.ecoute = (int)socket(AF_INET, SOCK_STREAM, 0);
#ifndef _WIN32
    int un = 1;   /* Windows : SO_REUSEADDR laisserait un autre programme prendre le même port */
    setsockopt(a.ecoute, SOL_SOCKET, SO_REUSEADDR, &un, sizeof un);
#endif
    struct sockaddr_in ad;
    memset(&ad, 0, sizeof ad);
    ad.sin_family = AF_INET;
    /* 127.0.0.1, sauf --reseau : alors toutes les adresses, en TLS seulement (docs/v2.md, § 5, règle 1 ; § 12) */
    ad.sin_addr.s_addr = htonl(reseau ? INADDR_ANY : 0x7F000001);
    ad.sin_port = htons((unsigned short)port);
    if (!prise_valide(a.ecoute) || bind(a.ecoute, (struct sockaddr *)&ad, sizeof ad) != 0 || listen(a.ecoute, 64) != 0) {
        if (port) fprintf(stderr, "Le port %d est déjà pris : choisis-en un autre avec --port.\n", port);
        else fputs("Impossible d'écouter sur 127.0.0.1.\n", stderr);
        return EXIT_FAILURE;
    }
#ifdef _WIN32
    SetHandleInformation((HANDLE)(SOCKET)a.ecoute, HANDLE_FLAG_INHERIT, 0);   /* les sessions n'en héritent pas */
#else
    fcntl(a.ecoute, F_SETFD, FD_CLOEXEC);
#endif
    socklen_t l = sizeof ad;
    getsockname(a.ecoute, (struct sockaddr *)&ad, &l);
    a.port = ntohs(ad.sin_port);
    snprintf(a.hote, sizeof a.hote, "127.0.0.1:%d", a.port);
    snprintf(a.origine, sizeof a.origine, "http://127.0.0.1:%d", a.port);
    char adresse[300];
    snprintf(adresse, sizeof adresse, "http://127.0.0.1:%d/?jeton=%s", a.port, a.jeton);
    if (a.tls) {
        a.hotes = grym_allouer(nb_noms * sizeof *a.hotes);
        a.origines = grym_allouer(nb_noms * sizeof *a.origines);
        for (size_t k = 0; k < nb_noms; k++) {
            const int v6 = strchr(noms[k], ':') != NULL;   /* une adresse IPv6 s'écrit entre crochets */
            a.hotes[k] = grym_formater(v6 ? "[%s]:%d" : "%s:%d", noms[k], a.port);
            a.origines[k] = grym_formater(v6 ? "https://[%s]:%d" : "https://%s:%d", noms[k], a.port);
        }
        a.nb_hotes = nb_noms;
        snprintf(adresse, sizeof adresse, "%s/?jeton=%s", a.origines[0], a.jeton);
    }
    if (a.pub) {
        /* 3.60 : derrière un frontal. L'écoute reste sur 127.0.0.1, en clair ; le seul hôte accepté est le nom public,
         * la seule origine celle du site (https si le frontal chiffre, --cookie-secure). */
        a.hotes = grym_allouer(sizeof *a.hotes);
        a.origines = grym_allouer(sizeof *a.origines);
        a.hotes[0] = grym_dupliquer(a.pub->nom);
        a.origines[0] = grym_formater("%s://%s", a.pub->cookie_secure ? "https" : "http", a.pub->nom);
        a.nb_hotes = 1;
        printf("« %s » est servi en public, une session par navigateur, derrière un frontal :\n"
               "  le frontal (%lu.%lu.%lu.%lu) transmet à http://127.0.0.1:%d\n"
               "  les visiteurs ouvrent %s\n"
               "Aucun port n'est ouvert vers l'extérieur : grym n'écoute que sur cette machine.\nCtrl+C pour arrêter.\n",
               programme, a.pub->frontal >> 24, (a.pub->frontal >> 16) & 255, (a.pub->frontal >> 8) & 255,
               a.pub->frontal & 255, a.port, a.origines[0]);
    } else {
        printf("« %s » est servi, une session par navigateur, à l'adresse :\n  %s\n%sCtrl+C pour arrêter.\n", programme, adresse,
               a.tls ? "Sur le réseau local, en TLS : chaque poste a installé l'autorité du cabinet (docs/v2.md, § 12).\n" : "");
    }
    fflush(stdout);
#ifdef _WIN32
    SetConsoleCtrlHandler(sur_ctrl, TRUE);
#else
    signal(SIGPIPE, SIG_IGN);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = sur_signal;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
#endif
    if (avec_veilleur) a.avec_veilleur = veilleur_fils_lancer(&a.veilleur, grym, programme, base, ecriture);
    if (navigateur && ouvrir && !a.pub) ouvrir(adresse);   /* en public, l'adresse est celle du frontal */
    while (!arreter) {
#ifdef _WIN32
        WSAPOLLFD q = { (SOCKET)a.ecoute, POLLRDNORM, 0 };
        const int r = WSAPoll(&q, 1, 1000);
        const int pret = r > 0 && (q.revents & POLLRDNORM);
#else
        struct pollfd q = { a.ecoute, POLLIN, 0 };
        const int r = poll(&q, 1, 1000);
        const int pret = r > 0 && (q.revents & POLLIN);
#endif
        surveiller_sessions(&a);
        if (pret) {
            struct sockaddr_in de;
#ifdef _WIN32
            int lde = sizeof de;
#else
            socklen_t lde = sizeof de;
#endif
            memset(&de, 0, sizeof de);
            int f = (int)accept(a.ecoute, (struct sockaddr *)&de, &lde);
            if (prise_valide(f)) accueillir(&a, f, ntohl(de.sin_addr.s_addr));
        }
    }
    printf("Arrêt : les sessions se ferment.\n");
    fflush(stdout);
    for (int k = 0; k < MAX_SESSIONS; k++) arreter_session(&a.s[k]);
    veilleur_fils_arreter(&a.veilleur);
#ifndef _WIN32
    while (waitpid(-1, NULL, WNOHANG) > 0) {}
#endif
    prise_fermer(a.ecoute);
    for (size_t k = 0; k < a.nb_hotes; k++) { free(a.hotes[k]); free(a.origines[k]); }
    free(a.hotes);
    free(a.origines);
    for (size_t k = 0; k < nb_noms; k++) free(noms[k]);
    free(noms);
    tls_serveur_detruire(a.tls);
    return EXIT_SUCCESS;
}
