/* GrymoiR : l'interface par le navigateur, servie en local (v2.0-a), avec les écrans (W1).
 * Spécification : docs/v2.md (révision 0.7), § 4, § 5 et § 9 ; docs/vm.md, § 13 ; docs/web.md, § 2, § 3 et § 5.
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "serveur.h"
#include "json.h"
#include "libelles.h"
#include "chrome.h"
#include "date.h"
#include "teinte.h"
#include "vm.h"
#include "types.h"

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <bcrypt.h>
typedef SOCKET Prise;
#define PRISE_INVALIDE INVALID_SOCKET
#define fermer_prise closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int Prise;
#define PRISE_INVALIDE (-1)
#define fermer_prise close
#endif

#define ENTETES_MAX 8192          /* octets d'en-têtes (§ 9) */
#define CORPS_MAX (50L * 1024 * 1024)   /* octets d'un envoi, fichiers compris (docs/v2.md, § 10) */
#define LIGNES_MAX 1000           /* affichage gardé dans la page */
#define ATTENTE_CLIENT 5          /* secondes : un client muet est congédié */
#define ATTENTE_FIN 2             /* secondes : après la page finale, plus rien n'est demandé */

/* Une image affichée par le programme, à sa place dans le fil. */
struct Image {
    size_t position;      /* octet de l'affichage devant lequel elle se place */
    long id;              /* /image/ID */
    unsigned char *octets;
    size_t taille;
    const char *type;     /* type MIME, d'après la signature */
    char *description;
    char *html;           /* une fiche (grammaire, § 20), déjà échappée, à la place d'une image ; ou NULL */
    int cachee;           /* image d'une fiche : servie, mais montrée par sa fiche */
};

/* Une question en cours : les champs, ce que l'utilisateur a tapé, les refus. */
typedef struct {
    Champ *champs;
    size_t n;
    char **saisi;
    char **refus;
    char *acceptes;
    Validation valider;
    void *vcontexte;
} Question;

/* Un écran ouvert, tel que le navigateur le montre (docs/web.md, § 3) : une copie de ce que la machine décrit. */
typedef struct {
    char *titre;
    size_t n;
    ElementEcran *el;       /* chaînes et tableaux copiés, libérés avec l'écran */
    char ***cellules;       /* liste : nb_lignes × nb_colonnes cellules */
    size_t *nb_lignes;
    long *choisie;          /* liste : la ligne choisie en dernier, ou −1 (« le … choisi de l'écran ») */
    char **valeurs;         /* zone : son texte, tel que la machine le donne avant chaque attente */
    char *erreur;           /* message à montrer sous le titre, jusqu'au prochain événement */
    char *signal;           /* « Signaler » (2.71) : ce qu'a dit le dernier geste réussi, jusqu'au prochain événement */
    unsigned char *etats;   /* élément : bit 1 inactif, bit 2 caché (§ 22.6) ; un élément caché n'est pas envoyé */
    unsigned long serie;    /* numéro d'ouverture : l'adresse d'une image change d'un écran à l'autre (§ 22.8) */
    unsigned long *versions;   /* image calculée : change avec ses octets, et l'adresse avec elle (§ 22.8) */
    int *onglets;              /* les onglets k : le rang de l'onglet choisi, retenu d'un envoi à l'autre (§ 22.10) */
    int taille_titre;          /* −1 en petit, 1 en grand, 0 celle du thème (§ 22.5) */
    char **erreurs_zones;      /* n messages, NULL pour une zone sans faute ; jusqu'au prochain événement (§ 22.6) */
    size_t a_confirmer;        /* k + 1 : le bouton k « à confirmer » attend sa confirmation, montrée en haut ; 0 sinon (2.65) */
    int mot_faux;              /* la confirmation est revenue sans le bon mot (2.65) */
    char **grilles;            /* agenda (2.74) : sa grille, telle que la machine la donne avant chaque attente */
    long *deplace;             /* agenda : la ligne mise de côté par « Déplacer », que le prochain créneau dépose ; −1 */
    long **ids;                /* la publication (3.56) : liste, l'objet de chaque ligne (identifiant, entité), ou NULL */
    char ***entites;
    size_t *nb_ids;
    unsigned char *redessine;  /* 3.143 : liste redessinée dans une autre langue ; ses lignes suivantes gardent la ligne choisie
                                  par son rang, leurs cellules ayant changé de langue ; NULL tant qu'aucune bascule */
} EcranWeb;

static void erreurs_vider(EcranWeb *e) {
    if (e->erreurs_zones) for (size_t k = 0; k < e->n; k++) free(e->erreurs_zones[k]);
    free(e->erreurs_zones);
    e->erreurs_zones = NULL;
}

static void graphique(Chaine *c, const EcranWeb *e, size_t k, Langue lg);   /* § 22.11 */
static char *feuille_des_places(const EcranWeb *e);   /* § 22.9 */

struct Serveur {
    char **echecs;       /* les échecs d'échéances à montrer sur la prochaine page, une fois (3.64, § 23.9) */
    size_t nb_echecs;
    char lang[8];        /* la langue de session de l'application (3.128) : « fr », « de »… ; vide : « fr » */
    const Machine *machine;   /* 3.138 : pour « Affichage » dans sa langue (serveur_machine) ; NULL : la table livrée */
    long minuterie_ms;   /* la minuterie de l'écran attendu (3.03, § 22.2), 0 sans ; la page la dit à grym.js */
    int annuler, refaire;   /* 3.67, § 22.30 : l'écran attendu permet d'annuler (0 : rien à défaire, 1 : un geste) ; -1 : il
                               ne le permet pas, la page n'en montre rien */
    unsigned long ouvertures;   /* écrans ouverts depuis le début : la série de chacun */
    int port;
    char jeton[33];
    char cookie[24];      /* « grym_PORT » : les cookies ne sont pas isolés par port */
    char hote[32];        /* « 127.0.0.1:PORT » */
    char origine[40];     /* « http://127.0.0.1:PORT » */
    char adresse[96];
    char *accueil;          /* 3.66 : l'adresse d'accueil que l'aiguilleur donne à la session ; NULL : pas de manifeste */
    char *titre;
    Transport t;
    Prise ecoute;
    Prise client;
    int reseau;           /* ouvert par serveur_ouvrir : prises et WSAStartup à rendre ; refus notés sur stderr */
    Chaine affichage;     /* depuis le dernier effacement, plafonné à LIGNES_MAX lignes */
    long numero;          /* numéro de la question courante (décision 6) */
    struct Image *images; /* images du fil, par position croissante (docs/v2.md, § 10) */
    size_t nb_images, cap_images;
    long prochaine_image;
    int fin_proche;       /* page finale servie : on ne sert plus que sa feuille et ses images, puis on s'en va */
    char *avis;           /* message à montrer une fois (réponse à une question close) */
    /* Écrans (docs/web.md, § 3 et § 5) */
    EcranWeb **ecrans;    /* la pile : le dernier est celui du dessus */
    size_t nb_ecrans, cap_ecrans;
    int attente_ecran;    /* la machine attend un événement */
    Evenement *file;      /* événements tirés d'un seul envoi, rendus un par un à la machine */
    size_t nb_file, tete_file;
    char *ev_texte;       /* ce que désigne le dernier événement rendu, gardé jusqu'au suivant */
    unsigned char *ev_octets;   /* le fichier du dernier événement (une zone de fichier), gardé de même */
    int taille_titre;           /* la taille du titre de l'écran qui va s'ouvrir (§ 22.5) */
    long *ev_choisies;
    int accent;           /* rang dans la palette (0 : bleue) */
    unsigned char *logo;
    size_t taille_logo;
    const char *type_logo;
    /* le thème libre (§ 22.5, 2.13) : les jetons dérivés (teinte.h), qui recouvrent ceux du thème ; la police */
    size_t nb_theme;
    char theme_noms[TEINTE_JETONS_MAX][24], theme_clair[TEINTE_JETONS_MAX][8], theme_sombre[TEINTE_JETONS_MAX][8];
    int clair_impose;
    unsigned char *police;
    size_t taille_police;
    unsigned char *signature;   /* l'image du bandeau (2.16), ou NULL */
    size_t taille_signature;
    const char *type_signature;
    const OptionsPage *publication;   /* la publication (3.56) : les adresses de la page fixe ; NULL pour grym servir */
    char *page_publiee;               /* la page fixe rendue à la dernière attente */
};

/* ---------------------------------------------------------------- */
/* Outils                                                           */
/* ---------------------------------------------------------------- */

static void echapper(Chaine *c, const char *s) {   /* HTML : rien de ce qui est saisi ne devient du HTML */
    char t[2] = { 0, 0 };
    for (; *s; s++) {
        switch (*s) {
        case '&': chaine_ajouter(c, "&amp;"); break;
        case '<': chaine_ajouter(c, "&lt;"); break;
        case '>': chaine_ajouter(c, "&gt;"); break;
        case '"': chaine_ajouter(c, "&quot;"); break;
        case '\'': chaine_ajouter(c, "&#39;"); break;
        default: t[0] = *s; chaine_ajouter(c, t);
        }
    }
}

