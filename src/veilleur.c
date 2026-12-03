/* GrymoiR : le veilleur (3.53, grammaire § 23.7 ; conception « le programme qui vit seul », § 4.1 à 4.3).
 *
 * Le tour du veilleur :
 * - il relit le programme si sa source, ou celle d'un fichier qu'il utilise, a changé ; une version qui ne se compile
 *   plus est dite au journal, et l'ancienne reste ;
 * - pour chaque échéance, ce qu'il y a à faire maintenant (machine_echeance_a_faire) : la naissance (notée sans être
 *   jouée), rien, ou l'occurrence due, qu'il joue (machine_executer_echeance), une ligne au journal par occurrence ;
 * - puis il dort jusqu'à la prochaine occurrence, 30 s au plus (l'ordinateur mis en veille, l'horloge réglée : au réveil,
 *   le tour suivant rattrape), sans jamais tourner à vide : POSIX, poll() sur un tube que les signaux remplissent ;
 *   Windows, WaitForMultipleObjects().
 * Une base occupée par un autre programme n'est pas un échec : l'occurrence reste à jouer, le veilleur le dit une fois
 * et réessaie 5 s plus tard, puis 10, 20, 30 s. Une échéance qui demande ce que la console ne sait pas faire (un
 * courriel, un envoi sur internet, une transcription) est laissée à l'application, qui la rattrapera à son ouverture.
 * Un seul veilleur par base sur une machine : le fichier « base.grymd-veilleur », verrouillé tant qu'il vit (POSIX :
 * fcntl ; Windows : ouvert sans partage d'écriture) ; un second attend qu'il s'arrête pour prendre le relais.
 *
 * localtime(), echeances_maintenant() et les machines : un seul fil d'exécution. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "veilleur.h"
#include "analyseur.h"
#include "bytecode.h"
#include "chemins.h"
#include "compilateur.h"
#include "echeances.h"
#include "mime.h"
#include "texte.h"
#include "vm.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

enum { SOMMEIL_MAX = 30, RELAIS = 5, PREMIER_ESSAI = 5, UNE_HEURE = 3600, EN_RETARD = 5,
       CADENCE_DOSSIER = 5,   /* un dossier surveillé se regarde toutes les 5 s au plus (3.54) */
       STABILITE = 5,         /* un fichier dont la taille et la date n'ont pas bougé depuis 5 s est entier (3.54) */
       CADENCE_RELEVE = 300 }; /* une messagerie se relève toutes les 5 minutes (3.65) */

static const char PREFIXE[] = "\x01" "échéance ";

/* L'interface de l'hôte (3.64) : NULL, celle de la console. */
static const Interface *interface_hote = NULL;

void veilleur_hote(const Interface *hote) { interface_hote = hote; }   /* pas « interface » : sous Windows, une macro (objbase.h) */

/* ---------------------------------------------------------------- */
/* L'arrêt demandé, et le sommeil qui l'entend                       */
/* ---------------------------------------------------------------- */

#ifdef _WIN32
static volatile LONG arret_demande = 0;
static HANDLE reveil = NULL;            /* Ctrl+C, la fermeture de la console */
static HANDLE arret_hote = NULL;        /* l'événement de l'hôte (GRYM_VEILLEUR_ARRET) */
static HANDLE hote = NULL;              /* le processus de l'hôte (GRYM_VEILLEUR_PARENT) : sa fin réveille */

static BOOL WINAPI sur_ctrl(DWORD t) {
    (void)t;
    arret_demande = 1;
    if (reveil) SetEvent(reveil);
    return TRUE;
}

static HANDLE poignee_de(const char *variable) {
    const char *v = getenv(variable);
    if (!v || !*v) return NULL;
    return (HANDLE)(uintptr_t)strtoull(v, NULL, 10);
}

static void preparer_arret(void) {
    reveil = CreateEventW(NULL, TRUE, FALSE, NULL);
    arret_hote = poignee_de("GRYM_VEILLEUR_ARRET");
    hote = poignee_de("GRYM_VEILLEUR_PARENT");
    SetConsoleCtrlHandler(sur_ctrl, TRUE);
}

/* Dort jusqu'à `secondes`, ou jusqu'à une demande d'arrêt. */
static void dormir(int secondes) {
    HANDLE h[3];
    DWORD n = 0;
    if (reveil) h[n++] = reveil;
    if (arret_hote) h[n++] = arret_hote;
    if (hote) h[n++] = hote;
    if (!n) { Sleep((DWORD)secondes * 1000); return; }
    const DWORD r = WaitForMultipleObjects(n, h, FALSE, (DWORD)secondes * 1000);
    if (r - WAIT_OBJECT_0 < n) arret_demande = 1;   /* WAIT_OBJECT_0 vaut 0 : « r >= 0 » toujours vrai, refusé par -Werror */
}

static int hote_parti(void) { return hote && WaitForSingleObject(hote, 0) == WAIT_OBJECT_0; }

static double horloge_fine(void) { return (double)GetTickCount() / 1000.0; }   /* une durée : le retour à zéro tous les 49 jours ne compte pas */
#else
static volatile sig_atomic_t arret_demande = 0;
static int tube[2] = { -1, -1 };   /* un octet par signal : le sommeil s'interrompt sans course */
static long pid_hote = 0;          /* GRYM_VEILLEUR_PARENT : s'il n'est plus notre père, l'hôte a disparu */

static void sur_signal(int n) {
    (void)n;
    arret_demande = 1;
    if (tube[1] >= 0) {
        const char x = 1;
        ssize_t e = write(tube[1], &x, 1);
        (void)e;
    }
}

static void preparer_arret(void) {
    if (pipe(tube) == 0) {
        for (int k = 0; k < 2; k++) {
            fcntl(tube[k], F_SETFD, FD_CLOEXEC);
            fcntl(tube[k], F_SETFL, fcntl(tube[k], F_GETFL) | O_NONBLOCK);
        }
    }
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = sur_signal;
    sa.sa_flags = SA_RESTART;   /* une commande en cours (§ 15.10) n'est pas interrompue : l'occurrence finit d'abord */
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    const char *p = getenv("GRYM_VEILLEUR_PARENT");
    if (p && *p) pid_hote = strtol(p, NULL, 10);
}

static void dormir(int secondes) {
    if (arret_demande) return;
    struct pollfd q = { tube[0], POLLIN, 0 };
    if (tube[0] < 0) { sleep((unsigned)secondes); return; }
    if (poll(&q, 1, secondes * 1000) > 0) {
        char b[16];
        while (read(tube[0], b, sizeof b) > 0) {}
    }
}

static int hote_parti(void) { return pid_hote > 0 && (long)getppid() != pid_hote; }

static double horloge_fine(void) {
    struct timeval t;
    gettimeofday(&t, NULL);
    return (double)t.tv_sec + (double)t.tv_usec / 1e6;
}
#endif

/* ---------------------------------------------------------------- */
/* Le journal                                                       */
/* ---------------------------------------------------------------- */

/* Une ligne : « [15.03.2027 07:00:57] … », à l'heure du veilleur (celle de GRYM_HORLOGE dans les essais). */
static void journal(time_t t, const char *format, ...) {
    const struct tm *l = localtime(&t);
    if (l) printf("[%02d.%02d.%04d %02d:%02d:%02d] ", l->tm_mday, l->tm_mon + 1, l->tm_year + 1900, l->tm_hour, l->tm_min,
                  l->tm_sec);
    va_list a;
    va_start(a, format);
    vprintf(format, a);
    va_end(a);
    putchar('\n');
    fflush(stdout);
}

static time_t maintenant(void) {
    time_t t;
    char *erreur = NULL;
    if (!echeances_maintenant(&t, &erreur)) { free(erreur); t = time(NULL); }   /* vérifiée au démarrage */
    return t;
}

/* « 4,0 s » */
static void duree_en_clair(double s, char texte[32]) {
    snprintf(texte, 32, "%.1f s", s < 0 ? 0.0 : s);
    char *point = strchr(texte, '.');
    if (point) *point = ',';
}

/* ---------------------------------------------------------------- */
/* Le programme, compilé une fois par échéance                      */
/* ---------------------------------------------------------------- */

/* Ce qu'un passage a vu d'un fichier d'un dossier surveillé (3.54) : depuis quand il n'a plus bougé. */
typedef struct {
    char *nom;
    long long taille, modifie;
    double depuis;      /* l'horloge fine du premier passage qui l'a vu ainsi */
    int laisse_dit;     /* « attend l'application » déjà dit pour lui */
} Observation;

typedef struct {
    char *cle;          /* « chaque jour à 07:00 » */
    char *phrase;       /* « chaque jour à 7:00 », pour le journal */
    Echeance e;
    unsigned char *octets;   /* son module compilé (compilateur_mode_echeance), sérialisé : une machine prend les blocs du
                                module qu'elle exécute, chaque usage en relit donc une copie fraîche */
    size_t taille;
    const char *manque; /* ce que la console ne sait pas faire, ou NULL */
    /* la base occupée */
    time_t reessai;     /* pas avant ce moment ; 0 : tout de suite */
    int delai;
    time_t occupee_depuis;
    int occupee_dite, heure_dite;
    char *erreur_dite;  /* la dernière erreur dite, pour ne pas la répéter à chaque tour */
    /* un dossier surveillé (3.54) */
    char *dossier;      /* tel que la clé le dit (« à traiter »), NULL pour une échéance au temps */
    Observation *vus;   /* ce que le dernier passage a vu du dossier */
    size_t nb_vus;
    int absent_dit;     /* « n'existe pas » déjà dit */
    double attente;     /* secondes avant qu'un fichier vu devienne stable ; 0 : aucun n'attend */
    /* une relève (3.65) */
    char *messagerie;   /* ce qui suit « la messagerie » dans la clé, NULL pour une autre échéance */
    unsigned char *octets_mess;   /* le module qui lit la messagerie (compilateur_mode_messagerie), sérialisé */
    size_t taille_mess;
    time_t prochaine_releve;      /* pas avant ce moment ; 0 : tout de suite */
} Veillee;

typedef struct {
    char *chemin;
    char *contenu;      /* tel qu'il était lu : la relecture compare */
    size_t taille;
} Source;

typedef struct {
    Veillee *v;
    size_t n;
    Source *sources;
    size_t nb_sources;
} Version;

static void oublier_vus(Veillee *v) {
    for (size_t k = 0; k < v->nb_vus; k++) free(v->vus[k].nom);
    free(v->vus);
    v->vus = NULL;
    v->nb_vus = 0;
}

static void version_liberer(Version *x) {
    for (size_t k = 0; k < x->n; k++) {
        oublier_vus(&x->v[k]);
        free(x->v[k].dossier);
        free(x->v[k].messagerie);
        free(x->v[k].octets_mess);
        free(x->v[k].cle);
        free(x->v[k].phrase);
        free(x->v[k].erreur_dite);
        free(x->v[k].octets);
    }
    free(x->v);
    for (size_t k = 0; k < x->nb_sources; k++) {
        free(x->sources[k].chemin);
        free(x->sources[k].contenu);
    }
    free(x->sources);
    memset(x, 0, sizeof *x);
}

static int est_compact(const char *chemin) {
    const size_t l = strlen(chemin);
    return l > 6 && strcmp(chemin + l - 6, ".grymc") == 0;
}

static char *texte_erreur(const char *chemin, const Diagnostic *d) {
    const char *f = d->fichier ? d->fichier : chemin;
    return d->ligne ? grym_formater("%s:%d:%d : erreur : %s", f, d->ligne, d->colonne, d->message ? d->message : "")
                    : grym_formater("%s : erreur : %s", f, d->message ? d->message : "");
}

/* Analyse puis compile la source ; cle : NULL (le programme) ou l'échéance. NULL et *erreur sinon. */
static int mode_messagerie_veilleur = 0;   /* 3.65 : compiler_source compile la messagerie d'une relève */

static Module *compiler_source(const char *chemin, const char *source, size_t taille, const char *cle, Programme *garde,
                               char **erreur) {
    Portee *portee = portee_creer();
    portee_fichier(portee, chemin);
    Programme p;
    Diagnostic d;
    memset(&d, 0, sizeof d);
    Module *m = NULL;
    const int lu = est_compact(chemin) ? analyser_compact(source, taille, portee, &p, &d)
                                       : analyser(source, taille, portee, 0, &p, &d);
    if (lu) {
        compilateur_mode_echeance(cle);
        compilateur_mode_messagerie(mode_messagerie_veilleur);
        m = compiler(&p, &d);
        compilateur_mode_messagerie(0);
        compilateur_mode_echeance(NULL);
        if (garde && m) *garde = p;
        else programme_liberer(&p);
    }
    if (!m) *erreur = texte_erreur(chemin, &d);
    diagnostic_liberer(&d);
    portee_detruire(portee);
    return m;
}

static void ajouter_source(Version *x, const char *chemin, char *contenu, size_t taille) {
    Source *s = grym_allouer((x->nb_sources + 1) * sizeof *s);
    if (x->nb_sources) memcpy(s, x->sources, x->nb_sources * sizeof *s);
    free(x->sources);
    x->sources = s;
    s[x->nb_sources].chemin = grym_dupliquer(chemin);
    s[x->nb_sources].contenu = contenu;
    s[x->nb_sources].taille = taille;
    x->nb_sources++;
}

/* Le programme et ses échéances : 1 et *x ; 0 et *erreur. */
static int charger_version(const char *chemin, Version *x, char **erreur) {
    memset(x, 0, sizeof *x);
    size_t taille = 0;
    char *source = chemin_lire(chemin, &taille);
    if (!source) { *erreur = grym_formater("Impossible d'ouvrir « %s ».", chemin); return 0; }
    Programme p;
    memset(&p, 0, sizeof p);
    Module *tout = compiler_source(chemin, source, taille, NULL, &p, erreur);
    if (!tout) { free(source); return 0; }
    char *copie = grym_allouer(taille + 1);
    memcpy(copie, source, taille);
    copie[taille] = 0;
    ajouter_source(x, chemin, copie, taille);
    for (size_t k = 0; k < p.nb_fichiers; k++) {   /* les fichiers utilisés (§ 21) : la relecture les surveille aussi */
        if (!p.fichiers[k]) continue;
        size_t t = 0;
        char *c = chemin_lire(p.fichiers[k], &t);
        ajouter_source(x, p.fichiers[k], c, c ? t : 0);
    }
    programme_liberer(&p);
    size_t n = 0;
    for (size_t k = 0; k < tout->nb; k++)
        if (tout->blocs[k] && tout->blocs[k]->nom && !strncmp(tout->blocs[k]->nom, PREFIXE, sizeof PREFIXE - 1)) n++;
    x->v = grym_allouer((n ? n : 1) * sizeof *x->v);
    memset(x->v, 0, (n ? n : 1) * sizeof *x->v);
    Machine *console = machine_creer();   /* l'interface de la console : ce qu'elle ne sait pas faire */
    if (interface_hote) machine_interface(console, interface_hote);   /* 3.64 : ou celle de l'hôte, qui en sait plus */
    int ok = 1;
    for (size_t k = 0; k < tout->nb && ok; k++) {
        const Bloc *b = tout->blocs[k];
        if (!b || !b->nom || strncmp(b->nom, PREFIXE, sizeof PREFIXE - 1) != 0) continue;
        const char *cle = b->nom + sizeof PREFIXE - 1;
        Veillee *v = &x->v[x->n];
        if (!echeance_lire_cle(cle, &v->e)) continue;   /* une sorte qu'une version plus récente connaît */
        Module *mod = compiler_source(chemin, source, taille, cle, NULL, erreur);
        if (!mod) { ok = 0; break; }
        v->cle = grym_dupliquer(cle);
        v->phrase = echeance_phrase_de_cle(cle);
        v->dossier = echeance_dossier_de_cle(cle);   /* 3.54 : NULL pour une échéance au temps */
        v->messagerie = echeance_messagerie_de_cle(cle);   /* 3.65 : NULL hors d'une relève */
        v->manque = machine_echeance_manque(console, mod, 0);
        if (v->messagerie && !(interface_hote && interface_hote->relever && interface_hote->relever_message))
            v->manque = "elle relève une messagerie";
        v->octets = module_serialiser(mod, &v->taille);
        module_detruire(mod);
        if (v->messagerie) {   /* la messagerie se relit à chaque relève, par un module à elle */
            mode_messagerie_veilleur = 1;
            Module *mm = compiler_source(chemin, source, taille, cle, NULL, erreur);
            mode_messagerie_veilleur = 0;
            if (!mm) { ok = 0; x->n++; break; }
            v->octets_mess = module_serialiser(mm, &v->taille_mess);
            module_detruire(mm);
        }
        v->delai = PREMIER_ESSAI;
        x->n++;
    }
    machine_detruire(console);
    module_detruire(tout);
    free(source);
    if (!ok) { version_liberer(x); return 0; }
    return 1;
}