static int egal_sans_casse(const char *a, const char *b, size_t n) {
    for (size_t k = 0; k < n; k++) {
        char x = a[k], y = b[k];
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return 1;
}

/* Comparaison en temps constant : la durée ne dit rien du jeton. */
static int meme_jeton(const char *a, size_t na, const char *b) {
    size_t nb = strlen(b);
    unsigned d = (unsigned)(na ^ nb);
    for (size_t k = 0; k < nb; k++) d |= (unsigned char)(k < na ? a[k] : 0) ^ (unsigned char)b[k];
    return d == 0;
}

static int utf8_valide(const unsigned char *s) {
    while (*s) {
        int n = *s < 0x80 ? 0 : (*s & 0xE0) == 0xC0 ? 1 : (*s & 0xF0) == 0xE0 ? 2 : (*s & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0 || (n == 1 && *s < 0xC2)) return 0;
        s++;
        for (int k = 0; k < n; k++, s++) if ((*s & 0xC0) != 0x80) return 0;
    }
    return 1;
}

/* Décodage « application/x-www-form-urlencoded » d'un morceau. NULL si mal formé. */
static char *decoder(const char *s, size_t n) {
    char *r = grym_allouer(n + 1), *w = r;
    for (size_t k = 0; k < n; k++) {
        if (s[k] == '+') { *w++ = ' '; continue; }
        if (s[k] != '%') { *w++ = s[k]; continue; }
        int h = 0;
        for (int q = 1; q <= 2; q++) {
            char c = k + (size_t)q < n ? s[k + (size_t)q] : 0;
            int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (v < 0) { free(r); return NULL; }
            h = h * 16 + v;
        }
        if (h == 0) { free(r); return NULL; }   /* un octet nul couperait le texte */
        *w++ = (char)h;
        k += 2;
    }
    *w = '\0';
    if (!utf8_valide((unsigned char *)r)) { free(r); return NULL; }
    return r;
}



/* « , au clavier « N » » (2.68) : dans le navigateur, la touche d'accès du bouton ; chaque navigateur choisit sa combinaison
   (Ctrl+Option+N dans Safari et Chrome sous macOS, Alt+N sous Windows), Cmd+N y restant au navigateur. */
static const char *touche_d_acces(const ElementEcran *b) {
    static char t[2][24];
    static int tour;
    if (!b->raccourci) return "";
    if (!isalnum((unsigned char)b->raccourci)) return "";   /* 3.94 : une touche seule (Suppr, « , »…) n'a pas de touche d'accès */
    tour = !tour;
    snprintf(t[tour], sizeof t[tour], " accesskey=\"%c\"", (char)tolower((unsigned char)b->raccourci));
    return t[tour];
}

/* Un envoi de formulaire, en « application/x-www-form-urlencoded » ou en « multipart/form-data ». */
typedef struct {
    char *nom;
    char *valeur;          /* texte décodé, ou octets d'un fichier */
    size_t taille;
    int fichier;           /* partie de fichier : nom_fichier dit son nom d'origine */
    int choisi;            /* un fichier a été choisi (le navigateur envoie une partie vide sinon) */
    char *nom_fichier;
    int mal;               /* texte illisible : octet nul ou UTF-8 invalide */
} Partie;

typedef struct {
    Partie *p;
    size_t n, cap;
} Envoi;

static void envoi_ajouter(Envoi *e, Partie x) {
    if (e->n == e->cap) {
        e->cap = e->cap ? e->cap * 2 : 8;
        Partie *t = grym_allouer(e->cap * sizeof *t);
        if (e->n) memcpy(t, e->p, e->n * sizeof *t);
        free(e->p);
        e->p = t;
    }
    e->p[e->n++] = x;
}

static void envoi_liberer(Envoi *e) {
    for (size_t k = 0; k < e->n; k++) {
        free(e->p[k].nom);
        free(e->p[k].valeur);
        free(e->p[k].nom_fichier);
    }
    free(e->p);
}

static Partie *envoi_partie(Envoi *e, const char *nom) {
    for (size_t k = 0; k < e->n; k++) if (strcmp(e->p[k].nom, nom) == 0) return &e->p[k];
    return NULL;
}

/* Recherche binaire d'une suite d'octets. */
static const char *chercher_octets(const char *d, size_t n, const char *motif, size_t m) {
    if (m == 0 || n < m) return NULL;
    for (size_t k = 0; k + m <= n; k++) if (d[k] == motif[0] && memcmp(d + k, motif, m) == 0) return d + k;
    return NULL;
}

/* Nom d'origine d'un fichier : le dernier segment, sans caractère de contrôle, jamais un chemin. */
static char *nom_de_fichier(const char *brut, size_t n) {
    size_t debut = 0;
    for (size_t k = 0; k < n; k++) if (brut[k] == '/' || brut[k] == '\\') debut = k + 1;
    char *r = grym_allouer(n - debut + 1), *w = r;
    for (size_t k = debut; k < n && (size_t)(w - r) < 255; k++)
        if ((unsigned char)brut[k] >= 0x20 && brut[k] != 0x7F) *w++ = brut[k];
    *w = '\0';
    if (!*r || !utf8_valide((unsigned char *)r) || strcmp(r, ".") == 0 || strcmp(r, "..") == 0) {
        free(r);
        r = grym_dupliquer("fichier");
    }
    return r;
}

/* Valeur d'un attribut d'en-tête : « name="c0" » dans « form-data; name="c0"; filename="a.jpg" ». */
static char *attribut(const char *entete, size_t n, const char *nom, int *present) {
    size_t ln = strlen(nom);
    for (size_t k = 0; k + ln + 2 <= n; k++) {
        if ((k == 0 || entete[k - 1] == ' ' || entete[k - 1] == ';') && strncmp(entete + k, nom, ln) == 0
            && entete[k + ln] == '=' && entete[k + ln + 1] == '"') {
            const char *v = entete + k + ln + 2;
            const char *f = memchr(v, '"', n - (size_t)(v - entete));
            if (!f) return NULL;
            *present = 1;
            return grym_formater("%.*s", (int)(f - v), v);
        }
    }
    return NULL;
}


/* ---------------------------------------------------------------- */
/* Requêtes                                                         */
/* ---------------------------------------------------------------- */

typedef struct {
    char methode[8];
    char *cible;          /* « / », « /?jeton=… », « /reponse », « /style.css » */
    char *hote, *cookie, *origine, *type_contenu;
    const char *corps;
    size_t taille_corps;
} Requete;

static void requete_liberer(Requete *r) {
    free(r->cible);
    free(r->hote);
    free(r->cookie);
    free(r->origine);
    free(r->type_contenu);
}

/* Lit la ligne de requête et les en-têtes utiles. 0 si mal formée. */
static int lire_requete(const char *d, size_t n, Requete *r) {
    memset(r, 0, sizeof *r);
    const char *fin_entetes = NULL;
    for (size_t k = 0; k + 3 < n; k++)
        if (d[k] == '\r' && d[k + 1] == '\n' && d[k + 2] == '\r' && d[k + 3] == '\n') { fin_entetes = d + k; break; }
    if (!fin_entetes) return 0;
    const char *p = d, *eol = strstr(d, "\r\n");
    const char *sp1 = memchr(p, ' ', (size_t)(eol - p));
    if (!sp1 || sp1 - p >= (long)sizeof r->methode) return 0;
    const char *sp2 = memchr(sp1 + 1, ' ', (size_t)(eol - sp1 - 1));
    if (!sp2 || strncmp(sp2 + 1, "HTTP/1.", 7) != 0) return 0;
    memcpy(r->methode, p, (size_t)(sp1 - p));
    r->cible = grym_formater("%.*s", (int)(sp2 - sp1 - 1), sp1 + 1);
    for (p = eol + 2; p < fin_entetes; p = eol + 2) {
        eol = strstr(p, "\r\n");
        const char *dp = memchr(p, ':', (size_t)(eol - p));
        if (!dp) { requete_liberer(r); return 0; }
        size_t ln = (size_t)(dp - p);
        const char *v = dp + 1;
        while (*v == ' ' || *v == '\t') v++;
        char *valeur = grym_formater("%.*s", (int)(eol - v), v);
        char **cible = ln == 4 && egal_sans_casse(p, "host", 4) ? &r->hote
                     : ln == 6 && egal_sans_casse(p, "cookie", 6) ? &r->cookie
                     : ln == 6 && egal_sans_casse(p, "origin", 6) ? &r->origine
                     : ln == 12 && egal_sans_casse(p, "content-type", 12) ? &r->type_contenu : NULL;
        if (cible && *cible) { free(valeur); requete_liberer(r); return 0; }   /* en-tête en double : refus */
        if (cible) *cible = valeur;
        else free(valeur);
    }
    r->corps = fin_entetes + 4;
    r->taille_corps = n - (size_t)(r->corps - d);
    return 1;
}

/* Lit le corps d'un envoi. 0 si mal formé. */
static int lire_envoi(const Requete *r, Envoi *e) {
    memset(e, 0, sizeof *e);
    const char *t = r->type_contenu ? r->type_contenu : "application/x-www-form-urlencoded";
    if (egal_sans_casse(t, "multipart/form-data", strlen("multipart/form-data")) && strlen(t) >= 19) {
        const char *b = strstr(t, "boundary=");
        if (!b) return 0;
        b += 9;
        size_t lb = strcspn(b, "; ");
        if (*b == '"') { b++; lb = strcspn(b, "\""); }
        if (lb == 0 || lb > 70) return 0;
        char *delim = grym_formater("--%.*s", (int)lb, b);
        size_t ld = strlen(delim);
        const char *d = r->corps, *fin = r->corps + r->taille_corps;
        const char *p = chercher_octets(d, (size_t)(fin - d), delim, ld);
        int ok = p != NULL;
        while (ok) {
            p += ld;
            if (fin - p >= 2 && p[0] == '-' && p[1] == '-') break;   /* dernier délimiteur */
            if (fin - p < 2 || p[0] != '\r' || p[1] != '\n') { ok = 0; break; }
            p += 2;
            const char *fe = chercher_octets(p, (size_t)(fin - p), "\r\n\r\n", 4);
            if (!fe) { ok = 0; break; }
            char *sep = grym_formater("\r\n%s", delim);
            const char *fd = chercher_octets(fe + 4, (size_t)(fin - fe - 4), sep, ld + 2);
            free(sep);
            if (!fd) { ok = 0; break; }
            int a_nom = 0, a_fichier = 0;
            char *nom = attribut(p, (size_t)(fe - p), "name", &a_nom);
            char *brut = attribut(p, (size_t)(fe - p), "filename", &a_fichier);
            if (!nom) { free(brut); ok = 0; break; }
            Partie x;
            memset(&x, 0, sizeof x);
            x.nom = nom;
            x.taille = (size_t)(fd - fe - 4);
            x.valeur = grym_allouer(x.taille + 1);
            if (x.taille) memcpy(x.valeur, fe + 4, x.taille);
            x.valeur[x.taille] = '\0';
            x.fichier = a_fichier;
            if (a_fichier) {
                x.nom_fichier = nom_de_fichier(brut, strlen(brut));
                x.choisi = brut[0] != '\0' || x.taille > 0;
            }
            else x.mal = strlen(x.valeur) != x.taille || !utf8_valide((unsigned char *)x.valeur);
            free(brut);
            envoi_ajouter(e, x);
            p = fd + 2;
        }
        free(delim);
        if (!ok) envoi_liberer(e);
        return ok;
    }
    char *corps = grym_formater("%.*s", (int)r->taille_corps, r->corps);
    for (const char *p = corps; *p; ) {
        const char *f = strchr(p, '&');
        size_t l = f ? (size_t)(f - p) : strlen(p);
        const char *eg = memchr(p, '=', l);
        if (eg) {
            Partie x;
            memset(&x, 0, sizeof x);
            x.nom = decoder(p, (size_t)(eg - p));
            x.valeur = decoder(eg + 1, l - (size_t)(eg - p) - 1);
            if (!x.nom) x.nom = grym_dupliquer("");
            if (!x.valeur) { x.mal = 1; x.valeur = grym_dupliquer(""); }
            x.taille = strlen(x.valeur);
            envoi_ajouter(e, x);
        }
        if (!f) break;
        p = f + 1;
    }
    free(corps);
    return 1;
}

static int authentifie(const Serveur *s, const Requete *r) {
    if (!r->cookie) return 0;
    size_t ln = strlen(s->cookie);
    for (const char *p = r->cookie; p && *p; ) {
        while (*p == ' ') p++;
        const char *fin = strchr(p, ';');
        size_t l = fin ? (size_t)(fin - p) : strlen(p);
        if (l > ln && strncmp(p, s->cookie, ln) == 0 && p[ln] == '=') return meme_jeton(p + ln + 1, l - ln - 1, s->jeton);
        p = fin ? fin + 1 : NULL;
    }
    return 0;
}

/* ---------------------------------------------------------------- */
/* Réponses                                                         */
/* ---------------------------------------------------------------- */

/* Jetons de couleur du thème, repris de src/atelier/theme/grymoir-jetons.json (docs/web.md, § 2.2).
 * test_serveur vérifie qu'ils n'en divergent pas. */
static const char *const NOMS_BASE[] = { "fond", "surface", "surface-alt", "bordure", "separateur", "texte", "texte-2", "texte-desactive", "fond-desactive", "danger", "sur-danger", "danger-doux", "survol" };
static const char *const BASE_CLAIR[] = { "#F5EFE6", "#FFFCF7", "#EEE5D8", "#86776A", "#E0D5C6", "#2B221B", "#675A4D", "#B2A698", "#EFE8DE", "#B42328", "#FFFFFF", "#F9EBE6", "#F6F0E8" };
static const char *const BASE_SOMBRE[] = { "#1B1613", "#241E1A", "#2F2822", "#8E8174", "#40372F", "#F2EAE0", "#C3B6A7", "#6B6158", "#2A231E", "#FF7F75", "#1B1613", "#472E29", "#2A231E" };
static const char *const NOMS_ACCENT[] = { "accent", "accent-survol", "accent-enfonce", "sur-accent", "accent-doux" };
static const char *const PALETTE[] = { "bleue", "verte", "turquoise", "violette", "grise" };
static const char *const ACCENTS[5][2][5] = {
    { { "#1F5AC7", "#1B4DAB", "#16418F", "#FFFFFF", "#D7DFEE" }, { "#86AEFF", "#9CBDFF", "#B2CBFF", "#1B1613", "#383B48" } },   /* bleue */
    { { "#1B7340", "#176337", "#13532E", "#FFFFFF", "#D6E3D6" }, { "#66C991", "#82D3A5", "#9DDCB9", "#1B1613", "#314032" } },   /* verte */
    { { "#0B6B79", "#095C68", "#084D57", "#FFFFFF", "#D3E2E0" }, { "#56C3CF", "#74CED8", "#93D9E0", "#1B1613", "#2E3F3E" } },   /* turquoise */
    { { "#6743BF", "#593AA4", "#4A308A", "#FFFFFF", "#E4DBED" }, { "#B9A5FF", "#C6B5FF", "#D2C5FF", "#1B1613", "#423948" } },   /* violette */
    { { "#645A50", "#564D45", "#48413A", "#FFFFFF", "#E3DFD9" }, { "#BCB1A5", "#C8BFB5", "#D4CDC5", "#1B1613", "#423B36" } },   /* grise */
};

const char *serveur_jeton(int sombre, int accent, const char *nom) {
    for (size_t k = 0; k < sizeof NOMS_BASE / sizeof *NOMS_BASE; k++)
        if (strcmp(NOMS_BASE[k], nom) == 0) return sombre ? BASE_SOMBRE[k] : BASE_CLAIR[k];
    for (size_t k = 0; accent >= 0 && accent < 5 && k < sizeof NOMS_ACCENT / sizeof *NOMS_ACCENT; k++)
        if (strcmp(NOMS_ACCENT[k], nom) == 0) return ACCENTS[accent][sombre ? 1 : 0][k];
    return NULL;
}

const char *serveur_palette(int accent) { return accent >= 0 && accent < 5 ? PALETTE[accent] : NULL; }

/* Les variables d'un mode : « --fond:#F5EFE6; » pour chaque jeton. */
static void variables(Chaine *c, int sombre, int accent, const Serveur *s) {
    chaine_ajouter(c, ":root{");
    for (size_t k = 0; k < sizeof NOMS_BASE / sizeof *NOMS_BASE; k++) {
        char *v = grym_formater("--%s:%s;", NOMS_BASE[k], sombre ? BASE_SOMBRE[k] : BASE_CLAIR[k]);
        chaine_ajouter(c, v);
        free(v);
    }
    for (size_t k = 0; k < sizeof NOMS_ACCENT / sizeof *NOMS_ACCENT; k++) {
        char *v = grym_formater("--%s:%s;", NOMS_ACCENT[k], ACCENTS[accent][sombre ? 1 : 0][k]);
        chaine_ajouter(c, v);
        free(v);
    }
    for (size_t k = 0; s && k < s->nb_theme; k++) {   /* le thème libre (2.13) : ses jetons recouvrent ceux du thème */
        const char *x = sombre ? s->theme_sombre[k] : s->theme_clair[k];
        if (!*x) continue;
        char *v = grym_formater("--%s:%s;", s->theme_noms[k], x);
        chaine_ajouter(c, v);
        free(v);
    }
    chaine_ajouter(c, sombre ? "color-scheme:dark}" : "color-scheme:light}");
}

/* La feuille de style : les jetons du thème, clair ou sombre selon le système du visiteur (docs/web.md, § 2.2).
 * Mesures reprises des jetons : corps 14/20, titre d'écran 20/28, étiquette 12/16, contrôles de 32, rayons 8 et 12. */
/* police : l'adresse de la police du thème (« /police » pour grym servir ; celle du fichier copié pour un site, 3.58). */
static char *feuille_de_style(const Serveur *s, const char *police) {
    Chaine c = {0};
    int a = s->accent >= 0 && s->accent < 5 ? s->accent : 0;
    variables(&c, s->clair_impose == 2, a, s);   /* 3.85 : « Les écrans sont sombres. » : les jetons sombres, seuls */
    if (!s->clair_impose) {   /* un fond donné (2.13) : les écrans restent clairs */
        chaine_ajouter(&c, "@media (prefers-color-scheme:dark){");
        variables(&c, 1, a, s);
        chaine_ajouter(&c, "}");
    }
    {   /* 3.66 : la grille de l'agenda et la largeur en caractères, en classes : une page n'écrit aucun style, que la
         * politique « style-src 'self' » ferait ignorer (l'agenda tombait en une colonne dans Chrome). Les bornes sont celles
         * de agenda() : 42 jours, 96 quarts d'heure ; et de l'analyse : 200 caractères. */
        char r[96];
        for (int n = 1; n <= 42; n++) {
            snprintf(r, sizeof r, ".agc-%d{grid-template-columns:3.5rem repeat(%d,minmax(6rem,1fr))}", n, n);
            chaine_ajouter(&c, r);
        }
        for (int n = 1; n <= 96; n++) {
            snprintf(r, sizeof r, ".agr-%d{grid-template-rows:auto repeat(%d,0.8rem)}.gs-%d{grid-row-end:span %d}", n, n, n, n);
            chaine_ajouter(&c, r);
        }
        for (int n = 1; n <= 43; n++) { snprintf(r, sizeof r, ".gc-%d{grid-column-start:%d}", n, n); chaine_ajouter(&c, r); }
        for (int n = 1; n <= 97; n++) { snprintf(r, sizeof r, ".gr-%d{grid-row-start:%d}", n, n); chaine_ajouter(&c, r); }
        for (int n = 1; n <= 200; n++) {
            snprintf(r, sizeof r, ".lc-%d{width:calc(%dch + 2em);max-width:100%%}", n, n);
            chaine_ajouter(&c, r);
        }
    }
    chaine_ajouter(&c,   /* l'agenda (2.74), à part : une seule chaîne passerait la longueur que C99 garantit */
    ".agenda{display:grid;gap:0;border:1px solid var(--bordure);border-radius:8px;overflow-x:auto;background:var(--surface)}"
    ".agenda .jour{padding:6px;text-align:center;font-weight:600;border-bottom:1px solid var(--bordure)}"
    ".agenda .heure{font-size:12px;color:var(--texte-2);text-align:right;padding-right:6px;border-top:1px solid var(--separateur)}"
    ".agenda button.creneau{margin:0;padding:0;min-height:0;border:0;border-radius:0;border-left:1px solid var(--separateur);"
    "background:transparent;cursor:pointer}.agenda button.creneau:hover{background:var(--accent-doux)}"
    ".agenda button.creneau.hors{background:repeating-linear-gradient(135deg,var(--separateur) 0 4px,transparent 4px 8px)}"
    ".agenda .rdv{z-index:1;display:flex;flex-direction:column;margin:1px 3px;overflow:hidden}"
    ".agenda .rdv button.carte{flex:1;min-height:0;padding:2px 6px;text-align:left;border:1px solid var(--accent);background:var(--fond)}"
    ".agenda .rdv button.deplacer{margin:0;min-height:0;padding:0 6px;font-size:12px;font-weight:400}"
    ".agenda .rdv.pris button.carte{outline:2px dashed var(--accent)}.deplacement{color:var(--texte-2)}");
    chaine_ajouter(&c,
    "body{margin:0;background:var(--fond);color:var(--texte);"
    "font:14px/20px \"Atkinson Hyperlegible Next\",system-ui,sans-serif}"
    "main{max-width:64rem;margin:0 auto;padding:24px}"
    "pre.sortie{font:13px/20px \"Atkinson Hyperlegible Mono\",ui-monospace,Menlo,Consolas,monospace;white-space:pre-wrap;margin:0 0 24px}"
    "form.question{background:var(--surface);border:1px solid var(--separateur);border-radius:12px;padding:16px 24px}"
    "p.champ{margin:8px 0}p.champ>label:first-child{display:inline-block;min-width:12rem}"
    "input[type=text],select{font:inherit;color:var(--texte);background:var(--surface);min-height:32px;box-sizing:border-box;"
    "padding:4px 8px;border:1px solid var(--bordure);border-radius:8px}"
    "input[type=text]{width:18rem;max-width:100%}"
    "input[readonly]{background:var(--fond-desactive);color:var(--texte-2)}"
    "input:focus,select:focus,button:focus{outline:2px solid var(--accent);outline-offset:1px}"
    ".refus{display:block;color:var(--danger);margin-left:12rem}.avis{color:var(--texte-2)}.erreur{color:var(--danger)}"
    "button{font:inherit;font-weight:600;min-height:32px;padding:4px 16px;margin-right:8px;color:var(--texte);"
    "background:var(--surface);border:1px solid var(--bordure);border-radius:8px;cursor:pointer}"
    "button:hover{background:var(--survol)}"
    "button.principal{background:var(--accent);border-color:var(--accent);color:var(--sur-accent)}"
    "button.destructif{border-color:var(--danger);color:var(--danger)}button.destructif:hover{background:var(--danger-doux)}"
    "button.principal:hover{background:var(--accent-survol);border-color:var(--accent-survol)}"
    "fieldset.groupe.inverse{background:var(--accent);border-color:var(--accent);color:var(--sur-accent);border-radius:12px;padding:20px 24px}"
    "fieldset.groupe.inverse>legend{color:var(--accent-doux);float:left;padding:0;margin-bottom:8px;font-size:12px;letter-spacing:.14em;text-transform:uppercase}"
    "fieldset.groupe.inverse label,fieldset.groupe.inverse .texte{color:var(--sur-accent)}"
    "fieldset.groupe.inverse input[type=text]{background:transparent;color:var(--sur-accent);border:1px solid var(--accent-doux);"
    "border-radius:8px;padding:0 12px;font-size:32px;font-weight:700;min-height:56px}"
    "fieldset.groupe.inverse input[type=text]:focus{outline:2px solid var(--sur-accent);outline-offset:0}"
    );
    chaine_ajouter(&c,   /* en deux morceaux : une chaîne littérale de C99 tient en 4095 octets */
    "p.texte.capitales{font-size:12px;line-height:16px;font-weight:600;letter-spacing:.16em;text-transform:uppercase;"
    "color:var(--texte-2);margin:12px 0 0}"
    ".cartes{display:grid;grid-template-columns:repeat(auto-fill,minmax(260px,1fr));gap:16px}"
    "button.carte{margin:0;display:flex;flex-direction:column;gap:8px;align-items:stretch;text-align:left;padding:20px 22px;"
    "border-radius:12px;border:1px solid var(--separateur);background:var(--surface)}"
    "button.carte .tete{display:flex;justify-content:space-between;align-items:baseline;gap:8px}"
    "button.carte .grand{font-size:28px;font-weight:600}button.carte .nom{font-size:18px;font-weight:500}"
    "button.carte .detail{font-weight:400;color:var(--texte-2)}.cartes p.vide{color:var(--texte-2)}"
    ".bandeau{padding:0 0 16px;margin:0 0 24px;border-bottom:1px solid var(--separateur)}.bandeau img{height:26px;width:auto;display:block}"
    ".tuiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:16px}"
    "button.tuile{margin:0;display:flex;flex-direction:column;justify-content:space-between;align-items:stretch;text-align:left;"
    "min-height:120px;padding:20px 22px;border-radius:12px;border:0;background:var(--surface-alt)}"
    "button.tuile:hover{background:var(--separateur)}"
    ".confirmation{border:2px solid var(--danger);border-radius:8px;padding:12px 16px;margin:0 0 16px}"   /* 2.65 */
    ".confirmation .question{font-weight:600;margin-top:0}"
    ".confirmation .boutons{display:flex;justify-content:flex-end;gap:8px}"
    "button.danger{background:var(--danger);border-color:var(--danger);color:#fff}"
    "button.tuile .tete{display:flex;justify-content:space-between;align-items:center;gap:8px}"
    "button.tuile .titre{font-size:20px;font-weight:600}button.tuile img{width:22px;height:auto}"
    "button.tuile .description{font-weight:400;color:var(--texte-2)}"
    ".actuel,.recu{color:var(--texte-2);margin-left:8px}"
    "pre.sortie img{display:block;max-width:100%;max-height:24rem;margin:4px 0;border-radius:6px}"
    "table.fiche{border-collapse:collapse;margin:8px 0 16px;background:var(--surface);border:1px solid var(--separateur)}"
    "table.fiche caption{text-align:left;font-weight:600;padding:4px 0}"
    "table.fiche th{text-align:left;font-weight:600;color:var(--texte-2);padding:4px 16px 4px 12px;vertical-align:top}"
    "table.fiche td{padding:4px 12px}table.fiche img{max-width:16rem;max-height:12rem;border-radius:6px}"
    /* écrans (docs/web.md, § 3) */
    ".fil{color:var(--texte-2);font-size:12px;line-height:16px;margin:0 0 8px}"
    "form.ecran{background:var(--surface);border:1px solid var(--separateur);border-radius:12px;padding:24px;"
    "display:flex;flex-direction:column;gap:12px}"
    ".entete{display:flex;align-items:center;gap:16px}"
    ".entete h1{flex:1;margin:0;font-size:20px;line-height:28px;font-weight:600}"
    ".entete img{height:24px;width:auto}.accueil .entete img{height:64px}"
    ".entete button{margin:0}"
    ".signal{margin:0 0 8px;padding:8px 12px;border:1px solid var(--accent);border-radius:8px;white-space:pre-line}"
    ".message{margin:0;padding:8px 12px;border:1px solid var(--danger);border-radius:8px;"
    "background:var(--danger-doux);color:var(--danger)}"
    ".cote{display:flex;flex-wrap:wrap;gap:16px}.cote>*{flex:1 1 16rem;min-width:0}"
    ".sous{display:flex;flex-direction:column;gap:12px}"
    /* « en position libre : » (§ 22.9) : chaque élément dans la même case, décalé par ses marges ; la case mesure
     * ce que les éléments occupent. Les places viennent de /ecran-style/…, la politique n'admettant aucun style écrit
     * dans la page. */
    );
    chaine_ajouter(&c,   /* les ajouts des écrans (§ 22.9 à § 22.12), à part : un littéral C99 tient en 4095 caractères */
    ".libre{display:grid;justify-items:start;align-items:start}.libre>.place{grid-area:1/1;margin:0;min-width:0}"
    ".graphique{max-width:100%;height:auto;font:inherit;fill:currentColor}"
    /* l'interrupteur (§ 22.6) : un rail et un bouton ; sans cette règle, une case ordinaire */
    ".choix-multiples{display:flex;flex-wrap:wrap;gap:4px 16px}"   /* des choix multiples (§ 22.1) */
    ".zone .indication{margin:0 0 4px;font-size:.9em;opacity:.75}"   /* l'indication sous le libellé (§ 22.6) */
    ".avec-unite{display:inline-flex;align-items:center;gap:6px}.avec-unite .unite{opacity:.8}"   /* l'unité (§ 22.6) */
    /* les zones en faute (§ 22.6) : le résumé en haut, le message sous la zone */
    ".resume-erreurs{border-left:4px solid #b3261e;padding:4px 12px;margin:0 0 12px}.resume-erreurs ul{margin:4px 0;padding-left:18px}"
    ".zone .erreur-zone{color:#b3261e;margin:0 0 4px;font-weight:600}.zone.en-faute input,.zone.en-faute select{border-color:#b3261e}"
    /* les étiquettes (§ 16.15) : un fond pâle, un texte foncé ; chaque paire dépasse 6,5:1 de contraste (WCAG 2.1 AA : 4,5:1) */
    ".etiquette{display:inline-block;padding:0 8px;border-radius:9px;font-size:.9em;font-weight:600}"
    ".etiquette-b{background:#dbe8f7;color:#1d4f8c}.etiquette-v{background:#d7f0dd;color:#1e5b2e}"
    ".etiquette-t{background:#d3efec;color:#0f5b55}.etiquette-p{background:#e9def5;color:#5b2a86}"
    ".etiquette-g{background:#e6e6e6;color:#3d3d3d}.etiquette-r{background:#f9dcda;color:#8c1d18}"
    ".etiquette-o{background:#fde6cc;color:#7a3d00}"
    ".entete h1.titre-petit{font-size:15px;line-height:20px}.entete h1.titre-grand{font-size:40px;line-height:46px;font-weight:700}"
    ".entete>button[name=clic]{margin:0 0 0 8px}"   /* la taille du titre (§ 22.5) */
    ".interrupteur input{appearance:none;width:36px;height:20px;border-radius:10px;background:var(--bordure,#999);position:relative;"
    "cursor:pointer;vertical-align:middle;margin:0 8px 0 0}.interrupteur input::before{content:\"\";position:absolute;top:2px;left:2px;"
    "width:16px;height:16px;border-radius:50%;background:#fff;transition:left .15s}.interrupteur input:checked{background:var(--accent)}"
    ".interrupteur input:checked::before{left:18px}"   /* § 22.11 ; le tableau, pour les lecteurs d'écran */
    ".lecteur{position:absolute;left:-10000px;width:1px;height:1px;overflow:hidden}"
    /* les menus (§ 22.12) : une barre en tête ; un menu ouvert pose ses boutons en colonne, par-dessus la page */
    ".menus{display:flex;gap:4px;margin:0 0 12px}.menu{position:relative}.menu>summary{cursor:pointer;padding:4px 10px;list-style:none}"
    ".menu[open]>.boutons{position:absolute;z-index:10;display:flex;flex-direction:column;align-items:stretch;background:inherit}"
    ".libre>.place>.zone,.libre>.place>p{margin:0}"
    ".boutons{display:flex;flex-wrap:wrap;gap:8px;justify-content:flex-end}.boutons button{margin:0}"
    ".texte{margin:0;white-space:pre-line}"
    ".zone label{display:block;font-size:12px;line-height:16px;font-weight:600;color:var(--texte-2);margin-bottom:4px}"
    ".zone label.case{display:flex;align-items:center;gap:8px;font-size:14px;line-height:20px;font-weight:400;color:var(--texte)}"
    ".liste{overflow-x:auto}"
    "table.liste{width:100%;border-collapse:collapse;font-variant-numeric:tabular-nums}"
    "table.liste th{text-align:left;font-size:12px;line-height:16px;font-weight:600;color:var(--texte-2);"
    "padding:8px 12px;border-bottom:1px solid var(--bordure)}"
    "table.liste td{padding:6px 12px;border-bottom:1px solid var(--separateur)}"
    "table.liste tr.choisie td{background:var(--accent-doux)}"
    "table.liste tr.total td{font-weight:700;border-top:2px solid currentColor}"
    "table.liste td.vide{color:var(--texte-2)}"
    "table.liste .selection{width:1%;padding-right:0}table.liste input[type=radio]{accent-color:var(--accent);margin:0}"
    "button.ligne{all:unset;cursor:pointer;color:var(--accent);text-decoration:underline;text-underline-offset:3px}"
    "button.ligne:focus{outline:2px solid var(--accent);outline-offset:2px}"
    ".invisible{position:absolute;left:-9999px;width:1px;height:1px;overflow:hidden}"
    "h2.journal{font-size:12px;line-height:16px;font-weight:600;color:var(--texte-2);margin:24px 0 8px}");
    chaine_ajouter(&c,   /* en deux morceaux : un seul littéral dépasserait les 4095 caractères de C99 */
    /* les onglets (§ 22.10) : avec le script, un panneau à la fois ; sans lui, tous, l'un sous l'autre */
    ".onglets>.barre{display:flex;gap:4px;border-bottom:1px solid currentColor;margin-bottom:12px}"
    ".onglets>.barre>button{border:0;border-bottom:3px solid transparent;border-radius:0;background:none;padding:6px 12px}"
    ".onglets>.barre>button.actif{border-bottom-color:currentColor;font-weight:600}"
    ".js .onglets>.panneau:not(.actif){display:none}.onglets>.panneau{display:flex;flex-direction:column;gap:12px}");
    /* Écrans, deuxième vague (grammaire, § 22.6 à § 22.8) : à part, la chaîne précédente touche la limite du C */
    chaine_ajouter(&c,
    "fieldset.groupe{display:flex;flex-direction:column;gap:12px;margin:0;padding:12px 16px 16px;"
    "border:1px solid var(--separateur);border-radius:8px;min-width:0}"
    "fieldset.groupe>legend{font-weight:600;color:var(--texte-2);padding:0 6px}"
    ".radios{display:flex;flex-wrap:wrap;gap:6px 16px}.radios label{display:flex;gap:6px;align-items:center}"
    ".requis{color:var(--texte-2)}"
    "textarea{font:inherit;color:var(--texte);background:var(--surface);width:100%;box-sizing:border-box;"
    "padding:4px 8px;border:1px solid var(--bordure);border-radius:8px}textarea[readonly]{background:var(--fond-desactive)}"
    "p.image{margin:0}p.image img{display:block;max-width:100%;max-height:24rem;border-radius:6px}");
    /* 3.66 (plan 4, A3) : le petit écran et le doigt, sans une phrase de plus dans le langage. Sous 600 pixels, des marges
     * plus étroites, les libellés au-dessus des champs, une liste dont chaque ligne devient une fiche « Colonne : valeur »
     * (data-colonne, écrit par liste()), les barres d'onglets qui défilent, les heures de l'agenda qui restent à gauche.
     * Au doigt, des cibles de 44 pixels (WCAG 2.2, critère 2.5.5, niveau AAA). Les champs en 16 pixels : Safari sur iPhone
     * agrandit la page au toucher d'un champ plus petit (connu, non vérifié ici). */
    chaine_ajouter(&c,
    "@media (max-width:600px){"
    "main{padding:12px}form.ecran,div.ecran,form.question{padding:12px;border-radius:8px}"
    "p.champ>label:first-child{display:block;min-width:0}.refus{margin-left:0}"
    "input,select,textarea{font-size:16px}input[type=text],input[type=password],input[type=date],select{width:100%;box-sizing:border-box}"
    ".liste{overflow-x:visible}table.liste,table.liste tbody,table.liste tr,table.liste td{display:block;width:auto;box-sizing:border-box}"
    "table.liste thead{display:none}"   /* chaque cellule dit sa colonne */
    "table.liste tr{border:1px solid var(--separateur);border-radius:8px;margin:0 0 8px;padding:6px 8px}"
    "table.liste td{border:0;padding:2px 0}table.liste td[data-colonne]{display:flex;gap:8px;align-items:baseline}"
    "table.liste td::before{content:attr(data-colonne);flex:0 0 7rem;color:var(--texte-2);font-weight:600}"
    "table.liste td.selection{float:right;width:auto;padding:2px;margin:0 0 0 8px}"
    ".onglets>.barre{overflow-x:auto}.menus,.entete,.boutons{flex-wrap:wrap}"
    ".agenda .heure{position:sticky;left:0;background:var(--surface);z-index:1}"
    "}"
    "@media (pointer:coarse){"
    "button,select,input[type=text],input[type=password],input[type=date],input[type=file]{min-height:44px}"
    "input[type=radio],input[type=checkbox]{width:24px;height:24px}"
    "}");
    if (s->police && police) {   /* la police de l'application (2.13), servie à /police : après la règle de body, qu'elle remplace */
        chaine_ajouter(&c, "@font-face{font-family:\"Police de l'application\";src:url(");
        chaine_ajouter(&c, police);
        chaine_ajouter(&c, ")}"
                           "body,button,input,select,textarea{font-family:\"Police de l'application\",\"Atkinson Hyperlegible Next\",system-ui,sans-serif}");
    }
    return chaine_rendre(&c);
}

static void repondre_octets(Serveur *s, const char *statut, const char *type, const unsigned char *corps,
                            size_t taille, const char *en_plus) {
    Chaine r = {0};
    char *entete = grym_formater(
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %lu\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'self'; img-src 'self'; media-src 'self'; font-src 'self'; "
        "script-src 'self'; manifest-src 'self'; "
        "form-action 'self'; "
        "frame-ancestors 'none'; base-uri 'none'\r\n"
        "X-Content-Type-Options: nosniff\r\n"
        "Referrer-Policy: same-origin\r\n"   /* no-referrer ferait envoyer « Origin: null » aux formulaires */
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n"
        "%s\r\n",
        statut, type, (unsigned long)taille, en_plus ? en_plus : "");
    chaine_ajouter(&r, entete);
    free(entete);
    size_t n = r.n + taille;
    char *tout = grym_allouer(n + 1);
    memcpy(tout, r.d, r.n);
    if (taille) memcpy(tout + r.n, corps, taille);
    s->t.envoyer(s->t.contexte, tout, n);
    free(tout);
    free(r.d);
}

static void repondre(Serveur *s, const char *statut, const char *type, const char *corps, const char *en_plus) {
    repondre_octets(s, statut, type, (const unsigned char *)corps, strlen(corps), en_plus);
}

static void rediriger(Serveur *s, const char *en_plus) {
    char *h = grym_formater("Location: /\r\n%s", en_plus ? en_plus : "");
    repondre(s, "303 See Other", "text/plain; charset=utf-8", "", h);
    free(h);
}

static char *balise_media(long id, const char *type, const char *description);

/* 3.66 : derrière l'aiguilleur, le manifeste et l'icône d'un écran d'accueil de téléphone. Le manifeste se charge avec le
 * cookie (« use-credentials ») : la session l'exige pour toute adresse. */
static void liens_accueil(const Serveur *s, Chaine *c) {
    if (!s->accueil) return;
    chaine_ajouter(c, "<link rel=\"manifest\" href=\"/manifeste\" crossorigin=\"use-credentials\">");
    if (s->logo) chaine_ajouter(c, "<link rel=\"apple-touch-icon\" href=\"/logo\">");
}

/* L'attribut lang des pages et du manifeste : la langue de session que la machine a dite (3.128), « fr » sans déclaration. */
static const char *lang_page(const Serveur *s) { return s->lang[0] ? s->lang : "fr"; }

/* Le chrome de la page (« Envoyer », « Aucune ligne. »…) dans la langue de session (3.143, src/chrome.c) : le français sans
 * déclaration, octet pour octet. */
static Langue langue_de(const Serveur *s) {
    const Langue l = langue_par_nom(lang_page(s));
    return l == LANGUE_AUCUNE ? LANGUE_FRANCAIS : l;
}

/* Le manifeste (W3C, « Web Application Manifest ») : le nom de l'application, son départ (l'adresse d'accueil, jeton
 * compris : il n'est servi qu'à qui a déjà le cookie, donc avait déjà le jeton), une fenêtre sans barre d'adresse. */
static void repondre_manifeste(Serveur *s) {
    Chaine c = {0};
    chaine_ajouter(&c, "{\"name\":");
    json_ecrire_texte(&c, s->titre ? s->titre : "GrymoiR");
    chaine_ajouter(&c, ",\"short_name\":");
    json_ecrire_texte(&c, s->titre ? s->titre : "GrymoiR");
    chaine_ajouter(&c, ",\"start_url\":");
    json_ecrire_texte(&c, s->accueil);
    chaine_ajouter(&c, ",\"scope\":\"/\",\"display\":\"standalone\",\"lang\":");
    json_ecrire_texte(&c, lang_page(s));
    if (s->logo) {
        chaine_ajouter(&c, ",\"icons\":[{\"src\":\"/logo\",\"type\":");
        json_ecrire_texte(&c, s->type_logo ? s->type_logo : "image/png");
        chaine_ajouter(&c, ",\"sizes\":\"any\"}]");
    }
    chaine_ajouter(&c, "}");
    char *t = chaine_rendre(&c);
    repondre(s, "200 OK", "application/manifest+json; charset=utf-8", t, NULL);
    free(t);
}

static void debut_page(const Serveur *s, Chaine *c) {
    chaine_ajouter(c, "<!DOCTYPE html>\n<html lang=\"");
    chaine_ajouter(c, lang_page(s));
    chaine_ajouter(c, "\"><head><meta charset=\"utf-8\">"
                      "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>");
    echapper(c, s->titre);
    chaine_ajouter(c, "</title><link rel=\"stylesheet\" href=\"/style.css\">");
    liens_accueil(s, c);
    chaine_ajouter(c, "</head><body><main>\n");
    if (s->affichage.n || s->nb_images) {
        chaine_ajouter(c, "<pre class=\"sortie\">");
        size_t depuis = 0;
        for (size_t k = 0; k <= s->nb_images; k++) {
            size_t jusqua = k < s->nb_images ? s->images[k].position : s->affichage.n;
            char *morceau = grym_formater("%.*s", (int)(jusqua - depuis), s->affichage.d ? s->affichage.d + depuis : "");
            echapper(c, morceau);
            free(morceau);
            depuis = jusqua;
            if (k < s->nb_images && s->images[k].html) {
                chaine_ajouter(c, s->images[k].html);
            } else if (k < s->nb_images && !s->images[k].cachee) {
                char *img = balise_media(s->images[k].id, s->images[k].type, s->images[k].description);
                chaine_ajouter(c, img);
                free(img);
            }
        }
        chaine_ajouter(c, "</pre>\n");
    }
}

/* Un refus se note dans le terminal, avec sa raison : c'est là qu'on cherche quand la page dit « Accès refusé ». */
static void noter_refus(const Serveur *s, const char *raison, const char *valeur) {
    if (s->reseau) fprintf(stderr, "grym servir : requête refusée, %s%s%s%s.\n", raison,
                           valeur ? " (« " : "", valeur ? valeur : "", valeur ? " »)" : "");
}

static void page_simple(Serveur *s, const char *statut, const char *message) {
    Chaine c = {0};
    chaine_ajouter(&c, "<!DOCTYPE html>\n<html lang=\"");
    chaine_ajouter(&c, lang_page(s));
    chaine_ajouter(&c, "\"><head><meta charset=\"utf-8\"><title>GrymoiR</title>"
                       "</head><body><p>");
    echapper(&c, message);
    chaine_ajouter(&c, "</p></body></html>\n");
    repondre(s, statut, "text/html; charset=utf-8", c.d, NULL);
    free(c.d);
}

static int est_fichier(const Champ *c) {
    return c->type && (type_fichier(c->type));
}

static int est_oui_non(const Champ *c) {
    return c->type && strcmp(c->type, "vrai ou faux") == 0;
}

/* « oui », « non » ou « » : la valeur affichée d'un champ vrai ou faux. */
static const char *oui_non(const char *v) {
    if (!v) return "";
    if (strcmp(v, "oui") == 0 || strcmp(v, "vrai") == 0) return "oui";
    if (strcmp(v, "non") == 0 || strcmp(v, "faux") == 0) return "non";
    return "";
}

static void option(Chaine *c, const char *valeur, const char *texte, int choisie) {
    chaine_ajouter(c, "<option value=\"");
    echapper(c, valeur);
    chaine_ajouter(c, choisie ? "\" selected>" : "\">");
    echapper(c, texte);
    chaine_ajouter(c, "</option>");
}

/* Les échecs d'échéances que la base n'avait pas encore montrés (3.64, § 23.9) : un paragraphe chacun, en tête de la
 * première page servie après eux, puis oubliés (la machine les a notés montrés). */
static void echecs_dans_la_page(Serveur *s, Chaine *c) {
    for (size_t k = 0; k < s->nb_echecs; k++) {
        chaine_ajouter(c, "<p class=\"message\" role=\"alert\">");
        echapper(c, s->echecs[k]);
        chaine_ajouter(c, "</p>\n");
        free(s->echecs[k]);
    }
    free(s->echecs);
    s->echecs = NULL;
    s->nb_echecs = 0;
}

void serveur_montrer_echec(void *serveur, const char *texte) {
    Serveur *s = serveur;
    char **e = grym_allouer((s->nb_echecs + 1) * sizeof *e);
    if (s->nb_echecs) memcpy(e, s->echecs, s->nb_echecs * sizeof *e);
    free(s->echecs);
    s->echecs = e;
    s->echecs[s->nb_echecs++] = grym_dupliquer(texte);
}

static void page_question(Serveur *s, const Question *q) {
    Chaine c = {0};
    debut_page(s, &c);
    echecs_dans_la_page(s, &c);
    if (s->avis) {
        chaine_ajouter(&c, "<p class=\"avis\">");
        echapper(&c, s->avis);
        chaine_ajouter(&c, "</p>\n");
        free(s->avis);
        s->avis = NULL;
    }
    int multipart = 0;
    for (size_t k = 0; k < q->n; k++) multipart |= est_fichier(&q->champs[k]) && !q->acceptes[k];
    char *num = grym_formater("%ld", s->numero);
    /* autocomplete="off" : chaque page nomme ses champs c0, c1…, et le navigateur proposerait sous « Choix ? »
     * tout ce qu'on a tapé un jour dans un premier champ, noms de compositeurs compris (docs/v2.md, § 10) */
    chaine_ajouter(&c, multipart ? "<form class=\"question\" method=\"post\" action=\"/reponse\" autocomplete=\"off\" enctype=\"multipart/form-data\">"
                                 : "<form class=\"question\" method=\"post\" action=\"/reponse\" autocomplete=\"off\">");
    chaine_ajouter(&c, "<input type=\"hidden\" name=\"q\" value=\"");
    chaine_ajouter(&c, num);
    chaine_ajouter(&c, "\">\n");
    free(num);
    int focus = 0;
    for (size_t k = 0; k < q->n; k++) {
        const Champ *ch = &q->champs[k];
        const char *valeur = q->saisi[k] ? q->saisi[k] : ch->valeur ? ch->valeur : "";
        char *id = grym_formater("c%lu", (unsigned long)k);
        chaine_ajouter(&c, "<p class=\"champ\"><label for=\"");
        chaine_ajouter(&c, id);
        chaine_ajouter(&c, "\">");
        echapper(&c, ch->libelle);
        chaine_ajouter(&c, "</label> ");
        const char *attente = !q->acceptes[k] && !focus ? " autofocus" : "";
        if (!q->acceptes[k]) focus = 1;
        if (est_fichier(ch)) {   /* un fichier : choisi sur la machine, jamais un chemin (§ 10) */
            if (q->acceptes[k]) {
                chaine_ajouter(&c, "<span class=\"recu\">reçu</span>");
            } else {
                chaine_ajouter(&c, "<input type=\"file\" id=\"");
                chaine_ajouter(&c, id);
                chaine_ajouter(&c, "\" name=\"");
                chaine_ajouter(&c, id);
                chaine_ajouter(&c, "\"");
                if (strcmp(ch->type, "image") == 0) chaine_ajouter(&c, " accept=\"image/png,image/jpeg,image/gif,image/webp\"");
                if (strcmp(ch->type, "son") == 0) chaine_ajouter(&c, " accept=\"audio/*\"");   /* § 15.7 */
                chaine_ajouter(&c, attente);
                chaine_ajouter(&c, ">");
                if (ch->valeur) {
                    chaine_ajouter(&c, " <span class=\"actuel\">actuel : ");
                    echapper(&c, ch->valeur);
                    chaine_ajouter(&c, "</span>");
                }
            }
        } else if (ch->suggestions_completes) {   /* un lien, tous les objets connus : un menu (docs/v2.md, § 10) */
            chaine_ajouter(&c, "<select id=\"");
            chaine_ajouter(&c, id);
            chaine_ajouter(&c, "\" name=\"");
            chaine_ajouter(&c, id);
            chaine_ajouter(&c, "\"");
            if (q->acceptes[k]) chaine_ajouter(&c, " disabled");
            chaine_ajouter(&c, attente);
            chaine_ajouter(&c, ">");
            const char *v = valeur ? valeur : "";
            int trouvee = !*v;
            for (size_t j = 0; j < ch->nb_suggestions && !trouvee; j++) trouvee = strcmp(ch->suggestions[j], v) == 0;
            /* le choix vide : absent pour un facultatif, valeur actuelle gardée en modification, sinon refusé */
            option(&c, "", "", !*v);
            /* la valeur actuelle hors de la liste (objet dans la corbeille) reste choisie, jamais perdue en silence */
            if (!trouvee) option(&c, v, v, 1);
            for (size_t j = 0; j < ch->nb_suggestions; j++)
                option(&c, ch->suggestions[j], ch->suggestions[j], strcmp(ch->suggestions[j], v) == 0);
            chaine_ajouter(&c, "</select>");
        } else if (est_oui_non(ch)) {   /* vrai ou faux : oui, non, ou rien pour un champ facultatif */
            chaine_ajouter(&c, "<select id=\"");
            chaine_ajouter(&c, id);
            chaine_ajouter(&c, "\" name=\"");
            chaine_ajouter(&c, id);
            chaine_ajouter(&c, "\"");
            if (q->acceptes[k]) chaine_ajouter(&c, " disabled");
            chaine_ajouter(&c, attente);
            chaine_ajouter(&c, ">");
            const char *v = oui_non(valeur);
            if (ch->facultatif || !*v) option(&c, "", "", !*v);
            option(&c, "oui", "oui", strcmp(v, "oui") == 0);
            option(&c, "non", "non", strcmp(v, "non") == 0);
            chaine_ajouter(&c, "</select>");
        } else if (ch->type && strcmp(ch->type, "mot de passe") == 0) {   /* la base chiffrée (2.37) : jamais renvoyé */
            if (q->acceptes[k]) chaine_ajouter(&c, "<span class=\"recu\">reçu</span>");
            else {
                chaine_ajouter(&c, "<input type=\"password\" id=\"");
                chaine_ajouter(&c, id);
                chaine_ajouter(&c, "\" name=\"");
                chaine_ajouter(&c, id);
                chaine_ajouter(&c, "\" autocomplete=\"off\"");
                chaine_ajouter(&c, attente);
                chaine_ajouter(&c, ">");
            }
        } else {
            chaine_ajouter(&c, "<input type=\"text\" id=\"");
            chaine_ajouter(&c, id);
            chaine_ajouter(&c, "\" name=\"");
            chaine_ajouter(&c, id);
            chaine_ajouter(&c, "\" value=\"");
            echapper(&c, valeur);
            chaine_ajouter(&c, "\"");
            if (ch->type && (strcmp(ch->type, "nombre") == 0)) chaine_ajouter(&c, " inputmode=\"decimal\"");
            else if (ch->type && (strcmp(ch->type, "nombre entier") == 0 || strcmp(ch->type, "année") == 0))
                chaine_ajouter(&c, " inputmode=\"numeric\"");
            if (ch->nb_suggestions && !q->acceptes[k]) {
                chaine_ajouter(&c, " list=\"l");
                chaine_ajouter(&c, id + 1);
                chaine_ajouter(&c, "\" autocomplete=\"off\"");
            }
            if (q->acceptes[k]) chaine_ajouter(&c, " readonly");
            chaine_ajouter(&c, attente);
            chaine_ajouter(&c, ">");
            if (ch->nb_suggestions && !q->acceptes[k]) {   /* les clés existantes : suggérées, sans script (§ 10) */
                chaine_ajouter(&c, "<datalist id=\"l");
                chaine_ajouter(&c, id + 1);
                chaine_ajouter(&c, "\">");
                for (size_t j = 0; j < ch->nb_suggestions; j++) {
                    chaine_ajouter(&c, "<option value=\"");
                    echapper(&c, ch->suggestions[j]);
                    chaine_ajouter(&c, "\">");
                }
                chaine_ajouter(&c, "</datalist>");
            }
        }
        if (ch->videable && !q->acceptes[k]) {
            chaine_ajouter(&c, " <label><input type=\"checkbox\" name=\"v");
            chaine_ajouter(&c, id + 1);
            chaine_ajouter(&c, "\" value=\"1\"> ");
            chaine_ajouter(&c, chrome(langue_de(s), CH_VIDER));
            chaine_ajouter(&c, "</label>");
        }
        if (q->refus[k]) {
            chaine_ajouter(&c, "<span class=\"refus\">");
            echapper(&c, q->refus[k]);
            chaine_ajouter(&c, "</span>");
        }
        chaine_ajouter(&c, "</p>\n");
        free(id);
    }
    chaine_ajouter(&c, "<p><button name=\"action\" value=\"envoyer\">");
    chaine_ajouter(&c, chrome(langue_de(s), CH_ENVOYER));
    chaine_ajouter(&c, "</button><button name=\"action\" value=\"annuler\">");
    chaine_ajouter(&c, chrome(langue_de(s), CH_ANNULER));
    chaine_ajouter(&c, "</button></p></form>\n</main></body></html>\n");
    repondre(s, "200 OK", "text/html; charset=utf-8", c.d, NULL);
    free(c.d);
}

static void page_finale(Serveur *s, const char *erreur, const char *annulation) {
    Chaine c = {0};
    debut_page(s, &c);
    echecs_dans_la_page(s, &c);
    if (erreur) {
        chaine_ajouter(&c, "<p class=\"erreur\">");
        echapper(&c, erreur);
        chaine_ajouter(&c, "</p>\n");
        if (annulation) {
            chaine_ajouter(&c, "<p>");
            echapper(&c, annulation);
            chaine_ajouter(&c, "</p>\n");
        }
    }
    chaine_ajouter(&c, "<p><strong>");
    chaine_ajouter(&c, chrome(langue_de(s), CH_APPLICATION_TERMINEE));
    chaine_ajouter(&c, "</strong> ");
    chaine_ajouter(&c, chrome(langue_de(s), CH_FERMER_ONGLET));
    chaine_ajouter(&c, "</p>\n</main></body></html>\n");
    repondre(s, "200 OK", "text/html; charset=utf-8", c.d, NULL);
    free(c.d);
}


/* ---------------------------------------------------------------- */
/* Écrans (docs/web.md, § 3 et § 5)                                 */
/* ---------------------------------------------------------------- */

/* Le seul script de la page, un confort (docs/web.md, § 2.3) : un menu ou une case qui change valide les zones
 * aussitôt, comme dans l'atelier. Un champ de texte attend Entrée : valider en le quittant perdrait le clic qui
 * l'a fait quitter. Un clic ailleurs sur une ligne la sélectionne. Sans script, le bouton « Valider les zones » et
 * les boutons radio font la même chose. */
static const char SCRIPT[] =
    /* les onglets (§ 22.10) : un clic montre le panneau, et le champ caché retient le choix pour le prochain envoi */
    "document.documentElement.classList.add('js');"
    "document.addEventListener('click',function(e){var b=e.target.closest&&e.target.closest('.onglets>.barre>button');"
    "if(!b)return;var o=b.closest('.onglets'),i=b.getAttribute('data-i');"
    "o.querySelectorAll(':scope>.barre>button,:scope>.panneau').forEach(function(x){"
    "var a=x.getAttribute('data-i')===i;x.classList.toggle('actif',a);if(x.tagName==='BUTTON')x.setAttribute('aria-selected',a);});"
    "o.querySelector(':scope>input[type=hidden]').value=i;});"
    "document.addEventListener('change',function(e){var t=e.target,f=t.form;"
    "if(!f||!f.classList.contains('ecran'))return;"
    "if(t.tagName==='SELECT'||t.type==='checkbox'||(t.type==='radio'&&t.name.charAt(0)==='z'))"
    "{var b=f.querySelector('button[name=valider]');if(b)b.click();}});"
    "document.addEventListener('click',function(e){var l=e.target.closest&&e.target.closest('table.liste tbody tr');"
    "if(!l||e.target.closest('button,input'))return;var r=l.querySelector('input[type=radio]');if(r)r.checked=true;});"
    /* la minuterie (3.03) : à l'échéance, le formulaire de l'écran repart avec « minuterie », s'il n'est pas déjà parti ;
       une saisie en cours part avec lui, comme pour tout geste */
    /* le curseur (3.141) : il écrit le champ, à la virgule ; le champ tapé le replace */
    "document.addEventListener('input',function(e){var t=e.target;"
    "if(t.matches&&t.matches('input.curseur')){var z=document.getElementById(t.getAttribute('data-zone'));"
    "if(z)z.value=String(t.value).replace('.',',').replace('-','\u2212');return;}"
    "var k=t.id&&document.querySelector('input.curseur[data-zone=\"'+t.id+'\"]');"
    "if(k){var v=parseFloat(String(t.value).replace(',','.').replace('\u2212','-'));if(!isNaN(v))k.value=v;}});"
    "(function(){var m=+document.body.getAttribute('data-minuterie');if(!(m>0))return;"
    "setTimeout(function(){var f=document.querySelector('form.ecran');if(!f)return;"
    "var i=document.createElement('input');i.type='hidden';i.name='minuterie';i.value='1';f.appendChild(i);f.submit();},m);})();";

static const char *type_image(const char *format);
static const char *type_ou_rien(const char *format) { return format ? type_image(format) : NULL; }
static const char *type_police(const Serveur *s) {   /* la police du thème (2.13) : OpenType ou TrueType */
    return s->taille_police >= 4 && !memcmp(s->police, "OTTO", 4) ? "font/otf" : "font/ttf";
}
static EcranWeb *ecran_dessus(const Serveur *s) { return s->nb_ecrans ? s->ecrans[s->nb_ecrans - 1] : NULL; }

static int est_case(const ElementEcran *e) { return e->type && strcmp(e->type, "vrai ou faux") == 0; }
/* « , avec l'indication « … » » (§ 22.6) : sous le libellé, désignée par le champ (aria-describedby). */
static void indication(Chaine *c, const ElementEcran *el, const char *id) {
    if (!el->indication) return;
    chaine_ajouter(c, "<p class=\"indication\" id=\"");
    chaine_ajouter(c, id);
    chaine_ajouter(c, "i\">");
    echapper(c, el->indication);
    chaine_ajouter(c, "</p>");
}
static int est_zone_fichier(const ElementEcran *e) {   /* une zone de fichier ou d'image : un champ de choix de fichier */
    return e->sorte == ELEMENT_ZONE && e->type && (type_fichier(e->type));
}

/* Une zone de saisie : son libellé au-dessus, son contrôle ; une case à cocher porte son libellé. */
static void zone(Chaine *c, const EcranWeb *e, size_t k, Langue lg) {
    const ElementEcran *el = &e->el[k];
    const char *v = e->valeurs[k] ? e->valeurs[k] : "";
    char *id = grym_formater("z%lu", (unsigned long)k);
    /* inactive, ou en lecture seule pour un menu ou une case : désactivée, donc absente de l'envoi ;
     * un texte en lecture seule reste sélectionnable (§ 22.6) */
    const int fige = (e->etats[k] & 1) || (el->lecture_seule && (est_case(el) || el->nb_choix));   /* menus et radios aussi */
    const char *attr0 = fige ? " disabled" : el->lecture_seule ? " readonly"
                      : !el->facultatif && !est_case(el) ? " aria-required=\"true\"" : "";
    char attr_b[224];   /* l'indication (§ 22.6) : le champ la désigne, un lecteur d'écran la lit avec lui */
    /* la longueur d'un texte se borne à la frappe (maxlength) ; un minimum, ou les bornes d'un nombre, se vérifient par la
     * machine, avec son message : posés dans la page, ils bloqueraient l'envoi de tout l'écran, « Fermer » compris */
    char longueur[48] = "";
    if (el->borne_max && type_textuel(el->type) && !el->nb_choix)
        snprintf(longueur, sizeof longueur, " maxlength=\"%ld\"", atol(el->borne_max));
    /* une zone en faute (§ 22.6) : son message sous le libellé, désigné par le champ, qui se dit invalide */
    const char *faute = e->erreurs_zones ? e->erreurs_zones[k] : NULL;
    char decrit[96] = "";
    if (el->indication || faute)
        snprintf(decrit, sizeof decrit, " aria-describedby=\"%s%s%s%s%s\"%s", faute ? id : "", faute ? "e" : "",
                 faute && el->indication ? " " : "", el->indication ? id : "", el->indication ? "i" : "",
                 faute ? " aria-invalid=\"true\"" : "");
    snprintf(attr_b, sizeof attr_b, "%s%s%s", attr0, decrit, longueur);
    const char *attr = attr_b;
    chaine_ajouter(c, faute ? "<div class=\"zone en-faute\">" : "<div class=\"zone\">");
    if (est_case(el)) {   /* la présence de « …p » dit qu'on a vu la case : décochée, elle n'envoie rien */
        chaine_ajouter(c, "<input type=\"hidden\" name=\"");
        chaine_ajouter(c, id);
        /* « en interrupteur » (§ 22.6) : la même case, annoncée comme un interrupteur, dessinée comme tel */
        chaine_ajouter(c, el->interrupteur ? "p\" value=\"1\"><label class=\"case interrupteur\"><input type=\"checkbox\" role=\"switch\" name=\""
                                           : "p\" value=\"1\"><label class=\"case\"><input type=\"checkbox\" name=\"");
        chaine_ajouter(c, id);
        chaine_ajouter(c, strcmp(v, "oui") == 0 ? "\" value=\"oui\" checked" : "\" value=\"oui\"");
        chaine_ajouter(c, attr);
        chaine_ajouter(c, "> ");
        echapper(c, el->texte);
        chaine_ajouter(c, "</label>");
        indication(c, el, id);
        if (faute) {
            chaine_ajouter(c, "<p class=\"erreur-zone\" id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "e\">");
            echapper(c, faute);
            chaine_ajouter(c, "</p>");
        }
    } else {
        chaine_ajouter(c, "<label for=\"");
        chaine_ajouter(c, id);
        chaine_ajouter(c, "\">");
        echapper(c, el->texte);
        /* une zone à remplir avant d'agir : un astérisque, et l'attribut pour les lecteurs d'écran (§ 22.6) */
        if (!el->facultatif && !el->lecture_seule) {
            chaine_ajouter(c, "<span class=\"requis\" title=\"");
            chaine_ajouter(c, chrome(lg, CH_OBLIGATOIRE));
            chaine_ajouter(c, "\"> *</span>");
        }
        chaine_ajouter(c, "</label>");
        indication(c, el, id);
        if (faute) {
            chaine_ajouter(c, "<p class=\"erreur-zone\" id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "e\">");
            echapper(c, faute);
            chaine_ajouter(c, "</p>");
        }
        if (el->type && strcmp(el->type, "texte") == 0 && el->nb_choix >= 2 && el->nb_choix <= 4) {
            /* valeurs permises, de deux à quatre : des boutons radio (§ 22.7) ; « — » pour l'absence si facultative */
            chaine_ajouter(c, "<div class=\"radios\" role=\"radiogroup\">");
            for (size_t j = el->facultatif ? 0 : 1; j <= el->nb_choix; j++) {
                const char *val = j ? el->choix[j - 1] : "";
                chaine_ajouter(c, "<label><input type=\"radio\" name=\"");
                chaine_ajouter(c, id);
                chaine_ajouter(c, "\" value=\"");
                echapper(c, val);
                chaine_ajouter(c, strcmp(val, v) == 0 && (j || !*v) ? "\" checked" : "\"");
                chaine_ajouter(c, attr);
                chaine_ajouter(c, "> ");
                echapper(c, j ? val : "—");
                chaine_ajouter(c, "</label>");
            }
            chaine_ajouter(c, "</div>");
        } else if (el->nb_choix && !el->multiple && (el->recherche || el->nb_choix > RECHERCHE_AU_DELA)) {
            /* « avec recherche », ou beaucoup d'objets : un champ où l'on tape, ses propositions filtrées par le
             * navigateur ; une saisie qui ne désigne aucun objet est refusée par la machine (§ 22.6) */
            chaine_ajouter(c, "<input type=\"text\" id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\" name=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\" list=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "l\" value=\"");
            echapper(c, v);
            chaine_ajouter(c, "\"");
            chaine_ajouter(c, attr);
            chaine_ajouter(c, "><datalist id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "l\">");
            for (size_t j = 0; j < el->nb_choix; j++) {
                chaine_ajouter(c, "<option value=\"");
                echapper(c, el->choix[j]);
                chaine_ajouter(c, "\">");
            }
            chaine_ajouter(c, "</datalist>");
        } else if (el->nb_choix && !el->multiple) {   /* une zone liée à une entité : le menu de ses clés, ligne vide en tête */
            chaine_ajouter(c, "<select id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\" name=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\"");
            chaine_ajouter(c, attr);
            chaine_ajouter(c, ">");
            int trouvee = !*v;
            for (size_t j = 0; j < el->nb_choix && !trouvee; j++) trouvee = strcmp(el->choix[j], v) == 0;
            option(c, "", "", !*v);
            if (!trouvee) option(c, v, v, 1);   /* la valeur actuelle hors du menu n'est jamais perdue en silence */
            for (size_t j = 0; j < el->nb_choix; j++) option(c, el->choix[j], el->choix[j], strcmp(el->choix[j], v) == 0);
            chaine_ajouter(c, "</select>");
        } else if (el->multiple) {   /* des choix multiples : une case par objet, cochée si sa clé est dans la valeur (§ 22.1) */
            chaine_ajouter(c, "<input type=\"hidden\" name=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "p\" value=\"1\"><div class=\"choix-multiples\" role=\"group\"");
            if (el->indication) { chaine_ajouter(c, " aria-describedby=\""); chaine_ajouter(c, id); chaine_ajouter(c, "i\""); }
            chaine_ajouter(c, ">");
            for (size_t j = 0; j < el->nb_choix; j++) {
                int coche = 0;
                for (const char *p = v; *p && !coche;) {
                    const char *f = strchr(p, '\x1e');
                    if (!f) f = p + strlen(p);
                    coche = (size_t)(f - p) == strlen(el->choix[j]) && strncmp(p, el->choix[j], (size_t)(f - p)) == 0;
                    p = *f ? f + 1 : f;
                }
                chaine_ajouter(c, "<label class=\"case\"><input type=\"checkbox\" name=\"");
                chaine_ajouter(c, id);
                chaine_ajouter(c, "\" value=\"");
                echapper(c, el->choix[j]);
                chaine_ajouter(c, coche ? "\" checked" : "\"");
                if (fige) chaine_ajouter(c, " disabled");
                chaine_ajouter(c, ">");
                echapper(c, el->choix[j]);
                chaine_ajouter(c, "</label>");
            }
            chaine_ajouter(c, "</div>");
        } else if (est_zone_fichier(el)) {   /* le fichier actuel, puis le choix d'un autre ; une image n'accepte que des images */
            if (*v) {
                chaine_ajouter(c, "<span class=\"fichier-actuel\">");
                echapper(c, v);
                chaine_ajouter(c, "</span>");
            }
            chaine_ajouter(c, "<input type=\"file\" id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\" name=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, strcmp(el->type, "image") == 0 ? "\" accept=\"image/png,image/jpeg,image/gif,image/webp\""
                            : strcmp(el->type, "son") == 0 ? "\" accept=\"audio/*\" capture" : "\"");   /* le micro d'un téléphone */
            chaine_ajouter(c, attr);
            chaine_ajouter(c, ">");
        } else if (el->plusieurs_lignes) {   /* « sur plusieurs lignes » : Entrée va à la ligne (§ 22.6) */
            chaine_ajouter(c, "<textarea rows=\"4\" id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\" name=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\"");
            chaine_ajouter(c, attr);
            chaine_ajouter(c, ">");
            echapper(c, v);
            chaine_ajouter(c, "</textarea>");
        } else {
            /* « masqué » : un champ de mot de passe, et sa valeur ne revient jamais dans la page (§ 22.6) */
            /* « téléphone » : type=tel, qui ne vérifie rien ; courriel et adresse web gardent type=text (type=email ou url
             * bloqueraient l'envoi de tout l'écran), leur clavier vient d'inputmode ; la machine vérifie la forme */
            const int tel = el->type && strcmp(el->type, "téléphone") == 0;
            if (el->unite) {   /* « avec l'unité « CHF » [devant] » : de part ou d'autre du champ, sans en faire partie (§ 22.6) */
                chaine_ajouter(c, "<span class=\"avec-unite\">");
                if (el->unite_devant) { chaine_ajouter(c, "<span class=\"unite\" aria-hidden=\"true\">"); echapper(c, el->unite); chaine_ajouter(c, "</span>"); }
            }
            /* une date : le calendrier du navigateur (type=date), qui parle en « 2026-10-19 » ; la machine reçoit
             * « 19.10.2026 » (zones_recues) */
            const int date = el->type && strcmp(el->type, "date") == 0 && !el->masque;
            char iso[11] = "";
            if (date && strlen(v) == 10 && v[2] == '.' && v[5] == '.')
                snprintf(iso, sizeof iso, "%.4s-%.2s-%.2s", v + 6, v + 3, v);
            if (el->curseur && el->borne_min && el->borne_max) {
                /* « , en curseur » (3.141) : un curseur sans nom, qui ne part pas ; grym.js le lie au champ, qui reste la
                 * zone (sans JavaScript, le champ suffit). Le curseur parle en « 0.2 », le champ en « 0,2 ». */
                char *val = grym_dupliquer(v);
                char *w = val;
                for (const char *r = v; *r; r++) {
                    if ((unsigned char)r[0] == 0xE2 && (unsigned char)r[1] == 0x88 && (unsigned char)r[2] == 0x92) { *w++ = '-'; r += 2; }
                    else if (*r == ',') *w++ = '.';
                    else if (*r != ' ' && *r != '\'') *w++ = *r;
                }
                *w = '\0';
                chaine_ajouter(c, "<input type=\"range\" class=\"curseur\" min=\"");
                chaine_ajouter(c, el->borne_min);
                chaine_ajouter(c, "\" max=\"");
                chaine_ajouter(c, el->borne_max);
                chaine_ajouter(c, "\" step=\"");
                chaine_ajouter(c, el->pas ? el->pas : strcmp(el->type, "nombre entier") == 0 ? "1" : "any");
                chaine_ajouter(c, "\" value=\"");
                echapper(c, val);
                chaine_ajouter(c, "\" data-zone=\"");
                chaine_ajouter(c, id);
                chaine_ajouter(c, "\" tabindex=\"-1\" aria-hidden=\"true\">");
                free(val);
            }
            chaine_ajouter(c, el->masque ? "<input type=\"password\" id=\"" : tel ? "<input type=\"tel\" id=\""
                              : date ? "<input type=\"date\" id=\"" : "<input type=\"text\" id=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\" name=\"");
            chaine_ajouter(c, id);
            chaine_ajouter(c, "\" value=\"");
            if (date) echapper(c, *iso || !*v ? iso : v);
            else if (!el->masque) echapper(c, v);
            chaine_ajouter(c, "\"");
            if (el->masque && *v) chaine_ajouter(c, " placeholder=\"••••••\"");   /* déjà rempli : rien ne se voit */
            /* la virgule suisse n'est pas un nombre pour un champ numérique : texte, vérifié par la machine */
            if (el->type && strcmp(el->type, "nombre") == 0) chaine_ajouter(c, " inputmode=\"decimal\"");
            if (el->type && strcmp(el->type, "courriel") == 0) chaine_ajouter(c, " inputmode=\"email\" autocomplete=\"email\"");
            if (el->type && strcmp(el->type, "adresse web") == 0) chaine_ajouter(c, " inputmode=\"url\"");
            if (el->largeur_caracteres > 0) {   /* « large de 12 caractères » (2.34) */
                char w[96];
                snprintf(w, sizeof w, " size=\"%d\" class=\"lc-%d\"", el->largeur_caracteres, el->largeur_caracteres);   /* 3.66 */
                chaine_ajouter(c, w);
            }
            if (tel) chaine_ajouter(c, " autocomplete=\"tel\"");
            else if (el->type && strcmp(el->type, "nombre entier") == 0) chaine_ajouter(c, " inputmode=\"numeric\"");
            if (el->unite) {   /* le lecteur d'écran l'entend avec le libellé : « Montant, CHF » */
                chaine_ajouter(c, " aria-label=\"");
                echapper(c, el->texte);
                chaine_ajouter(c, ", ");
                echapper(c, el->unite);
                chaine_ajouter(c, "\"");
            }
            chaine_ajouter(c, attr);
            chaine_ajouter(c, ">");
            if (el->unite) {
                if (!el->unite_devant) { chaine_ajouter(c, "<span class=\"unite\" aria-hidden=\"true\">"); echapper(c, el->unite); chaine_ajouter(c, "</span>"); }
                chaine_ajouter(c, "</span>");
            }
        }
    }
    chaine_ajouter(c, "</div>");
    free(id);
}

/* Une liste : un tableau. Comme dans l'atelier, sélectionner une ligne et la choisir sont deux gestes : le bouton
 * radio la sélectionne (« le … choisi de l'écran », envoyé avec chaque événement), la première cellule la choisit
 * (« Quand on choisit … »). */
/* Une cellule de liste : « ␝v payée » est une étiquette verte (§ 16.15) ; le reste, un texte. */
static void cellule(Chaine *c, const char *t) {
    if (t[0] == '\x1d' && t[1]) {
        char o[48];
        snprintf(o, sizeof o, "<span class=\"etiquette etiquette-%c\">", t[1]);
        chaine_ajouter(c, o);
        echapper(c, t + 2);
        chaine_ajouter(c, "</span>");
    } else echapper(c, t);
}

/* La valeur d'une fiche (§ 22.3) : en étiquette (§ 16.15), ou en lien, un courriel à écrire, une adresse web à
 * ouvrir (§ 22.13) ; sinon un texte. Le lien d'écriture encode tout sauf les caractères sûrs d'une adresse ; une
 * adresse web n'est un lien que si elle commence par http:// ou https:// (la machine l'a déjà vérifié). */
static void valeur_de_fiche(Chaine *c, const char *t, char etiquette, int lien) {
    if (etiquette) {
        char o[48];
        snprintf(o, sizeof o, "<span class=\"etiquette etiquette-%c\">", etiquette);
        chaine_ajouter(c, o);
        echapper(c, t);
        chaine_ajouter(c, "</span>");
    } else if (lien == LIEN_COURRIEL && *t) {
        chaine_ajouter(c, "<a href=\"mailto:");
        for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
            if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr("-._~@+", *p)) { char u[2] = { (char)*p, 0 }; chaine_ajouter(c, u); }
            else { char u[4]; snprintf(u, sizeof u, "%%%02X", *p); chaine_ajouter(c, u); }
        }
        chaine_ajouter(c, "\">");
        echapper(c, t);
        chaine_ajouter(c, "</a>");
    } else if (lien == LIEN_WEB && (strncmp(t, "http://", 7) == 0 || strncmp(t, "https://", 8) == 0)) {
        chaine_ajouter(c, "<a href=\"");
        echapper(c, t);
        chaine_ajouter(c, "\" target=\"_blank\" rel=\"noopener noreferrer\">");
        echapper(c, t);
        chaine_ajouter(c, "</a>");
    } else echapper(c, t);
}