/* Une source a-t-elle changé depuis la lecture ? */
static int version_changee(const Version *x) {
    for (size_t k = 0; k < x->nb_sources; k++) {
        size_t t = 0;
        char *c = chemin_lire(x->sources[k].chemin, &t);
        const int pareil = (!c && !x->sources[k].contenu)
                        || (c && x->sources[k].contenu && t == x->sources[k].taille && !memcmp(c, x->sources[k].contenu, t));
        free(c);
        if (!pareil) return 1;
    }
    return 0;
}

/* ---------------------------------------------------------------- */
/* Un seul veilleur par base sur une machine                        */
/* ---------------------------------------------------------------- */

#ifdef _WIN32
typedef HANDLE Verrou;
#define VERROU_NUL INVALID_HANDLE_VALUE
static wchar_t *large(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = grym_allouer((size_t)(n > 0 ? n : 1) * sizeof *w);
    if (n <= 0 || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) w[0] = 0;
    return w;
}
/* Ouvert en écriture sans partage d'écriture : un second veilleur ne peut pas l'ouvrir ; Windows le ferme à la fin du
 * processus, même tué. */
static Verrou verrouiller(const char *chemin, long *autre) {
    wchar_t *w = large(chemin);
    HANDLE h = CreateFileW(w, GENERIC_WRITE, FILE_SHARE_READ, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    free(w);
    *autre = 0;
    if (h == INVALID_HANDLE_VALUE) return VERROU_NUL;
    char t[32];
    DWORD ecrit = 0;
    snprintf(t, sizeof t, "%lu\n", (unsigned long)GetCurrentProcessId());
    SetEndOfFile(h);
    WriteFile(h, t, (DWORD)strlen(t), &ecrit, NULL);
    return h;
}
static void deverrouiller(Verrou v) { if (v != VERROU_NUL) CloseHandle(v); }
#else
typedef int Verrou;
#define VERROU_NUL (-1)
/* fcntl : le verrou tombe avec le processus, même tué ; un fichier à part, jamais la base (SQLite pose ses propres
 * verrous fcntl sur elle, et en fermer un autre descripteur les ferait tomber). */
static Verrou verrouiller(const char *chemin, long *autre) {
    *autre = 0;
    int f = open(chemin, O_RDWR | O_CREAT, 0644);
    if (f < 0) return VERROU_NUL;
    fcntl(f, F_SETFD, FD_CLOEXEC);
    struct flock l;
    memset(&l, 0, sizeof l);
    l.l_type = F_WRLCK;
    l.l_whence = SEEK_SET;
    if (fcntl(f, F_SETLK, &l) != 0) {
        if (fcntl(f, F_GETLK, &l) == 0 && l.l_type != F_UNLCK) *autre = (long)l.l_pid;
        close(f);
        return VERROU_NUL;
    }
    char t[32];
    snprintf(t, sizeof t, "%ld\n", (long)getpid());
    if (ftruncate(f, 0) == 0 && write(f, t, strlen(t)) < 0) { /* le numéro n'est qu'une indication */ }
    return f;
}
static void deverrouiller(Verrou v) { if (v != VERROU_NUL) close(v); }
#endif

/* ---------------------------------------------------------------- */
/* Le tour                                                          */
/* ---------------------------------------------------------------- */

typedef struct {
    const char *programme, *base, *ecriture, *dossier;
    int un_tour;
} Veilleur;

/* Une copie fraîche du module d'une échéance ; NULL (impossible : il a été écrit par ce même grym). */
static Module *module_de(const Veillee *v) {
    char *erreur = NULL;
    Module *m = module_lire(v->octets, v->taille, &erreur);
    free(erreur);
    return m;
}

static Machine *machine_pour(const Veilleur *w) {
    Machine *m = machine_creer();
    if (interface_hote) machine_interface(m, interface_hote);   /* 3.64 : ce que l'hôte sait faire (l'application) */
    if (w->dossier) machine_dossier(m, w->dossier);
    machine_base(m, w->base);
    if (w->ecriture) machine_dossier_ecriture(m, w->ecriture);
    return m;
}

/* « « chaque jour à 7:00 » du 15.03.2027 à 7:00 » ; pour un dossier surveillé, « L'arrivée de « a.wav » dans « à traiter » »
 * (l'occurrence est alors le nom du fichier) : à libérer */
static char *designer(const Veillee *v, const char *occurrence) {
    if (v->dossier) return grym_formater("L'arrivée de « %s » dans « %s »", occurrence, v->dossier);
    Moment m;
    char *quand = moment_lire(occurrence, &m) ? moment_en_clair(m) : grym_dupliquer(occurrence);
    char *r = grym_formater("« %s » du %s", v->phrase, quand);
    free(quand);
    return r;
}

/* La base est occupée (ou l'occurrence n'a pas pu commencer) : dit une fois, réessayé plus tard. */
static void occupee(const Veilleur *w, Veillee *v, time_t t, const char *occurrence, const char *pourquoi, int base_prise) {
    char *qui = designer(v, occurrence);
    if (!v->occupee_dite) {
        if (base_prise)
            journal(t, "%s : la base est occupée (%s) ; l'occurrence reste à jouer%s", qui, pourquoi,
                    w->un_tour ? "." : ", le veilleur réessaie dans un instant.");
        else
            journal(t, "%s n'a pas pu commencer : %s L'occurrence reste à jouer%s", qui, pourquoi,
                    w->un_tour ? "." : ", le veilleur réessaie dans un instant.");
        v->occupee_dite = 1;
        v->occupee_depuis = t;
    } else if (!v->heure_dite && t - v->occupee_depuis >= UNE_HEURE) {
        journal(t, "%s attend depuis une heure : %s Le veilleur réessaie encore.", qui, pourquoi);
        v->heure_dite = 1;
    }
    free(qui);
    v->reessai = t + v->delai;
    v->delai = v->delai * 2 > SOMMEIL_MAX ? SOMMEIL_MAX : v->delai * 2;
}

static void libre(Veillee *v) {
    v->occupee_dite = v->heure_dite = 0;
    v->reessai = 0;
    v->delai = PREMIER_ESSAI;
}

static void dire_erreur(Veillee *v, time_t t, const char *erreur) {
    if (v->erreur_dite && !strcmp(v->erreur_dite, erreur)) return;
    journal(t, "« %s » : %s Le veilleur réessaie au tour suivant.", v->phrase, erreur);
    free(v->erreur_dite);
    v->erreur_dite = grym_dupliquer(erreur);
}

static void jouer(const Veilleur *w, Veillee *v, const char *occurrence) {
    Machine *m = machine_pour(w);
    Chaine sortie = {0};
    Diagnostic d;
    Module *mod = module_de(v);
    const double debut = horloge_fine();
    const time_t parti = maintenant();   /* le retard se mesure au départ : une échéance longue jouée à l'heure n'est pas « rattrapée » */
    int r = -2;
    if (mod) r = machine_executer_echeance(m, mod, v->cle, occurrence, &sortie, &d);
    else { memset(&d, 0, sizeof d); d.message = grym_dupliquer("Le module de l'échéance ne se relit pas."); }
    const double duree = horloge_fine() - debut;
    const int prise = machine_base_occupee(m);
    machine_detruire(m);
    module_detruire(mod);
    const time_t t = maintenant();
    char *qui = designer(v, occurrence), duree_texte[32];
    duree_en_clair(duree, duree_texte);
    if (r == 1) {
        Moment o;
        time_t joue = t;
        if (moment_lire(occurrence, &o)) moment_instant(o, &joue);
        if (parti - joue >= EN_RETARD) journal(t, "%s : rattrapée, jouée en %s.", qui, duree_texte);
        else journal(t, "%s : jouée en %s.", qui, duree_texte);
    } else if (r == 0) {
        journal(t, "%s : déjà faite ailleurs, rien à jouer.", qui);
    } else if (r == -1) {
        char *texte = echeance_texte_echec(v->cle, occurrence, d.message, d.fichier, d.ligne);
        journal(t, "%s L'échec est écrit dans la base (en %s).", texte, duree_texte);
        free(texte);
    } else {
        occupee(w, v, t, occurrence, d.message ? d.message : "raison inconnue.", prise);
    }
    if (r != -2) libre(v);
    if (sortie.d && *sortie.d) {   /* ce que le bloc affiche (« Afficher », « Signaler ») : au journal, en retrait */
        for (char *l = sortie.d; *l;) {
            char *fin = strchr(l, '\n');
            if (fin) *fin = 0;
            printf("    %s\n", l);
            if (!fin) break;
            l = fin + 1;
        }
        fflush(stdout);
    }
    free(sortie.d);
    if (r != 1 && r != 0) diagnostic_liberer(&d);
    free(qui);
}

static void tour(Veilleur *w, Version *x) {
    for (size_t k = 0; k < x->n && !arret_demande; k++) {
        Veillee *v = &x->v[k];
        if (v->manque || v->dossier || v->messagerie) continue;   /* un dossier surveillé, une relève : leur passage (3.54, 3.65) */
        const time_t t = maintenant();
        if (v->reessai && t < v->reessai) continue;
        Machine *m = machine_pour(w);
        Module *mod = module_de(v);
        char occurrence[17] = "", *erreur = NULL;
        const int r = mod ? machine_echeance_a_faire(m, mod, v->cle, t, occurrence, &erreur) : -1;
        if (!mod) erreur = grym_dupliquer("Le module de l'échéance ne se relit pas.");
        machine_detruire(m);
        module_detruire(mod);
        if (r == ECHEANCE_A_JOUER) jouer(w, v, occurrence);
        else if (r == ECHEANCE_NAISSANCE || r == ECHEANCE_FAUSSEE) {
            Moment o;
            char *quand = moment_lire(occurrence, &o) ? moment_en_clair(o) : grym_dupliquer(occurrence);
            if (r == ECHEANCE_NAISSANCE)
                journal(t, "« %s » est neuve : l'occurrence du %s est notée faite, sans être jouée.", v->phrase, quand);
            else
                journal(t, "« %s » : sa marque était plus d'un jour dans l'avenir (une horloge réglée trop loin, puis "
                           "corrigée) ; l'occurrence du %s est notée faite, sans être jouée.", v->phrase, quand);
            free(quand);
        } else if (r == -2) {
            Moment o;
            char derniere[17] = "";
            if (echeance_derniere(&v->e, t, &o, NULL)) moment_iso(o, derniere);
            occupee(w, v, t, derniere, erreur ? erreur : "raison inconnue.", 1);
        } else if (r < 0) {
            dire_erreur(v, t, erreur ? erreur : "raison inconnue.");
            v->reessai = 0;
        }
        if (r >= 0 && r != ECHEANCE_A_JOUER) libre(v);
        free(erreur);
    }
}

/* ---------------------------------------------------------------- */
/* Le dossier surveillé (3.54, grammaire § 23.8)                     */
/* ---------------------------------------------------------------- */

/* L'attente de stabilité : STABILITE, ou GRYM_STABILITE (secondes, de 0 à 3600), pour les essais. */
static int stabilite(void) {
    const char *t = getenv("GRYM_STABILITE");
    char *fin = NULL;
    const long n = t && *t ? strtol(t, &fin, 10) : -1;
    return n >= 0 && n <= 3600 && fin && !*fin ? (int)n : STABILITE;
}

static int chemin_absolu_ecrit(const char *c) {
    return c[0] == '/' || c[0] == '\\' || (c[0] && c[1] == ':' && (c[2] == '/' || c[2] == '\\'));
}

/* Le dossier réel : « ~/ » le dossier de l'utilisateur ; un chemin absolu tel quel ; sinon, relatif au dossier
 * d'écriture s'il est fixé (une application fabriquée : c'est là qu'on dépose), ou au dossier du programme. */
static char *dossier_reel(const Veilleur *w, const char *ecrit) {
    if (ecrit[0] == '~' && (ecrit[1] == '/' || ecrit[1] == '\\')) return grym_chemin_utilisateur(ecrit);
    if (chemin_absolu_ecrit(ecrit)) return grym_dupliquer(ecrit);
    if (w->ecriture) return grym_formater("%s/%s", w->ecriture, ecrit);
    if (w->dossier) return grym_formater("%s/%s", w->dossier, ecrit);
    return grym_dupliquer(ecrit);
}

/* La base et ses fichiers compagnons (« -journal », « -veilleur », « -echeance », « .clés ») dans le dossier surveillé :
 * jamais des arrivées, sans quoi le veilleur se répondrait à lui-même. Le préfixe à ignorer, ou NULL. */
static char *prefixe_de_la_base(const Veilleur *w, const char *reel) {
    char *a = chemin_absolu(reel), *b = chemin_absolu(w->base), *r = NULL;
    if (a && b) {   /* les dossiers comparés absolus (sous Windows, chemin_absolu les met en minuscules) ; le nom, tel qu'écrit */
        const char *barre = strrchr(b, '/');
        const char *nom = strrchr(w->base, '/');
#ifdef _WIN32
        const char *contre = strrchr(w->base, '\\');
        if (contre && (!nom || contre > nom)) nom = contre;
#endif
        if (barre && (size_t)(barre - b) == strlen(a) && !strncmp(a, b, strlen(a))) r = grym_dupliquer(nom ? nom + 1 : w->base);
    }
    free(a);
    free(b);
    return r;
}

static int ordre_des_noms(const void *x, const void *y) {
    return strcmp(((const EntreeDossier *)x)->nom, ((const EntreeDossier *)y)->nom);
}

/* Une arrivée jouée : une ligne au journal, et ce que le bloc affiche, en retrait. */
static void jouer_arrivee(const Veilleur *w, Veillee *v, const char *chemin, const EntreeDossier *e, const char *modifie) {
    Machine *m = machine_pour(w);
    Chaine sortie = {0};
    Diagnostic d;
    Module *mod = module_de(v);
    const double debut = horloge_fine();
    int r = -2;
    if (mod) r = machine_executer_arrivee(m, mod, v->cle, chemin, e->nom, e->taille, modifie, &sortie, &d);
    else { memset(&d, 0, sizeof d); d.message = grym_dupliquer("Le module de l'échéance ne se relit pas."); }
    const double duree = horloge_fine() - debut;
    const int prise = machine_base_occupee(m);
    machine_detruire(m);
    module_detruire(mod);
    const time_t t = maintenant();
    char *qui = designer(v, e->nom), duree_texte[32];
    duree_en_clair(duree, duree_texte);
    if (r == 1) journal(t, "%s : traitée en %s.", qui, duree_texte);
    else if (r == 0) journal(t, "%s : déjà traitée ailleurs, rien à faire.", qui);
    else if (r == -1) {
        char *texte = echeance_texte_echec(v->cle, e->nom, d.message, d.fichier, d.ligne);
        journal(t, "%s L'échec est écrit dans la base (en %s) ; le fichier reste en place et ne sera pas repris tel quel : "
                   "renomme-le, ou dépose-le de nouveau, modifié.", texte, duree_texte);
        free(texte);
    } else occupee(w, v, t, e->nom, d.message ? d.message : "raison inconnue.", prise);
    if (r != -2) libre(v);
    if (sortie.d && *sortie.d) {
        for (char *l = sortie.d; *l;) {
            char *fin = strchr(l, '\n');
            if (fin) *fin = 0;
            printf("    %s\n", l);
            if (!fin) break;
            l = fin + 1;
        }
        fflush(stdout);
    }
    free(sortie.d);
    if (r != 1 && r != 0) diagnostic_liberer(&d);
    free(qui);
}

/* Le passage sur un dossier surveillé : ce qu'il contient ; la naissance ; chaque fichier ordinaire, ni caché ni
 * temporaire, que la base ne connaît pas et qui n'a plus bougé depuis l'attente de stabilité, joué une fois. Le dossier
 * n'est que lu : rien n'y est écrit, aucun fichier n'y est touché. */
static void passage_dossier(const Veilleur *w, Veillee *v) {
    const time_t t = maintenant();
    v->attente = 0;
    if (v->reessai && t < v->reessai) return;
    char *reel = dossier_reel(w, v->dossier);
    EntreeDossier *l = NULL;
    size_t n = 0;
    const int existe = grym_lister_dossier(reel, &l, &n);
    if (!existe) {
        if (!v->absent_dit) journal(t, "Le dossier « %s » n'existe pas : « %s » attend qu'il existe.", reel, v->phrase);
        v->absent_dit = 1;
        oublier_vus(v);
    } else if (v->absent_dit) {
        journal(t, "Le dossier « %s » existe : « %s » le surveille.", reel, v->phrase);
        v->absent_dit = 0;
    }
    /* les candidats : des fichiers ordinaires, ni cachés, ni temporaires, ni la base */
    char *prefixe = existe ? prefixe_de_la_base(w, reel) : NULL;
    size_t nc = 0;
    for (size_t k = 0; k < n; k++) {
        const EntreeDossier *e = &l[k];
        const int garde = e->sorte == ENTREE_FICHIER && !e->cache && !arrivee_nom_ignore(e->nom)
                       && !(prefixe && !strncmp(e->nom, prefixe, strlen(prefixe)));
        if (garde) l[nc++] = l[k];
        else free(l[k].nom);
    }
    free(prefixe);
    if (nc > 1) qsort(l, nc, sizeof *l, ordre_des_noms);
    /* la stabilité : un fichier vu avec la même taille et la même date garde son « depuis » */
    const double fin = horloge_fine();
    Observation *vus = grym_allouer((nc ? nc : 1) * sizeof *vus);
    for (size_t k = 0; k < nc; k++) {
        vus[k].nom = grym_dupliquer(l[k].nom);
        vus[k].taille = l[k].taille;
        vus[k].modifie = l[k].modifie;
        vus[k].depuis = fin;
        vus[k].laisse_dit = 0;
        for (size_t q = 0; q < v->nb_vus; q++)
            if (!strcmp(v->vus[q].nom, l[k].nom) && v->vus[q].taille == l[k].taille && v->vus[q].modifie == l[k].modifie) {
                vus[k].depuis = v->vus[q].depuis;
                vus[k].laisse_dit = v->vus[q].laisse_dit;
            }
    }
    oublier_vus(v);
    v->vus = vus;
    v->nb_vus = nc;
    /* ce que la base connaît déjà, ou la naissance */
    const char **noms = grym_allouer((nc ? nc : 1) * sizeof *noms);
    const char **modifies = grym_allouer((nc ? nc : 1) * sizeof *modifies);
    long long *tailles = grym_allouer((nc ? nc : 1) * sizeof *tailles);
    char (*isos)[21] = grym_allouer((nc ? nc : 1) * sizeof *isos);
    unsigned char *connus = grym_allouer(nc ? nc : 1);
    for (size_t k = 0; k < nc; k++) {
        noms[k] = l[k].nom;
        tailles[k] = l[k].taille;
        instant_iso_utc(l[k].modifie, isos[k]);
        modifies[k] = isos[k];
        connus[k] = 0;
    }
    Machine *m = machine_pour(w);
    Module *mod = module_de(v);
    char *erreur = NULL;
    const int r = mod ? machine_arrivees_connues(m, mod, v->cle, t, nc, noms, tailles, modifies, connus, &erreur) : -1;
    if (!mod) erreur = grym_dupliquer("Le module de l'échéance ne se relit pas.");
    machine_detruire(m);
    module_detruire(mod);
    if (r == ECHEANCE_NAISSANCE) {
        if (!existe)
            journal(t, "« %s » est neuve : son dossier n'existe pas encore ; chaque fichier qui y arrivera sera traité.", v->phrase);
        else if (!nc)
            journal(t, "« %s » est neuve : le dossier « %s » est vide ; chaque fichier qui y arrivera sera traité.", v->phrase, reel);
        else if (nc == 1)
            journal(t, "« %s » est neuve : 1 fichier déjà présent dans « %s » est noté connu, sans être traité.", v->phrase, reel);
        else
            journal(t, "« %s » est neuve : %lu fichiers déjà présents dans « %s » sont notés connus, sans être traités.", v->phrase,
                    (unsigned long)nc, reel);
        libre(v);
    } else if (r == -2) {
        occupee(w, v, t, nc ? l[0].nom : "?", erreur ? erreur : "raison inconnue.", 1);
    } else if (r < 0) {
        dire_erreur(v, t, erreur ? erreur : "raison inconnue.");
    } else {
        libre(v);
        const int s = stabilite();
        for (size_t k = 0; k < nc && !arret_demande; k++) {
            if (connus[k]) continue;
            const double reste = vus[k].depuis + s - horloge_fine();
            if (reste > 0) {   /* en cours de copie, peut-être : il attend le passage suivant */
                if (v->attente <= 0 || reste < v->attente) v->attente = reste;
                continue;
            }
            if (v->manque) {   /* laissé à l'application : ni joué, ni noté */
                if (!vus[k].laisse_dit)
                    journal(maintenant(), "L'arrivée de « %s » dans « %s » attend l'application : %s. Le fichier reste à traiter ; "
                                          "l'application le prendra à son ouverture.", l[k].nom, v->dossier, v->manque);
                vus[k].laisse_dit = 1;
                continue;
            }
            char *chemin = grym_formater("%s/%s", reel, l[k].nom);
            jouer_arrivee(w, v, chemin, &l[k], isos[k]);
            free(chemin);
            if (v->reessai) break;   /* la base occupée : le passage suivant reprendra */
        }
    }
    free(erreur);
    free(noms);
    free(modifies);
    free(tailles);
    free(isos);
    free(connus);
    grym_liberer_dossier(l, nc);
    free(reel);
}

/* Tous les dossiers surveillés ; 1 si un fichier attend encore sa stabilité. */
static int passages_dossiers(const Veilleur *w, Version *x) {
    int attend = 0;
    for (size_t k = 0; k < x->n && !arret_demande; k++)
        if (x->v[k].dossier) {
            passage_dossier(w, &x->v[k]);
            attend |= x->v[k].attente > 0;
        }
    return attend;
}

/* ---------------------------------------------------------------- */
/* La relève d'une messagerie (3.65, grammaire § 25.3)               */
/* ---------------------------------------------------------------- */

/* La cadence des relèves : CADENCE_RELEVE, ou GRYM_CADENCE_RELEVE (secondes, de 1 à 3600), pour les essais. */
static int cadence_releve(void) {
    const char *t = getenv("GRYM_CADENCE_RELEVE");
    char *fin = NULL;
    const long n = t && *t ? strtol(t, &fin, 10) : -1;
    return n >= 1 && n <= 3600 && fin && !*fin ? (int)n : CADENCE_RELEVE;
}

static Module *module_messagerie_de(const Veillee *v) {
    char *erreur = NULL;
    Module *m = module_lire(v->octets_mess, v->taille_mess, &erreur);
    free(erreur);
    return m;
}

static void effacer_champs(char *champs[3]) {
    for (int k = 0; k < 3; k++) {
        if (champs[k]) { memset(champs[k], 0, strlen(champs[k])); free(champs[k]); }
        champs[k] = NULL;
    }
}

static int ordre_des_uid(const void *x, const void *y) {
    const long long a = *(const long long *)x, b = *(const long long *)y;
    return a < b ? -1 : a > b;
}

/* Un courriel joué : une ligne au journal, et ce que le bloc affiche, en retrait. 1 s'il faut s'arrêter (la base
 * occupée). */
static int jouer_courriel(const Veilleur *w, Veillee *v, long long uidvalidite, long long uid, const char *octets, size_t taille) {
    MimeCourriel c;
    char *pb = NULL;
    const int lu = mime_lire(octets, taille, &c, &pb);
    free(pb);
    char *qui = mime_designation(lu ? &c : NULL, uid);
    if (lu) mime_liberer(&c);
    Machine *m = machine_pour(w);
    Chaine sortie = {0};
    Diagnostic d;
    Module *mod = module_de(v);
    const double debut = horloge_fine();
    int r = -2;
    if (mod) r = machine_executer_courriel(m, mod, v->cle, uidvalidite, uid, octets, taille, &sortie, &d);
    else { memset(&d, 0, sizeof d); d.message = grym_dupliquer("Le module de l'échéance ne se relit pas."); }
    const double duree = horloge_fine() - debut;
    const int prise = machine_base_occupee(m);
    machine_detruire(m);
    module_detruire(mod);
    const time_t t = maintenant();
    char duree_texte[32];
    duree_en_clair(duree, duree_texte);
    if (r == 1) journal(t, "Le courriel %s, dans la messagerie %s : traité en %s.", qui, v->messagerie, duree_texte);
    else if (r == 0) journal(t, "Le courriel %s, dans la messagerie %s : déjà traité ailleurs, rien à faire.", qui, v->messagerie);
    else if (r == -1) {
        char *texte = echeance_texte_echec(v->cle, qui, d.message, d.fichier, d.ligne);
        journal(t, "%s L'échec est écrit dans la base (en %s) ; le courriel reste dans la boîte et ne sera pas repris.", texte,
                duree_texte);
        free(texte);
    } else {
        char *occ = grym_formater("le courriel %s", qui);
        occupee(w, v, t, occ, d.message ? d.message : "raison inconnue.", prise);
        free(occ);
    }
    if (r != -2) libre(v);
    if (sortie.d && *sortie.d) {
        for (char *l = sortie.d; *l;) {
            char *fin = strchr(l, '\n');
            if (fin) *fin = 0;
            printf("    %s\n", l);
            if (!fin) break;
            l = fin + 1;
        }
        fflush(stdout);
    }
    free(sortie.d);
    if (r != 1 && r != 0) diagnostic_liberer(&d);
    free(qui);
    return r == -2;
}

/* La relève d'une messagerie : relire la messagerie ; lister la boîte ; la naissance ; chaque courriel que la base ne
 * connaît pas, du plus ancien au plus récent, joué une fois. La boîte n'est que lue : rien n'y est marqué lu, déplacé ni
 * effacé. */
static void passage_messagerie(const Veilleur *w, Veillee *v) {
    const time_t t = maintenant();
    if (v->reessai && t < v->reessai) return;
    if (v->prochaine_releve && t < v->prochaine_releve) return;
    v->prochaine_releve = t + cadence_releve();
    char *champs[3] = { NULL, NULL, NULL };
    Diagnostic d;
    memset(&d, 0, sizeof d);
    Machine *m = machine_pour(w);
    Module *mm = module_messagerie_de(v);
    int ok = mm ? machine_messagerie(m, mm, champs, &d) : 0;
    if (!mm) d.message = grym_dupliquer("Le module de la messagerie ne se relit pas.");
    const int prise = machine_base_occupee(m);
    machine_detruire(m);
    module_detruire(mm);
    if (!ok) {
        char *x = grym_formater("la messagerie ne se lit pas : %s", d.message ? d.message : "raison inconnue.");
        if (prise) occupee(w, v, t, "la relève", d.message ? d.message : "raison inconnue.", 1);
        else dire_erreur(v, t, x);
        free(x);
        diagnostic_liberer(&d);
        return;
    }
    long long uidvalidite = 0, *uids = NULL;
    size_t n = 0;
    char *erreur = NULL;
    if (!interface_hote->relever(interface_hote->contexte, champs[0], champs[1], champs[2], &uidvalidite, &uids, &n, &erreur)) {
        char *x = grym_formater("la relève de la messagerie %s a échoué : %s", v->messagerie, erreur ? erreur : "raison inconnue.");
        dire_erreur(v, t, x);
        free(x);
        free(erreur);
        effacer_champs(champs);
        return;
    }
    free(v->erreur_dite);   /* la relève a réussi : une erreur suivante se redira */
    v->erreur_dite = NULL;
    if (n > 1) qsort(uids, n, sizeof *uids, ordre_des_uid);
    unsigned char *connus = grym_allouer(n ? n : 1);
    memset(connus, 0, n ? n : 1);
    m = machine_pour(w);
    Module *mod = module_de(v);
    const int r = mod ? machine_courriels_connus(m, mod, v->cle, uidvalidite, n, uids, connus, &erreur) : -1;
    if (!mod) erreur = grym_dupliquer("Le module de l'échéance ne se relit pas.");
    machine_detruire(m);
    module_detruire(mod);
    if (r == ECHEANCE_NAISSANCE || r == ECHEANCE_FAUSSEE) {
        const char *pourquoi = r == ECHEANCE_NAISSANCE ? "est neuve" : "trouve une boîte refaite (son UIDVALIDITY a changé)";
        if (!n)
            journal(t, "« %s » %s : la boîte de réception est vide ; chaque courriel qui y arrivera sera traité.", v->phrase,
                    pourquoi);
        else if (n == 1)
            journal(t, "« %s » %s : 1 courriel déjà dans la boîte de réception est noté connu, sans être traité.", v->phrase,
                    pourquoi);
        else
            journal(t, "« %s » %s : %lu courriels déjà dans la boîte de réception sont notés connus, sans être traités.",
                    v->phrase, pourquoi, (unsigned long)n);
        libre(v);
    } else if (r == -2) {
        occupee(w, v, t, "la relève", erreur ? erreur : "raison inconnue.", 1);
    } else if (r < 0) {
        dire_erreur(v, t, erreur ? erreur : "raison inconnue.");
    } else {
        libre(v);
        for (size_t k = 0; k < n && !arret_demande; k++) {
            if (connus[k]) continue;
            char *octets = NULL, *pb = NULL;
            size_t taille = 0;
            if (!interface_hote->relever_message(interface_hote->contexte, champs[0], champs[1], champs[2], uidvalidite, uids[k],
                                                 &octets, &taille, &pb)) {
                char *x = grym_formater("le courriel n° %lld de la messagerie %s ne se lit pas : %s Il sera repris à la relève "
                                        "suivante.", uids[k], v->messagerie, pb ? pb : "raison inconnue.");
                journal(maintenant(), "« %s » : %s", v->phrase, x);
                free(x);
                free(pb);
                break;
            }
            const int arret = jouer_courriel(w, v, uidvalidite, uids[k], octets, taille);
            free(octets);
            if (arret || v->reessai) break;   /* la base occupée : la relève suivante reprendra */
        }
    }
    free(erreur);
    free(connus);
    free(uids);
    effacer_champs(champs);
}

/* Toutes les relèves dues. */
static void passages_messageries(const Veilleur *w, Version *x) {
    for (size_t k = 0; k < x->n && !arret_demande; k++)
        if (x->v[k].messagerie && !x->v[k].manque) passage_messagerie(w, &x->v[k]);
}

/* Combien dormir : jusqu'à la prochaine occurrence d'une échéance que le veilleur joue, ou au prochain essai d'une base
 * occupée ; une seconde au moins, SOMMEIL_MAX au plus ; CADENCE_DOSSIER au plus s'il surveille un dossier, et jusqu'à ce
 * qu'un fichier vu devienne stable (3.54). */
static int sommeil(const Version *x) {
    const time_t t = maintenant();
    long s = SOMMEIL_MAX;
    for (size_t k = 0; k < x->n; k++) {
        const Veillee *v = &x->v[k];
        if (v->dossier) {
            if (s > CADENCE_DOSSIER) s = CADENCE_DOSSIER;
            if (v->attente > 0 && (long)(v->attente + 0.999) < s) s = (long)(v->attente + 0.999);
        }
        if (v->reessai && (long)(v->reessai - t) < s) s = (long)(v->reessai - t);
        if (v->messagerie && !v->manque) {   /* 3.65 */
            const long r = v->prochaine_releve > t ? (long)(v->prochaine_releve - t) : 1;
            if (r < s) s = r;
        }
        if (v->manque || v->dossier || v->messagerie) continue;
        Moment o;
        time_t joue;
        if (echeance_prochaine(&v->e, t, &o, &joue) && (long)(joue - t) < s) s = (long)(joue - t);
    }
    return s < 1 ? 1 : (int)s;
}

static void dire_laissees(const Version *x, time_t t) {
    for (size_t k = 0; k < x->n; k++)
        if (x->v[k].manque && x->v[k].messagerie)   /* 3.65 */
            journal(t, "« %s » attend l'application : %s. Le veilleur ne relève pas ; les courriels restent dans la boîte, et "
                       "l'application les prendra à son ouverture.", x->v[k].phrase, x->v[k].manque);
        else if (x->v[k].manque && x->v[k].dossier)   /* 3.54 */
            journal(t, "« %s » attend l'application : %s. Le veilleur ne traite pas ses fichiers ; ils restent à traiter, et "
                       "l'application les prendra à son ouverture.", x->v[k].phrase, x->v[k].manque);
        else if (x->v[k].manque)
            journal(t, "« %s » attend l'application : %s. Le veilleur ne la joue pas ; l'application la rattrapera à son "
                       "ouverture.", x->v[k].phrase, x->v[k].manque);
}

/* Le chemin de la base, comme grym lancer la situe (à côté du programme : factures.grym → factures.grymd), ou --base. */
static char *base_du_programme(const char *programme) {
    const size_t l = strlen(programme);
    const size_t coupe = l > 6 && (!strcmp(programme + l - 6, ".grymc") || !strcmp(programme + l - 6, ".grymb")) ? l - 6
                       : l > 5 && !strcmp(programme + l - 5, ".grym") ? l - 5 : l;
    return grym_formater("%.*s.grymd", (int)coupe, programme);
}

int veilleur_veiller(const char *programme, const char *base, const char *ecriture, int un_tour) {
    time_t t;
    char *erreur = NULL;
    if (!echeances_maintenant(&t, &erreur)) {
        fprintf(stderr, "%s\n", erreur);
        free(erreur);
        return EXIT_FAILURE;
    }
    Version x;
    if (!charger_version(programme, &x, &erreur)) {
        fprintf(stderr, "%s\n", erreur);
        free(erreur);
        return EXIT_FAILURE;
    }
    if (!x.n) {   /* 3.64 : l'application lance son veilleur sans savoir si son programme a des échéances */
        printf("« %s » n'a aucune échéance : rien à veiller.\n", programme);
        fflush(stdout);
        version_liberer(&x);
        return EXIT_SUCCESS;
    }
    /* une échéance donne le même résultat où qu'elle tourne : « le service à plusieurs postes » n'est pas le sien */
#ifdef _WIN32
    _putenv_s("GRYM_SESSION", "");
#else
    unsetenv("GRYM_SESSION");
#endif
    Veilleur w;
    memset(&w, 0, sizeof w);
    char *chemin_base = base ? grym_dupliquer(base) : base_du_programme(programme);
    const char *barre = strrchr(programme, '/');
    char *dossier = barre ? grym_formater("%.*s", (int)(barre - programme), programme) : NULL;
    if (dossier && !*dossier) { free(dossier); dossier = grym_dupliquer("/"); }
    w.programme = programme;
    w.base = chemin_base;
    w.ecriture = ecriture;
    w.dossier = dossier;
    w.un_tour = un_tour;
    preparer_arret();
    printf("Veilleur de « %s » : %lu échéance%s, base « %s ».%s\n", programme, (unsigned long)x.n, x.n > 1 ? "s" : "",
           chemin_base, un_tour ? "" : " Ctrl+C pour arrêter.");
    fflush(stdout);
    char *chemin_verrou = grym_formater("%s-veilleur", chemin_base);
    long autre = 0;
    Verrou verrou = verrouiller(chemin_verrou, &autre);
    if (verrou == VERROU_NUL) {
        char pid[48] = "";
        if (autre > 0) snprintf(pid, sizeof pid, " (processus %ld)", autre);
        if (un_tour) {
            printf("Un veilleur tourne déjà pour la base « %s »%s : ce tour n'a rien à faire.\n", chemin_base, pid);
        } else {
            printf("Un veilleur tourne déjà pour la base « %s »%s : celui-ci attend qu'il s'arrête pour prendre le relais.\n",
                   chemin_base, pid);
            fflush(stdout);
            while (verrou == VERROU_NUL && !arret_demande && !hote_parti()) {
                dormir(RELAIS);
                if (!arret_demande) verrou = verrouiller(chemin_verrou, &autre);
            }
            if (verrou != VERROU_NUL) journal(maintenant(), "Le veilleur prend le relais.");
        }
    }
    if (verrou != VERROU_NUL) {
        dire_laissees(&x, maintenant());
        while (!arret_demande) {
            if (version_changee(&x)) {   /* relire : à un tour, avant de jouer */
                Version y;
                char *pb = NULL;
                const time_t tr = maintenant();
                if (charger_version(programme, &y, &pb)) {
                    version_liberer(&x);
                    x = y;
                    journal(tr, "« %s » a changé : relu, %lu échéance%s.", programme, (unsigned long)x.n, x.n > 1 ? "s" : "");
                    dire_laissees(&x, tr);
                } else {
                    journal(tr, "« %s » a changé mais ne se compile plus : %s Le veilleur garde la version d'avant.",
                            programme, pb);
                    free(pb);
                    /* ne pas le redire à chaque tour : les sources lues deviennent celles du disque */
                    for (size_t k = 0; k < x.nb_sources; k++) {
                        size_t n = 0;
                        free(x.sources[k].contenu);
                        x.sources[k].contenu = chemin_lire(x.sources[k].chemin, &n);
                        x.sources[k].taille = x.sources[k].contenu ? n : 0;
                    }
                }
            }
            tour(&w, &x);
            passages_messageries(&w, &x);   /* 3.65 */
            /* les dossiers surveillés (3.54) ; un seul tour (--un-tour) attend, s'il le faut, qu'un fichier vu devienne
             * stable, puis regarde encore une fois */
            if (passages_dossiers(&w, &x) && un_tour && !arret_demande) {
                double plus = 0;
                for (size_t k = 0; k < x.n; k++) if (x.v[k].attente > plus) plus = x.v[k].attente;
                dormir((int)(plus + 0.999));
                if (!arret_demande) passages_dossiers(&w, &x);
            }
            if (un_tour || arret_demande) break;
            if (hote_parti()) { journal(maintenant(), "L'hôte du veilleur s'est arrêté."); break; }
            dormir(sommeil(&x));
        }
        if (!un_tour) journal(maintenant(), "Le veilleur s'arrête.");
    }
    deverrouiller(verrou);
    free(chemin_verrou);
    version_liberer(&x);
    free(chemin_base);
    free(dossier);
    return EXIT_SUCCESS;
}

/* ---------------------------------------------------------------- */
/* Le veilleur, fils d'un hôte                                      */
/* ---------------------------------------------------------------- */

#ifdef _WIN32
/* Les arguments, cités selon les règles de la bibliothèque C de Microsoft (comme l'aiguilleur). */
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

int veilleur_fils_lancer(VeilleurFils *v, const char *grym, const char *programme, const char *base, const char *ecriture) {
    (void)grym;
    memset(v, 0, sizeof *v);
    wchar_t exe[4096];
    const DWORD le = GetModuleFileNameW(NULL, exe, 4096);
    if (le == 0 || le >= 4096) { fputs("Le veilleur ne part pas : le chemin de grym est introuvable.\n", stderr); return 0; }
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE arret = CreateEventW(&sa, TRUE, FALSE, NULL), moi = NULL;
    DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &moi, SYNCHRONIZE, TRUE, 0);
    char valeur[32];
    snprintf(valeur, sizeof valeur, "%llu", (unsigned long long)(uintptr_t)arret);
    SetEnvironmentVariableA("GRYM_VEILLEUR_ARRET", valeur);
    snprintf(valeur, sizeof valeur, "%llu", (unsigned long long)(uintptr_t)moi);
    SetEnvironmentVariableA("GRYM_VEILLEUR_PARENT", valeur);
    Chaine c = {0};
    chaine_ajouter(&c, "grym");
    citer(&c, "veiller");
    citer(&c, programme);
    if (base) { citer(&c, "--base"); citer(&c, base); }
    if (ecriture) { citer(&c, "--ecriture"); citer(&c, ecriture); }
    wchar_t *ligne = large(c.d);
    free(c.d);
    STARTUPINFOW si;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof pi);
    const BOOL ok = CreateProcessW(exe, ligne, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    free(ligne);
    SetEnvironmentVariableA("GRYM_VEILLEUR_ARRET", NULL);
    SetEnvironmentVariableA("GRYM_VEILLEUR_PARENT", NULL);
    if (moi) CloseHandle(moi);   /* le fils a sa copie */
    if (!ok) {
        if (arret) CloseHandle(arret);
        fputs("Le veilleur ne part pas (CreateProcessW).\n", stderr);
        return 0;
    }
    CloseHandle(pi.hThread);
    v->processus = pi.hProcess;
    v->arret = arret;
    return 1;
}

int veilleur_fils_termine(VeilleurFils *v, int *code) {
    if (!v->processus || WaitForSingleObject(v->processus, 0) != WAIT_OBJECT_0) return 0;
    DWORD c = 0;
    *code = GetExitCodeProcess(v->processus, &c) ? (int)c : -1;
    CloseHandle(v->processus);
    if (v->arret) CloseHandle(v->arret);
    v->processus = v->arret = NULL;
    return 1;
}

void veilleur_fils_arreter(VeilleurFils *v) {
    if (!v->processus) return;
    if (v->arret) SetEvent(v->arret);
    if (WaitForSingleObject(v->processus, 30000) != WAIT_OBJECT_0) {
        TerminateProcess(v->processus, 1);
        WaitForSingleObject(v->processus, 5000);
    }
    CloseHandle(v->processus);
    if (v->arret) CloseHandle(v->arret);
    v->processus = v->arret = NULL;
}
#else
int veilleur_fils_lancer(VeilleurFils *v, const char *grym, const char *programme, const char *base, const char *ecriture) {
    v->pid = 0;
    char hote[32];
    snprintf(hote, sizeof hote, "%ld", (long)getpid());
    fflush(stdout);
    const pid_t p = fork();
    if (p < 0) { fputs("Le veilleur ne part pas : plus de processus disponible.\n", stderr); return 0; }
    if (p == 0) {
        /* rien de l'hôte ne passe au veilleur, sauf ses trois sorties : sa prise d'écoute resterait ouverte (et son port
         * pris) tant que le veilleur vit */
        long max = sysconf(_SC_OPEN_MAX);
        for (long f = 3; f < (max > 0 && max < 4096 ? max : 4096); f++) close((int)f);
        setenv("GRYM_VEILLEUR_PARENT", hote, 1);   /* s'il n'est plus notre père, l'hôte a disparu sans nous arrêter */
        unsetenv("GRYM_SESSION");
        signal(SIGPIPE, SIG_DFL);
        const char *argv[10];
        int n = 0;
        argv[n++] = grym;
        argv[n++] = "veiller";
        argv[n++] = programme;
        if (base) { argv[n++] = "--base"; argv[n++] = base; }
        if (ecriture) { argv[n++] = "--ecriture"; argv[n++] = ecriture; }
        argv[n] = NULL;
        execvp(grym, (char *const *)argv);
        _exit(127);
    }
    v->pid = (long)p;
    return 1;
}

int veilleur_fils_termine(VeilleurFils *v, int *code) {
    if (v->pid <= 0) return 0;
    int etat = 0;
    const pid_t r = waitpid((pid_t)v->pid, &etat, WNOHANG);
    if (r == 0) return 0;
    *code = r > 0 && WIFEXITED(etat) ? WEXITSTATUS(etat) : -1;   /* ramassé ailleurs (ECHILD) : inconnu */
    v->pid = 0;
    return 1;
}

void veilleur_fils_arreter(VeilleurFils *v) {
    if (v->pid <= 0) return;
    kill((pid_t)v->pid, SIGTERM);
    int etat = 0;
    for (int k = 0; k < 300; k++) {   /* 30 s : l'occurrence en cours finit */
        const pid_t r = waitpid((pid_t)v->pid, &etat, WNOHANG);
        if (r != 0) { v->pid = 0; return; }
        struct timespec dixieme = { 0, 100000000L };
        nanosleep(&dixieme, NULL);
    }
    kill((pid_t)v->pid, SIGKILL);
    waitpid((pid_t)v->pid, &etat, 0);
    v->pid = 0;
}
#endif