/* Une liste en cartes (2.19) : chaque ligne un bouton de choix ; la première colonne en grand, les étiquettes en haut à
 * droite, la deuxième colonne dessous, les autres jointes par « · ». La ligne de total n'en fait pas. */
/* La publication (3.56) : l'adresse de la page de l'objet de la ligne r de la liste k, ou NULL. */
static char *adresse_de_ligne(const OptionsPage *o, const EcranWeb *e, size_t k, size_t r) {
    if (!o || !o->adresse_ligne || !e->ids || !e->ids[k] || r >= e->nb_ids[k]) return NULL;
    return o->adresse_ligne(o->contexte, k, r, e->ids[k][r], e->entites[k][r]);
}

static void cartes(Chaine *c, const EcranWeb *e, size_t k, const OptionsPage *o, Langue lg) {
    const ElementEcran *el = &e->el[k];
    const size_t nc = el->nb_colonnes;
    chaine_ajouter(c, "<div class=\"cartes\">");
    if (!e->nb_lignes[k]) {
        chaine_ajouter(c, "<p class=\"vide\">");
        chaine_ajouter(c, chrome(lg, CH_RIEN_POUR_LINSTANT));
        chaine_ajouter(c, "</p>");
    }
    for (size_t r = 0; r < e->nb_lignes[k] && nc; r++) {
        char *const *ligne = &e->cellules[k][r * nc];
        if (ligne[0][0] == '\x1c') continue;
        char *lien = adresse_de_ligne(o, e, k, r);
        char *v;
        if (o && lien) {   /* une page fixe : la carte est un lien vers la page de son objet (3.56) */
            chaine_ajouter(c, "<a class=\"carte\" href=\"");
            echapper(c, lien);
            v = grym_dupliquer("\"><span class=\"tete\"><span class=\"grand\">");
        } else if (o) v = grym_dupliquer("<div class=\"carte\"><span class=\"tete\"><span class=\"grand\">");
        else v = grym_formater("<button class=\"carte\" name=\"choix\" value=\"%lu.%lu\"><span class=\"tete\"><span class=\"grand\">",
                               (unsigned long)k, (unsigned long)r);
        chaine_ajouter(c, v);
        free(v);
        cellule(c, ligne[0]);
        chaine_ajouter(c, "</span><span class=\"etiquettes\">");
        for (size_t q = 1; q < nc; q++) if (ligne[q][0] == '\x1d') cellule(c, ligne[q]);
        chaine_ajouter(c, "</span></span>");
        int nom = 0, detail = 0;
        for (size_t q = 1; q < nc; q++) {
            if (ligne[q][0] == '\x1d' || !ligne[q][0]) continue;
            if (!nom) { chaine_ajouter(c, "<span class=\"nom\">"); cellule(c, ligne[q]); chaine_ajouter(c, "</span>"); nom = 1; continue; }
            chaine_ajouter(c, detail ? " · " : "<span class=\"detail\">");
            cellule(c, ligne[q]);
            detail = 1;
        }
        if (detail) chaine_ajouter(c, "</span>");
        chaine_ajouter(c, !o ? "</button>" : lien ? "</a>" : "</div>");
        free(lien);
    }
    chaine_ajouter(c, "</div>\n");
}

/* L'agenda (2.74), sans JavaScript : une grille de quarts d'heure, une colonne par jour montré. Chaque quart d'heure est un
 * bouton (« creneau=k|JJ.MM.AAAA|HH:MM ») : un clic choisit le créneau, ou dépose la ligne mise de côté par « Déplacer » ;
 * chaque objet un bouton de choix, avec son bouton « Déplacer ». */
static int jour_semaine(long j) {   /* 1 lundi … 7 dimanche ; le 2 novembre 2026 est un lundi */
    const long d = (j - date_jours(2026, 11, 2)) % 7;
    return (int)((d + 7) % 7) + 1;
}

static long lire_jour(const char *t) {   /* « 02.11.2026 » ; −1 si illisible */
    int j = 0, m = 0, a = 0;
    if (!t || sscanf(t, "%d.%d.%d", &j, &m, &a) != 3 || m < 1 || m > 12 || j < 1 || j > 31 || a < 1) return -1;
    return date_jours(a, m, j);
}

static void agenda(Chaine *c, const EcranWeb *e, size_t k, Langue lg) {
    const ElementEcran *el = &e->el[k];
    const size_t nc = el->nb_colonnes;
    const char *g = e->grilles[k] ? e->grilles[k] : "";
    long premier = lire_jour(g), dernier = -1;
    const char *b = strchr(g, '|');
    if (b) dernier = lire_jour(b + 1);
    if (premier < 0) premier = date_aujourdhui();
    if (dernier < premier) dernier = premier;
    if (dernier - premier > 41) dernier = premier + 41;
    int plages[8][8][2];   /* jour de la semaine → au plus 8 plages, en minutes */
    int nb[8] = {0};
    int une_plage = 0, h0 = 7 * 60, h1 = 20 * 60;
    for (const char *p = b ? strchr(b + 1, '|') : NULL; p; p = strchr(p + 1, '|')) {
        char *f = NULL;
        const long js = strtol(p + 1, &f, 10);
        if (js < 1 || js > 7) continue;
        int ha, ma, hb, mb, lu = 0;
        for (const char *q = f; sscanf(q, " %d:%d-%d:%d%n", &ha, &ma, &hb, &mb, &lu) == 4; q += lu) {
            const int a = ha * 60 + ma, z = hb * 60 + mb;
            if (a < z && nb[js] < 8) { plages[js][nb[js]][0] = a; plages[js][nb[js]][1] = z; nb[js]++; une_plage = 1; }
            if (a < h0) h0 = a / 60 * 60;
            if (z > h1) h1 = (z + 59) / 60 * 60;
        }
    }
    long jours[42];
    int nj = 0;
    for (long j = premier; j <= dernier && nj < 42; j++)
        if (!une_plage || nb[jour_semaine(j)]) jours[nj++] = j;
    if (!nj) { chaine_ajouter(c, "<p class=\"vide\">Aucun jour travaillé dans cette période.</p>\n"); return; }
    for (size_t r = 0; r < e->nb_lignes[k] && nc >= 2; r++) {   /* les heures s'élargissent aux objets */
        char *const *l = &e->cellules[k][r * nc];
        int hh, mm;
        if (sscanf(l[1][0] == '\x1d' ? l[1] + 2 : l[1], "%d:%d", &hh, &mm) != 2) continue;
        const int d = nc > 2 ? atoi(l[2][0] == '\x1d' ? l[2] + 2 : l[2]) : 0;
        if (hh * 60 < h0) h0 = hh * 60;
        if (hh * 60 + mm + (d > 0 ? d : 60) > h1) h1 = ((hh * 60 + mm + (d > 0 ? d : 60)) + 59) / 60 * 60;
    }
    if (h1 > 24 * 60) h1 = 24 * 60;
    const int rangs = (h1 - h0) / 15;
    if (e->deplace[k] >= 0 && (size_t)e->deplace[k] < e->nb_lignes[k]) {
        char *v = grym_formater("<p class=\"deplacement\" role=\"status\">%s"
                                "<button name=\"annuler_deplacement\" value=\"%lu\">%s</button></p>",
                                chrome(lg, CH_DEPLACEMENT_INVITE), (unsigned long)k, chrome(lg, CH_ANNULER));
        chaine_ajouter(c, v);
        free(v);
    }
    char *v = grym_formater("<div class=\"agenda agc-%d agr-%d\">", nj, rangs);   /* 3.66 : des classes, pas de style */
    chaine_ajouter(c, v);
    free(v);
    for (int q = 0; q < nj; q++) {
        int a, m, j;
        date_civile(jours[q], &a, &m, &j);
        v = grym_formater("<div class=\"jour gc-%d gr-1\">%s %d.%d.</div>", q + 2,
                          chrome(lg, (ChromeId)(CH_JOUR_LUN + jour_semaine(jours[q]) - 1)), j, m);
        chaine_ajouter(c, v);
        free(v);
    }
    for (int t = 0; t < rangs; t++) {
        const int min = h0 + t * 15;
        if (min % 60 == 0) {
            v = grym_formater("<div class=\"heure gc-1 gr-%d gs-4\">%02d:00</div>", t + 2, min / 60);
            chaine_ajouter(c, v);
            free(v);
        }
        for (int q = 0; q < nj; q++) {
            const int js = jour_semaine(jours[q]);
            int dedans = !une_plage;
            for (int p = 0; p < nb[js]; p++) dedans |= min >= plages[js][p][0] && min < plages[js][p][1];
            char *d = date_suisse(jours[q]);
            v = grym_formater("<button class=\"creneau gc-%d gr-%d%s\" name=\"creneau\" value=\"%lu|%s|%02d:%02d\" "
                              "aria-label=\"%s %02d:%02d\"></button>", q + 2, t + 2, dedans ? "" : " hors", (unsigned long)k, d, min / 60,
                              min % 60, d, min / 60, min % 60);
            free(d);
            chaine_ajouter(c, v);
            free(v);
        }
    }
    for (size_t r = 0; r < e->nb_lignes[k] && nc >= 2; r++) {
        char *const *l = &e->cellules[k][r * nc];
        if (l[0][0] == '\x1c') continue;
        const long j = lire_jour(l[0][0] == '\x1d' ? l[0] + 2 : l[0]);
        int hh, mm;
        if (j < 0 || sscanf(l[1][0] == '\x1d' ? l[1] + 2 : l[1], "%d:%d", &hh, &mm) != 2) continue;
        int q = 0;
        while (q < nj && jours[q] != j) q++;
        if (q == nj) continue;
        const int d = nc > 2 ? atoi(l[2][0] == '\x1d' ? l[2] + 2 : l[2]) : 0;
        const int debut = (hh * 60 + mm - h0) / 15, duree = ((d > 0 ? d : 60) + 14) / 15;
        const int rd = debut + 2 < 1 ? 1 : debut + 2 > 97 ? 97 : debut + 2, sd = duree < 1 ? 1 : duree > 96 ? 96 : duree;
        v = grym_formater("<div class=\"rdv gc-%d gr-%d gs-%d%s\"><button class=\"carte\" name=\"choix\" "
                          "value=\"%lu.%lu\"><span class=\"nom\">%02d:%02d ", q + 2, rd, sd, e->deplace[k] == (long)r ? " pris" : "",
                          (unsigned long)k, (unsigned long)r, hh, mm);
        chaine_ajouter(c, v);
        free(v);
        for (size_t x = 3; x < nc; x++) {
            if (!l[x][0]) continue;
            if (x > 3) chaine_ajouter(c, x == 4 ? "</span><span class=\"detail\">" : " · ");
            cellule(c, l[x]);
        }
        chaine_ajouter(c, "</span></button>");
        v = grym_formater("<button class=\"deplacer\" name=\"deplacer\" value=\"%lu.%lu\">%s</button></div>", (unsigned long)k, (unsigned long)r,
                          chrome(lg, CH_DEPLACER));
        chaine_ajouter(c, v);
        free(v);
    }
    chaine_ajouter(c, "</div>\n");
}

/* Une liste ; o non NULL : sur une page fixe (3.56), sans colonne de sélection, chaque première cellule un lien vers la
 * page de son objet, ou du texte ; un agenda s'y montre en tableau. */
/* « <td data-colonne="Titre"> » : le titre de sa colonne, échappé ; un petit écran le montre devant la valeur (3.66). */
static void td_colonne(Chaine *c, const ElementEcran *el, size_t q) {
    if (q >= el->nb_colonnes || !el->colonnes[q]) { chaine_ajouter(c, "<td>"); return; }
    chaine_ajouter(c, "<td data-colonne=\"");
    echapper(c, el->colonnes[q]);
    chaine_ajouter(c, "\">");
}

static void liste(Chaine *c, const EcranWeb *e, size_t k, const OptionsPage *o, Langue lg) {
    const ElementEcran *el = &e->el[k];
    const size_t nc = el->nb_colonnes;
    if (el->support) return;   /* 3.109 : la liste des pistes d'une ligne de temps ne se montre pas */
    if (el->apercu) {   /* l'aperçu (3.76) : la vidéo vit dans l'atelier et les applications fabriquées */
        chaine_ajouter(c, "<p class=\"apercu\">");
        chaine_ajouter(c, chrome(lg, CH_APERCU_ATELIER));
        chaine_ajouter(c, "</p>");
        return;
    }
    if (el->cartes) { cartes(c, e, k, o, lg); return; }
    if (el->agenda && !o) { agenda(c, e, k, lg); return; }
    chaine_ajouter(c, o ? "<div class=\"liste\"><table class=\"liste\"><thead><tr>"
                        : "<div class=\"liste\"><table class=\"liste\"><thead><tr><th class=\"selection\"></th>");
    for (size_t q = 0; q < nc; q++) {
        chaine_ajouter(c, "<th>");
        echapper(c, el->colonnes[q]);
        chaine_ajouter(c, "</th>");
    }
    if (!nc) chaine_ajouter(c, "<th></th>");
    chaine_ajouter(c, "</tr></thead><tbody>");
    for (size_t r = 0; r < e->nb_lignes[k]; r++) {
        if (nc && e->cellules[k][r * nc][0] == '\x1c') {   /* une ligne de total (§ 22.3) : ni sélection, ni choix */
            chaine_ajouter(c, o ? "<tr class=\"total\">" : "<tr class=\"total\"><td class=\"selection\"></td>");
            for (size_t q = 0; q < nc; q++) {
                td_colonne(c, el, q);
                cellule(c, e->cellules[k][r * nc + q] + (q == 0));
                chaine_ajouter(c, "</td>");
            }
            chaine_ajouter(c, "</tr>");
            continue;
        }
        if (o) {   /* une page fixe (3.56) : la première cellule mène à la page de l'objet, s'il en a une */
            chaine_ajouter(c, "<tr>");
            char *lien = adresse_de_ligne(o, e, k, r);
            for (size_t q = 0; q < (nc ? nc : 1); q++) {
                const char *t = nc ? e->cellules[k][r * nc + q] : "";
                td_colonne(c, el, q);
                if (q == 0 && lien) {
                    chaine_ajouter(c, "<a href=\"");
                    echapper(c, lien);
                    chaine_ajouter(c, "\">");
                    cellule(c, t);
                    chaine_ajouter(c, "</a>");
                } else cellule(c, t);
                chaine_ajouter(c, "</td>");
            }
            free(lien);
            chaine_ajouter(c, "</tr>");
            continue;
        }
        chaine_ajouter(c, e->choisie[k] == (long)r ? "<tr class=\"choisie\">" : "<tr>");
        char *radio = grym_formater("<td class=\"selection\"><input type=\"radio\" name=\"s%lu\" value=\"%lu\" "
                                    "aria-label=\"%s %lu\"%s></td>", (unsigned long)k, (unsigned long)r,
                                    chrome(lg, CH_SELECTIONNER_LIGNE), (unsigned long)r + 1, e->choisie[k] == (long)r ? " checked" : "");
        chaine_ajouter(c, radio);
        free(radio);
        for (size_t q = 0; q < (nc ? nc : 1); q++) {
            const char *t = nc ? e->cellules[k][r * nc + q] : "";
            td_colonne(c, el, q);
            if (q == 0) {
                char *v = grym_formater("<button class=\"ligne\" name=\"choix\" value=\"%lu.%lu\">",
                                        (unsigned long)k, (unsigned long)r);
                chaine_ajouter(c, v);
                free(v);
                if (*t) cellule(c, t);
                else chaine_ajouter(c, chrome(lg, CH_CHOISIR));   /* une première cellule vide doit rester cliquable */
                chaine_ajouter(c, "</button>");
            } else {
                cellule(c, t);
            }
            chaine_ajouter(c, "</td>");
        }
        chaine_ajouter(c, "</tr>");
    }
    if (!e->nb_lignes[k]) {
        char *v = grym_formater("<tr><td class=\"vide\" colspan=\"%lu\">%s</td></tr>", (unsigned long)(nc ? nc : 1) + (o ? 0 : 1),
                                chrome(lg, CH_AUCUNE_LIGNE));
        chaine_ajouter(c, v);
        free(v);
    }
    chaine_ajouter(c, "</tbody></table></div>");
}

/* La publication (3.56) : un bouton d'une page fixe, en lien ; inactif (« actif si » faux) ou sans adresse, il est omis. */
static void ecrire_lien_de_bouton(Chaine *c, const ElementEcran *b, const char *a) {
    chaine_ajouter(c, b->principal ? "<a class=\"bouton principal\" href=\"" : b->destructif ? "<a class=\"bouton destructif\" href=\""
                                   : "<a class=\"bouton\" href=\"");
    echapper(c, a);
    chaine_ajouter(c, "\">");
    echapper(c, b->texte);
    chaine_ajouter(c, "</a>");
}
static void lien_de_bouton(Chaine *c, const OptionsPage *o, size_t k, const ElementEcran *b, unsigned char etat) {
    char *a = (etat & 1) || !o->adresse_bouton ? NULL : o->adresse_bouton(o->contexte, k, b);
    if (a) ecrire_lien_de_bouton(c, b, a);
    free(a);
}

/* La publication (3.56) : l'adresse d'un fichier de la page fixe, écrite dans un attribut (« <img src=" » avant, « "> »
 * après), ou rien si l'appelant n'en donne pas. Rend 1 si elle est écrite. */
static int adresse_de_fichier(Chaine *c, const OptionsPage *o, const char *quoi, size_t k, const unsigned char *octets,
                              size_t taille, const char *type, const char *nom, const char *avant, const char *apres) {
    char *a = o && o->adresse_fichier ? o->adresse_fichier(o->contexte, quoi, k, octets, taille, type, nom) : NULL;
    if (!a) return 0;
    chaine_ajouter(c, avant);
    echapper(c, a);
    chaine_ajouter(c, apres);
    free(a);
    return 1;
}

/* La page de l'écran du dessus : un seul formulaire, qui envoie ses zones avec chaque événement. o non NULL : la page
 * FIXE de la publication (3.56), rendue par le même chemin mais sans rien qui poste : ni formulaire, ni champ caché, ni
 * numéro d'attente, ni script, ni croix du titre, ni zone, ni avis, fil, message, confirmation ou affichage ; un bouton est
 * un lien si l'appelant lui en donne un, sinon il est omis ; les adresses des fichiers viennent de l'appelant. */
static char *page_html(Serveur *s, const OptionsPage *o) {
    const EcranWeb *e = ecran_dessus(s);
    const int pub = o != NULL;
    Chaine c = {0};
    chaine_ajouter(&c, "<!DOCTYPE html>\n<html lang=\"");
    chaine_ajouter(&c, lang_page(s));
    chaine_ajouter(&c, "\"><head><meta charset=\"utf-8\">"
                       "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"><title>");
    echapper(&c, e->titre);
    if (pub) {
        chaine_ajouter(&c, "</title>");
        adresse_de_fichier(&c, o, "style.css", 0, NULL, 0, NULL, NULL, "<link rel=\"stylesheet\" href=\"", "\">");
    } else {
        chaine_ajouter(&c, "</title><link rel=\"stylesheet\" href=\"/style.css\">");
        liens_accueil(s, &c);
    }
    for (size_t k = 0; k < e->n; k++)
        if (e->el[k].sorte == ELEMENT_LIBRE) {   /* les places du bloc en position libre (§ 22.9) */
            if (pub) {   /* 3.58 : la feuille des places, un fichier du site que l'appelant écrit */
                char *css = feuille_des_places(e);
                adresse_de_fichier(&c, o, "places", 0, (const unsigned char *)css, strlen(css), "text/css", NULL,
                                   "<link rel=\"stylesheet\" href=\"", "\">");
                free(css);
                break;
            }
            char *l = grym_formater("<link rel=\"stylesheet\" href=\"/ecran-style/%lu\">", e->serie);
            chaine_ajouter(&c, l);
            free(l);
            break;
        }
    chaine_ajouter(&c, pub ? "</head><body" : "<script src=\"/grym.js\" defer></script></head><body");
    if (!pub && s->minuterie_ms > 0) {   /* 3.03 : grym.js renvoie le formulaire à l'échéance, avec « minuterie » */
        char *m = grym_formater(" data-minuterie=\"%ld\"", s->minuterie_ms);
        chaine_ajouter(&c, m);
        free(m);
    }
    chaine_ajouter(&c, s->nb_ecrans == 1 ? " class=\"accueil\"><main>\n" : "><main>\n");
    if (!pub) echecs_dans_la_page(s, &c);   /* 3.64 : jamais sur une page publiée */
    if (!pub && s->avis) {
        chaine_ajouter(&c, "<p class=\"avis\">");
        echapper(&c, s->avis);
        chaine_ajouter(&c, "</p>\n");
        free(s->avis);
        s->avis = NULL;
    }
    if (pub && s->signature) adresse_de_fichier(&c, o, "signature", 0, s->signature, s->taille_signature, s->type_signature, NULL,
                                                "<header class=\"bandeau\"><img src=\"", "\" alt=\"\"></header>\n");
    else if (s->signature) chaine_ajouter(&c, "<header class=\"bandeau\"><img src=\"/signature\" alt=\"\"></header>\n");   /* 2.16 */
    if (!pub && s->nb_ecrans > 1) {   /* le fil : les écrans ouverts dessous, du premier au plus proche */
        chaine_ajouter(&c, "<p class=\"fil\">");
        for (size_t k = 0; k + 1 < s->nb_ecrans; k++) {
            if (k) chaine_ajouter(&c, " › ");
            echapper(&c, s->ecrans[k]->titre);
        }
        chaine_ajouter(&c, "</p>\n");
    }
    if (pub) chaine_ajouter(&c, "<div class=\"ecran\">\n<div class=\"entete\">");   /* une page fixe : rien n'y poste */
    else {
    char *num = grym_formater("%ld", s->numero);
    int fichiers = 0;   /* une zone de fichier : l'envoi se fait en multipart, le seul qui porte un fichier */
    for (size_t k = 0; k < e->n; k++) fichiers |= est_zone_fichier(&e->el[k]);
    chaine_ajouter(&c, fichiers ? "<form class=\"ecran\" method=\"post\" action=\"/evenement\" autocomplete=\"off\" "
                                  "enctype=\"multipart/form-data\">" : "<form class=\"ecran\" method=\"post\" action=\"/evenement\" autocomplete=\"off\">");
    chaine_ajouter(&c, "<input type=\"hidden\" name=\"q\" value=\"");
    chaine_ajouter(&c, num);
    free(num);
    /* Entrée dans une zone envoie le premier bouton du formulaire : celui-ci, qui ne fait que valider les zones */
    chaine_ajouter(&c, "\"><button class=\"invisible\" name=\"valider\" value=\"1\" tabindex=\"-1\" aria-hidden=\"true\">"
                       );
    chaine_ajouter(&c, chrome(langue_de(s), CH_VALIDER));
    chaine_ajouter(&c, "</button>\n<div class=\"entete\">");
    }
    if (pub && s->logo && !s->signature) adresse_de_fichier(&c, o, "logo", 0, s->logo, s->taille_logo, s->type_logo, NULL,
                                                            "<img src=\"", "\" alt=\"\">");
    else if (s->logo && !s->signature) chaine_ajouter(&c, "<img src=\"/logo\" alt=\"\">");   /* une signature le remplace (2.16) */
    chaine_ajouter(&c, e->taille_titre > 0 ? "<h1 class=\"titre-grand\">" : e->taille_titre < 0 ? "<h1 class=\"titre-petit\">" : "<h1>");
    echapper(&c, e->titre);
    chaine_ajouter(&c, "</h1>");
    for (size_t k = 0; k < e->n; k++) {   /* les boutons « à côté du titre » (2.17), sur la ligne du titre */
        const ElementEcran *b = &e->el[k];
        if (b->sorte != ELEMENT_BOUTON || !b->a_cote_du_titre || (e->etats[k] & 2)) continue;
        if (pub) { lien_de_bouton(&c, o, k, b, e->etats[k]); continue; }
        char *v = grym_formater("<button name=\"clic\" value=\"%lu\"%s%s%s>", (unsigned long)k, b->principal ? " class=\"principal\"" : b->destructif ? " class=\"destructif\"" : "",
                                (e->etats[k] & 1) ? " disabled" : "", touche_d_acces(b));
        chaine_ajouter(&c, v);
        free(v);
        echapper(&c, b->texte);
        chaine_ajouter(&c, "</button>");
    }
    if (!pub && s->annuler >= 0 && e == ecran_dessus(s)) {   /* 3.67 : « Annuler », « Refaire », sur la ligne du titre */
        const Langue lg = langue_de(s);
        chaine_ajouter(&c, "<button name=\"defaire\" value=\"1\" title=\"");
        chaine_ajouter(&c, chrome(lg, s->annuler ? CH_DEFAIRE_TITRE : CH_RIEN_A_ANNULER));
        chaine_ajouter(&c, s->annuler ? "\">" : "\" disabled>");
        chaine_ajouter(&c, chrome(lg, CH_DEFAIRE));
        chaine_ajouter(&c, "</button><button name=\"refaire\" value=\"1\" title=\"");
        chaine_ajouter(&c, chrome(lg, s->refaire > 0 ? CH_REFAIRE_TITRE : CH_RIEN_A_REFAIRE));
        chaine_ajouter(&c, s->refaire > 0 ? "\">" : "\" disabled>");
        chaine_ajouter(&c, chrome(lg, CH_REFAIRE));
        chaine_ajouter(&c, "</button>");
    }
    if (pub) chaine_ajouter(&c, "</div>\n");
    else {
        chaine_ajouter(&c, "<button name=\"fermer\" value=\"1\" title=\"");
        chaine_ajouter(&c, chrome(langue_de(s), CH_FERMER_ECRAN));
        chaine_ajouter(&c, "\" aria-label=\"");
        chaine_ajouter(&c, chrome(langue_de(s), CH_FERMER_ECRAN));
        chaine_ajouter(&c, "\">×</button></div>\n");
    }
    if (pub) {}   /* une page fixe n'a ni message, ni signal, ni confirmation */
    else if (e->erreur && e->erreurs_zones) {   /* le résumé : ce qui ne va pas, chaque faute un lien vers sa zone (§ 22.6) */
        size_t fautes = 0;
        for (size_t k = 0; k < e->n; k++) fautes += e->erreurs_zones[k] != NULL;
        const Langue lg = langue_de(s);
        char *titre = fautes == 1 ? grym_dupliquer(chrome(lg, CH_PROBLEME_UN))
                                  : grym_formater("%s%lu%s", chrome(lg, CH_PROBLEMES_AVANT), (unsigned long)fautes, chrome(lg, CH_PROBLEMES_APRES));
        chaine_ajouter(&c, "<div class=\"resume-erreurs\" role=\"alert\"><p>");
        chaine_ajouter(&c, titre);
        free(titre);
        chaine_ajouter(&c, "</p><ul>");
        for (size_t k = 0; k < e->n; k++)
            if (e->erreurs_zones[k]) {
                char *a = grym_formater("<li><a href=\"#z%lu\">", (unsigned long)k);
                chaine_ajouter(&c, a);
                free(a);
                echapper(&c, e->erreurs_zones[k]);
                chaine_ajouter(&c, "</a></li>");
            }
        chaine_ajouter(&c, "</ul></div>\n");
    } else if (e->erreur) {
        chaine_ajouter(&c, "<p class=\"message\" role=\"alert\">");
        echapper(&c, e->erreur);
        chaine_ajouter(&c, "</p>\n");
    }
    if (!pub && e->signal && !e->erreur) {   /* « Signaler » (2.71) : sans bloquer, lu par les lecteurs d'écran */
        chaine_ajouter(&c, "<p class=\"signal\" role=\"status\">");
        echapper(&c, e->signal);
        chaine_ajouter(&c, "</p>\n");
    }
    if (!pub && e->a_confirmer && e->a_confirmer <= e->n) {   /* la confirmation d'un bouton (2.65) : en haut, Annuler d'abord */
        const size_t k = e->a_confirmer - 1;
        const ElementEcran *b = &e->el[k];
        chaine_ajouter(&c, "<div class=\"confirmation\" role=\"alertdialog\" aria-labelledby=\"question-confirmation\">"
                           "<p id=\"question-confirmation\" class=\"question\">");
        echapper(&c, b->confirmation);
        chaine_ajouter(&c, "</p>");
        if (b->confirmation_mot) {
            if (e->mot_faux) {
                chaine_ajouter(&c, "<p class=\"message\" role=\"alert\">");
                chaine_ajouter(&c, chrome(langue_de(s), CH_MOT_FAUX));
                chaine_ajouter(&c, "</p>");
            }
            chaine_ajouter(&c, "<p><label for=\"mot-confirmation\">");
            chaine_ajouter(&c, chrome(langue_de(s), CH_CONFIRMER_AVANT));
            echapper(&c, b->confirmation_mot);
            chaine_ajouter(&c, chrome(langue_de(s), CH_CONFIRMER_APRES));
            chaine_ajouter(&c, "</label></p><p><input id=\"mot-confirmation\" name=\"mot_confirmation\" autofocus></p>");
        }
        char *v = grym_formater("<input type=\"hidden\" name=\"confirme\" value=\"%lu\"><div class=\"boutons\">"
                                "<button name=\"annuler_confirmation\" value=\"1\"%s>%s</button>"
                                "<button class=\"danger\" name=\"clic\" value=\"%lu\">", (unsigned long)k,
                                b->confirmation_mot ? "" : " autofocus", chrome(langue_de(s), CH_ANNULER), (unsigned long)k);
        chaine_ajouter(&c, v);
        free(v);
        echapper(&c, b->texte);
        chaine_ajouter(&c, "</button></div></div>\n");
    }
    int boutons = 0;   /* des boutons qui se suivent : une rangée, à droite (comme dans l'atelier) */
    int tuiles = 0;    /* des tuiles qui se suivent : une grille (2.15) */
    int groupes[16], prof = 0;   /* les blocs ouverts : 1 un groupe (fieldset), 4 un onglet (section), 0 un div ; + 2 placé */
    /* les onglets (§ 22.10) : pour chaque onglet, ses onglets et son rang */
    size_t *parent = grym_allouer((e->n ? e->n : 1) * sizeof *parent);
    int *rang = grym_allouer((e->n ? e->n : 1) * sizeof *rang);
    {
        size_t pile[16], np = 0;
        int compte[16] = {0};
        for (size_t k = 0; k < e->n; k++) {
            const SorteElement s2 = e->el[k].sorte;
            parent[k] = 0;
            rang[k] = 0;
            if (s2 == ELEMENT_ONGLET && np) { parent[k] = pile[np - 1]; rang[k] = compte[np - 1]++; }
            if (s2 == ELEMENT_COTE_A_COTE || s2 == ELEMENT_L_UN_SOUS_L_AUTRE || s2 == ELEMENT_GROUPE || s2 == ELEMENT_LIBRE
                || s2 == ELEMENT_ONGLETS || s2 == ELEMENT_ONGLET) {
                if (np < 16) { pile[np] = k; compte[np] = 0; np++; }
            } else if (s2 == ELEMENT_FIN_DE_BLOC && np) np--;
        }
    }
    /* Les menus d'abord, en tête de la page, où qu'ils soient écrits : une barre de navigation, chaque menu un
     * <details> qui s'ouvre sans script ; puis le reste de l'écran (§ 22.12). */
    unsigned char *en_menu = grym_allouer(e->n ? e->n : 1);
    int menus = 0;
    for (size_t k = 0, dedans = 0; k < e->n; k++) {
        if (e->el[k].sorte == ELEMENT_MENU) { dedans = 1; menus = 1; }
        en_menu[k] = (unsigned char)dedans;
        if (dedans && e->el[k].sorte == ELEMENT_FIN_DE_BLOC) dedans = 0;
    }
    if (menus) chaine_ajouter(&c, "<nav class=\"menus\">\n");
    for (int passe = 0; passe < 2; passe++)
    for (size_t k = 0; k < e->n; k++) {
        if (passe == 1 && k == 0 && menus) {   /* les menus sont écrits : la barre se ferme */
            if (boutons) { chaine_ajouter(&c, "</div>\n"); boutons = 0; }
            chaine_ajouter(&c, "</nav>\n");
        }
        if (en_menu[k] != (passe == 0)) continue;
        const ElementEcran *el = &e->el[k];
        if ((e->etats[k] & 2) && (el->sorte == ELEMENT_BOUTON || el->sorte == ELEMENT_TEXTE || el->sorte == ELEMENT_ZONE
                                    || el->sorte == ELEMENT_IMAGE || el->sorte == ELEMENT_LANGUE))
            continue;   /* « visible si » faux : l'élément n'est pas dans la page (§ 22.6) */
        if (pub && el->sorte == ELEMENT_LANGUE) continue;   /* une page fixe ne choisit rien (3.143) */
        if (el->sorte == ELEMENT_BOUTON && el->a_cote_du_titre && !el->place) continue;   /* déjà dans l'en-tête (2.17) */
        char *lien = NULL;   /* une page fixe (3.56) : un bouton est un lien, ou il n'est pas dans la page */
        if (pub && el->sorte == ELEMENT_BOUTON) {
            lien = (e->etats[k] & 1) || !o->adresse_bouton ? NULL : o->adresse_bouton(o->contexte, k, el);
            if (!lien) continue;
        }
        if (pub && el->sorte == ELEMENT_ZONE) continue;   /* une page fixe ne reçoit rien (grym verifier le dit) */
        if (((el->sorte != ELEMENT_BOUTON && el->sorte != ELEMENT_LANGUE) || el->place || el->tuile) && boutons) {
            chaine_ajouter(&c, "</div>\n");   /* le choix de langue se range avec les boutons (3.143) */
            boutons = 0;
        }
        if ((el->sorte != ELEMENT_BOUTON || el->place || !el->tuile) && tuiles) { chaine_ajouter(&c, "</div>\n"); tuiles = 0; }
        if (el->place) {   /* un élément en position libre : sa boîte, que /ecran-style/… place (§ 22.9) */
            char *v = grym_formater("<div class=\"place\" id=\"p%lu\">", (unsigned long)k);
            chaine_ajouter(&c, v);
            free(v);
        }
        switch (el->sorte) {
        case ELEMENT_LIBRE: chaine_ajouter(&c, "<div class=\"libre\">\n"); if (prof < 16) groupes[prof++] = el->place ? 2 : 0; break;
        case ELEMENT_ONGLETS: {   /* la barre des onglets, puis leurs panneaux (§ 22.10) */
            if (pub) {   /* une page fixe, sans script : chaque panneau sous le précédent, avec son titre (3.56) */
                chaine_ajouter(&c, "<div class=\"onglets\">\n");
                if (prof < 16) groupes[prof++] = el->place ? 2 : 0;
                break;
            }
            char *v = grym_formater("<div class=\"onglets\"><input type=\"hidden\" name=\"o%lu\" value=\"%d\">"
                                    "<div class=\"barre\" role=\"tablist\">", (unsigned long)k, e->onglets[k]);
            chaine_ajouter(&c, v);
            free(v);
            for (size_t q = k + 1; q < e->n; q++)
                if (e->el[q].sorte == ELEMENT_ONGLET && parent[q] == k) {
                    v = grym_formater("<button type=\"button\" role=\"tab\" data-i=\"%d\" aria-selected=\"%s\"%s>", rang[q],
                                      rang[q] == e->onglets[k] ? "true" : "false", rang[q] == e->onglets[k] ? " class=\"actif\"" : "");
                    chaine_ajouter(&c, v);
                    free(v);
                    echapper(&c, e->el[q].texte);
                    chaine_ajouter(&c, "</button>");
                }
            chaine_ajouter(&c, "</div>\n");
            if (prof < 16) groupes[prof++] = el->place ? 2 : 0;
            break;
        }
        case ELEMENT_ONGLET: {
            if (pub) {
                chaine_ajouter(&c, "<section class=\"panneau actif\"><h2 class=\"onglet\">");
                echapper(&c, el->texte);
                chaine_ajouter(&c, "</h2>\n");
                if (prof < 16) groupes[prof++] = 4;
                break;
            }
            char *v = grym_formater("<section class=\"panneau%s\" role=\"tabpanel\" data-i=\"%d\">\n",
                                    rang[k] == e->onglets[parent[k]] ? " actif" : "", rang[k]);
            chaine_ajouter(&c, v);
            free(v);
            if (prof < 16) groupes[prof++] = 4;
            break;
        }
        case ELEMENT_COTE_A_COTE: chaine_ajouter(&c, "<div class=\"cote\">\n"); if (prof < 16) groupes[prof++] = el->place ? 2 : 0; break;
        case ELEMENT_L_UN_SOUS_L_AUTRE: chaine_ajouter(&c, "<div class=\"sous\">\n"); if (prof < 16) groupes[prof++] = el->place ? 2 : 0; break;
        case ELEMENT_GROUPE:   /* « le groupe « Adresse » : » (§ 22.7) */
            chaine_ajouter(&c, el->inverse ? "<fieldset class=\"groupe inverse\"><legend>" : "<fieldset class=\"groupe\"><legend>");   /* 2.18 */
            echapper(&c, el->texte);
            chaine_ajouter(&c, "</legend>\n");
            if (prof < 16) groupes[prof++] = el->place ? 3 : 1;
            break;
        case ELEMENT_ECOUTE: case ELEMENT_ECOUTES: break;   /* jamais ici : la machine refuse l'écran d'une écoute au navigateur (2.69) */
        case ELEMENT_LANGUE: {   /* « un choix de langue » (3.143) : un menu des langues, chacune dans sa langue ; le script
                                    l'envoie dès qu'il change, sans script le bouton qui suit */
            /* le nom du menu pour un lecteur d'écran, dans la langue de la page */
            const Langue lp = langue_par_nom(el->texte ? el->texte : "fr");
            if (!boutons && !el->place) { chaine_ajouter(&c, "<div class=\"boutons\">"); boutons = 1; }
            char *v = grym_formater("<select name=\"l%lu\" class=\"langue\" aria-label=\"%s\"%s>", (unsigned long)k,
                                    chrome(lp, CH_NOM_CHOIX_LANGUE), (e->etats[k] & 1) ? " disabled" : "");
            chaine_ajouter(&c, v);
            free(v);
            for (size_t q = 0; q < el->nb_choix; q++) {
                const char *nom = langue_autonyme(langue_par_nom(el->choix[q]));
                option(&c, el->choix[q], nom ? nom : el->choix[q], el->texte && strcmp(el->choix[q], el->texte) == 0);
            }
            chaine_ajouter(&c, "</select><noscript><button name=\"valider\" value=\"1\">");
            chaine_ajouter(&c, chrome(lp, CH_OK));
            chaine_ajouter(&c, "</button></noscript>");
            break;
        }
        case ELEMENT_MENU:   /* « le menu « Membres » : » : un titre qui ouvre ses boutons (§ 22.12) */
            chaine_ajouter(&c, "<details class=\"menu\"><summary>");
            echapper(&c, el->texte);
            chaine_ajouter(&c, "</summary>\n");
            if (prof < 16) groupes[prof++] = 8;
            break;
        case ELEMENT_FIN_DE_BLOC:   /* la fin du bloc, puis celle de sa boîte s'il est placé (§ 22.9) */
            chaine_ajouter(&c, prof && (groupes[prof - 1] & 8) ? "</details>\n" : prof && (groupes[prof - 1] & 1) ? "</fieldset>\n"
                               : prof && (groupes[prof - 1] & 4) ? "</section>\n" : "</div>\n");
            if (prof && (groupes[prof - 1] & 2)) chaine_ajouter(&c, "</div>\n");
            if (prof) prof--;
            break;
        case ELEMENT_TEXTE:
            chaine_ajouter(&c, el->capitales ? "<p class=\"texte capitales\">" : "<p class=\"texte\">");   /* 2.20 */
            if (el->valeur_depuis && el->valeur_depuis <= strlen(el->texte)) {   /* « État : payée » d'une fiche (§ 22.3) */
                char *debut = grym_dupliquer(el->texte);
                debut[el->valeur_depuis] = 0;
                echapper(&c, debut);
                free(debut);
                if (pub && el->octets && el->format) {   /* une page fixe : le fichier à l'adresse que donne l'appelant */
                    const int son = strncmp(type_image(el->format), "audio/", 6) == 0;
                    if (adresse_de_fichier(&c, o, "image", k, el->octets, el->taille, type_image(el->format), el->indication,
                                           son ? "<audio controls preload=\"metadata\" src=\"" : "<br><img src=\"",
                                           son ? "\" aria-label=\"" : "\" alt=\"")) {
                        echapper(&c, el->texte + el->valeur_depuis);
                        chaine_ajouter(&c, son ? "\"></audio>" : "\">");
                    } else echapper(&c, el->texte + el->valeur_depuis);
                } else if (pub && el->octets) {   /* 3.58 : un autre fichier d'une fiche, un lien qui le télécharge sous son nom */
                    /* une fiche publiée porte le nom d'origine du fichier dans indication (machine_publier_fiche) */
                    const char *nom = el->indication && *el->indication ? el->indication : el->texte + el->valeur_depuis;
                    if (adresse_de_fichier(&c, o, "image", k, el->octets, el->taille, NULL, el->indication,
                                           "<a href=\"", "\" download=\"")) {
                        echapper(&c, nom);
                        chaine_ajouter(&c, "\">");
                        echapper(&c, nom);
                        chaine_ajouter(&c, "</a>");
                    } else echapper(&c, el->texte + el->valeur_depuis);
                } else if (el->octets && el->format) {   /* une image ou un son de la fiche (§ 15.7) : servi à part, comme une image */
                    const int son = strncmp(type_image(el->format), "audio/", 6) == 0;
                    char *v = grym_formater(son ? "<audio controls preload=\"metadata\" src=\"/ecran-image/%lu/%lu\" aria-label=\""
                                                : "<br><img src=\"/ecran-image/%lu/%lu\" alt=\"", e->serie, (unsigned long)k);
                    chaine_ajouter(&c, v);
                    free(v);
                    echapper(&c, el->texte + el->valeur_depuis);
                    chaine_ajouter(&c, son ? "\"></audio>" : "\">");
                } else valeur_de_fiche(&c, el->texte + el->valeur_depuis, el->etiquette, el->lien);
            } else echapper(&c, el->texte);
            chaine_ajouter(&c, "</p>\n");
            break;
        case ELEMENT_ZONE: zone(&c, e, k, langue_de(s)); chaine_ajouter(&c, "\n"); break;
        case ELEMENT_LISTE: liste(&c, e, k, o, langue_de(s)); chaine_ajouter(&c, "\n"); break;
        case ELEMENT_GRAPHIQUE: graphique(&c, e, k, langue_de(s)); break;
        case ELEMENT_IMAGE: {   /* « l'image « plan.png » » (§ 22.8) : servie à part, la politique de sécurité n'admet que 'self' */
            if (el->calculee && !el->octets) { chaine_ajouter(&c, "<p class=\"image\"></p>\n"); break; }   /* absente */
            if (pub) {
                if (!el->octets || !adresse_de_fichier(&c, o, "image", k, el->octets, el->taille, type_ou_rien(el->format), NULL,
                                                       "<p class=\"image\"><img src=\"", "\" alt=\"\"></p>\n"))
                    chaine_ajouter(&c, "<p class=\"image\"></p>\n");
                break;
            }
            char *v = el->calculee   /* calculée : l'adresse porte sa version, le navigateur ne garde pas l'ancienne */
                      ? grym_formater("<p class=\"image\"><img src=\"/ecran-image/%lu/%lu/%lu\" alt=\"\"></p>\n", e->serie,
                                      (unsigned long)k, e->versions[k])
                      : grym_formater("<p class=\"image\"><img src=\"/ecran-image/%lu/%lu\" alt=\"\"></p>\n", e->serie, (unsigned long)k);
            chaine_ajouter(&c, v);
            free(v);
            break;
        }
        case ELEMENT_BOUTON: {
            if (el->tuile && !el->place) {   /* une tuile (2.15) : son titre, sa description, son image */
                if (!tuiles) { chaine_ajouter(&c, "<div class=\"tuiles\">"); tuiles = 1; }
                if (pub) {   /* une page fixe : la tuile est un lien (3.56) */
                    chaine_ajouter(&c, el->principal ? "<a class=\"tuile principal\" href=\"" : "<a class=\"tuile\" href=\"");
                    echapper(&c, lien);
                    chaine_ajouter(&c, "\"><span class=\"tete\"><span class=\"titre\">");
                    echapper(&c, el->texte);
                    chaine_ajouter(&c, "</span>");
                    if (el->octets) adresse_de_fichier(&c, o, "image", k, el->octets, el->taille, type_ou_rien(el->format), NULL,
                                                       "<img src=\"", "\" alt=\"\">");
                    chaine_ajouter(&c, "</span>");
                    if (el->indication && *el->indication) {
                        chaine_ajouter(&c, "<span class=\"description\">");
                        echapper(&c, el->indication);
                        chaine_ajouter(&c, "</span>");
                    }
                    chaine_ajouter(&c, "</a>");
                    free(lien);
                    break;
                }
                char *v = grym_formater("<button class=\"tuile%s\" name=\"clic\" value=\"%lu\"%s%s><span class=\"tete\"><span class=\"titre\">",
                                        el->principal ? " principal" : "", (unsigned long)k, (e->etats[k] & 1) ? " disabled" : "",
                                        touche_d_acces(el));
                chaine_ajouter(&c, v);
                free(v);
                echapper(&c, el->texte);
                chaine_ajouter(&c, "</span>");
                if (el->octets) {
                    v = grym_formater("<img src=\"/ecran-image/%lu/%lu\" alt=\"\">", e->serie, (unsigned long)k);
                    chaine_ajouter(&c, v);
                    free(v);
                }
                chaine_ajouter(&c, "</span>");
                if (el->indication && *el->indication) {
                    chaine_ajouter(&c, "<span class=\"description\">");
                    echapper(&c, el->indication);
                    chaine_ajouter(&c, "</span>");
                }
                chaine_ajouter(&c, "</button>");
                break;
            }
            if (!boutons && !el->place) { chaine_ajouter(&c, "<div class=\"boutons\">"); boutons = 1; }
            if (pub) { ecrire_lien_de_bouton(&c, el, lien); free(lien); break; }
            char *v = grym_formater("<button name=\"clic\" value=\"%lu\"%s%s%s>", (unsigned long)k,
                                    el->principal ? " class=\"principal\"" : el->destructif ? " class=\"destructif\"" : "",   /* 2.14, 2.72 */
                                    (e->etats[k] & 1) ? " disabled" : "",   /* « actif si » faux (§ 22.6) */
                                    touche_d_acces(el));   /* 2.68 */
            chaine_ajouter(&c, v);
            free(v);
            echapper(&c, el->texte);
            chaine_ajouter(&c, "</button>");
            break;
        }
        }
        if (el->place && el->sorte != ELEMENT_LIBRE && el->sorte != ELEMENT_COTE_A_COTE && el->sorte != ELEMENT_L_UN_SOUS_L_AUTRE
            && el->sorte != ELEMENT_GROUPE && el->sorte != ELEMENT_ONGLETS)
            chaine_ajouter(&c, "</div>\n");   /* un bloc placé ferme sa boîte avec lui */
    }
    free(en_menu);
    free(parent);
    free(rang);
    if (boutons) chaine_ajouter(&c, "</div>\n");
    if (tuiles) chaine_ajouter(&c, "</div>\n");
    int zones = 0;
    for (size_t k = 0; k < e->n; k++) zones |= e->el[k].sorte == ELEMENT_ZONE;
    if (zones && !pub) {   /* sans script, un menu changé attend ce bouton (docs/web.md, § 3.1) */
        chaine_ajouter(&c, "<noscript><div class=\"boutons\"><button name=\"valider\" value=\"1\">");
        chaine_ajouter(&c, chrome(langue_de(s), CH_VALIDER_ZONES));
        chaine_ajouter(&c, "</button></div></noscript>\n");
    }
    chaine_ajouter(&c, pub ? "</div>\n" : "</form>\n");
    char *pied = pub && o->pied ? o->pied(o->contexte) : NULL;
    if (pied) {   /* 3.58 : « Publié le 29.11.2026 », sur la seule page qui a lu le jour */
        chaine_ajouter(&c, "<footer class=\"publie\">");
        echapper(&c, pied);
        chaine_ajouter(&c, "</footer>\n");
        free(pied);
    }
    if (!pub && s->affichage.n) {   /* ce que le programme a affiché : sous l'écran, comme la console de l'atelier */
        /* « Affichage », dans la langue de session (3.138) : le catalogue du développeur, puis la table livrée */
        const char *mot = s->machine ? machine_libelle_affiche(s->machine, "Affichage")
                                     : libelle_livre(langue_par_nom(lang_page(s)), "Affichage");
        chaine_ajouter(&c, "<h2 class=\"journal\">");
        chaine_ajouter(&c, mot ? mot : "Affichage");
        chaine_ajouter(&c, "</h2><pre class=\"sortie\">");
        echapper(&c, s->affichage.d);
        chaine_ajouter(&c, "</pre>\n");
    }
    chaine_ajouter(&c, "</main></body></html>\n");
    return chaine_rendre(&c);
}

static void page_ecran(Serveur *s) {
    char *html = page_html(s, NULL);
    repondre(s, "200 OK", "text/html; charset=utf-8", html, NULL);
    free(html);
}

/* Les places d'un écran (§ 22.9) : « #p3{margin:16px 0 0 96px;width:240px} », et, sous la largeur du plus large bloc
 * libre, les éléments empilés dans l'ordre écrit : un téléphone reste utilisable. Une taille non dite garde la taille
 * naturelle de l'élément ; une taille dite s'impose aussi au contrôle qu'il contient. */
static char *feuille_des_places(const EcranWeb *e) {
    Chaine c = {0};
    int large = 0;
    for (size_t k = 0; k < e->n; k++) {
        const ElementEcran *el = &e->el[k];
        if (!el->place) continue;
        const int fin = el->gauche + (el->largeur ? el->largeur : 200);
        if (fin > large) large = fin;
        char *v = grym_formater("#p%lu{margin:%dpx 0 0 %dpx", (unsigned long)k, el->haut, el->gauche);
        chaine_ajouter(&c, v);
        free(v);
        if (el->largeur) { v = grym_formater(";width:%dpx", el->largeur); chaine_ajouter(&c, v); free(v); }
        if (el->hauteur) { v = grym_formater(";height:%dpx", el->hauteur); chaine_ajouter(&c, v); free(v); }
        chaine_ajouter(&c, "}\n");
        if (el->largeur) {
            v = grym_formater("#p%lu input,#p%lu select,#p%lu textarea,#p%lu table,#p%lu img,#p%lu button{width:100%%;"
                              "box-sizing:border-box;max-width:none}\n", (unsigned long)k, (unsigned long)k, (unsigned long)k,
                              (unsigned long)k, (unsigned long)k, (unsigned long)k);
            chaine_ajouter(&c, v);
            free(v);
        }
        if (el->largeur || el->hauteur) {   /* un bloc placé : il remplit sa boîte */
            v = grym_formater("#p%lu>.cote,#p%lu>.sous,#p%lu>.libre,#p%lu>fieldset{box-sizing:border-box;width:100%%;height:100%%}\n",
                              (unsigned long)k, (unsigned long)k, (unsigned long)k, (unsigned long)k);
            chaine_ajouter(&c, v);
            free(v);
        }
        if (el->hauteur) {
            v = grym_formater("#p%lu textarea,#p%lu table,#p%lu img,#p%lu button{height:100%%;box-sizing:border-box;"
                              "object-fit:contain}\n", (unsigned long)k, (unsigned long)k, (unsigned long)k, (unsigned long)k);
            chaine_ajouter(&c, v);
            free(v);
        }
    }
    char *v = grym_formater("@media (max-width:%dpx){.libre{display:flex;flex-direction:column;gap:12px}"
                            ".libre>.place{margin:0!important;width:auto!important;height:auto!important}}\n", large + 64);
    chaine_ajouter(&c, v);
    free(v);
    return chaine_rendre(&c);
}

static void file_ajouter(Serveur *s, Evenement ev) {
    Evenement *t = grym_allouer((s->nb_file + 1) * sizeof *t);
    if (s->nb_file) memcpy(t, s->file, s->nb_file * sizeof *t);
    t[s->nb_file++] = ev;
    free(s->file);
    s->file = t;
}

/* Vide la file : les événements qui restent visaient un écran qui a changé (ouvert, fermé, erreur). */
static void file_vider(Serveur *s) {
    for (size_t k = s->tete_file; k < s->nb_file; k++) {
        free((char *)s->file[k].texte);
        free((long *)s->file[k].choisies);
        free((unsigned char *)s->file[k].octets);
    }
    free(s->file);
    s->file = NULL;
    s->nb_file = s->tete_file = 0;
}

static long *choisies(const EcranWeb *e) {
    long *c = grym_allouer((e->n ? e->n : 1) * sizeof *c);
    memcpy(c, e->choisie, e->n * sizeof *c);
    return c;
}

/* Un envoi de l'écran : d'abord chaque zone modifiée (un changement chacune, dans l'ordre de l'écran), puis le
 * bouton, la ligne choisie ou la fermeture. Rend 1 si la machine a quelque chose à faire. */
/* Le mot tapé pour confirmer (2.65) : sans les espaces autour, les majuscules ASCII comme les minuscules. */
static int meme_mot(const char *tape, const char *attendu) {
    while (*tape == ' ' || *tape == '\t') tape++;
    size_t n = strlen(tape);
    while (n && (tape[n - 1] == ' ' || tape[n - 1] == '\t' || tape[n - 1] == '\r' || tape[n - 1] == '\n')) n--;
    if (n != strlen(attendu)) return 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char a = (unsigned char)tape[i], b = (unsigned char)attendu[i];
        if (a >= 'A' && a <= 'Z') a = (unsigned char)(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = (unsigned char)(b - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

static int evenements_de(Serveur *s, Envoi *env) {
    EcranWeb *e = ecran_dessus(s);
    for (size_t k = 0; k < e->n; k++) {   /* la ligne sélectionnée de chaque liste, d'abord */
        if (e->el[k].sorte != ELEMENT_LISTE) continue;
        char nom[24];
        snprintf(nom, sizeof nom, "s%lu", (unsigned long)k);
        Partie *ps = envoi_partie(env, nom);
        if (!ps || ps->fichier) continue;
        char *fin = NULL;
        unsigned long r = strtoul(ps->valeur, &fin, 10);
        if (fin != ps->valeur && !*fin && r < e->nb_lignes[k]) e->choisie[k] = (long)r;
    }
    for (size_t k = 0; k < e->n; k++) {
        if (e->el[k].sorte != ELEMENT_ZONE || (e->etats[k] & 3) || e->el[k].lecture_seule) continue;   /* § 22.6 */
        char nom[24];
        snprintf(nom, sizeof nom, "z%lu", (unsigned long)k);
        Partie *pv = envoi_partie(env, nom);
        const char *nouveau;
        /* le calendrier du navigateur envoie « 2026-10-19 » : la machine lit « 19.10.2026 » (§ 14.1) ; déclarée ici, car
           « nouveau » la désigne encore après le bloc qui la remplit (1er novembre 2026 ; avant : lue hors de sa portée) */
        char suisse[11];
        if (est_case(&e->el[k])) {
            snprintf(nom, sizeof nom, "z%lup", (unsigned long)k);
            if (!envoi_partie(env, nom)) continue;   /* case absente de l'envoi : rien à dire */
            nouveau = pv && !pv->fichier && strcmp(pv->valeur, "oui") == 0 ? "oui" : "non";
        } else if (e->el[k].multiple) {   /* des choix multiples : toutes les cases cochées, U+001E entre leurs clés */
            snprintf(nom, sizeof nom, "z%lup", (unsigned long)k);
            if (!envoi_partie(env, nom)) continue;
            snprintf(nom, sizeof nom, "z%lu", (unsigned long)k);
            Chaine ch = {0};
            for (size_t q = 0; q < env->n; q++)
                if (!env->p[q].fichier && strcmp(env->p[q].nom, nom) == 0 && !env->p[q].mal) {
                    if (ch.n) chaine_ajouter(&ch, "\x1e");
                    chaine_ajouter(&ch, env->p[q].valeur);
                }
            char *coches = chaine_rendre(&ch);
            if (strcmp(coches, e->valeurs[k] ? e->valeurs[k] : "") == 0) { free(coches); continue; }
            Evenement ev = { EVENEMENT_CHANGEMENT, k, 0, coches, choisies(e), e->n, NULL, 0 };
            file_ajouter(s, ev);
            continue;
        } else if (est_zone_fichier(&e->el[k])) {   /* un fichier choisi : son nom et ses octets ; aucun choisi : rien ne change */
            if (!pv || !pv->fichier || !pv->choisi) continue;
            unsigned char *o = grym_allouer(pv->taille ? pv->taille : 1);
            memcpy(o, pv->valeur, pv->taille);
            Evenement ev = { EVENEMENT_CHANGEMENT, k, 0, grym_dupliquer(pv->nom_fichier ? pv->nom_fichier : "fichier"), choisies(e), e->n,
                             o, pv->taille };
            file_ajouter(s, ev);
            continue;
        } else {
            if (!pv || pv->fichier) continue;
            if (pv->mal) {   /* octet nul ou UTF-8 invalide : jamais transmis à la machine */
                free(e->erreur);
                e->erreur = grym_formater("Texte illisible dans « %s » : réécris-le.", e->el[k].texte);
                file_vider(s);
                return 0;
            }
            nouveau = pv->valeur;
            if (e->el[k].masque && !*nouveau) continue;   /* la page ne le renvoie pas : vide, il ne change rien */
            if (e->el[k].type && strcmp(e->el[k].type, "date") == 0 && strlen(nouveau) == 10 && nouveau[4] == '-'
                && nouveau[7] == '-') {
                snprintf(suisse, sizeof suisse, "%.2s.%.2s.%.4s", nouveau + 8, nouveau + 5, nouveau);
                nouveau = suisse;
            }
        }
        if (strcmp(nouveau, e->valeurs[k] ? e->valeurs[k] : "") == 0) continue;
        Evenement ev = { EVENEMENT_CHANGEMENT, k, 0, grym_dupliquer(nouveau), choisies(e), e->n, NULL, 0 };
        file_ajouter(s, ev);
    }
    for (size_t k = 0; k < e->n; k++) {   /* le choix de langue (3.143) : « l3=de », un changement s'il change de langue */
        if (e->el[k].sorte != ELEMENT_LANGUE || (e->etats[k] & 3)) continue;
        char nom[24];
        snprintf(nom, sizeof nom, "l%lu", (unsigned long)k);
        Partie *pl = envoi_partie(env, nom);
        if (!pl || pl->fichier || pl->mal || strcmp(pl->valeur, e->el[k].texte ? e->el[k].texte : "") == 0) continue;
        Evenement ev = { EVENEMENT_CHANGEMENT, k, 0, grym_dupliquer(pl->valeur), choisies(e), e->n, NULL, 0 };
        file_ajouter(s, ev);
    }
    for (size_t k = 0; k < e->n; k++)   /* l'onglet choisi de chaque « les onglets » (§ 22.10) : retenu, sans événement */
        if (e->el[k].sorte == ELEMENT_ONGLETS) {
            char nom[32];
            snprintf(nom, sizeof nom, "o%lu", (unsigned long)k);
            Partie *po = envoi_partie(env, nom);
            char *f2 = NULL;
            if (po && !po->fichier) {
                const long i = strtol(po->valeur, &f2, 10);
                if (f2 != po->valeur && !*f2 && i >= 0 && i < 64) e->onglets[k] = (int)i;
            }
        }
    Partie *pc = envoi_partie(env, "clic"), *px = envoi_partie(env, "choix"), *pf = envoi_partie(env, "fermer");
    char *fin = NULL;
    /* une confirmation (2.65) tient jusqu'au geste suivant : Annuler, un autre bouton, une ligne, Fermer ; « Entrée » dans
       le champ du mot (le bouton invisible « valider ») la laisse ouverte */
    const size_t attendue = e->a_confirmer;
    if (pc || px || pf || envoi_partie(env, "annuler_confirmation")) { e->a_confirmer = 0; e->mot_faux = 0; }
    Partie *pm = envoi_partie(env, "minuterie");
    Partie *pd = envoi_partie(env, "defaire"), *pr = envoi_partie(env, "refaire");   /* 3.67 */
    if (pf && !pf->fichier) {
        Evenement ev = { EVENEMENT_FERMETURE, 0, 0, NULL, choisies(e), e->n, NULL, 0 };
        file_ajouter(s, ev);
    } else if (((pd && !pd->fichier) || (pr && !pr->fichier)) && !pc && !px) {   /* 3.67 : défaire, refaire le dernier geste */
        Evenement ev = { pd ? EVENEMENT_ANNULER : EVENEMENT_REFAIRE, 0, 0, NULL, choisies(e), e->n, NULL, 0 };
        file_ajouter(s, ev);
    } else if (pm && !pm->fichier && !pc && !px) {   /* l'échéance de la minuterie (3.03) ; un geste l'emporte sur elle */
        Evenement ev = { EVENEMENT_MINUTERIE, 0, 0, NULL, choisies(e), e->n, NULL, 0 };
        file_ajouter(s, ev);
    } else if (pc && !pc->fichier) {
        unsigned long k = strtoul(pc->valeur, &fin, 10);
        if (fin == pc->valeur || *fin) {   /* « clic=Enregistrer » (2.36) : un bouton par son libellé, unique dans l'écran */
            k = e->n;
            for (size_t q = 0; q < e->n && k == e->n; q++)
                /* son nom français, quelle que soit la langue affichée (3.133) */
                if (e->el[q].sorte == ELEMENT_BOUTON && element_nom(&e->el[q]) && strcmp(element_nom(&e->el[q]), pc->valeur) == 0) k = q;
            fin = (char *)"";
        }
        int confirme = 1;
        /* « … si l'écran est modifié » (2.67) : la question ne se pose qu'après une saisie pas encore écrite dans la base,
           celle d'avant (le bit ETAT_MODIFIE) ou celle que cet envoi apporte (un changement déjà dans la file) */
        const int a_demander = k < e->n && e->el[k].confirmation
                               && (!e->el[k].confirmation_si_modifie || (e->etats[k] & ETAT_MODIFIE) || s->nb_file > s->tete_file);
        if (k < e->n && e->el[k].sorte == ELEMENT_BOUTON && !(e->etats[k] & 3) && a_demander) {
            /* à confirmer (2.65) : le clic montre d'abord la question ; il ne compte que revenu de la confirmation de ce
               même bouton, avec le mot s'il en faut un (sans JavaScript : c'est le serveur qui vérifie) */
            Partie *pq = envoi_partie(env, "confirme");
            char *fq = NULL;
            const unsigned long kq = pq && !pq->fichier ? strtoul(pq->valeur, &fq, 10) : 0;
            confirme = attendue == k + 1 && pq && !pq->fichier
                       && ((fq != pq->valeur && !*fq && kq == k) || strcmp(pq->valeur, element_nom(&e->el[k])) == 0);   /* le rang, ou le libellé (2.36, 3.133) */
            if (confirme && e->el[k].confirmation_mot) {
                Partie *pm = envoi_partie(env, "mot_confirmation");
                confirme = pm && !pm->fichier && meme_mot(pm->valeur, e->el[k].confirmation_mot);
                if (!confirme) e->mot_faux = 1;
            }
            if (!confirme) e->a_confirmer = k + 1;
        }
        if (confirme && k < e->n && e->el[k].sorte == ELEMENT_BOUTON && !(e->etats[k] & 3)) {
            Evenement ev = { EVENEMENT_CLIC, (size_t)k, 0, NULL, choisies(e), e->n, NULL, 0 };
            file_ajouter(s, ev);
        }
    } else if (envoi_partie(env, "deplacer") && !envoi_partie(env, "deplacer")->fichier) {
        /* « Déplacer » (2.74) : la ligne mise de côté ; le prochain créneau la déposera ; aucun événement */
        Partie *pd = envoi_partie(env, "deplacer");
        unsigned long k = strtoul(pd->valeur, &fin, 10), r = 0;
        if (fin != pd->valeur && *fin == '.') {
            const char *d = fin + 1;
            r = strtoul(d, &fin, 10);
            if (fin != d && !*fin && k < e->n && e->el[k].agenda && r < e->nb_lignes[k]) {
                e->deplace[k] = (long)r;
                free(e->signal);   /* le message du geste d'avant ne reste pas au-dessus de celui du déplacement */
                e->signal = NULL;
            }
        }
    } else if (envoi_partie(env, "annuler_deplacement")) {
        for (size_t k = 0; k < e->n; k++) e->deplace[k] = -1;
    } else if (envoi_partie(env, "creneau") && !envoi_partie(env, "creneau")->fichier) {
        /* « k|JJ.MM.AAAA|HH:MM » : un créneau (2.75), ou le dépôt de la ligne mise de côté (2.74) */
        Partie *pk = envoi_partie(env, "creneau");
        unsigned long k = strtoul(pk->valeur, &fin, 10);
        if (fin != pk->valeur && *fin == '|' && k < e->n && e->el[k].agenda && strchr(fin + 1, '|')) {
            const long r = e->deplace[k];
            e->deplace[k] = -1;
            const int depot = r >= 0 && (size_t)r < e->nb_lignes[k];
            Evenement ev = { depot ? EVENEMENT_DEPLACEMENT : EVENEMENT_CRENEAU, (size_t)k, depot ? (size_t)r : 0,
                             grym_dupliquer(fin + 1), choisies(e), e->n, NULL, 0 };
            file_ajouter(s, ev);
        }
    } else if (px && !px->fichier) {   /* « k.r » : la ligne r de la liste k */
        unsigned long k = strtoul(px->valeur, &fin, 10), r = 0;
        int bon = fin != px->valeur && *fin == '.';
        if (bon) {
            const char *d = fin + 1;
            r = strtoul(d, &fin, 10);
            bon = fin != d && !*fin && k < e->n && e->el[k].sorte == ELEMENT_LISTE && r < e->nb_lignes[k];
        }
        if (bon) {
            e->choisie[k] = (long)r;   /* la ligne choisie le reste : « le … choisi de l'écran » */
            Evenement ev = { EVENEMENT_CHOIX, (size_t)k, (size_t)r, NULL, choisies(e), e->n, NULL, 0 };
            file_ajouter(s, ev);
        }
    }
    if (s->nb_file) { free(e->erreur); e->erreur = NULL; free(e->signal); e->signal = NULL; erreurs_vider(e); }   /* les messages tiennent jusqu'au prochain événement */
    return s->nb_file > s->tete_file;
}

/* ---------------------------------------------------------------- */
/* Traitement d'une requête                                         */
/* ---------------------------------------------------------------- */

typedef enum { SUITE, FINI_REPONDU, FINI_ANNULE, FINI_ARRET, PAGE_FINALE_SERVIE, FINI_EVENEMENT } Suite;

/* Traite une requête. q : la question en cours, ou NULL (fin du programme). */
static Suite traiter(Serveur *s, const char *donnees, size_t n, Question *q,
                     const char *erreur, const char *annulation) {
    Requete r;
    if (!lire_requete(donnees, n, &r)) {
        page_simple(s, "400 Bad Request", chrome(langue_de(s), CH_REQUETE_MAL_FORMEE));
        return SUITE;
    }
    Suite suite = SUITE;
    /* § 5, règle 3 : un nom d'hôte étranger est un détournement par le DNS */
    if (!r.hote || strcmp(r.hote, s->hote) != 0) {
        noter_refus(s, "nom d'hôte inattendu", r.hote);
        page_simple(s, "403 Forbidden", chrome(langue_de(s), CH_ACCES_REFUSE));
    } else if (strcmp(r.methode, "GET") == 0 && strncmp(r.cible, "/?jeton=", 8) == 0) {
        if (meme_jeton(r.cible + 8, strlen(r.cible + 8), s->jeton)) {
            char *c = grym_formater("Set-Cookie: %s=%s; HttpOnly; SameSite=Strict; Path=/\r\n", s->cookie, s->jeton);
            rediriger(s, c);
            free(c);
        } else {
            noter_refus(s, "jeton faux dans l'adresse", NULL);
            page_simple(s, "403 Forbidden", chrome(langue_de(s), CH_ACCES_REFUSE_ADRESSE));
        }
    } else if (!authentifie(s, &r)) {
        noter_refus(s, r.cookie ? "cookie sans le bon jeton" : "aucun cookie", r.cible);
        page_simple(s, "403 Forbidden", chrome(langue_de(s), CH_ACCES_REFUSE_ADRESSE));
    } else if (strcmp(r.methode, "GET") == 0 && strcmp(r.cible, "/style.css") == 0) {
        char *f = feuille_de_style(s, "/police");
        repondre(s, "200 OK", "text/css; charset=utf-8", f, NULL);
        free(f);
    } else if (strcmp(r.methode, "GET") == 0 && strncmp(r.cible, "/image/", 7) == 0) {
        char *e = NULL;
        long id = strtol(r.cible + 7, &e, 10);
        struct Image *im = NULL;
        for (size_t k = 0; e && *e == '\0' && e != r.cible + 7 && k < s->nb_images; k++)
            if (s->images[k].id == id) im = &s->images[k];
        if (im) repondre_octets(s, "200 OK", im->type, im->octets, im->taille, NULL);
        else page_simple(s, "404 Not Found", chrome(langue_de(s), CH_IMAGE_INCONNUE));
    } else if (strcmp(r.methode, "GET") == 0 && strcmp(r.cible, "/") == 0) {
        if (q) page_question(s, q);
        else if (s->attente_ecran && ecran_dessus(s)) page_ecran(s);
        else { page_finale(s, erreur, annulation); suite = PAGE_FINALE_SERVIE; }
    } else if (strcmp(r.methode, "GET") == 0 && strcmp(r.cible, "/grym.js") == 0) {
        repondre(s, "200 OK", "text/javascript; charset=utf-8", SCRIPT, NULL);
    } else if (strcmp(r.methode, "GET") == 0 && strcmp(r.cible, "/police") == 0 && s->police) {
        repondre_octets(s, "200 OK", type_police(s), s->police, s->taille_police, NULL);
    } else if (strcmp(r.methode, "GET") == 0 && strcmp(r.cible, "/signature") == 0 && s->signature) {
        repondre_octets(s, "200 OK", s->type_signature, s->signature, s->taille_signature, NULL);
    } else if (strcmp(r.methode, "GET") == 0 && strcmp(r.cible, "/manifeste") == 0 && s->accueil) {
        repondre_manifeste(s);   /* 3.66 */
    } else if (strcmp(r.methode, "GET") == 0 && strcmp(r.cible, "/logo") == 0 && s->logo) {
        repondre_octets(s, "200 OK", s->type_logo, s->logo, s->taille_logo, NULL);
    } else if (strcmp(r.methode, "GET") == 0 && strncmp(r.cible, "/ecran-image/", 13) == 0 && ecran_dessus(s)) {
        /* « /ecran-image/série/k » : l'image k de l'écran du dessus, s'il est bien celui de cette série (§ 22.8) */
        const EcranWeb *e = ecran_dessus(s);
        char *fin = NULL;
        const unsigned long serie = strtoul(r.cible + 13, &fin, 10);
        unsigned long k = fin && *fin == '/' ? strtoul(fin + 1, &fin, 10) : (unsigned long)-1;
        if (k < e->n && e->el[k].calculee) {   /* « /série/k/version » : la version en cours seulement */
            const unsigned long ver = fin && *fin == '/' ? strtoul(fin + 1, &fin, 10) : (unsigned long)-1;
            if (ver != e->versions[k]) k = (unsigned long)-1;
        }
        if (serie == e->serie && fin && !*fin && k < e->n
            && (e->el[k].sorte == ELEMENT_IMAGE || e->el[k].sorte == ELEMENT_TEXTE) && e->el[k].octets   /* fiche : § 15.7 */
            && !(e->etats[k] & 2))
            repondre_octets(s, "200 OK", type_image(e->el[k].format), e->el[k].octets, e->el[k].taille, NULL);
        else
            page_simple(s, "404 Not Found", chrome(langue_de(s), CH_IMAGE_INTROUVABLE));
    } else if (strcmp(r.methode, "GET") == 0 && strncmp(r.cible, "/ecran-style/", 13) == 0 && ecran_dessus(s)) {
        /* « /ecran-style/série » : les places des éléments en position libre de l'écran du dessus (§ 22.9) */
        const EcranWeb *e = ecran_dessus(s);
        char *fin = NULL;
        const unsigned long serie = strtoul(r.cible + 13, &fin, 10);
        if (serie == e->serie && fin && !*fin) {
            char *css = feuille_des_places(e);
            repondre(s, "200 OK", "text/css; charset=utf-8", css, NULL);
            free(css);
        } else
            page_simple(s, "404 Not Found", chrome(langue_de(s), CH_FEUILLE_INTROUVABLE));
    } else if (strcmp(r.methode, "POST") == 0 && strcmp(r.cible, "/evenement") == 0) {
        /* même règle que les réponses : un envoi vient de la page de l'application, et d'elle seule */
        if (!r.origine || strcmp(r.origine, s->origine) != 0) {
            noter_refus(s, r.origine ? "origine inattendue" : "aucune origine", r.origine);
            page_simple(s, "403 Forbidden", chrome(langue_de(s), CH_ACCES_REFUSE));
        } else {
            Envoi e;
            if (!lire_envoi(&r, &e)) {
                page_simple(s, "400 Bad Request", chrome(langue_de(s), CH_ENVOI_MAL_FORME));
            } else {
                Partie *pq = envoi_partie(&e, "q");
                char attendu[24];
                snprintf(attendu, sizeof attendu, "%ld", s->numero);
                if (!s->attente_ecran || !ecran_dessus(s) || !pq || pq->fichier || strcmp(pq->valeur, attendu) != 0) {
                    free(s->avis);   /* un écran d'hier, ou un autre onglet : l'événement ne vise plus rien */
                    s->avis = grym_dupliquer("Cet écran a changé depuis : voici son état actuel.");
                    rediriger(s, NULL);
                } else {
                    int agir = evenements_de(s, &e);
                    rediriger(s, NULL);
                    if (agir) suite = FINI_EVENEMENT;
                }
                envoi_liberer(&e);
            }
        }
    } else if (strcmp(r.methode, "POST") == 0 && strcmp(r.cible, "/reponse") == 0) {
        /* § 5, règle 3 : un envoi vient de la page de l'application, et d'elle seule */
        if (!r.origine || strcmp(r.origine, s->origine) != 0) {
            noter_refus(s, r.origine ? "origine inattendue" : "aucune origine", r.origine);
            page_simple(s, "403 Forbidden", chrome(langue_de(s), CH_ACCES_REFUSE));
        } else {
            Envoi e;
            if (!lire_envoi(&r, &e)) {
                page_simple(s, "400 Bad Request", chrome(langue_de(s), CH_ENVOI_MAL_FORME));
            } else {
                Partie *pq = envoi_partie(&e, "q"), *pa = envoi_partie(&e, "action");
                char attendu[24];
                snprintf(attendu, sizeof attendu, "%ld", s->numero);
                if (!q || !pq || pq->fichier || strcmp(pq->valeur, attendu) != 0) {
                    free(s->avis);   /* décision 6 : une réponse à une question close ne répond à rien */
                    s->avis = grym_dupliquer("Cette question a déjà reçu sa réponse.");
                    rediriger(s, NULL);
                } else if (pa && !pa->fichier && strcmp(pa->valeur, "annuler") == 0) {
                    rediriger(s, NULL);
                    suite = FINI_ANNULE;
                } else {
                    int tout = 1;
                    for (size_t k = 0; k < q->n && suite == SUITE; k++) {
                        if (q->acceptes[k]) continue;
                        char nom[24];
                        snprintf(nom, sizeof nom, "c%lu", (unsigned long)k);
                        Partie *pv = envoi_partie(&e, nom);
                        snprintf(nom, sizeof nom, "v%lu", (unsigned long)k);
                        Partie *pvider = envoi_partie(&e, nom);
                        Champ *ch = &q->champs[k];
                        free(q->refus[k]);
                        q->refus[k] = NULL;
                        free(q->saisi[k]);
                        q->saisi[k] = grym_dupliquer(pv && !pv->fichier && !pv->mal ? pv->valeur : "");
                        if (pv && pv->mal) {   /* octet nul ou UTF-8 invalide : jamais transmis à la machine */
                            q->refus[k] = grym_dupliquer("Texte illisible : réécris-le.");
                            tout = 0;
                            continue;
                        }
                        ch->vider = ch->videable && pvider && !pvider->fichier && strcmp(pvider->valeur, "1") == 0;
                        if (est_fichier(ch) && pv && pv->fichier && pv->choisi && !ch->vider) {
                            /* le fichier choisi passe à la machine, sans jamais toucher le disque (§ 10) */
                            ch->fichier_recu = 1;
                            ch->octets = (unsigned char *)pv->valeur;
                            ch->taille = pv->taille;
                            ch->nom_fichier = pv->nom_fichier;
                            pv->valeur = NULL;
                            pv->nom_fichier = NULL;
                        }
                        free(ch->ligne);   /* un nouvel envoi, après un refus : l'ancienne ligne fuyait */
                        ch->ligne = grym_dupliquer(ch->vider || est_fichier(ch) ? "" : q->saisi[k]);
                        char *message = NULL;
                        int res = q->valider(q->vcontexte, k, &message);
                        if (res < 0) { free(message); suite = FINI_ARRET; break; }
                        if (res > 0) { q->refus[k] = message ? message : grym_dupliquer("Réponse refusée."); tout = 0; }
                        else { free(message); q->acceptes[k] = 1; }
                    }
                    rediriger(s, NULL);
                    if (suite == SUITE && tout) suite = FINI_REPONDU;
                }
                envoi_liberer(&e);
            }
        }
    } else {
        page_simple(s, "404 Not Found", chrome(langue_de(s), CH_PAGE_INCONNUE));
    }
    requete_liberer(&r);
    return suite;
}

/* ---------------------------------------------------------------- */
/* L'interface                                                      */
/* ---------------------------------------------------------------- */

/* Les images placées avant l'octet k quittent le fil ; les autres reculent de k. */
static void retirer_images(Serveur *s, size_t k) {
    size_t w = 0;
    for (size_t r = 0; r < s->nb_images; r++) {
        if (s->images[r].position < k) {
            free(s->images[r].octets);
            free(s->images[r].description);
            free(s->images[r].html);
            continue;
        }
        s->images[r].position -= k;
        s->images[w++] = s->images[r];
    }
    s->nb_images = w;
}

/* Ajoute la sortie de la machine à l'affichage, en gardant les LIGNES_MAX dernières lignes. */
static void absorber(Serveur *s, Chaine *sortie) {
    if (sortie->n) {
        chaine_ajouter(&s->affichage, sortie->d);
        sortie->n = 0;
        sortie->d[0] = '\0';
    }
    size_t lignes = 0;
    for (size_t k = 0; k < s->affichage.n; k++) if (s->affichage.d[k] == '\n') lignes++;
    if (lignes <= LIGNES_MAX) return;
    size_t k = 0;
    for (size_t trop = lignes - LIGNES_MAX; trop && k < s->affichage.n; k++) if (s->affichage.d[k] == '\n') trop--;
    memmove(s->affichage.d, s->affichage.d + k, s->affichage.n - k + 1);
    s->affichage.n -= k;
    retirer_images(s, k);
}

static int serveur_disponible(void *contexte) { (void)contexte; return 1; }

static Issue serveur_formulaire(void *contexte, Chaine *sortie, Champ *champs, size_t n, size_t *arret,
                                Validation valider, void *vcontexte) {
    Serveur *s = contexte;
    absorber(s, sortie);
    s->numero++;
    Question q = { champs, n, grym_allouer((n ? n : 1) * sizeof(char *)), grym_allouer((n ? n : 1) * sizeof(char *)),
                   grym_allouer(n ? n : 1), valider, vcontexte };
    for (size_t k = 0; k < n; k++) { q.saisi[k] = NULL; q.refus[k] = NULL; q.acceptes[k] = 0; }
    Issue issue = ISSUE_FIN;
    for (;;) {
        size_t taille = 0;
        int interrompu = 0;
        char *d = s->t.recevoir(s->t.contexte, &taille, &interrompu);
        if (interrompu) { issue = ISSUE_INTERROMPU; break; }
        if (!d) { issue = ISSUE_FIN; break; }
        Suite suite = traiter(s, d, taille, &q, NULL, NULL);
        free(d);
        if (suite == FINI_REPONDU) { issue = ISSUE_REPONDU; break; }
        if (suite == FINI_ANNULE) { issue = ISSUE_ANNULE; break; }
        if (suite == FINI_ARRET) { issue = ISSUE_ARRET; break; }
    }
    *arret = 0;
    for (size_t k = 0; k < n; k++) {
        if (!q.acceptes[k] && *arret == 0) *arret = k;
        free(q.saisi[k]);
        free(q.refus[k]);
    }
    free(q.saisi);
    free(q.refus);
    free(q.acceptes);
    return issue;
}

/* « La base est chiffrée. » (2.37) : le mot de passe, demandé par une page ; nouveau, choisi (huit caractères au moins)
 * puis confirmé. */
typedef struct { Champ *champs; int nouveau; int premier_refuse; Langue langue; } DemandeMdp;

/* La confirmation suit le premier champ : refusé, elle l'est aussi, et les deux se retapent ensemble. */
static int valider_mdp(void *contexte, size_t k, char **message) {
    DemandeMdp *d = contexte;
    const char *l = d->champs[k].ligne ? d->champs[k].ligne : "";
    if (k == 0) d->premier_refuse = 1;
    if (k == 0 && !*l) { *message = grym_dire(d->langue, "Donne le mot de passe."); return 1; }
    if (k == 0 && d->nouveau && strlen(l) < 8) { *message = grym_dire(d->langue, "Au moins huit caractères."); return 1; }
    if (k == 0) d->premier_refuse = 0;
    if (k == 1 && d->premier_refuse) { *message = grym_dire(d->langue, "Retape-le aussi."); return 1; }
    if (k == 1 && strcmp(l, d->champs[0].ligne ? d->champs[0].ligne : "") != 0) {
        *message = grym_dire(d->langue, "Les deux saisies diffèrent.");
        return 1;
    }
    return 0;
}

char *serveur_demander_mot_de_passe(void *contexte, int nouveau) {
    Serveur *s = contexte;
    Champ ch[2];
    memset(ch, 0, sizeof ch);
    const Langue l = langue_de(s);   /* 3.153 : la langue de départ, que la machine a dite avant d'ouvrir la base */
    char *libelles[2] = { nouveau ? grym_dire(l, "Les données sont chiffrées : choisis leur mot de passe (au moins huit "
                                                 "caractères), et note-le en lieu sûr.")
                                  : grym_dire(l, "Les données sont chiffrées : leur mot de passe ?"),
                          grym_dire(l, "Le même, encore") };
    ch[0].libelle = libelles[0];
    ch[0].question = 1;
    ch[0].type = "mot de passe";
    ch[1].libelle = libelles[1];
    ch[1].question = 1;
    ch[1].type = "mot de passe";
    DemandeMdp d = { ch, nouveau, 0, l };
    Chaine vide = {0};
    size_t arret = 0;
    const Issue issue = serveur_formulaire(s, &vide, ch, nouveau ? 2 : 1, &arret, valider_mdp, &d);
    free(vide.d);
    char *r = issue == ISSUE_REPONDU && ch[0].ligne ? grym_dupliquer(ch[0].ligne) : NULL;
    for (int k = 0; k < 2; k++) {
        if (ch[k].ligne) { memset(ch[k].ligne, 0, strlen(ch[k].ligne)); free(ch[k].ligne); }
        free(libelles[k]);
    }
    return r;
}

static void serveur_effacer(void *contexte, Chaine *sortie) {
    Serveur *s = contexte;
    if (sortie->n) { sortie->n = 0; sortie->d[0] = '\0'; }   /* ce qui précède l'effacement disparaît */
    s->affichage.n = 0;
    if (s->affichage.d) s->affichage.d[0] = '\0';
    retirer_images(s, (size_t)-1);
}

static struct Image *nouveau_segment(Serveur *s) {
    if (s->nb_images == s->cap_images) {
        s->cap_images = s->cap_images ? s->cap_images * 2 : 8;
        struct Image *t = grym_allouer(s->cap_images * sizeof *t);
        if (s->nb_images) memcpy(t, s->images, s->nb_images * sizeof *t);
        free(s->images);
        s->images = t;
    }
    struct Image *im = &s->images[s->nb_images++];
    memset(im, 0, sizeof *im);
    im->position = s->affichage.n;
    im->id = ++s->prochaine_image;
    return im;
}

static const char *type_image(const char *format) {
    static const char *const SONS[][2] = { {"WAV", "audio/wav"}, {"MP3", "audio/mpeg"}, {"AAC", "audio/aac"},
                                           {"M4A", "audio/mp4"}, {"Ogg", "audio/ogg"}, {"WebM", "audio/webm"},
                                           {"FLAC", "audio/flac"} };   /* un son se joue (§ 15.7) */
    for (size_t k = 0; k < sizeof SONS / sizeof *SONS; k++) if (strcmp(format, SONS[k][0]) == 0) return SONS[k][1];
    return strcmp(format, "PNG") == 0 ? "image/png" : strcmp(format, "JPEG") == 0 ? "image/jpeg"
         : strcmp(format, "GIF") == 0 ? "image/gif" : strcmp(format, "SVG") == 0 ? "image/svg+xml" : "image/webp";
}

/* Une image dans le fil ou une fiche, ou un son : un lecteur, avec ses commandes (§ 15.7). */
static char *balise_media(long id, const char *type, const char *description) {
    Chaine c = {0};
    char *d = grym_formater(strncmp(type, "audio/", 6) == 0 ? "<audio controls preload=\"metadata\" src=\"/image/%ld\" aria-label=\""
                                                            : "<img src=\"/image/%ld\" alt=\"", id);
    chaine_ajouter(&c, d);
    free(d);
    echapper(&c, description ? description : "");
    chaine_ajouter(&c, strncmp(type, "audio/", 6) == 0 ? "\"></audio>" : "\">");
    return chaine_rendre(&c);
}

/* « Afficher la photo. » : l'image prend place dans le fil (docs/v2.md, § 10). */
static void serveur_afficher_image(void *contexte, Chaine *sortie, const unsigned char *octets, size_t taille,
                                   const char *format, const char *description) {
    Serveur *s = contexte;
    absorber(s, sortie);
    struct Image *im = nouveau_segment(s);
    im->octets = grym_allouer(taille ? taille : 1);
    if (taille) memcpy(im->octets, octets, taille);
    im->taille = taille;
    im->type = type_image(format);
    im->description = grym_dupliquer(description);
}

/* « Afficher la fiche de p. » : un tableau dans le fil, une image montrée en image (grammaire, § 20). */
static void serveur_afficher_fiche(void *contexte, Chaine *sortie, const char *titre, const LigneFiche *l, size_t n) {
    Serveur *s = contexte;
    absorber(s, sortie);
    Chaine h = {0};
    chaine_ajouter(&h, "</pre><table class=\"fiche\"><caption>");
    echapper(&h, titre);
    chaine_ajouter(&h, "</caption>");
    for (size_t k = 0; k < n; k++) {
        chaine_ajouter(&h, "<tr><th>");
        echapper(&h, l[k].libelle);
        chaine_ajouter(&h, "</th><td>");
        if (l[k].format) {
            struct Image *im = nouveau_segment(s);
            im->cachee = 1;
            im->octets = grym_allouer(l[k].taille ? l[k].taille : 1);
            if (l[k].taille) memcpy(im->octets, l[k].octets, l[k].taille);
            im->taille = l[k].taille;
            im->type = type_image(l[k].format);
            im->description = grym_dupliquer(l[k].texte);
            char *img = balise_media(im->id, im->type, l[k].texte);
            chaine_ajouter(&h, img);
            free(img);
        } else {
            valeur_de_fiche(&h, l[k].texte ? l[k].texte : "", l[k].etiquette, l[k].lien);
        }
        chaine_ajouter(&h, "</td></tr>");
    }
    chaine_ajouter(&h, "</table><pre class=\"sortie\">");
    struct Image *seg = nouveau_segment(s);
    seg->html = chaine_rendre(&h);
    seg->description = grym_dupliquer(titre);
}


/* --- Écrans (grammaire, § 22 ; docs/web.md, § 3 et § 5) --- */

static void ecran_liberer(EcranWeb *e) {
    if (!e) return;
    for (size_t k = 0; k < e->n; k++) {
        ElementEcran *el = &e->el[k];
        free((char *)el->texte);
        free((char *)el->source);
        free((char *)el->type);
        for (size_t q = 0; q < el->nb_colonnes; q++) free((char *)el->colonnes[q]);
        free((char **)el->colonnes);
        for (size_t q = 0; q < el->nb_choix; q++) free((char *)el->choix[q]);
        free((char **)el->choix);
        for (size_t q = 0; e->cellules[k] && q < e->nb_lignes[k] * el->nb_colonnes; q++) free(e->cellules[k][q]);
        free(e->cellules[k]);
        free(e->valeurs[k]);
    }
    for (size_t k = 0; k < e->n; k++) free((unsigned char *)e->el[k].octets);
    free(e->el);
    free(e->cellules);
    free(e->nb_lignes);
    free(e->choisie);
    free(e->valeurs);
    free(e->etats);
    free(e->versions);
    free(e->onglets);
    for (size_t k = 0; e->grilles && k < e->n; k++) free(e->grilles[k]);
    free(e->grilles);
    for (size_t k = 0; e->ids && k < e->n; k++) {   /* la publication (3.56) */
        for (size_t r = 0; e->entites[k] && r < e->nb_ids[k]; r++) free(e->entites[k][r]);
        free(e->entites[k]);
        free(e->ids[k]);
    }
    free(e->ids);
    free(e->entites);
    free(e->nb_ids);
    free(e->deplace);
    free(e->redessine);
    free(e->titre);
    free(e->erreur);
    free(e->signal);
    erreurs_vider(e);
    free(e);
}

static const char *const *copier_textes(const char *const *t, size_t n) {
    if (!n) return NULL;
    char **r = grym_allouer(n * sizeof *r);
    for (size_t k = 0; k < n; k++) r[k] = grym_dupliquer(t[k] ? t[k] : "");
    return (const char *const *)r;
}

static void serveur_ecran_taille_titre(void *contexte, int taille) { ((Serveur *)contexte)->taille_titre = taille; }

static void serveur_ecran_erreurs_zones(void *contexte, const size_t *els, const char *const *msgs, size_t n) {   /* § 22.6 */
    EcranWeb *e = ecran_dessus((Serveur *)contexte);
    if (!e) return;
    erreurs_vider(e);
    e->erreurs_zones = grym_allouer((e->n ? e->n : 1) * sizeof *e->erreurs_zones);
    for (size_t k = 0; k < e->n; k++) e->erreurs_zones[k] = NULL;
    for (size_t i = 0; i < n; i++) if (els[i] < e->n && !e->erreurs_zones[els[i]]) e->erreurs_zones[els[i]] = grym_dupliquer(msgs[i]);
}

static void serveur_ecran_ouvrir(void *contexte, Chaine *sortie, const char *titre, const ElementEcran *el, size_t n) {
    Serveur *s = contexte;
    absorber(s, sortie);
    file_vider(s);   /* un écran s'ouvre par-dessus : ce qui visait l'ancien ne s'exécute pas */
    s->annuler = s->refaire = -1;   /* 3.67 : la machine le dira avant l'attente, si l'écran permet d'annuler */
    EcranWeb *e = grym_allouer(sizeof *e);
    memset(e, 0, sizeof *e);
    e->taille_titre = s->taille_titre;   /* annoncée juste avant (§ 22.5) */
    s->taille_titre = 0;
    e->titre = grym_dupliquer(titre ? titre : "");
    e->n = n;
    e->serie = ++s->ouvertures;
    size_t m = n ? n : 1;
    e->el = grym_allouer(m * sizeof *e->el);
    e->cellules = grym_allouer(m * sizeof *e->cellules);
    e->nb_lignes = grym_allouer(m * sizeof *e->nb_lignes);
    e->choisie = grym_allouer(m * sizeof *e->choisie);
    e->valeurs = grym_allouer(m * sizeof *e->valeurs);
    e->etats = grym_allouer(m);
    memset(e->etats, 0, m);
    e->onglets = grym_allouer(m * sizeof *e->onglets);
    memset(e->onglets, 0, m * sizeof *e->onglets);
    e->grilles = grym_allouer(m * sizeof *e->grilles);
    memset(e->grilles, 0, m * sizeof *e->grilles);
    e->deplace = grym_allouer(m * sizeof *e->deplace);
    for (size_t k = 0; k < m; k++) e->deplace[k] = -1;
    e->versions = grym_allouer(m * sizeof *e->versions);
    memset(e->versions, 0, m * sizeof *e->versions);
    for (size_t k = 0; k < n; k++) {
        e->el[k] = el[k];
        e->el[k].texte = el[k].texte ? grym_dupliquer(el[k].texte) : NULL;
        e->el[k].source = el[k].source ? grym_dupliquer(el[k].source) : NULL;   /* 3.133 : le nom français d'un texte traduit */
        e->el[k].type = el[k].type ? grym_dupliquer(el[k].type) : NULL;
        e->el[k].colonnes = copier_textes(el[k].colonnes, el[k].nb_colonnes);
        e->el[k].choix = copier_textes(el[k].choix, el[k].nb_choix);
        if (el[k].octets) {   /* une image : copiée, la page la demande après que la machine a continué */
            unsigned char *o = grym_allouer(el[k].taille ? el[k].taille : 1);
            memcpy(o, el[k].octets, el[k].taille);
            e->el[k].octets = o;
        }
        e->cellules[k] = NULL;
        e->nb_lignes[k] = 0;
        e->choisie[k] = -1;
        e->valeurs[k] = NULL;
    }
    if (s->nb_ecrans == s->cap_ecrans) {
        s->cap_ecrans = s->cap_ecrans ? s->cap_ecrans * 2 : 4;
        EcranWeb **t = grym_allouer(s->cap_ecrans * sizeof *t);
        if (s->nb_ecrans) memcpy(t, s->ecrans, s->nb_ecrans * sizeof *t);
        free(s->ecrans);
        s->ecrans = t;
    }
    s->ecrans[s->nb_ecrans++] = e;
}

/* Le point du cercle unité à la fraction t d'un tour, partant de midi, dans le sens des aiguilles : un vecteur tourné
 * par 4096 petits pas (rotation complexe, sans sin ni cos : pas de bibliothèque mathématique à lier pour un camembert ;
 * l'erreur reste sous le millième de pixel sur un rayon de 90). */
static void point_du_tour(double t, double *x, double *y) {
    const double d = 2 * 3.14159265358979323846 / 4096;   /* le pas, en radians */
    const double cd = 1 - d * d / 2 + d * d * d * d / 24, sd = d - d * d * d / 6 + d * d * d * d * d / 120;
    double cx = 0, cy = -1;   /* midi */
    long pas = (long)(t * 4096 + 0.5);
    for (long i = 0; i < pas; i++) {
        const double nx = cx * cd - cy * sd, ny = cx * sd + cy * cd;
        cx = nx;
        cy = ny;
    }
    *x = cx;
    *y = cy;
}

/* Un nombre affiché (« 1'234.5 », « 12,5 ») en double, pour la longueur d'une barre ou l'angle d'un secteur. */
static double nombre_affiche(const char *t) {
    char b[64];
    size_t n = 0;
    for (const char *p = t; *p && n + 1 < sizeof b; p++)
        if ((*p >= '0' && *p <= '9') || *p == '-' || *p == '.') b[n++] = *p;
        else if (*p == ',') b[n++] = '.';
    b[n] = 0;
    return n ? strtod(b, NULL) : 0;
}

/* Le graphique (§ 22.11) : un SVG dans la page, barres ou secteurs ; un tableau masqué pour les lecteurs d'écran. */
static void graphique(Chaine *c, const EcranWeb *e, size_t k, Langue lg) {
    static const char *const teintes[] = {"#2f6f8f", "#c0633a", "#5a8f3c", "#8f5aa8", "#c49a2c", "#3c8f86", "#a84a6a", "#6a6a6a"};
    const size_t n = e->nb_lignes[k];
    char **x = e->cellules[k];
    if (!n) {
        chaine_ajouter(c, "<p class=\"graphique vide\">");
        chaine_ajouter(c, chrome(lg, CH_AUCUNE_DONNEE));
        chaine_ajouter(c, "</p>\n");
        return;
    }
    double max = 0, total = 0;
    for (size_t r = 0; r < n; r++) {
        const double v = nombre_affiche(x[2 * r + 1]);
        if (v > max) max = v;
        if (v > 0) total += v;
    }
    char *v;
    if (e->el[k].graphique & 2) {   /* en secteurs : un disque, une légende à droite */
        v = grym_formater("<svg class=\"graphique\" role=\"img\" aria-label=\"%s\" viewBox=\"0 0 480 %lu\" width=\"480\">", chrome(lg, CH_GRAPHIQUE),
                          (unsigned long)(n * 24 > 200 ? n * 24 + 10 : 210));
        chaine_ajouter(c, v);
        free(v);
        double fait = 0;   /* la fraction du tour déjà dessinée */
        for (size_t r = 0; r < n && total > 0; r++) {
            const double part = nombre_affiche(x[2 * r + 1]) / total;
            if (part <= 0) continue;
            double x0, y0, x1, y1;
            point_du_tour(fait, &x0, &y0);
            point_du_tour(fait + part, &x1, &y1);
            if (part >= 0.9999) v = grym_formater("<circle cx=\"100\" cy=\"100\" r=\"90\" fill=\"%s\"/>", teintes[r % 8]);
            else
                v = grym_formater("<path d=\"M100,100 L%.2f,%.2f A90,90 0 %d,1 %.2f,%.2f Z\" fill=\"%s\"/>", 100 + 90 * x0,
                                  100 + 90 * y0, part > 0.5, 100 + 90 * x1, 100 + 90 * y1, teintes[r % 8]);
            chaine_ajouter(c, v);
            free(v);
            fait += part;
        }
        for (size_t r = 0; r < n; r++) {
            v = grym_formater("<rect x=\"220\" y=\"%lu\" width=\"14\" height=\"14\" fill=\"%s\"/><text x=\"242\" y=\"%lu\">",
                              (unsigned long)(10 + r * 24), teintes[r % 8], (unsigned long)(22 + r * 24));
            chaine_ajouter(c, v);
            free(v);
            echapper(c, x[2 * r]);
            chaine_ajouter(c, " : ");
            echapper(c, x[2 * r + 1]);
            chaine_ajouter(c, "</text>");
        }
    } else {   /* en barres : le libellé à gauche, la barre, sa valeur au bout */
        v = grym_formater("<svg class=\"graphique\" role=\"img\" aria-label=\"%s\" viewBox=\"0 0 480 %lu\" width=\"480\">", chrome(lg, CH_GRAPHIQUE),
                          (unsigned long)(n * 30 + 10));
        chaine_ajouter(c, v);
        free(v);
        for (size_t r = 0; r < n; r++) {
            const double val = nombre_affiche(x[2 * r + 1]);
            const double l = max > 0 && val > 0 ? 260.0 * val / max : 0;
            v = grym_formater("<text x=\"130\" y=\"%lu\" text-anchor=\"end\">", (unsigned long)(25 + r * 30));
            chaine_ajouter(c, v);
            free(v);
            echapper(c, x[2 * r]);
            v = grym_formater("</text><rect x=\"140\" y=\"%lu\" width=\"%.1f\" height=\"20\" fill=\"%s\"/><text x=\"%.1f\" y=\"%lu\">",
                              (unsigned long)(10 + r * 30), l, teintes[0], 146 + l, (unsigned long)(25 + r * 30));
            chaine_ajouter(c, v);
            free(v);
            echapper(c, x[2 * r + 1]);
            chaine_ajouter(c, "</text>");
        }
    }
    chaine_ajouter(c, "</svg>\n<table class=\"lecteur\">");   /* ce que le dessin dit, pour qui ne le voit pas */
    for (size_t r = 0; r < n; r++) {
        chaine_ajouter(c, "<tr><th>");
        echapper(c, x[2 * r]);
        chaine_ajouter(c, "</th><td>");
        echapper(c, x[2 * r + 1]);
        chaine_ajouter(c, "</td></tr>");
    }
    chaine_ajouter(c, "</table>\n");
}

static void serveur_ecran_lignes(void *contexte, size_t element, const char *const *cellules, size_t nb_lignes) {
    Serveur *s = contexte;
    EcranWeb *e = ecran_dessus(s);
    if (!e || element >= e->n) return;
    const size_t nc = e->el[element].nb_colonnes;
    char **avant = e->cellules[element];
    const size_t nb_avant = e->nb_lignes[element];
    const long ancienne = e->choisie[element];
    e->cellules[element] = grym_allouer((nb_lignes * nc > 0 ? nb_lignes * nc : 1) * sizeof(char *));
    for (size_t q = 0; q < nb_lignes * nc; q++) e->cellules[element][q] = grym_dupliquer(cellules && cellules[q] ? cellules[q] : "");
    e->nb_lignes[element] = nb_lignes;
    /* La ligne choisie suit son contenu, pas son rang : une ligne ajoutée au-dessus ne déplace pas le choix.
     * Si elle a disparu, plus rien n'est choisi. Juste après une bascule de langue (3.143), les cellules ont changé de
     * langue : la ligne garde son rang, si la liste a autant de lignes. */
    e->choisie[element] = -1;
    if (e->redessine && e->redessine[element]) {
        e->redessine[element] = 0;
        if (nb_lignes == nb_avant && ancienne >= 0 && (size_t)ancienne < nb_lignes) e->choisie[element] = ancienne;
        for (size_t q = 0; avant && q < nb_avant * nc; q++) free(avant[q]);
        free(avant);
        return;
    }
    for (size_t r = 0; avant && nc && ancienne >= 0 && (size_t)ancienne < nb_avant && r < nb_lignes; r++) {
        size_t q = 0;
        while (q < nc && strcmp(avant[(size_t)ancienne * nc + q], e->cellules[element][r * nc + q]) == 0) q++;
        if (q == nc) { e->choisie[element] = (long)r; break; }
    }
    for (size_t q = 0; avant && q < nb_avant * nc; q++) free(avant[q]);
    free(avant);
}

static void serveur_ecran_valeurs(void *contexte, const char *const *valeurs, size_t n) {
    Serveur *s = contexte;
    EcranWeb *e = ecran_dessus(s);
    for (size_t k = 0; e && k < n && k < e->n; k++) {
        free(e->valeurs[k]);
        e->valeurs[k] = valeurs[k] ? grym_dupliquer(valeurs[k]) : NULL;
    }
}

static void serveur_ecran_etats(void *contexte, const unsigned char *etats, size_t n) {   /* § 22.6 */
    EcranWeb *e = ecran_dessus(contexte);
    for (size_t k = 0; e && k < n && k < e->n; k++) e->etats[k] = etats[k];
}

/* L'image calculée (§ 22.8) : copiée, la page la demande après que la machine a continué ; sa version change
 * quand ses octets changent. */
static void serveur_ecran_image(void *contexte, size_t k, const unsigned char *octets, size_t taille, const char *format) {
    EcranWeb *e = ecran_dessus(contexte);
    if (!e || k >= e->n) return;
    ElementEcran *el = &e->el[k];
    const int meme = (!octets && !el->octets) || (octets && el->octets && taille == el->taille && memcmp(octets, el->octets, taille) == 0);
    if (meme) return;
    free((unsigned char *)el->octets);
    el->octets = NULL;
    el->taille = 0;
    el->format = format;   /* une constante de la machine (« PNG », « JPEG »…) */
    if (octets) {
        unsigned char *o = grym_allouer(taille ? taille : 1);
        memcpy(o, octets, taille);
        el->octets = o;
        el->taille = taille;
    }
    e->versions[k]++;
}

static void serveur_ecran_erreur(void *contexte, Chaine *sortie, const char *message) {
    Serveur *s = contexte;
    absorber(s, sortie);
    file_vider(s);   /* un changement refusé : le bouton envoyé avec lui ne s'exécute pas (l'atelier fait de même) */
    EcranWeb *e = ecran_dessus(s);
    if (!e) return;
    free(e->erreur);
    e->erreur = grym_dupliquer(message ? message : "");
}

static void serveur_ecran_signaler(void *contexte, Chaine *sortie, const char *message) {   /* 2.71 */
    Serveur *s = contexte;
    absorber(s, sortie);
    EcranWeb *e = ecran_dessus(s);
    if (!e) return;
    free(e->signal);
    e->signal = grym_dupliquer(message ? message : "");
}

static void serveur_ecran_fermer(void *contexte, Chaine *sortie) {
    Serveur *s = contexte;
    absorber(s, sortie);
    file_vider(s);
    if (s->nb_ecrans) ecran_liberer(s->ecrans[--s->nb_ecrans]);   /* celui du dessous reprend (§ 22.3) */
}

static Issue serveur_ecran_attendre(void *contexte, Chaine *sortie, Evenement *ev) {
    Serveur *s = contexte;
    absorber(s, sortie);
    free(s->ev_texte);
    free(s->ev_octets);
    s->ev_octets = NULL;
    free(s->ev_choisies);
    s->ev_texte = NULL;
    s->ev_choisies = NULL;
    Issue issue = ISSUE_REPONDU;
    if (s->tete_file == s->nb_file) {   /* rien en attente : on écoute le navigateur */
        file_vider(s);
        s->numero++;
        s->attente_ecran = 1;
        for (;;) {
            size_t taille = 0;
            int interrompu = 0;
            char *d = s->t.recevoir(s->t.contexte, &taille, &interrompu);
            if (interrompu || !d) { issue = ISSUE_INTERROMPU; break; }
            Suite suite = traiter(s, d, taille, NULL, NULL, NULL);
            free(d);
            if (suite == FINI_EVENEMENT) break;
        }
        s->attente_ecran = 0;
    }
    if (issue != ISSUE_REPONDU) { file_vider(s); return issue; }
    *ev = s->file[s->tete_file++];
    s->ev_texte = (char *)ev->texte;      /* gardés jusqu'à l'attente suivante : la machine les lit entre-temps */
    s->ev_octets = (unsigned char *)ev->octets;
    s->ev_choisies = (long *)ev->choisies;
    if (s->tete_file == s->nb_file) {
        free(s->file);
        s->file = NULL;
        s->nb_file = s->tete_file = 0;
    }
    return ISSUE_REPONDU;
}

/* « Les écrans ont la couleur verte et le logo « logo.png ». » (grammaire, § 22.5) */
static void serveur_ecran_apparence(void *contexte, int couleur, const unsigned char *logo, size_t taille, const char *format) {
    Serveur *s = contexte;
    s->accent = couleur >= 0 && couleur < 5 ? couleur : 0;
    free(s->logo);
    s->logo = NULL;
    s->taille_logo = 0;
    if (logo && format) {
        s->logo = grym_allouer(taille ? taille : 1);
        if (taille) memcpy(s->logo, logo, taille);
        s->taille_logo = taille;
        s->type_logo = type_image(format);
    }
}

/* Le thème libre (§ 22.5, 2.13) : les jetons dérivés, et la police */
static void serveur_ecran_theme(void *contexte, const char *const *noms, const char *const *clair, const char *const *sombre,
                                size_t n, int clair_impose, const unsigned char *police, size_t taille_police) {
    Serveur *s = contexte;
    s->nb_theme = 0;
    for (size_t k = 0; k < n && k < TEINTE_JETONS_MAX; k++) {
        snprintf(s->theme_noms[k], sizeof s->theme_noms[k], "%s", noms[k]);
        snprintf(s->theme_clair[k], sizeof s->theme_clair[k], "%s", clair[k] ? clair[k] : "");
        snprintf(s->theme_sombre[k], sizeof s->theme_sombre[k], "%s", sombre[k] ? sombre[k] : "");
        s->nb_theme++;
    }
    s->clair_impose = clair_impose;
    free(s->police);
    s->police = NULL;
    s->taille_police = 0;
    if (police && taille_police) {
        s->police = grym_allouer(taille_police);
        memcpy(s->police, police, taille_police);
        s->taille_police = taille_police;
    }
}

/* La signature (2.16) : l'image du bandeau, en tête de chaque écran */
static void serveur_ecran_signature(void *contexte, const unsigned char *octets, size_t taille, const char *format) {
    Serveur *s = contexte;
    free(s->signature);
    s->signature = grym_allouer(taille ? taille : 1);
    if (taille) memcpy(s->signature, octets, taille);
    s->taille_signature = taille;
    s->type_signature = type_image(format);
}

/* Les clés d'une zone liée, changées depuis l'ouverture (3 novembre 2026) : copiées, le menu les montre au prochain
 * affichage. */
/* La minuterie de l'écran attendu (3.03) : la page la portera ; 0 l'arrête. */
static void serveur_ecran_minuterie(void *contexte, long ms) { ((Serveur *)contexte)->minuterie_ms = ms; }
/* L'écran attendu permet-il d'annuler, et y a-t-il de quoi (3.67) ? La page le montrera. */
static void serveur_ecran_annulation(void *contexte, int annuler, int refaire) {
    ((Serveur *)contexte)->annuler = annuler;
    ((Serveur *)contexte)->refaire = refaire;
}

/* La langue de session (3.128) : son code, pour l'attribut lang des pages. */
static void serveur_langue(void *contexte, const char *code) {
    snprintf(((Serveur *)contexte)->lang, sizeof ((Serveur *)contexte)->lang, "%s", code);
}

static void serveur_ecran_choix(void *contexte, size_t k, const char *const *choix, size_t n) {
    EcranWeb *e = ecran_dessus(contexte);
    if (!e || k >= e->n) return;
    for (size_t q = 0; q < e->el[k].nb_choix; q++) free((char *)e->el[k].choix[q]);
    free((char **)e->el[k].choix);
    e->el[k].choix = copier_textes(choix, n);
    e->el[k].nb_choix = n;
}

/* Le texte calculé (§ 22.1, 2.24) : copié, la page le montre au prochain affichage. */
static void serveur_ecran_texte(void *contexte, size_t k, const char *texte) {
    EcranWeb *e = ecran_dessus(contexte);
    if (e && k == (size_t)-1) {   /* le titre calculé (2.33) */
        free(e->titre);
        e->titre = grym_dupliquer(texte ? texte : "");
        return;
    }
    if (!e || k >= e->n) return;
    if (e->el[k].agenda) {   /* la grille d'un agenda (2.74) */
        free(e->grilles[k]);
        e->grilles[k] = grym_dupliquer(texte ? texte : "");
        return;
    }
    free((char *)e->el[k].texte);
    e->el[k].texte = grym_dupliquer(texte ? texte : "");
    free((char *)e->el[k].source);   /* 3.133 : un texte calculé n'a plus de nom français fixe */
    e->el[k].source = NULL;
}

/* La bascule de langue (3.143) : l'écran à cette profondeur prend son titre et les textes de ses éléments dans la nouvelle
 * langue ; ce qui est tapé (valeurs), la ligne choisie, l'onglet, les états, les cellules restent. Les indications, unités et
 * confirmations sont, comme à l'ouverture, celles de la machine : leurs adresses changent avec la traduction. */
static void serveur_ecran_redessiner(void *contexte, size_t profondeur, const char *titre, const ElementEcran *el, size_t n) {
    Serveur *s = contexte;
    if (profondeur >= s->nb_ecrans) return;
    EcranWeb *e = s->ecrans[s->nb_ecrans - 1 - profondeur];
    if (n != e->n) return;
    free(e->titre);
    e->titre = grym_dupliquer(titre ? titre : "");
    if (!e->redessine) e->redessine = grym_allouer(n ? n : 1);
    for (size_t k = 0; k < n; k++) {
        ElementEcran *x = &e->el[k];
        if (x->sorte != el[k].sorte) continue;
        free((char *)x->texte);
        x->texte = el[k].texte ? grym_dupliquer(el[k].texte) : NULL;
        free((char *)x->source);
        x->source = el[k].source ? grym_dupliquer(el[k].source) : NULL;
        if (x->nb_colonnes == el[k].nb_colonnes) {
            for (size_t q = 0; q < x->nb_colonnes; q++) free((char *)x->colonnes[q]);
            free((char **)x->colonnes);
            x->colonnes = copier_textes(el[k].colonnes, el[k].nb_colonnes);
        }
        for (size_t q = 0; q < x->nb_choix; q++) free((char *)x->choix[q]);
        free((char **)x->choix);
        x->choix = copier_textes(el[k].choix, el[k].nb_choix);
        x->nb_choix = el[k].nb_choix;
        x->indication = el[k].indication;
        x->unite = el[k].unite;
        x->confirmation = el[k].confirmation;
        x->confirmation_mot = el[k].confirmation_mot;
        e->redessine[k] = x->sorte == ELEMENT_LISTE;
    }
}

/* ---------------------------------------------------------------- */
/* La publication (3.56, grammaire § 24)                            */
/* ---------------------------------------------------------------- */

/* Les objets des lignes d'une liste, que machine_identifiants rend après ecran_lignes : gardés pour les liens de la page. */
void serveur_identifiants(void *contexte, size_t k, const long *ids, const char *const *entites, size_t n) {
    EcranWeb *e = ecran_dessus(contexte);
    if (!e || k >= e->n) return;
    if (!e->ids) {
        const size_t m = e->n ? e->n : 1;
        e->ids = grym_allouer(m * sizeof *e->ids);
        e->entites = grym_allouer(m * sizeof *e->entites);
        e->nb_ids = grym_allouer(m * sizeof *e->nb_ids);
        for (size_t q = 0; q < m; q++) { e->ids[q] = NULL; e->entites[q] = NULL; e->nb_ids[q] = 0; }
    }
    for (size_t r = 0; e->entites[k] && r < e->nb_ids[k]; r++) free(e->entites[k][r]);
    free(e->entites[k]);
    free(e->ids[k]);
    e->ids[k] = grym_allouer((n ? n : 1) * sizeof *e->ids[k]);
    e->entites[k] = grym_allouer((n ? n : 1) * sizeof *e->entites[k]);
    for (size_t r = 0; r < n; r++) {
        e->ids[k][r] = ids[r];
        e->entites[k][r] = grym_dupliquer(entites && entites[r] ? entites[r] : "");
    }
    e->nb_ids[k] = n;
}

/* Personne ne répond à une publication : la machine refuse déjà toute question à sa ligne ; ceci n'attend rien. */
static int publication_disponible(void *contexte) { (void)contexte; return 0; }
static Issue publication_formulaire(void *contexte, Chaine *sortie, Champ *champs, size_t n, size_t *arret, Validation v,
                                    void *vc) {
    (void)contexte; (void)sortie; (void)champs; (void)n; (void)v; (void)vc;
    *arret = 0;
    return ISSUE_FIN;
}

/* L'attente de la photographie : l'écran est tel que la machine l'a décrit (listes, textes, états, images) ; sa page fixe
 * se rend maintenant, puis la main revient sans événement (une fermeture), sans écouter personne. */
static Issue publication_attendre(void *contexte, Chaine *sortie, Evenement *ev) {
    Serveur *s = contexte;
    absorber(s, sortie);
    free(s->page_publiee);
    s->page_publiee = ecran_dessus(s) && s->publication ? page_html(s, s->publication) : NULL;
    memset(ev, 0, sizeof *ev);
    ev->sorte = EVENEMENT_FERMETURE;
    return ISSUE_REPONDU;
}

Interface serveur_interface_publication(Serveur *s, const OptionsPage *o) {
    Interface i = serveur_interface(s);
    s->publication = o;
    i.disponible = publication_disponible;
    i.formulaire = publication_formulaire;
    i.ecran_attendre = publication_attendre;
    i.ecran_minuterie = NULL;
    return i;
}

/* 3.58 : la police du thème, copiée par l'appelant ; sans adresse, la feuille ne la nomme pas (le système choisit). */
char *serveur_feuille(const Serveur *s, const OptionsPage *o) {
    char *police = s->police && o && o->adresse_fichier
                   ? o->adresse_fichier(o->contexte, "police", 0, s->police, s->taille_police, type_police(s), NULL) : NULL;
    char *f = feuille_de_style(s, police);
    free(police);
    return f;
}

char *serveur_page_publiee(Serveur *s) {
    char *p = s->page_publiee;
    s->page_publiee = NULL;
    return p;
}

Interface serveur_interface(Serveur *s) {
    Interface i = { s, serveur_disponible, serveur_formulaire, serveur_effacer, 1, serveur_afficher_image,
                    serveur_afficher_fiche, serveur_ecran_ouvrir, serveur_ecran_lignes, serveur_ecran_attendre,
                    serveur_ecran_erreur, serveur_ecran_fermer, serveur_ecran_valeurs, serveur_ecran_apparence,
                    serveur_ecran_etats, serveur_ecran_image, serveur_ecran_taille_titre, serveur_ecran_erreurs_zones, NULL, NULL,
                    serveur_ecran_theme, serveur_ecran_signature, serveur_ecran_texte, NULL, NULL, NULL, NULL, 0,
                    serveur_ecran_signaler, NULL, serveur_ecran_choix, NULL,   /* NULL : pas de courriel (§ 22.27) */
                    serveur_ecran_minuterie, NULL,   /* NULL : pas de commande dans le navigateur (§ 15.10) */
                    NULL, NULL, NULL, NULL,   /* NULL : ni segments, ni voix, ni écoute, ni MP3 dans le navigateur (3.39 à 3.43) */
                    NULL, NULL,   /* NULL : pas de relève dans le navigateur (3.65) */
                    serveur_ecran_annulation,   /* 3.67 */
                    NULL,     /* NULL : pas de presse-papiers de l'ordinateur depuis le navigateur (3.73) */
                    NULL, NULL,   /* ecran_son, duree_son : NULL (3.115) ; NULL : le navigateur ne reçoit pas les octets d'un son (atelier 1.32) */
                    serveur_langue,   /* 3.128 : l'attribut lang des pages */
                    serveur_ecran_redessiner };   /* 3.143 : la bascule de langue */
    return i;
}

void serveur_terminer(Serveur *s, Chaine *sortie, const char *erreur, const char *annulation) {
    absorber(s, sortie);
    /* Après la page finale, le navigateur demande encore sa feuille de style et ses images : on les sert
     * tant qu'il en demande (le transport réseau abandonne après ATTENTE_FIN secondes de silence). */
    for (;;) {
        size_t taille = 0;
        int interrompu = 0;
        char *d = s->t.recevoir(s->t.contexte, &taille, &interrompu);
        if (!d) return;
        Suite suite = traiter(s, d, taille, NULL, erreur, annulation);
        free(d);
        if (suite == PAGE_FINALE_SERVIE) s->fin_proche = 1;
    }
}

const char *serveur_adresse(const Serveur *s) { return s->adresse; }

void serveur_machine(Serveur *s, const Machine *m) { s->machine = m; }

Serveur *serveur_creer(int port, const char *jeton, const char *titre, Transport t) {
    Serveur *s = grym_allouer(sizeof *s);
    memset(s, 0, sizeof *s);
    s->annuler = s->refaire = -1;   /* 3.67 */
    s->port = port;
    snprintf(s->jeton, sizeof s->jeton, "%s", jeton);
    snprintf(s->cookie, sizeof s->cookie, "grym_%d", port);
    snprintf(s->hote, sizeof s->hote, "127.0.0.1:%d", port);
    snprintf(s->origine, sizeof s->origine, "http://127.0.0.1:%d", port);
    snprintf(s->adresse, sizeof s->adresse, "http://127.0.0.1:%d/?jeton=%s", port, s->jeton);
    s->titre = grym_dupliquer(titre);
    s->t = t;
    s->ecoute = s->client = PRISE_INVALIDE;
    return s;
}

void serveur_accueil(Serveur *s, const char *adresse) {
    free(s->accueil);
    s->accueil = adresse && *adresse ? grym_dupliquer(adresse) : NULL;
}

void serveur_fermer(Serveur *s) {
    if (!s) return;
    if (s->client != PRISE_INVALIDE) fermer_prise(s->client);
    if (s->ecoute != PRISE_INVALIDE) fermer_prise(s->ecoute);
#ifdef _WIN32
    if (s->reseau) WSACleanup();
#endif
    retirer_images(s, (size_t)-1);
    for (size_t k = 0; k < s->nb_echecs; k++) free(s->echecs[k]);
    free(s->echecs);
    free(s->images);
    while (s->nb_ecrans) ecran_liberer(s->ecrans[--s->nb_ecrans]);
    free(s->ecrans);
    file_vider(s);
    free(s->ev_texte);
    free(s->ev_octets);
    s->ev_octets = NULL;
    free(s->ev_choisies);
    free(s->signature);
    free(s->police);
    free(s->logo);
    free(s->titre);
    free(s->accueil);
    free(s->affichage.d);
    free(s->avis);
    free(s->page_publiee);
    free(s);
}

/* ---------------------------------------------------------------- */
/* Transport par le réseau                                          */
/* ---------------------------------------------------------------- */

/* 128 bits du générateur du système (§ 5, règle 2). */
static int jeton_aleatoire(char *hex) {
    unsigned char o[16];
#ifdef _WIN32
    if (BCryptGenRandom(NULL, o, sizeof o, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0) return 0;
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return 0;
    size_t lu = fread(o, 1, sizeof o, f);
    fclose(f);
    if (lu != sizeof o) return 0;
#endif
    for (size_t k = 0; k < sizeof o; k++) snprintf(hex + 2 * k, 3, "%02x", o[k]);
    return 1;
}

/* Attend qu'une prise soit prête, par tranches d'une seconde, pour voir passer un Ctrl+C. */
static int attendre(Prise p, int secondes, int *interrompu) {
    for (int t = 0; secondes < 0 || t < secondes; t++) {
        if (grym_interruption) { *interrompu = 1; return 0; }
        fd_set ens;
        FD_ZERO(&ens);
        FD_SET(p, &ens);
        struct timeval tv = { 1, 0 };
        int r = select((int)p + 1, &ens, NULL, NULL, &tv);
        if (r > 0) return 1;
        if (r < 0 && !grym_interruption) return 0;
    }
    return 0;
}

static void envoyer_prise(void *contexte, const char *donnees, size_t taille) {
    Serveur *s = contexte;
    if (s->client == PRISE_INVALIDE) return;
    while (taille) {
        long e = (long)send(s->client, donnees, (int)taille, 0);
        if (e <= 0) break;
        donnees += e;
        taille -= (size_t)e;
    }
    fermer_prise(s->client);
    s->client = PRISE_INVALIDE;
}

static long longueur_annoncee(const char *d, size_t fin) {
    for (size_t k = 0; k + 15 < fin; k++) {
        if ((k == 0 || d[k - 1] == '\n') && egal_sans_casse(d + k, "content-length:", 15)) {
            const char *v = d + k + 15;
            while (*v == ' ') v++;
            char *e = NULL;
            long l = strtol(v, &e, 10);
            return e == v || l < 0 ? -2 : l;
        }
    }
    return 0;
}

static char *recevoir_prise(void *contexte, size_t *taille, int *interrompu) {
    Serveur *s = contexte;
    for (;;) {
        if (!attendre(s->ecoute, s->fin_proche ? ATTENTE_FIN : -1, interrompu)) return NULL;
        s->client = accept(s->ecoute, NULL, NULL);
        if (s->client == PRISE_INVALIDE) continue;
        char *d = grym_allouer(ENTETES_MAX + 1);
        size_t n = 0, cap = ENTETES_MAX, fin = 0;
        long corps = -1;
        int valide = 0;
        for (;;) {
            if (!attendre(s->client, ATTENTE_CLIENT, interrompu)) break;
            long r = (long)recv(s->client, d + n, (int)(cap - n), 0);
            if (r <= 0) break;
            n += (size_t)r;
            d[n] = '\0';
            if (!fin) {
                char *e = strstr(d, "\r\n\r\n");
                if (e) {
                    fin = (size_t)(e - d) + 4;
                    corps = longueur_annoncee(d, fin);
                    if (corps < 0 || corps > CORPS_MAX) { corps = -3; break; }
                    if (fin + (size_t)corps > cap) {
                        cap = fin + (size_t)corps;
                        char *t = grym_allouer(cap + 1);
                        memcpy(t, d, n + 1);
                        free(d);
                        d = t;
                    }
                } else if (n == cap) {
                    corps = -4;   /* en-têtes trop longs */
                    break;
                }
            }
            if (fin && n >= fin + (size_t)corps) { valide = 1; break; }
        }
        if (*interrompu) { free(d); fermer_prise(s->client); s->client = PRISE_INVALIDE; return NULL; }
        if (valide) { *taille = fin + (size_t)corps; return d; }
        free(d);
        if (corps == -3) page_simple(s, "413 Content Too Large", chrome(langue_de(s), CH_ENVOI_TROP_VOLUMINEUX));
        else if (corps == -4) page_simple(s, "431 Request Header Fields Too Large", "En-têtes trop longs.");
        else { fermer_prise(s->client); s->client = PRISE_INVALIDE; }
    }
}

Serveur *serveur_ouvrir(int port, const char *titre, char **erreur) {
#ifdef _WIN32
    WSADATA w;
    if (WSAStartup(MAKEWORD(2, 2), &w) != 0) { *erreur = grym_dupliquer("Réseau indisponible (WSAStartup)."); return NULL; }
#endif
    char jeton[33];
    if (!jeton_aleatoire(jeton)) { *erreur = grym_dupliquer("Aucun générateur aléatoire du système : pas de jeton."); return NULL; }
    Prise p = socket(AF_INET, SOCK_STREAM, 0);
    if (p == PRISE_INVALIDE) { *erreur = grym_dupliquer("Impossible de créer une prise réseau."); return NULL; }
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(0x7F000001);   /* 127.0.0.1, jamais le réseau (§ 5, règle 1) */
    a.sin_port = htons((unsigned short)port);
    if (bind(p, (struct sockaddr *)&a, sizeof a) != 0 || listen(p, 16) != 0) {
        fermer_prise(p);
        *erreur = port ? grym_formater("Le port %d est déjà pris : choisis-en un autre avec --port.", port)
                       : grym_dupliquer("Impossible d'écouter sur 127.0.0.1.");
        return NULL;
    }
    socklen_t l = sizeof a;
    getsockname(p, (struct sockaddr *)&a, &l);
    Transport t = { NULL, recevoir_prise, envoyer_prise };
    Serveur *s = serveur_creer(ntohs(a.sin_port), jeton, titre, t);
    s->t.contexte = s;
    s->ecoute = p;
    s->reseau = 1;
    serveur_accueil(s, getenv("GRYM_ACCUEIL"));   /* 3.66 : une session de l'aiguilleur ; seul, rien */
    return s;
}
