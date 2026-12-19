/* GrymoiR : machine virtuelle à pile, v0.2
 * Spécification : docs/vm.md (révision 1.32).
 */
#include "chemins.h"
#include "vm.h"
#include "morse.h"
#include "video.h"
#include "serie.h"
#include "json.h"
#include "qr.h"
#include "coffre.h"
#include "teinte.h"
#include "vm_interne.h"
#include "base.h"
#include "lexeur.h"
#include "date.h"
#include "langues.h"
#include "chrome.h"
#include "messages.h"
#include "libelles.h"
#include "echeances.h"
#include "mime.h"
#include "decimal.h"
#include "types.h"
#include "empreinte.h"
#include "natif.h"
#include "grym_natif.h"

#include <errno.h>
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>

static char *morceau_de_zone(const char *s2, char sep);   /* plus bas, avec les bornes (§ 22.6) */

/* ---------------------------------------------------------------- */
/* Valeurs (docs/vm.md, § 2)                                        */
/* ---------------------------------------------------------------- */


/* La sorte d'un échec qui nomme une valeur (grammaire, § 18.2) : « absence » si elle est absente, sinon aucune. */
#define ABSENCE(t) ((t) == V_ABSENT ? "absence" : NULL)
#define ABSENCE_2(a, b) ((a) == V_ABSENT || (b) == V_ABSENT ? "absence" : NULL)

static const char *nom_type(TypeValeur t) {
    return t == V_NOMBRE ? "un nombre" : t == V_TEXTE ? "un texte" : t == V_BOOLEEN ? "un booléen"
         : t == V_DATE ? "une date" : t == V_HEURE ? "une heure" : t == V_ANNEE ? "une année" : t == V_FICHIER ? "un fichier" : t == V_LISTE ? "une liste"
         : t == V_ABSENT ? "absente" : t == V_LIGNE ? "une ligne de tableau" : t == V_ENSEMBLE ? "un ensemble" : t == V_TABLE ? "une table" : "un objet";
}

static Valeur valeur_copier(const Valeur *v) {
    Valeur r;
    r.type = v->type;
    r.nombre = v->type == V_NOMBRE ? dec_copier(&v->nombre) : dec_zero();
    r.texte = (v->type == V_TEXTE || v->type == V_ABSENT || v->type == V_LIGNE) && v->texte ? grym_dupliquer(v->texte) : NULL;
    r.vrai = v->vrai;
    r.objet = v->objet;
    r.jours = v->jours;
    r.fichier = v->fichier;
    if (r.fichier) r.fichier->references++;
    r.liste = v->liste;
    if (r.liste) r.liste->references++;
    return r;
}

static void valeur_liberer(Valeur *v);

static Valeur valeur_copier(const Valeur *v);

/* 3.16 : les valeurs vues d'un objet, rendues */
struct Objet;
static void oublier_vus(struct Objet *o);

static void valeur_liberer(Valeur *v) {
    dec_liberer(&v->nombre);
    free(v->texte);
    v->texte = NULL;
    if (v->fichier && --v->fichier->references == 0) {
        free(v->fichier->octets);
        free(v->fichier->nom);
        free(v->fichier);
    }
    v->fichier = NULL;
    if (v->liste && --v->liste->references == 0) {
        if (v->liste->valeurs) {   /* un ensemble : ses éléments (§ 13.9) */
            for (size_t k = 0; k < v->liste->n; k++) valeur_liberer(&v->liste->valeurs[k]);
            free(v->liste->valeurs);
        } else {
            for (size_t k = 0; k < v->liste->n; k++) free(v->liste->classes[k]);
            free(v->liste->classes);
            free(v->liste->ids);
        }
        free(v->liste);
    }
    v->liste = NULL;
}

static Valeur valeur_nombre(Decimal d) {
    Valeur v;
    v.type = V_NOMBRE;
    v.nombre = d;
    v.texte = NULL;
    v.vrai = 0;
    v.objet = NULL;
    v.jours = 0;
    v.fichier = NULL;
    v.liste = NULL;
    return v;
}

static Valeur valeur_date(long jours) {
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_DATE;
    v.jours = jours;
    return v;
}

static Valeur valeur_heure(long minutes) {   /* § 14.7 */
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_HEURE;
    v.jours = minutes;
    return v;
}

static Valeur valeur_annee(long annee) {
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_ANNEE;
    v.jours = annee;
    return v;
}

/* Nombre entier, dans [min, max] ; 0 sinon. */
static int dec_en_long_borne(const Decimal *d, long min, long max, long *r) {
    if (!dec_est_entier(d)) return 0;
    char *t = dec_canonique(d), *fin = NULL;
    errno = 0;
    long long n = strtoll(t, &fin, 10);
    int ok = errno == 0 && fin != t && (*fin == '\0' || *fin == '.') && n >= min && n <= max;
    free(t);
    if (ok) *r = (long)n;
    return ok;
}

/* Nombre entier de jours, borné à la largeur du calendrier ; 0 sinon. */
static int dec_en_jours(const Decimal *d, long *r) {
    if (!dec_est_entier(d)) return 0;
    Decimal borne = dec_depuis_canonique("3652059");
    Decimal inf = dec_negation(&borne);
    int dedans = dec_comparer(d, &borne) <= 0 && dec_comparer(d, &inf) >= 0;
    dec_liberer(&borne);
    dec_liberer(&inf);
    if (!dedans) return 0;
    long v = 0;
    for (size_t i = 0; i < d->n; i++) {
        long rang = (long)i + d->exp;
        if (rang < 0) continue;                 /* décimales nulles d'un entier (« 3,00 ») */
        long q = 1;
        for (long e = 0; e < rang; e++) q *= 10;
        v += d->ch[i] * q;
    }
    *r = d->negatif ? -v : v;
    return 1;
}

static Decimal dec_depuis_long(long v) {
    char t[32];
    snprintf(t, sizeof t, "%ld", v);
    return dec_depuis_canonique(t);
}

static Valeur valeur_booleen(int vrai) {
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_BOOLEEN;
    v.vrai = vrai != 0;
    return v;
}

/* ---------------------------------------------------------------- */
/* Machine : table globale et journal d'annulation                  */
/* ---------------------------------------------------------------- */

typedef struct {
    char *nom;
    int definie;
    Valeur valeur;
    unsigned long epoque;   /* exécution au cours de laquelle la case est entrée au journal */
} Case;

typedef struct {
    size_t c;          /* case modifiée */
    Objet *objet;      /* ou champ modifié : objet et index (objet NULL pour une case) */
    size_t index;      /* SIZE_MAX : identifiant en base de l'objet (Conserver, Supprimer) */
    long ancien_id;
    int etait_definie;
    Valeur ancienne;
} Ecriture;

typedef struct {
    char *nom;
    Bloc *bloc;
    size_t *liaison;   /* noms du bloc → cases globales */
} Formule;

/* Point de reprise d'un bloc « Essayer » (grammaire, § 18 ; docs/vm.md, § 6) : ce qu'il faut
 * rétablir si le bloc échoue. La base garde le sien sous la forme d'un SAVEPOINT. */
typedef struct {
    size_t cadre;          /* cadre qui exécute le bloc */
    size_t pile;           /* profondeur de la pile */
    size_t journal;        /* marque dans le journal */
    size_t a_ecrire;       /* écritures sur le disque déjà prévues */
    size_t cible;          /* début du bloc « En cas d'échec » */
    long ecran;            /* 2.86 : le numéro de l'écran du dessus ; ceux ouverts depuis se ferment avec l'échec */
    Valeur *locaux;        /* photographie des cases locales du cadre */
    unsigned char *definis;
    int nb_locaux;
    size_t rendus;         /* 3.158 : les portées de langue ouvertes à l'essai ; l'échec rattrapé ferme les autres */
    int texte_rendu;       /* 3.158 : et les TEXTE_RENDU ouverts */
    long ecrans;           /* 3.163 : le numéro du dernier écran ouvert à l'essai (ecrans_ouverts) */
} Essai;

/* Écriture sur le disque, différée à la fin de l'exécution (§ 15.2). */
typedef struct {
    char *chemin;      /* chemin effectif */
    char *ecrit;       /* chemin tel qu'écrit dans le programme */
    Fichier *fichier;
} Ecriture_disque;

struct Machine {
    long minuterie;   /* MINUTERIE (3.03) : l'intervalle, en secondes, pour l'ÉCRAN_ATTENDRE qui suit ; remis à 0 par lui */
    const char *sorte_fixee;   /* la sorte d'un échec, fixée par son instruction (§ 18.2) ; NULL : celle de son motif */
    char *sorte_echec;         /* la sorte du dernier échec rattrapé, pour SORTE_ÉCHEC */
    char *sorte_relancee;      /* la sorte d'un échec qui remonte (RELANCER) */
    int echec_traduit;         /* 3.148 : le motif du dernier échec (rattrapé, ou non rattrapé à la fin d'une exécution) est un
                                  message de la machine traduit (grym_est_traduit) : il voyage avec l'échec, comme sa sorte */
    int echec_ligne, echec_colonne;   /* la position d'origine du dernier échec rattrapé, pour RELANCER */
    char *echec_fichier;
    Valeur *filtres;        /* les choix filtrés des zones de l'écran qui s'ouvre (2.48), par rang de zone */
    size_t *filtres_k;
    size_t nb_filtres;
    Chaine *xml;            /* le XML en cours d'écriture (2.46), NULL hors d'un XML */
    char **xml_pile;        /* les éléments ouverts, la racine en bas */
    int *xml_enfants;       /* chacun : 1 s'il a déjà des enfants ou un contenu */
    size_t xml_n;
    int xml_balise;         /* la balise du dernier élément ouvert n'est pas encore fermée par « > » : un attribut y va */
    struct CalEcrit *cal;   /* le calendrier en cours d'écriture (3.63), NULL hors d'un calendrier */
    int envoi_ouvert;       /* les valeurs d'un envoi s'évaluent : un secret s'y lit (2.42) */
    char *dossier;          /* dossier du programme : base des chemins relatifs */
    char **natifs_noms;     /* les bibliothèques natives chargées (3.14) : leur nom, leur poignée système */
    void **natifs;
    size_t nb_natifs;
    char *dossier_ecriture; /* où s'écrit un fichier au chemin relatif, s'il diffère (une application fabriquée) */
    char *chemin_base;      /* fichier de la base des entités, NULL : en mémoire (§ 16.5) */
    char *mdp_base;         /* le mot de passe de la base chiffrée (§ 16.18), en mémoire seulement, ou NULL */
    char *(*demander_mdp)(void *contexte, int nouveau);   /* l'hôte le demande (2.37) ; NULL : pas d'hôte pour cela */
    void *contexte_mdp;
    int essais_mdp;         /* plus de 1 : un mot de passe faux se redemande, l'hôte le sachant (6 novembre 2026) */
    Chaine *essai_migration;   /* non NULL : préparer la base, dire ce qui changerait, tout annuler (A2-c) */
    int scenario;              /* grym scenarios (§ 9.7) : les écrans sont simulés, joués par les gestes préparés (3.08) */
    int publication;           /* la publication (3.56, § 24) : la base en lecture seule, ce qui varierait refusé à sa ligne */
    void (*identifiants)(void *contexte, size_t element, const long *ids, const char *const *entites, size_t n);   /* 3.56 */
    int site_politique;        /* 3.57 : ce que le site montre des champs est donné (machine_champs_du_site) */
    unsigned long aujourdhui_lus;   /* 3.58 : combien de fois le jour a été lu (« aujourd'hui »…) ; la page dit « Publié le » */
    char **site_entites, **site_champs;   /* « Le site (ne) montre (pas) le courriel du membre. » */
    unsigned char *site_montres;
    size_t nb_site;
    struct Geste *gestes;      /* les gestes préparés par « On clique sur … », dans l'ordre (3.08) */
    size_t nb_gestes, cap_gestes, geste_prochain;
    char *geste_erreur;        /* un geste impossible : l'attente s'interrompt avec ce message (3.08) */
    char **documents;          /* les titres des documents fabriqués dans un scénario, dans l'ordre (3.09) */
    size_t nb_documents;
    char *copie;               /* le dernier texte copié dans un scénario, ou NULL : « le presse-papiers » (3.75) */
    struct HoteScenario *hote; /* l'interface simulée d'un scénario, possédée */
    size_t regles_verifiees;   /* vérifications complètes de règles (docs/vm.md, § 3.3), pour les essais */
    struct EcranVM *ecran;     /* l'écran ouvert (§ 22), ou NULL */
    int fermer_ecran;          /* « Fermer l'écran. » a été demandé par l'événement en cours */
    char *signal;              /* « Signaler « … ». » (2.71) : dit à la prochaine attente d'un écran, oublié si l'événement échoue */
    long ecrans_ouverts;       /* 2.67 : le numéro du dernier écran ouvert */
    long irreversibles;        /* 3.67 : ce qui ne se défait pas (un fichier à écrire, un envoi, un courriel, une commande, un
                                  port, une sauvegarde, une restauration), compté ; un geste qui en a fait ne s'annule pas */
    long ecran_evenement;      /* 2.67 : le numéro de l'écran dont l'événement s'exécute, 0 sinon */
    int imbrique;              /* > 0 : une exécution dans l'exécution (les règles d'une fiche, § 16.14) ; elle ne
                                  touche ni à la transaction, ni aux écrans, ni aux essais, ni au ramasse-miettes */
    int absent_permis;         /* la source d'une image calculée (§ 22.8) : un champ d'un objet absent vaut absent */
    Base *base;             /* ouverte au premier besoin */
    char *signature;        /* « Signer le journal avec t. » (2.87) : l'auteur des lignes du journal, ou NULL */
    Objet *connecte;        /* « l'utilisateur connecté » (3.17), ou NULL ; une racine du ramasse-miettes */
    int base_engagee;       /* dernière exécution : une base était en jeu (message d'annulation, § 3.3) */
    int fichiers_prevus;    /* dernière exécution : des fichiers devaient être écrits */
    int style;              /* affichage des nombres : 0 suisse, 1 française, 2 sans séparateur (§ 4.1) */
    int question_posee;     /* dernière exécution : une question a validé ce qui précède (§ 17) */
    Console console;        /* l'interface par défaut, et son état (docs/vm.md, § 13) */
    Interface iface;        /* questions, formulaires, effacement : console ou autre */
    long *carte_cles;       /* carte d'identité : identifiant en base → objet en mémoire (§ 16.4) */
    Objet **carte_objets;   /* clé 0 : case vide ; clé −1 : case libérée */
    size_t carte_cap, carte_n;
    Ecriture_disque *a_ecrire;
    size_t nb_a_ecrire;
    size_t exemples, exemples_rates;   /* grym exemples (grammaire, § 9.6) */
    uint64_t hasard;                    /* état du tirage au hasard (§ 3.6) ; 0 : pas encore semé */
    Case *cases;
    size_t nb_cases, cap_cases;
    Ecriture *journal;
    size_t nb_journal, cap_journal;
    Essai *essais;          /* blocs « Essayer » en cours, du plus ancien au plus récent (§ 18) */
    size_t nb_essais, cap_essais;
    Formule *formules;
    size_t nb_formules;
    size_t *formules_index;   /* table de hachage des formules par nom : rang + 1, 0 libre (7 novembre 2026) */
    size_t cap_index;         /* une puissance de 2, au moins deux fois nb_formules */
    size_t index_pour;        /* le nb_formules pour lequel la table est faite ; (size_t)−1 : à refaire */
    unsigned long epoque;   /* numéro de l'exécution en cours */
    ClasseVM **classes;     /* la dernière déclarée l'emporte à nom égal */
    size_t nb_classes;
    Objet *tas;             /* tous les objets vivants ou non encore ramassés */
    size_t nb_objets, depuis_ramassage, seuil;
    long jour_fixe;         /* « On est le … » d'un scénario (3.21) : la date du jour, 0 : celle de l'horloge */
    long minute_fixe;       /* « On est le … à 6:00 » (3.52) : maintenant, en minutes ; −1 : celui de l'horloge */
    time_t horloge;         /* le moment du scénario, quand minute_fixe le fixe (3.52) */
    /* Les échéances jouées (3.52, grammaire § 23.6) */
    char *echeance_cle;     /* machine_executer_echeance : la clé de l'échéance jouée sur la base ; NULL sinon */
    int echeance_prise;     /* la marque « faite » a été prise dans cette exécution */
    int echeance_validee;   /* … et déjà validée à mi-chemin, avec ce qui précédait un envoi (3.64) */
    int en_echeance;        /* une occurrence se joue : « la date prévue » la dit, et personne n'est devant l'écran */
    Moment prevue;          /* l'occurrence jouée */
    const char *cle_courante;   /* sa clé */
    char **cles_scenario;   /* les échéances du programme, par rang, que le dernier geste du temps a nommées */
    size_t nb_cles_scenario;
    struct OccurrenceScenario *file;   /* les occurrences que le geste va jouer, dans l'ordre du temps */
    size_t nb_file, file_prochaine, rang_courant;
    time_t fin_horloge;     /* le moment où l'attente s'arrête */
    int attente_suivie;     /* « On voit l'échec » suit le geste : ses échecs l'attendent */
    struct EchecScenario *echecs_scenario;   /* les échecs qu'aucun « On voit l'échec » n'a encore lus */
    size_t nb_echecs_scenario;
    void (*montrer_echecs)(void *contexte, const char *texte);   /* l'hôte montre les échecs non vus (3.52) */
    void *contexte_echecs;
    /* Le dossier surveillé (3.54, grammaire § 23.8) */
    char *arrivee_cle;      /* l'échéance du dossier dont une arrivée se joue ; NULL sinon */
    char *arrivee_chemin;   /* où lire le fichier arrivé ; NULL s'il est déjà lu (« On dépose ») */
    char *arrivee_nom;      /* ce qui l'identifie : son nom, sa taille, sa date de modification (UTC) */
    long long arrivee_taille;
    char *arrivee_modifie;
    Fichier *arrivee_fichier;   /* lu au premier ARRIVE, ou par « On dépose » ; la machine en garde une référence */
    /* La relève d'une messagerie (3.65, grammaire § 25.3) */
    char *courriel_cle;     /* l'échéance dont un courriel se joue ; NULL sinon */
    long long courriel_uidvalidite, courriel_uid;   /* ce qui l'identifie dans la boîte */
    char *courriel_designation;   /* « « Rendez-vous », de a@b.ch » : ce que l'échec en dit */
    MimeCourriel *courriel; /* décodé avant de jouer */
    char *messagerie[3];    /* MESSAGERIE : le serveur, le compte et la clé de courriel lus ; NULL avant */
    /* La langue de l'application (3.128, conception 7) : jamais défaite par un échec rattrapé, ce n'est pas un état de la base */
    Langue langue_session;  /* LANGUE_FRANCAIS (0) tant que LANGUES ne s'est pas exécutée */
    /* 3.158 : la langue de ce qui se rend, que lit tout ce qui traduit ; langue_session hors d'une portée LANGUE_RENDU */
    Langue langue_rendu;
    Langue *rendus;         /* la langue de rendu d'avant chaque LANGUE_RENDU en cours, la plus récente en dernier */
    size_t nb_rendus, cap_rendus;
    int texte_rendu;        /* TEXTE_RENDU ouverts : ce qui s'écrit est du texte rendu (style et lettres de la langue de rendu) */
    int langue_a_ranger;    /* 3.143 : la langue a changé ; elle se range hors de la transaction du programme (ranger_langue) */
    void (*noter)(void *contexte, const char *texte);   /* le journal de l'hôte (machine_journal), ou NULL */
    void *contexte_noter;
    Langue langues[4];      /* LANGUES : celles que l'application parle, dans l'ordre écrit */
    int nb_langues;         /* 0 sans « L'application parle … » */
    /* Le catalogue des traductions (CATALOGUE, 3.133) : la constante copiée et coupée en place, ses entrées triées par clé */
    char *catalogue;
    struct TraductionVM *traductions;
    size_t nb_traductions;
};

/* Une entrée du catalogue : le texte français (la clé, NFC), puis sa traduction dans chaque langue (ordre de Langue), vide
 * si elle manque ; des pointeurs dans Machine.catalogue. */
typedef struct TraductionVM { const char *cle; const char *texte[4]; } TraductionVM;

/* Une occurrence qu'un geste du temps va jouer (3.52) : son échéance (rang, à partir de 1), son moment écrit, et
 * l'horloge pendant qu'elle se joue (« aujourd'hui », « maintenant »). */
typedef struct OccurrenceScenario {
    size_t rang;
    Moment occurrence;
    time_t ordre;           /* l'instant où elle se joue, pour l'ordre du temps */
    time_t horloge;
} OccurrenceScenario;

/* Un échec d'échéance dans un scénario, en attente de « On voit l'échec « … ». » (3.52). */
typedef struct EchecScenario {
    char *phrase;           /* « chaque jour à 7:00 » */
    char *motif;            /* « Division par zéro. » */
    char *texte;            /* le texte complet, celui que la console montrerait */
} EchecScenario;

#define SEUIL_RAMASSAGE 10000   /* objets créés entre deux ramassages, au minimum */

volatile sig_atomic_t grym_interruption = 0;

/* Un rang démesuré (plus de 15 chiffres), ramené à un entier que la suite manie sans débordement : un long fait
 * 32 bits sous Windows et en WebAssembly, 64 ailleurs (9 novembre 2026 ; avant, la constante y devenait négative). */
#if LONG_MAX > 2147483647L
#define RANG_ENORME 999999999999999L
#else
#define RANG_ENORME 999999999L
#endif
#define APPELS_MAX 1000   /* profondeur d'appels : au-delà, « Trop d'appels imbriqués » */

/* Tirage au hasard (grammaire, § 3.6) : xorshift64*, semé au premier tirage par l'horloge, ou par la variable
 * d'environnement GRYM_HASARD (un nombre) pour rejouer une exécution. Pas pour la cryptographie. */
static uint64_t hasard_suivant(Machine *m) {
    if (!m->hasard) {
        const char *g = getenv("GRYM_HASARD");
        uint64_t s = g && *g ? (uint64_t)strtoull(g, NULL, 10) : ((uint64_t)time(NULL) << 20) ^ (uint64_t)clock() ^ (uint64_t)(uintptr_t)m;
        s ^= 0x9E3779B97F4A7C15ULL;
        m->hasard = s ? s : 1;
    }
    m->hasard ^= m->hasard >> 12;
    m->hasard ^= m->hasard << 25;
    m->hasard ^= m->hasard >> 27;
    return m->hasard * 0x2545F4914F6CDD1DULL;
}

/* Un entier de 0 à n − 1, sans biais (rejet). */
static uint64_t hasard_jusqua(Machine *m, uint64_t n) {
    uint64_t limite = UINT64_MAX - UINT64_MAX % n, x;
    do x = hasard_suivant(m); while (x >= limite);
    return x % n;
}

size_t machine_exemples(const Machine *m, size_t *rates) {
    if (rates) *rates = m->exemples_rates;
    return m->exemples;
}

Machine *machine_creer(void) {
    Machine *m = grym_allouer(sizeof *m);
    memset(m, 0, sizeof *m);
    m->minute_fixe = -1;
    m->iface = console_interface(&m->console);
    return m;
}

/* ---------------------------------------------------------------- */
/* Carte d'identité : un objet conservé n'existe qu'une fois en mémoire */
/* ---------------------------------------------------------------- */

static size_t carte_case(long id, size_t cap) {
    unsigned long h = (unsigned long)id * 2654435761UL;
    return (size_t)(h % cap);
}

static Objet *carte_trouver(const Machine *m, long id) {
    if (!m->carte_cap || id <= 0) return NULL;
    for (size_t i = carte_case(id, m->carte_cap), q = 0; q < m->carte_cap; q++, i = (i + 1) % m->carte_cap) {
        if (m->carte_cles[i] == 0) return NULL;
        if (m->carte_cles[i] == id) return m->carte_objets[i];
    }
    return NULL;
}

static void carte_mettre(Machine *m, long id, Objet *o);

static void carte_agrandir(Machine *m) {
    long *cles = m->carte_cles;
    Objet **objets = m->carte_objets;
    size_t cap = m->carte_cap;
    m->carte_cap = cap ? cap * 2 : 64;
    m->carte_cles = grym_allouer(m->carte_cap * sizeof *m->carte_cles);
    m->carte_objets = grym_allouer(m->carte_cap * sizeof *m->carte_objets);
    memset(m->carte_cles, 0, m->carte_cap * sizeof *m->carte_cles);
    m->carte_n = 0;
    for (size_t i = 0; i < cap; i++) if (cles[i] > 0) carte_mettre(m, cles[i], objets[i]);
    free(cles);
    free(objets);
}

static void carte_mettre(Machine *m, long id, Objet *o) {
    if (id <= 0) return;
    if ((m->carte_n + 1) * 2 > m->carte_cap) carte_agrandir(m);
    size_t libre = (size_t)-1;
    for (size_t i = carte_case(id, m->carte_cap), q = 0; q < m->carte_cap; q++, i = (i + 1) % m->carte_cap) {
        if (m->carte_cles[i] == id) { m->carte_objets[i] = o; return; }
        if (m->carte_cles[i] == -1 && libre == (size_t)-1) libre = i;
        if (m->carte_cles[i] == 0) { if (libre == (size_t)-1) libre = i; break; }
    }
    m->carte_cles[libre] = id;
    m->carte_objets[libre] = o;
    m->carte_n++;
}

static void carte_retirer(Machine *m, long id, const Objet *o) {
    if (!m->carte_cap || id <= 0) return;
    for (size_t i = carte_case(id, m->carte_cap), q = 0; q < m->carte_cap; q++, i = (i + 1) % m->carte_cap) {
        if (m->carte_cles[i] == 0) return;
        if (m->carte_cles[i] == id) {
            if (m->carte_objets[i] == o) { m->carte_cles[i] = -1; m->carte_objets[i] = NULL; }
            return;
        }
    }
}

char *machine_annulation(const Machine *m, int interactif) {
    if (m->question_posee) {   /* une question a validé ce qui la précédait (§ 17) */
        if (!m->base_engagee && !m->fichiers_prevus) return NULL;
        return grym_dupliquer("Exécution annulée : rien n'a été conservé depuis la dernière question.");
    }
    const char *base = m->base_engagee ? "rien n'a été conservé dans la base" : NULL;
    const char *disque = m->fichiers_prevus ? "aucun fichier n'a été écrit" : NULL;
    if (interactif)
        return grym_formater("Saisie annulée : aucun nom n'a changé%s%s%s%s.", base ? ", " : "", base ? base : "",
                             disque ? ", " : "", disque ? disque : "");
    if (base && disque) return grym_dupliquer("Exécution annulée : rien n'a été conservé, ni dans la base ni sur le disque.");
    if (base) return grym_formater("Exécution annulée : %s.", base);
    if (disque) return grym_formater("Exécution annulée : %s.", disque);
    return NULL;
}

void machine_lecteur(Machine *m, char *(*lire)(void *contexte, Chaine *sortie, const char *question),
                     void *contexte) {
    m->console.lire = lire;
    m->console.contexte = contexte;
}

void machine_lecteur_masque(Machine *m, char *(*lire)(void *contexte, Chaine *sortie, const char *question)) {
    m->console.lire_masque = lire;
}

void machine_terminal(Machine *m, int terminal) {
    m->console.terminal = terminal;
}

void machine_interface(Machine *m, const Interface *i) {
    m->iface = i ? *i : console_interface(&m->console);
}

void machine_essai_migration(Machine *m, Chaine *rapport) { m->essai_migration = rapport; }


void machine_base(Machine *m, const char *chemin) {
    free(m->signature);
    m->signature = NULL;
    m->connecte = NULL;   /* une autre base, d'autres utilisateurs (3.17) */
    free(m->chemin_base);
    m->chemin_base = chemin ? grym_dupliquer(chemin) : NULL;
}

static void oublier_mdp(Machine *m) {
    if (m->mdp_base) { memset(m->mdp_base, 0, strlen(m->mdp_base)); free(m->mdp_base); }
    m->mdp_base = NULL;
}

void machine_mot_de_passe_base(Machine *m, const char *mdp) {
    oublier_mdp(m);
    m->mdp_base = mdp ? grym_dupliquer(mdp) : NULL;
}

void machine_demande_mot_de_passe(Machine *m, char *(*demander)(void *contexte, int nouveau), void *contexte) {
    m->demander_mdp = demander;
    m->contexte_mdp = contexte;
}

void machine_essais_mot_de_passe(Machine *m, int essais) { m->essais_mdp = essais; }

/* La base, ouverte au premier besoin ; chiffrée (« La base est chiffrée. », 2.37), avec son mot de passe : celui que
 * l'hôte a donné, sinon la variable d'environnement GRYM_MOT_DE_PASSE_BASE (les essais automatiques), sinon celui que
 * l'hôte demande (nouveau : le fichier des clés n'existe pas encore). Un mot de passe refusé est oublié. */
static Base *ouvrir_la_base_seule(Machine *m, const Module *module, char **erreur);
static char *grym_nom(const Machine *m, const char *nom);

static char *nom_pour_la_base(const void *contexte, const char *champ) { return grym_nom(contexte, champ); }

/* La base de la machine ; ses messages d'enregistrement parlent la langue de session (3.148, base_parler). */
static Base *ouvrir_la_base(Machine *m, const Module *module, char **erreur) {
    Base *b = ouvrir_la_base_seule(m, module, erreur);
    if (b) base_parler(b, &m->langue_rendu, nom_pour_la_base, m);
    return b;
}

static Langue langue_a_venir(const Machine *m, const Module *module);

/* 3.153 : la page du mot de passe d'une base chiffrée parle la langue de départ. La base s'ouvre avant que LANGUES ne
 * s'exécute : l'hôte reçoit d'avance la langue que LANGUES donnera, lue dans le module (la première déclarée, ou
 * GRYM_LANGUE parlée ; jamais la langue rangée, qui est dans la base encore fermée). Le français ne se dit pas : une
 * application qui part en français, ou sans déclaration, ne change pas d'un octet. */
static void annoncer_langue_de_depart(Machine *m, const Module *module) {
    const Langue l = langue_a_venir(m, module);
    if (l != LANGUE_FRANCAIS && l != LANGUE_AUCUNE && m->iface.langue) m->iface.langue(m->iface.contexte, langue_code(l));
}

static Base *ouvrir_la_base_seule(Machine *m, const Module *module, char **erreur) {
    if (m->publication) {   /* 3.56 : en lecture seule ; le mot de passe par la même voie qu'un lancement, jamais un nouveau */
        if (!module->base_chiffree) return base_ouvrir_lecture(m->chemin_base, NULL, erreur);
        if (!m->mdp_base && getenv("GRYM_MOT_DE_PASSE_BASE")) m->mdp_base = grym_dupliquer(getenv("GRYM_MOT_DE_PASSE_BASE"));
        if (!m->mdp_base && m->demander_mdp && m->chemin_base && base_cles_existent(m->chemin_base)) {
            annoncer_langue_de_depart(m, module);
            m->mdp_base = m->demander_mdp(m->contexte_mdp, 0);
        }
        if (!m->mdp_base) { *erreur = grym_dupliquer("Cette base est chiffrée : sans son mot de passe, rien ne s'ouvre."); return NULL; }
        Base *b = base_ouvrir_lecture(m->chemin_base, m->mdp_base, erreur);
        if (!b) oublier_mdp(m);
        return b;
    }
    if (!module->base_chiffree || !m->chemin_base) return base_ouvrir(m->chemin_base, erreur);
    /* un essai de migration ne crée ni clés ni chiffrement : une base encore en clair s'y lit telle quelle */
    if (m->essai_migration && !base_cles_existent(m->chemin_base)) return base_ouvrir(m->chemin_base, erreur);
    if (!m->mdp_base && getenv("GRYM_MOT_DE_PASSE_BASE")) m->mdp_base = grym_dupliquer(getenv("GRYM_MOT_DE_PASSE_BASE"));
    /* un mot de passe faux se redemande (6 novembre 2026), si l'hôte l'a demandé : le bit 2 de « nouveau » lui dit que le
     * précédent a été refusé ; sinon, une seule demande, comme avant */
    const int demande = !m->mdp_base && m->demander_mdp;
    const int essais = demande && m->essais_mdp > 1 ? m->essais_mdp : 1;
    unsigned char publique[32];   /* étape 3 : la clé publique de secours du projet, s'il en a une */
    const int secours = base_lire_cle_publique(m->dossier, publique);
    for (int k = 0; k < essais; k++) {
        if (demande) {
            const int nouveau = !base_cles_existent(m->chemin_base);
            annoncer_langue_de_depart(m, module);
            m->mdp_base = m->demander_mdp(m->contexte_mdp, nouveau | (k > 0 ? 2 : 0));
        }
        if (!m->mdp_base) { *erreur = grym_dupliquer("Cette base est chiffrée : sans son mot de passe, rien ne s'ouvre."); return NULL; }
        Base *b = base_ouvrir_chiffree(m->chemin_base, m->mdp_base, secours ? publique : NULL, erreur);
        if (b) return b;
        oublier_mdp(m);
        if (k + 1 < essais && *erreur && !strcmp(*erreur, "Mot de passe faux.")) { free(*erreur); *erreur = NULL; continue; }
        return NULL;
    }
    return NULL;
}

void machine_dossier(Machine *m, const char *dossier) {
    free(m->dossier);
    m->dossier = dossier && *dossier ? grym_dupliquer(dossier) : NULL;
}

void machine_transcripteur(Machine *m, char *(*transcrire)(void *, const unsigned char *, size_t, char **)) {
    m->iface.transcrire = transcrire;   /* sur l'interface en place, son contexte compris (§ 15.8) */
}

void machine_transcripteur_segments(Machine *m, char *(*segments)(void *, const unsigned char *, size_t, char **)) {
    m->iface.transcrire_segments = segments;   /* « les segments de x » (3.39) : sur l'interface en place */
}

/* Un nombre de secondes en double, pour l'interface (« Écouter x, de d à f. », 3.41) : la forme canonique, virgule en point. */
static double secondes_en_double(const Decimal *d) {
    char *t = dec_canonique(d);
    for (char *p = t; *p; p++) if (*p == ',') *p = '.';
    const double r = strtod(t, NULL);
    free(t);
    return r;
}

void machine_compresseur(Machine *m, int (*compresser)(void *, const unsigned char *, size_t, unsigned char **, size_t *, char **)) {
    m->iface.compresser = compresser;   /* « x en MP3 » (3.43) : sur l'interface en place */
}

void machine_joueur(Machine *m, void (*jouer)(void *, const unsigned char *, size_t, double, double)) {
    m->iface.jouer = jouer;   /* « Écouter x » (3.41) : sur l'interface en place */
}

void machine_separateur_voix(Machine *m, char *(*voix)(void *, const unsigned char *, size_t, long, char **)) {
    m->iface.separer_voix = voix;   /* « les voix de x » (3.40) : sur l'interface en place */
}

void machine_dossier_ecriture(Machine *m, const char *dossier) {
    free(m->dossier_ecriture);
    m->dossier_ecriture = dossier && *dossier ? grym_dupliquer(dossier) : NULL;
}


/* 3.163 : les portées de langue ouvertes quand un écran s'ouvre (« Dans la langue de x : » autour de « Ouvrir l'écran ») :
 * l'écran et ses événements sont dans la langue de session, et la portée reprend à sa fermeture. */
typedef struct {
    Langue *pile;   /* la pile des langues de rendu d'avant, possédée ; NULL sans portée */
    size_t nb;
    Langue langue;  /* la langue de rendu */
    int texte;      /* les TEXTE_RENDU ouverts */
} RendusSuspendus;

/* L'écran ouvert (grammaire, § 22). */
typedef struct EcranVM {
    char *titre;
    char *titre_source;    /* 3.133 : le titre français quand `titre` en est la traduction, NULL sinon ; possédé */
    char *nom;             /* le nom déclaré (« de saisie ») : les gestes d'un scénario le désignent (§ 9.7, 3.08) */
    int titre_calcule;  /* 2.33 : le titre vient d'une expression, relue à chaque tour (ÉCRAN_TEXTE 0xFFFF) */
    int taille_titre;   /* −1 en petit, 1 en grand, 0 celle du thème (§ 22.5) */
    size_t n;
    ElementEcran *elements;
    char **textes;         /* libellés, textes fixes, entités : possédés */
    char **textes_source;  /* 3.133 : le texte français d'un élément traduit (bouton, texte fixe, onglet, groupe, menu), NULL
                              sinon, ou le tableau NULL sans traduction ; possédés. L'élément le montre par `source` */
    char ***colonnes;      /* pour chaque liste : titres des colonnes (possédés) */
    size_t *nb_colonnes;
    size_t **champs;       /* pour chaque liste : l'index du champ de chaque colonne */
    Valeur *listes;        /* pour chaque liste : la dernière liste montrée (sinon type V_ABSENT) */
    Objet *objet;          /* l'écran est un objet : ses zones et la ligne choisie de chaque liste (§ 22.1) */
    long *champ;           /* pour chaque élément : zone → son champ ; liste → le champ « … choisi » ; sinon −1 */
    char **types;          /* zone : son type ; possédés */
    char **indications;    /* zone : son indication, ou NULL ; possédées (§ 22.6) */
    char **bornes;         /* zone : « min ␛ max », ou NULL ; possédées (§ 22.6) */
    char **unites;         /* zone : « <CHF » ou « >% », ou NULL ; possédées (§ 22.6) */
    char ***choix;         /* zone liée à une entité : les clés de ses objets ; zone à valeurs permises : leur français */
    size_t *nb_choix;
    char ***choix_montres; /* 3.138 : zone à valeurs permises, en session traduite : leurs textes affichés (autant que
                              nb_choix), ce que montre ElementEcran.choix ; NULL sinon, ou tout le tableau NULL */
    struct EcranVM *dessous;   /* l'écran qu'il recouvre (écrans empilés, § 22.3), ou NULL */
    char ***chemins;       /* liste aux colonnes choisies : le chemin de chaque colonne (« compositeur␜naissance »), sinon NULL */
    unsigned char *etats;  /* pour chaque élément : bit 1 inactif, bit 2 caché (§ 22.6) ; relus avant chaque attente */
    size_t cadre;          /* le cadre qui a ouvert l'écran : y lire une zone vide (listes, conditions) rend absent */
    Valeur *images;        /* image (§ 22.8) : le fichier lu à l'ouverture, sinon absent */
    unsigned char *calcules;   /* 1 : texte calculé (§ 22.1, 2.24), relu à chaque tour */
    const void **sons;         /* zone (son) : le fichier dernièrement donné à l'interface (ecran_son), pour ne le redonner
                                  que s'il change ; une adresse comparée, jamais lue (atelier 1.32) */
    size_t *tailles_sons;
    char **grilles;            /* la grille d'un agenda (2.74), relue à chaque tour ; NULL sinon */
    int document;          /* un document (2.25) : jamais montré par l'interface, lu une fois puis rendu en PDF */
    char ***doc_cellules;  /* document : les cellules de chaque liste, ligne après ligne (possédées) */
    size_t *doc_lignes;
    int modifie;           /* 2.67 : une zone a reçu une saisie depuis l'ouverture, ou depuis le dernier événement de cet
                              écran qui a écrit dans la base (« Enregistrer ») ; relu par « … si l'écran est modifié » */
    long numero;           /* 2.67 : un numéro propre à cet écran, pour le retrouver dans la pile sans garder son adresse */
    /* 3.67, § 22.30 : « L'écran X permet d'annuler. » */
    int annulable;
    void *geste;           /* le relevé du geste en cours (base_geste_commencer), de l'événement reçu jusqu'à l'attente suivante */
    long geste_irreversibles;   /* m->irreversibles quand le geste a commencé */
    int geste_rate;        /* l'événement du geste a été refusé (ÉCRAN_ERREUR) */
    struct GesteFait *defaire, *refaire;   /* les gestes qu'on défait, du plus ancien au plus récent ; ceux qu'on refait */
    size_t nb_defaire, nb_refaire;
    struct Eclipse *eclipses;   /* les objets que l'écran désignait et qu'un geste défait a retirés de la base */
    size_t nb_eclipses;
    struct SourcesFr *fr;  /* 3.143 : quand l'application parle plusieurs langues, par élément, le français de ce que la
                              traduction remplace, pour retraduire l'écran ouvert depuis ses sources ; NULL sinon */
    RendusSuspendus rendus;   /* 3.163 : les portées de langue ouvertes avant l'écran, reprises à sa fermeture */
} EcranVM;

/* Le français d'un élément, gardé à la lecture de l'écran (3.143) : la bascule de langue retraduit depuis lui, jamais depuis
 * une traduction. */
typedef struct SourcesFr {
    char *zone;            /* zone : son nom tel qu'écrit (« date de naissance »), d'où vient son libellé */
    char *indication;      /* zone : son indication ; bouton : sa description (tuile) */
    char *unite;           /* zone : « <CHF » ; bouton : « question ␀ mot ␀ » (une confirmation) */
    size_t taille_unite;   /* ses octets, les deux zéros d'une confirmation compris */
    char **colonnes;       /* liste aux colonnes choisies : le titre de chaque colonne, sans article */
    size_t nb_colonnes;
} SourcesFr;

/* Un champ de l'écran (« l'œuvre de l'écran ») dont l'objet a quitté la base avec le geste défait : le champ est devenu
 * absent, et retrouvera l'objet si le geste se refait. */
typedef struct Eclipse { size_t champ; long id; char *classe; } Eclipse;

static void eclipses_vider(EcranVM *e) {
    for (size_t k = 0; k < e->nb_eclipses; k++) free(e->eclipses[k].classe);
    free(e->eclipses);
    e->eclipses = NULL;
    e->nb_eclipses = 0;
}

/* Ce qu'un geste a laissé dans la base, tel que SQLite le relève (base_geste_clore). */
typedef struct GesteFait { unsigned char *octets; int taille; } GesteFait;
#define GESTES_GARDES 100   /* au-delà, le plus ancien s'oublie */

static void gestes_vider(GesteFait **t, size_t *n) {
    for (size_t k = 0; k < *n; k++) base_geste_liberer((*t)[k].octets);
    free(*t);
    *t = NULL;
    *n = 0;
}

static void gestes_empiler(GesteFait **t, size_t *n, unsigned char *octets, int taille) {
    if (*n == GESTES_GARDES) {
        base_geste_liberer((*t)[0].octets);
        memmove(*t, *t + 1, (*n - 1) * sizeof **t);
        (*n)--;
    }
    GesteFait *u = grym_allouer((*n + 1) * sizeof *u);
    if (*n) memcpy(u, *t, *n * sizeof *u);
    free(*t);
    *t = u;
    u[*n].octets = octets;
    u[*n].taille = taille;
    (*n)++;
}

static char *texte_valeur(const Machine *m, const Valeur *v);
static void xml_oublier(Machine *m);

/* ---------- Les gestes d'un scénario (§ 9.7, 3.08) ---------- */

static const unsigned char *octets_du_fichier(const Fichier *f, char **erreur);

typedef struct Geste {
    int sorte;      /* 1 écrire, 2 choisir, 3 cliquer, 4 fermer, 5 confirmer, 6 renoncer, 7 un créneau, 8 déplacer (3.12),
                       9 voir l'erreur attendue (3.19) */
    char *quand;    /* un créneau, un déplacement : « JJ.MM.AAAA|HH:MM » (3.12) */
    char *ecran;    /* le nom déclaré de l'écran */
    char *element;  /* la zone (écrire, choisir une valeur), le bouton (cliquer), ou NULL (choisir un objet, fermer) */
    Valeur v;       /* ce qu'on écrit ou choisit ; absent sinon */
    int ligne;
} Geste;

/* L'interface d'un scénario : la console pour le reste, les écrans simulés. Console en tête : ses fonctions reçoivent ce
 * contexte comme le leur. */
typedef struct HoteScenario {
    Console console;
    Machine *m;
    long choisies[64];     /* la ligne choisie de chaque liste de l'écran ouvert, gardée d'un geste à l'autre */
    char *erreur_ecran;    /* ce qu'un événement a montré comme erreur : le scénario échoue */
} HoteScenario;

static void sim_ouvrir(void *c, Chaine *s, const char *t, const ElementEcran *el, size_t n) {
    HoteScenario *h = c;
    (void)s; (void)t; (void)el; (void)n;
    for (size_t k = 0; k < 64; k++) h->choisies[k] = -1;
}
static void sim_lignes(void *c, size_t e, const char *const *cel, size_t nb) { (void)c; (void)e; (void)cel; (void)nb; }
static void sim_valeurs(void *c, const char *const *v, size_t n) { (void)c; (void)v; (void)n; }
static void sim_apparence(void *c, int coul, const unsigned char *l, size_t t, const char *f) { (void)c; (void)coul; (void)l; (void)t; (void)f; }
static void sim_etats(void *c, const unsigned char *e, size_t n) { (void)c; (void)e; (void)n; }
static void sim_image(void *c, size_t e, const unsigned char *o, size_t t, const char *f) { (void)c; (void)e; (void)o; (void)t; (void)f; }
static void sim_theme(void *c, const char *const *n, const char *const *cl, const char *const *so, size_t nb, int ci,
                      const unsigned char *p, size_t tp) { (void)c; (void)n; (void)cl; (void)so; (void)nb; (void)ci; (void)p; (void)tp; }
static void sim_signature(void *c, const unsigned char *o, size_t t, const char *f) { (void)c; (void)o; (void)t; (void)f; }
static void sim_texte(void *c, size_t e, const char *t) { (void)c; (void)e; (void)t; }
static void sim_transcrire(void *c, size_t ci, const unsigned char *o, size_t t) { (void)c; (void)ci; (void)o; (void)t; }
static void sim_choix(void *c, size_t e, const char *const *ch, size_t n) { (void)c; (void)e; (void)ch; (void)n; }
static void sim_signaler(void *c, Chaine *s, const char *message) { (void)c; chaine_ajouter(s, message); chaine_ajouter(s, "\n"); }
static void sim_erreur(void *c, Chaine *s, const char *message) {
    HoteScenario *h = c;
    (void)s;
    if (!h->erreur_ecran) h->erreur_ecran = grym_dupliquer(message);
}
static void sim_fermer(void *c, Chaine *s) {
    HoteScenario *h = c;
    (void)s;
    for (size_t k = 0; k < 64; k++) h->choisies[k] = -1;
}

static Issue sim_refuser(Machine *m, char *message) {
    free(m->geste_erreur);
    m->geste_erreur = message;
    return ISSUE_INTERROMPU;
}

/* Un geste refusé : sa ligne en tête du message. */
static Issue sim_refuser_l(Machine *m, int ligne, char *message) {
    char *x = grym_formater("Geste de la ligne %d : %s", ligne, message);
    free(message);
    return sim_refuser(m, x);
}

/* Le geste suivant, rendu en événement ; plus aucun : l'écran se ferme. Un geste impossible arrête le scénario. */
static Issue sim_attendre(void *c, Chaine *sortie, Evenement *e) {
    HoteScenario *h = c;
    Machine *m = h->m;
    static GRYM_PAR_FIL char texte[1024];   /* 3.64 : à chaque fil */
    (void)sortie;
    memset(e, 0, sizeof *e);
    e->sorte = EVENEMENT_FERMETURE;
    EcranVM *ec = m->ecran;
    e->choisies = h->choisies;
    e->nb_choisies = ec && ec->n < 64 ? ec->n : 64;
    if (h->erreur_ecran) {
        /* « On voit l'erreur « … » » juste après le geste refusé (3.19) : l'erreur attendue, qui contient ce texte, est
         * consommée et le scénario continue ; sinon, l'erreur arrête le scénario */
        const Geste *att = ec && m->geste_prochain < m->nb_gestes ? &m->gestes[m->geste_prochain] : NULL;
        if (att && att->sorte == 9 && ec->nom && strcmp(ec->nom, att->ecran) == 0) {
            m->geste_prochain++;
            if (strstr(h->erreur_ecran, att->element ? att->element : "")) {
                free(h->erreur_ecran);
                h->erreur_ecran = NULL;
                return sim_attendre(c, sortie, e);
            }
            char *x = grym_formater("Geste de la ligne %d : l'écran %s a montré « %s », pas « %s ».", att->ligne, ec->nom,
                                    h->erreur_ecran, att->element ? att->element : "");
            free(h->erreur_ecran);
            h->erreur_ecran = NULL;
            return sim_refuser(m, x);
        }
        char *x = grym_formater("L'écran %s a montré une erreur : %s", ec && ec->nom ? ec->nom : "", h->erreur_ecran);
        free(h->erreur_ecran);
        h->erreur_ecran = NULL;
        return sim_refuser(m, x);
    }
    if (!ec || m->geste_prochain >= m->nb_gestes) return ISSUE_REPONDU;   /* plus de geste : l'écran se ferme */
    const Geste *g = &m->gestes[m->geste_prochain];
    if (g->sorte == 9) {   /* une erreur attendue qui n'est pas venue (3.19) */
        m->geste_prochain++;
        return sim_refuser(m, grym_formater("Geste de la ligne %d : l'écran %s n'a montré aucune erreur ; « %s » était attendue.",
                                            g->ligne, ec->nom ? ec->nom : g->ecran, g->element ? g->element : ""));
    }
    if (g->sorte == 5 || g->sorte == 6) {   /* une réponse sans question (3.09) */
        m->geste_prochain++;
        return sim_refuser(m, grym_formater("Geste de la ligne %d : « On %s » ne répond à aucune question : il suit le clic d'un "
                                            "bouton « à confirmer par … ».", g->ligne, g->sorte == 5 ? "confirme" : "renonce"));
    }
    if (!ec->nom || strcmp(ec->nom, g->ecran) != 0)
        return sim_refuser(m, grym_formater("Le geste de la ligne %d attendait l'écran %s ; c'est l'écran %s qui est ouvert.",
                                            g->ligne, g->ecran, ec->nom ? ec->nom : ""));
    m->geste_prochain++;
    if (g->sorte == 4) return ISSUE_REPONDU;   /* fermer */
    if (g->sorte == 16 || g->sorte == 17) {   /* « On annule dans l'écran E. », « On refait dans l'écran E. » (3.67) */
        e->sorte = g->sorte == 16 ? EVENEMENT_ANNULER : EVENEMENT_REFAIRE;
        return ISSUE_REPONDU;
    }
    size_t k = 0;
    if (g->sorte == 22) {   /* « On choisit l'allemand dans le choix de langue de l'écran E. » (3.143) : le nom de la langue */
        while (k < ec->n && ec->elements[k].sorte != ELEMENT_LANGUE) k++;
        if (k == ec->n) return sim_refuser_l(m, g->ligne, grym_formater("L'écran %s n'a pas de choix de langue.", ec->nom));
        if (ec->etats[k] & 3)
            return sim_refuser_l(m, g->ligne, grym_formater("Le choix de langue est %s dans l'écran %s : le geste ne peut pas se faire.",
                                                            ec->etats[k] & 2 ? "caché" : "inactif", ec->nom));
        snprintf(texte, sizeof texte, "%s", g->element ? g->element : "");
        e->sorte = EVENEMENT_CHANGEMENT;
        e->element = k;
        e->texte = texte;
        return ISSUE_REPONDU;
    }
    if (g->sorte == 3) {   /* cliquer sur « B » */
        /* le nom français du bouton, quelle que soit la langue affichée (3.133) */
        while (k < ec->n && !(ec->elements[k].sorte == ELEMENT_BOUTON && strcmp(element_nom(&ec->elements[k]), g->element) == 0)) k++;
        if (k == ec->n) return sim_refuser_l(m, g->ligne, grym_formater("« %s » n'est pas un bouton de l'écran %s.", g->element, ec->nom));
        if (ec->etats[k] & 3)
            return sim_refuser_l(m, g->ligne, grym_formater("« %s » est %s dans l'écran %s : le geste ne peut pas se faire.", g->element,
                                                ec->etats[k] & 2 ? "caché" : "inactif", ec->nom));
        const ElementEcran *b = &ec->elements[k];
        if (b->confirmation && (!b->confirmation_si_modifie || ec->modifie)) {   /* la question : le geste suivant y répond (3.09) */
            const Geste *rep = m->geste_prochain < m->nb_gestes ? &m->gestes[m->geste_prochain] : NULL;
            if (!rep || (rep->sorte != 5 && rep->sorte != 6))
                return sim_refuser_l(m, g->ligne, grym_formater("« %s » demande une confirmation (« %s ») : écris « On confirme. » ou "
                                                                 "« On renonce. » juste après le clic.", g->element, b->confirmation));
            m->geste_prochain++;
            if (rep->sorte == 6) return sim_attendre(c, sortie, e);   /* on renonce : rien ne se passe, le geste suivant */
        }
        e->sorte = EVENEMENT_CLIC;
        e->element = k;
        return ISSUE_REPONDU;
    }
    if (g->sorte == 18 || g->sorte == 19 || g->sorte == 20 || g->sorte == 21) {   /* la ligne de temps (3.69) : un objet déplacé, ou retaillé ; fondu (3.124) ; une image clé (3.151) */
        for (k = 0; k < ec->n; k++) {
            if (ec->elements[k].sorte != ELEMENT_LISTE || !ec->elements[k].ligne_de_temps) continue;
            if (ec->etats[k] & 3)
                return sim_refuser_l(m, g->ligne, grym_formater("La ligne de temps est %s dans l'écran %s.", ec->etats[k] & 2 ? "cachée" : "inactive", ec->nom));
            snprintf(texte, sizeof texte, "%s", g->quand ? g->quand : "");
            e->texte = texte;
            e->element = k;
            if (g->sorte == 20 && !(ec->elements[k].ligne_de_temps & 8))
                return sim_refuser_l(m, g->ligne, grym_formater("La ligne de temps de l'écran %s n'a pas de fondus : « …, en ligne de "
                                                                 "temps, les fondus par … et … ».", ec->nom));
            if (g->sorte == 21 && !(ec->elements[k].ligne_de_temps & 64))
                return sim_refuser_l(m, g->ligne, grym_formater("La ligne de temps de l'écran %s n'a pas d'images clés : « …, en ligne "
                                                                 "de temps, les images clés par … ».", ec->nom));
            if (g->v.type != V_OBJET || !g->v.objet->id || ec->listes[k].type != V_LISTE)
                return sim_refuser_l(m, g->ligne, grym_dupliquer(g->sorte == 20 ? "On fond un objet conservé que la ligne de temps montre."
                                                               : g->sorte == 21 ? "On déplace une image clé d'un objet conservé que la ligne de temps montre."
                                                                               : "On déplace ou on retaille un objet conservé que la ligne de temps montre."));
            const Liste *l = ec->listes[k].liste;
            for (size_t r = 0; r < l->n; r++)
                if (l->ids[r] == g->v.objet->id && strcmp(l->classes[r], g->v.objet->classe->nom) == 0) {
                    e->sorte = g->sorte == 18 ? EVENEMENT_DEPLACEMENT : g->sorte == 19 ? EVENEMENT_RETAILLE
                             : g->sorte == 20 ? EVENEMENT_FONDU : EVENEMENT_CLE;
                    e->ligne = r;
                    return ISSUE_REPONDU;
                }
            char *n = texte_valeur(m, &g->v);
            Issue i = sim_refuser_l(m, g->ligne, grym_formater("« %s » n'est pas sur la ligne de temps de l'écran %s.", n, ec->nom));
            free(n);
            return i;
        }
        return sim_refuser_l(m, g->ligne, grym_formater("L'écran %s n'a pas de ligne de temps.", ec->nom));
    }
    if (g->sorte == 7 || g->sorte == 8) {   /* l'agenda (3.12) : un créneau, ou un objet déplacé */
        for (k = 0; k < ec->n; k++) {
            if (ec->elements[k].sorte != ELEMENT_LISTE || !ec->elements[k].agenda) continue;
            if (ec->etats[k] & 3)
                return sim_refuser_l(m, g->ligne, grym_formater("L'agenda est %s dans l'écran %s.", ec->etats[k] & 2 ? "caché" : "inactif", ec->nom));
            snprintf(texte, sizeof texte, "%s", g->quand ? g->quand : "");
            e->texte = texte;
            e->element = k;
            if (g->sorte == 7) { e->sorte = EVENEMENT_CRENEAU; return ISSUE_REPONDU; }
            if (g->v.type != V_OBJET || !g->v.objet->id || ec->listes[k].type != V_LISTE)
                return sim_refuser_l(m, g->ligne, grym_dupliquer("On déplace un objet conservé que l'agenda montre."));
            const Liste *l = ec->listes[k].liste;
            for (size_t r = 0; r < l->n; r++)
                if (l->ids[r] == g->v.objet->id && strcmp(l->classes[r], g->v.objet->classe->nom) == 0) {
                    e->sorte = EVENEMENT_DEPLACEMENT;
                    e->ligne = r;
                    return ISSUE_REPONDU;
                }
            char *n = texte_valeur(m, &g->v);
            Issue i = sim_refuser_l(m, g->ligne, grym_formater("« %s » n'est pas dans l'agenda de l'écran %s.", n, ec->nom));
            free(n);
            return i;
        }
        return sim_refuser_l(m, g->ligne, grym_formater("L'écran %s n'a pas d'agenda.", ec->nom));
    }
    if (g->sorte == 2 && !g->element) {   /* choisir un objet : la liste qui le montre */
        if (g->v.type != V_OBJET || !g->v.objet->id)
            return sim_refuser_l(m, g->ligne, grym_formater("Ligne %d : on choisit dans une liste un objet conservé ; ailleurs, nomme la zone "
                                                "(« dans le pays de l'écran … »).", g->ligne));
        for (k = 0; k < ec->n; k++) {
            if (ec->elements[k].sorte != ELEMENT_LISTE || ec->listes[k].type != V_LISTE) continue;
            if (ec->elements[k].apercu) continue;   /* 2.31 : un aperçu montre les plans, on n'y choisit rien (3.82 : il peut venir avant la liste) */
            const Liste *l = ec->listes[k].liste;
            for (size_t r = 0; r < l->n; r++)
                if (l->ids[r] == g->v.objet->id && strcmp(l->classes[r], g->v.objet->classe->nom) == 0) {
                    if (ec->etats[k] & 3)
                        return sim_refuser_l(m, g->ligne, grym_formater("La liste qui montre cet objet est %s dans l'écran %s.",
                                                            ec->etats[k] & 2 ? "cachée" : "inactive", ec->nom));
                    if (k < 64) h->choisies[k] = (long)r;
                    e->sorte = EVENEMENT_CHOIX;
                    e->element = k;
                    e->ligne = r;
                    return ISSUE_REPONDU;
                }
        }
        char *n = texte_valeur(m, &g->v);
        Issue i = sim_refuser_l(m, g->ligne, grym_formater("« %s » n'est dans aucune liste de l'écran %s.", n, ec->nom));
        free(n);
        return i;
    }
    /* écrire, ou choisir une valeur : la zone de ce nom */
    while (k < ec->n && !(ec->elements[k].sorte == ELEMENT_ZONE && ec->champ[k] >= 0 && ec->objet
                          && strcmp(ec->objet->classe->champs[ec->champ[k]], g->element) == 0)) k++;
    if (k == ec->n) return sim_refuser_l(m, g->ligne, grym_formater("« %s » n'est pas une zone de l'écran %s.", g->element, ec->nom));
    if ((ec->etats[k] & 3) || ec->elements[k].lecture_seule)
        return sim_refuser_l(m, g->ligne, grym_formater("La zone « %s » est %s dans l'écran %s : le geste ne peut pas se faire.", g->element,
                                            ec->etats[k] & 2 ? "cachée" : ec->etats[k] & 1 ? "inactive" : "en lecture seule", ec->nom));
    char *t = g->v.type == V_TEXTE ? grym_dupliquer(g->v.texte ? g->v.texte : "") : texte_valeur(m, &g->v);
    if (g->sorte == 2 && ec->elements[k].nb_choix) {
        /* 3.138 : le choix se vise par son français (ec->choix), quelle que soit la langue du menu montré */
        const char *const *choix = ec->choix[k] ? (const char *const *)ec->choix[k] : ec->elements[k].choix;
        size_t q = 0;
        while (q < ec->elements[k].nb_choix && strcmp(choix[q], t) != 0) q++;
        if (q == ec->elements[k].nb_choix) {
            Issue i = sim_refuser_l(m, g->ligne, grym_formater("« %s » n'est pas un choix de la zone « %s » de l'écran %s.", t, g->element, ec->nom));
            free(t);
            return i;
        }
    }
    snprintf(texte, sizeof texte, "%s", t);
    free(t);
    e->sorte = EVENEMENT_CHANGEMENT;
    e->element = k;
    e->texte = texte;
    if (g->v.type == V_FICHIER) {   /* « On choisit le fichier « a.wav » dans … » (3.115) : une zone de fichier, d'image, de son */
        char *err = NULL;
        if (!octets_du_fichier(g->v.fichier, &err)) return sim_refuser_l(m, g->ligne, err);
        snprintf(texte, sizeof texte, "%s", g->v.fichier->nom ? g->v.fichier->nom : "");
        e->octets = g->v.fichier->octets;
        e->taille = g->v.fichier->taille;
    }
    return ISSUE_REPONDU;
}

/* Un document, dans un scénario (3.09) : fabriqué de sa page HTML, sans PDF réel ; montré, il ne s'ouvre nulle part. */
static unsigned char *sim_rendre_pdf(void *c, const char *html, size_t *taille, char **erreur) {
    (void)c; (void)erreur;
    *taille = strlen(html);
    unsigned char *o = grym_allouer(*taille + 1);
    memcpy(o, html, *taille + 1);
    return o;
}
static void sim_montrer_document(void *c, const unsigned char *o, size_t t, const char *nom) { (void)c; (void)o; (void)t; (void)nom; }
static void sim_ouvrir_adresse(void *c, const char *adresse) { (void)c; (void)adresse; }
static void sim_copier(void *c, const char *texte) { (void)c; (void)texte; }   /* 3.73 : un scénario copie sans rien toucher */

/* Dans un scénario, personne ne répond au clavier : une saisie y est refusée au lieu d'attendre. */
static Issue sim_formulaire(void *c, Chaine *s, Champ *ch, size_t n, size_t *arret, Validation v, void *vc) {
    (void)c; (void)s; (void)ch; (void)n; (void)v; (void)vc;
    *arret = 0;
    return ISSUE_FIN;
}

void machine_mode_publication(Machine *m, int actif) { m->publication = actif != 0; }

void machine_champs_du_site(Machine *m, const char *const *entites, const char *const *champs, const unsigned char *montres,
                            size_t n) {
    for (size_t k = 0; k < m->nb_site; k++) { free(m->site_entites[k]); free(m->site_champs[k]); }
    free(m->site_entites);
    free(m->site_champs);
    free(m->site_montres);
    m->site_entites = grym_allouer((n ? n : 1) * sizeof *m->site_entites);
    m->site_champs = grym_allouer((n ? n : 1) * sizeof *m->site_champs);
    m->site_montres = grym_allouer(n ? n : 1);
    for (size_t k = 0; k < n; k++) {
        m->site_entites[k] = grym_dupliquer(entites[k]);
        m->site_champs[k] = grym_dupliquer(champs[k]);
        m->site_montres[k] = montres[k] != 0;
    }
    m->nb_site = n;
    m->site_politique = 1;
}

void machine_jour_fixe(Machine *m, long jour) { m->jour_fixe = jour; }

unsigned long machine_aujourdhui_lus(const Machine *m) { return m->aujourdhui_lus; }

void machine_identifiants(Machine *m, void (*identifiants)(void *, size_t, const long *, const char *const *, size_t)) {
    m->identifiants = identifiants;
}

void machine_mode_scenario(Machine *m, int actif) {
    m->scenario = actif;
    if (!actif || m->hote) return;
    m->hote = grym_allouer(sizeof *m->hote);
    memset(m->hote, 0, sizeof *m->hote);
    m->hote->m = m;
    Interface i = console_interface(&m->hote->console);
    i.formulaire = sim_formulaire;
    i.ecran_ouvrir = sim_ouvrir;
    i.ecran_lignes = sim_lignes;
    i.ecran_attendre = sim_attendre;
    i.ecran_erreur = sim_erreur;
    i.ecran_fermer = sim_fermer;
    i.ecran_valeurs = sim_valeurs;
    i.ecran_apparence = sim_apparence;
    i.ecran_etats = sim_etats;
    i.ecran_image = sim_image;
    i.ecran_theme = sim_theme;
    i.ecran_signature = sim_signature;
    i.ecran_texte = sim_texte;
    i.ecran_transcrire = sim_transcrire;
    i.ecran_choix = sim_choix;
    i.ecran_signaler = sim_signaler;
    i.rendre_pdf = sim_rendre_pdf;
    i.montrer_document = sim_montrer_document;
    i.ouvrir_adresse = sim_ouvrir_adresse;
    i.copier = sim_copier;
    machine_interface(m, &i);
}

/* Les gestes préparés qui n'ont pas servi, après un scénario ; 0 s'il n'en reste aucun. *texte : le premier, à libérer. */
size_t machine_gestes_restants(const Machine *m, char **texte) {
    const size_t n = m->nb_gestes - m->geste_prochain;
    if (n && texte) *texte = grym_formater("Le geste de la ligne %d n'a pas servi : aucun écran ne l'a reçu.", m->gestes[m->geste_prochain].ligne);
    return n;
}


static void ecran_detruire(EcranVM *e);

static void valeur_liberer(Valeur *v);

/* L'arrivée jouée (3.54) : tout ce qui la désigne, et la référence de la machine sur le fichier lu. */
/* Le courriel reçu et ce qui l'identifie : oubliés (3.65). */
static void oublier_courriel(Machine *m) {
    free(m->courriel_cle);
    free(m->courriel_designation);
    m->courriel_cle = m->courriel_designation = NULL;
    m->courriel_uidvalidite = m->courriel_uid = 0;
    if (m->courriel) { mime_liberer(m->courriel); free(m->courriel); m->courriel = NULL; }
}

static void oublier_messagerie(Machine *m) {
    for (int k = 0; k < 3; k++) {
        if (m->messagerie[k]) { memset(m->messagerie[k], 0, strlen(m->messagerie[k])); free(m->messagerie[k]); }
        m->messagerie[k] = NULL;
    }
}

static void oublier_arrivee(Machine *m) {
    free(m->arrivee_cle);
    free(m->arrivee_chemin);
    free(m->arrivee_nom);
    free(m->arrivee_modifie);
    m->arrivee_cle = m->arrivee_chemin = m->arrivee_nom = m->arrivee_modifie = NULL;
    m->arrivee_taille = 0;
    if (m->arrivee_fichier) {   /* comme une valeur qu'on lâche */
        Valeur v = valeur_nombre(dec_zero());
        v.type = V_FICHIER;
        v.fichier = m->arrivee_fichier;
        valeur_liberer(&v);
        m->arrivee_fichier = NULL;
    }
}

/* Les occurrences préparées par un geste du temps, et (tout) les clés et les échecs en attente (3.52). */
static void oublier_echeances_scenario(Machine *m, int tout) {
    free(m->file);
    m->file = NULL;
    m->nb_file = m->file_prochaine = 0;
    if (!tout) return;
    for (size_t k = 0; k < m->nb_cles_scenario; k++) free(m->cles_scenario[k]);
    free(m->cles_scenario);
    m->cles_scenario = NULL;
    m->nb_cles_scenario = 0;
    for (size_t k = 0; k < m->nb_echecs_scenario; k++) {
        free(m->echecs_scenario[k].phrase);
        free(m->echecs_scenario[k].motif);
        free(m->echecs_scenario[k].texte);
    }
    free(m->echecs_scenario);
    m->echecs_scenario = NULL;
    m->nb_echecs_scenario = 0;
}

void machine_montrer_echecs(Machine *m, void (*montrer)(void *contexte, const char *texte), void *contexte) {
    m->montrer_echecs = montrer;
    m->contexte_echecs = contexte;
}

void machine_detruire(Machine *m) {
    xml_oublier(m);   /* un XML ou un calendrier (3.63) qu'une erreur a laissé ouvert */
    free(m->catalogue);   /* 3.133 */
    free(m->traductions);
    free(m->rendus);      /* 3.158 */
    for (size_t k = 0; k < m->nb_gestes; k++) {
        free(m->gestes[k].ecran);
        free(m->gestes[k].element);
        free(m->gestes[k].quand);
        valeur_liberer(&m->gestes[k].v);
    }
    free(m->gestes);
    free(m->geste_erreur);
    for (size_t k = 0; k < m->nb_site; k++) { free(m->site_entites[k]); free(m->site_champs[k]); }   /* 3.57 */
    free(m->site_entites);
    free(m->site_champs);
    free(m->site_montres);
    for (size_t k = 0; k < m->nb_documents; k++) free(m->documents[k]);
    free(m->documents);
    free(m->copie);   /* 3.75 */
    oublier_echeances_scenario(m, 1);   /* 3.52 */
    free(m->echeance_cle);
    oublier_arrivee(m);   /* 3.54 */
    oublier_courriel(m);   /* 3.65 */
    oublier_messagerie(m);
    if (m->hote) free(m->hote->erreur_ecran);
    free(m->hote);
    if (!m) return;
    free(m->sorte_echec);   /* § 18.2 */
    free(m->sorte_relancee);
    free(m->echec_fichier);
    while (m->ecran) {   /* les écrans empilés, du dessus au dessous */
        struct EcranVM *d = m->ecran->dessous;
        ecran_detruire(m->ecran);
        m->ecran = d;
    }
    base_fermer(m->base);
    oublier_mdp(m);
    free(m->signal);
    free(m->carte_cles);
    free(m->carte_objets);
    free(m->signature);
    free(m->chemin_base);
    free(m->dossier);
    free(m->dossier_ecriture);
    for (size_t i = 0; i < m->nb_natifs; i++) {   /* 3.14 */
        free(m->natifs_noms[i]);
        natif_fermer(m->natifs[i]);
    }
    free(m->natifs_noms);
    free(m->natifs);
    for (size_t i = 0; i < m->nb_cases; i++) {
        free(m->cases[i].nom);
        if (m->cases[i].definie) valeur_liberer(&m->cases[i].valeur);
    }
    free(m->cases);
    free(m->journal);
    free(m->essais);
    for (size_t i = 0; i < m->nb_formules; i++) {
        free(m->formules[i].nom);
        bloc_detruire(m->formules[i].bloc);
        free(m->formules[i].liaison);
    }
    free(m->formules);
    free(m->formules_index);
    while (m->tas) {
        Objet *o = m->tas;
        m->tas = o->suivant;
        for (size_t k = 0; k < o->classe->nb_champs; k++)
            if (o->definis[k]) valeur_liberer(&o->champs[k]);
        free(o->champs);
        free(o->definis);
        free(o->epoques);
        oublier_vus(o);
        free(o);
    }
    for (size_t i = 0; i < m->nb_classes; i++) {
        free(m->classes[i]->nom);
        for (size_t k = 0; k < m->classes[i]->nb_champs; k++) free(m->classes[i]->champs[k]);
        for (size_t k = 0; k < m->classes[i]->nb_champs; k++) {
            free(m->classes[i]->types[k]);
            free(m->classes[i]->departs[k]);
            free(m->classes[i]->valeurs[k]);
            if (m->classes[i]->couleurs) free(m->classes[i]->couleurs[k]);   /* une classe d'écran n'en a pas */
            if (m->classes[i]->transcrit_de) free(m->classes[i]->transcrit_de[k]);
        }
        free(m->classes[i]->valeurs);
        free(m->classes[i]->couleurs);
        free(m->classes[i]->transcrit_de);
        free(m->classes[i]->departs);
        free(m->classes[i]->types);
        free(m->classes[i]->uniques);
        free(m->classes[i]->pluriel);
        if (m->classes[i]->anciens)
            for (size_t k = 0; k < m->classes[i]->nb_champs; k++) free(m->classes[i]->anciens[k]);
        free(m->classes[i]->anciens);
        for (size_t k = 0; k < m->classes[i]->nb_abandonnes; k++) free(m->classes[i]->abandonnes[k]);
        free(m->classes[i]->abandonnes);
        free(m->classes[i]->ancien);
        free(m->classes[i]->champs);
        free(m->classes[i]->proprietaires);
        free(m->classes[i]->aptitudes);
        free(m->classes[i]);
    }
    free(m->classes);
    free(m);
}

/* Liaison (docs/vm.md, § 5) : case de la table globale pour un nom, créée au besoin. */
static size_t case_de(Machine *m, const char *nom) {
    for (size_t i = 0; i < m->nb_cases; i++)
        if (strcmp(m->cases[i].nom, nom) == 0) return i;
    if (m->nb_cases == m->cap_cases) {
        m->cap_cases = m->cap_cases ? m->cap_cases * 2 : 16;
        Case *c = grym_allouer(m->cap_cases * sizeof *c);
        if (m->nb_cases) memcpy(c, m->cases, m->nb_cases * sizeof *c);
        free(m->cases);
        m->cases = c;
    }
    Case *c = &m->cases[m->nb_cases];
    c->nom = grym_dupliquer(nom);
    c->definie = 0;
    c->epoque = 0;
    return m->nb_cases++;
}

/* Seule la première écriture d'une case au cours d'une exécution entre au journal :
 * c'est la valeur d'avant l'exécution qu'il faut pouvoir rendre. Une boucle qui
 * modifie un nom un million de fois n'occupe ainsi qu'une entrée. */
static void ecrire(Machine *m, size_t c, Valeur v) {
    Case *k = &m->cases[c];
    if (k->epoque == m->epoque) {
        valeur_liberer(&k->valeur);
        k->valeur = v;
        return;
    }
    k->epoque = m->epoque;
    if (m->nb_journal == m->cap_journal) {
        m->cap_journal = m->cap_journal ? m->cap_journal * 2 : 16;
        Ecriture *j = grym_allouer(m->cap_journal * sizeof *j);
        if (m->nb_journal) memcpy(j, m->journal, m->nb_journal * sizeof *j);
        free(m->journal);
        m->journal = j;
    }
    Ecriture *e = &m->journal[m->nb_journal++];
    e->c = c;
    e->objet = NULL;
    e->index = 0;
    e->etait_definie = m->cases[c].definie;
    if (e->etait_definie) e->ancienne = m->cases[c].valeur;   /* la valeur passe au journal */
    m->cases[c].valeur = v;
    m->cases[c].definie = 1;
}

/* Écriture d'un champ, journalisée comme celle d'une case (première écriture seulement). */
static void ecrire_champ(Machine *m, Objet *o, size_t k, Valeur v) {
    if (o->definis[k] && o->champs[k].type == V_FICHIER && !o->champs[k].fichier->octets) {
        /* un fichier resté en base que l'objet quitte : sa ligne va partir, une copie peut encore servir */
        char *e = NULL;
        base_fichier_lire(o->champs[k].fichier, &e);
        free(e);
    }
    if (o->epoques[k] == m->epoque) {
        if (o->definis[k]) valeur_liberer(&o->champs[k]);
        o->champs[k] = v;
        o->definis[k] = 1;
        return;
    }
    o->epoques[k] = m->epoque;
    if (m->nb_journal == m->cap_journal) {
        m->cap_journal = m->cap_journal ? m->cap_journal * 2 : 16;
        Ecriture *j = grym_allouer(m->cap_journal * sizeof *j);
        if (m->nb_journal) memcpy(j, m->journal, m->nb_journal * sizeof *j);
        free(m->journal);
        m->journal = j;
    }
    Ecriture *e = &m->journal[m->nb_journal++];
    e->c = 0;
    e->objet = o;
    e->index = k;
    e->etait_definie = o->definis[k];
    if (e->etait_definie) e->ancienne = o->champs[k];
    o->champs[k] = v;
    o->definis[k] = 1;
}

static const unsigned char *octets_du_fichier(const Fichier *f, char **erreur);

/* Un son vient d'être écrit dans le champ k : les champs « transcrite du … » qui le transcrivent reçoivent son texte,
 * fabriqué par l'interface (§ 15.8). Sans transcripteur (console, navigateur), ou si la transcription échoue, ils
 * restent tels quels. Rend l'index du champ transcrit, ou −1. */
static long transcrire_si_besoin(Machine *m, Objet *o, size_t k) {
    const ClasseVM *c = o->classe;
    if (!c->transcrit_de || !o->definis[k] || o->champs[k].type != V_FICHIER || !m->iface.transcrire) return -1;
    long fait = -1;
    for (size_t q = 0; q < c->nb_champs; q++) {
        if (!c->transcrit_de[q] || strcmp(c->transcrit_de[q], c->champs[k]) != 0) continue;
        char *e = NULL;
        const unsigned char *octets = octets_du_fichier(o->champs[k].fichier, &e);
        free(e);
        if (!octets) continue;
        char *erreur = NULL;
        char *texte = m->iface.transcrire(m->iface.contexte, octets, o->champs[k].fichier->taille, &erreur);
        /* l'échec se dit dans le champ même, là où on attend le texte : il se taisait, et le champ restait vide sans
         * qu'on sache pourquoi (24 octobre 2026) ; un silence aussi */
        if (!texte) texte = grym_formater("⚠ Transcription impossible : %s", erreur ? erreur : "raison inconnue.");
        else if (!*texte) { free(texte); texte = grym_dupliquer("⚠ Rien n'a été reconnu dans cet enregistrement."); }
        free(erreur);
        ecrire_champ(m, o, q, vi_texte(texte));
        free(texte);
        fait = (long)q;
    }
    return fait;
}

/* Identifiant en base d'un objet, journalisé : une exécution ratée le rend tel qu'avant. */
static void ecrire_id(Machine *m, Objet *o, long id) {
    if (m->nb_journal == m->cap_journal) {
        m->cap_journal = m->cap_journal ? m->cap_journal * 2 : 16;
        Ecriture *j = grym_allouer(m->cap_journal * sizeof *j);
        if (m->nb_journal) memcpy(j, m->journal, m->nb_journal * sizeof *j);
        free(m->journal);
        m->journal = j;
    }
    Ecriture *e = &m->journal[m->nb_journal++];
    e->c = 0;
    e->objet = o;
    e->index = (size_t)-1;
    e->ancien_id = o->id;
    e->etait_definie = 0;
    carte_retirer(m, o->id, o);
    o->id = id;
    carte_mettre(m, id, o);
}

/* Rejoue le journal du plus récent au plus ancien, jusqu'à la marque (0 : tout). */
static void annuler_jusqu_a(Machine *m, size_t marque) {
    while (m->nb_journal > marque) {
        Ecriture *e = &m->journal[--m->nb_journal];
        if (e->objet && e->index == (size_t)-1) {
            carte_retirer(m, e->objet->id, e->objet);
            e->objet->id = e->ancien_id;
            carte_mettre(m, e->objet->id, e->objet);
            continue;
        }
        if (e->objet) {
            Objet *o = e->objet;
            valeur_liberer(&o->champs[e->index]);
            o->definis[e->index] = e->etait_definie;
            if (e->etait_definie) o->champs[e->index] = e->ancienne;
            continue;
        }
        Case *c = &m->cases[e->c];
        valeur_liberer(&c->valeur);
        c->definie = e->etait_definie;
        if (e->etait_definie) c->valeur = e->ancienne;
    }
}

static void annuler(Machine *m) { annuler_jusqu_a(m, 0); }

static void valider(Machine *m) {
    for (size_t i = 0; i < m->nb_journal; i++)
        if (m->journal[i].etait_definie) valeur_liberer(&m->journal[i].ancienne);
    m->nb_journal = 0;
}

/* ---------------------------------------------------------------- */
/* Exécution                                                        */
/* ---------------------------------------------------------------- */

typedef struct {
    Valeur *v;
    size_t n, cap;
} Pile;

static void empiler(Pile *p, Valeur v) {
    if (p->n == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 32;
        Valeur *nv = grym_allouer(p->cap * sizeof *nv);
        if (p->n) memcpy(nv, p->v, p->n * sizeof *nv);
        free(p->v);
        p->v = nv;
    }
    p->v[p->n++] = v;
}

static Valeur depiler(Pile *p) { return p->v[--p->n]; }

static void vider(Pile *p) {
    while (p->n) valeur_liberer(&p->v[--p->n]);
    free(p->v);
    p->v = NULL;
    p->cap = 0;
}

/* ---------- Les fonctions C (3.14, § 21.10, grym_natif.h) ---------- */

static int utf8_bien_forme(const unsigned char *s, size_t n);

typedef struct {
    grym_resultat r;   /* en tête : la fonction ne voit qu'elle */
    Valeur v;
    int rendus;        /* rappels reçus : exactement un */
    char *erreur;
} RetourNatif;

static RetourNatif *retour_natif(grym_resultat *r) { return (RetourNatif *)(void *)r; }

static int natif_premier(RetourNatif *x) {
    if (x->rendus++ == 0) return 1;
    if (!x->erreur) x->erreur = grym_dupliquer("a rendu plus d'une valeur");
    return 0;
}

static void natif_nombre(grym_resultat *r, const char *d) {
    RetourNatif *x = retour_natif(r);
    if (!natif_premier(x)) return;
    if (!d || !dec_canonique_valide(d))
        x->erreur = grym_formater("a rendu « %s », qui n'est pas un nombre écrit « -12.35 »", d ? d : "(rien)");
    else x->v = vi_nombre_canonique(d);
}

static void natif_texte(grym_resultat *r, const char *t) {
    RetourNatif *x = retour_natif(r);
    if (!natif_premier(x)) return;
    if (!t || !utf8_bien_forme((const unsigned char *)t, strlen(t))) x->erreur = grym_dupliquer("a rendu un texte qui n'est pas de l'UTF-8");
    else x->v = vi_texte(t);
}

static void natif_verite(grym_resultat *r, int vrai) {
    RetourNatif *x = retour_natif(r);
    if (natif_premier(x)) x->v = vi_booleen(vrai != 0);
}

static void natif_absent(grym_resultat *r) {
    RetourNatif *x = retour_natif(r);
    if (natif_premier(x)) x->v = vi_absent(NULL);
}

static void natif_echec(grym_resultat *r, const char *message) {
    RetourNatif *x = retour_natif(r);
    if (natif_premier(x)) x->erreur = grym_dupliquer(message && *message ? message : "a échoué");
}

/* La bibliothèque partagée de « bib », chargée au premier appel puis gardée ; NULL et *erreur sinon. */
static void *natif_charger(Machine *m, const char *bib, char **erreur) {
    *erreur = NULL;
    for (size_t k = 0; k < m->nb_natifs; k++)
        if (strcmp(m->natifs_noms[k], bib) == 0) return m->natifs[k];
    const char *d = m->dossier ? m->dossier : ".";
    size_t ld = strlen(d);
    const char *sep = ld && (d[ld - 1] == '/' || d[ld - 1] == '\\') ? "" : "/";
    char *chemin = grym_formater("%s%sbibliothèques/%s/natif.%s", d, sep, bib, natif_extension());
    char *rel = grym_formater("bibliothèques/%s/natif.%s", bib, natif_extension());
    void *h = NULL;
    if (!chemin_existe(chemin))
        *erreur = grym_formater("La bibliothèque « %s » n'a pas de code natif pour ce système : il manque « %s ».", bib, rel);
    else {
        char *e = NULL;
        h = natif_ouvrir(chemin, &e);
        if (!h) *erreur = grym_formater("« %s » ne se charge pas : %s.", rel, e ? e : "raison inconnue");
        free(e);
    }
    if (h) {
        int (*version)(void) = NULL;
        void *s = natif_symbole(h, "grym_natif_version");
        memcpy(&version, &s, sizeof s);   /* dlsym rend un pointeur d'objet ; POSIX garantit la conversion */
        int v = version ? version() : 0;
        if (!version)
            *erreur = grym_formater("« %s » n'exporte pas « grym_natif_version » : compile-la avec grym_natif.h.", rel);
        else if (v != GRYM_NATIF_VERSION)
            *erreur = grym_formater("« %s » suit le contrat natif %d ; cette version de grym suit le contrat %d : "
                                    "recompile-la avec son grym_natif.h.", rel, v, GRYM_NATIF_VERSION);
        if (*erreur) { natif_fermer(h); h = NULL; }
    }
    free(rel);
    free(chemin);
    if (!h) return NULL;
    m->natifs_noms = realloc(m->natifs_noms, (m->nb_natifs + 1) * sizeof *m->natifs_noms);
    m->natifs = realloc(m->natifs, (m->nb_natifs + 1) * sizeof *m->natifs);
    if (!m->natifs_noms || !m->natifs) { fprintf(stderr, "grym : mémoire épuisée\n"); exit(1); }
    m->natifs_noms[m->nb_natifs] = grym_dupliquer(bib);
    m->natifs[m->nb_natifs++] = h;
    return h;
}

/* Appelle « fonction » de « bib » sur nb arguments ; rend le message d'échec, ou NULL et *r. */
static char *natif_appeler(Machine *m, const char *bib, const char *fonction, Valeur *args, size_t nb, Valeur *r) {
    char *e = NULL;
    void *h = natif_charger(m, bib, &e);
    if (!h) return e;
    void *s = natif_symbole(h, fonction);
    if (!s) return grym_formater("La bibliothèque « %s » n'exporte pas la fonction C « %s ».", bib, fonction);
    grym_fonction f;
    memcpy(&f, &s, sizeof s);
    grym_valeur *va = grym_allouer((nb ? nb : 1) * sizeof *va);
    char **a_liberer = grym_allouer((nb ? nb : 1) * sizeof *a_liberer);
    char *mp = NULL;
    for (size_t q = 0; q < nb; q++) {
        a_liberer[q] = NULL;
        va[q].texte = NULL;
        va[q].vrai = 0;
        switch (args[q].type) {
        case V_NOMBRE: va[q].sorte = GRYM_NOMBRE; a_liberer[q] = dec_canonique(&args[q].nombre); va[q].texte = a_liberer[q]; break;
        case V_TEXTE: va[q].sorte = GRYM_TEXTE; va[q].texte = args[q].texte ? args[q].texte : ""; break;
        case V_BOOLEEN: va[q].sorte = GRYM_VERITE; va[q].vrai = args[q].vrai != 0; break;
        case V_ABSENT: va[q].sorte = GRYM_ABSENT; break;
        default:
            if (!mp) mp = grym_echec(ABSENCE(args[q].type), "L'argument %lu de la fonction C « %s » est %s : une fonction C reçoit un nombre, un "
                                        "texte, vrai ou faux, ou absent.", (unsigned long)q + 1, fonction, nom_type(args[q].type));
        }
    }
    if (!mp) {
        RetourNatif x;
        memset(&x, 0, sizeof x);
        x.r.machine = m;
        x.r.nombre = natif_nombre;
        x.r.texte = natif_texte;
        x.r.verite = natif_verite;
        x.r.absent = natif_absent;
        x.r.echec = natif_echec;
        x.v.type = V_ABSENT;
        f((int)nb, va, &x.r);
        if (!x.rendus && !x.erreur) x.erreur = grym_dupliquer("n'a rien rendu");
        if (x.erreur) {
            if (x.rendus > 0) valeur_liberer(&x.v);
            mp = grym_formater("La fonction C « %s » %s.", fonction, x.erreur);
            free(x.erreur);
        } else *r = x.v;
    }
    for (size_t q = 0; q < nb; q++) free(a_liberer[q]);
    free(a_liberer);
    free(va);
    return mp;
}

static int echouer(Diagnostic *d, const Bloc *b, size_t decalage, char *message) {
    d->message = message;
    bloc_position(b, decalage, &d->ligne, &d->colonne);
    free(d->fichier);   /* une formule d'un fichier utilisé désigne son fichier (§ 21) */
    d->fichier = b->fichier ? grym_dupliquer(b->fichier) : NULL;
    return 0;
}

static char *message_statut(StatutDecimal st) {
    switch (st) {
    case DEC_DIVISION_PAR_ZERO:
        return grym_echec("division", "Division par zéro.");
    case DEC_TROP_GRAND:
        return grym_echec("nombre", "Nombre trop grand : un résultat est limité à %d chiffres.", DEC_CHIFFRES_MAX);
    case DEC_EXPOSANT_NON_ENTIER:
        return grym_echec_poser("nombre", grym_dupliquer("Exposant non entier : la puissance n'accepte qu'un exposant "
                              "entier (2 ^ 3, 2 ^ −1)."));
    default:
        return grym_dupliquer("Erreur interne de calcul.");
    }
}

static size_t *lier(Machine *m, const Bloc *b) {
    size_t *liaison = grym_allouer((b->nb_noms ? b->nb_noms : 1) * sizeof *liaison);
    for (size_t i = 0; i < b->nb_noms; i++) liaison[i] = case_de(m, b->noms[i]);
    return liaison;
}

static int meme_classe(const char *a, const char *b) {
    return (!a && !b) || (a && b && strcmp(a, b) == 0);
}

/* Version exacte d'une formule : même nom, même classe (NULL pour une formule sans classe). */
static size_t hachage_nom(const char *s) {   /* FNV-1a */
    size_t h = (size_t)2166136261u;
    for (; *s; s++) { h ^= (unsigned char)*s; h *= (size_t)16777619u; }
    return h;
}

/* Chaque appel cherchait sa formule en comparant son nom à toutes les autres : avec les quelque 360 formules de Praxis,
 * des centaines de strcmp par appel (outils/banc-de-mesure, 7 novembre 2026). Une table de hachage, refaite quand la
 * liste des formules change, rend la recherche directe ; l'ordre de la liste départage toujours, comme avant. */
static Formule *formule_de(Machine *m, const char *nom, const char *classe) {
    if (!m->formules_index || m->index_pour != m->nb_formules) {
        size_t cap = 16;
        while (cap < 2 * m->nb_formules + 1) cap *= 2;
        free(m->formules_index);
        m->formules_index = grym_allouer(cap * sizeof *m->formules_index);
        memset(m->formules_index, 0, cap * sizeof *m->formules_index);
        m->cap_index = cap;
        for (size_t i = 0; i < m->nb_formules; i++) {
            size_t p = hachage_nom(m->formules[i].nom) & (cap - 1);
            while (m->formules_index[p]) p = (p + 1) & (cap - 1);
            m->formules_index[p] = i + 1;
        }
        m->index_pour = m->nb_formules;
    }
    /* les formules d'un même nom se suivent dans la sonde, dans l'ordre de la liste : la première qui convient gagne */
    Formule *trouvee = NULL;
    for (size_t p = hachage_nom(nom) & (m->cap_index - 1); m->formules_index[p]; p = (p + 1) & (m->cap_index - 1)) {
        Formule *f = &m->formules[m->formules_index[p] - 1];
        if (strcmp(f->nom, nom) == 0 && meme_classe(f->bloc->classe, classe) && (!trouvee || f < trouvee)) trouvee = f;
    }
    return trouvee;
}

/* Remplacements effectués par un module, pour revenir en arrière en cas d'échec. */
typedef struct {
    size_t index;
    Bloc *bloc;
    size_t *liaison;
} Remplacement;

/* Cadre d'appel : le bloc exécuté, sa position, ses cases locales. */
typedef struct {
    const Bloc *b;
    const size_t *liaison;
    size_t ip;
    Valeur *locaux;
    unsigned char *definis;
    int rend;   /* l'appelant attend une valeur (un calcul, ou une action « , qui donne … », 2.57) */
} Cadre;

static void liberer_cadre(Cadre *c) {
    if (c->locaux)
        for (int k = 0; k < c->b->nb_locaux; k++)
            if (c->definis[k]) valeur_liberer(&c->locaux[k]);
    free(c->locaux);
    free(c->definis);
}

/* ---------------------------------------------------------------- */
/* Ramasse-miettes : marquage et balayage (docs/vm.md, principe 4)  */
/* ---------------------------------------------------------------- */

typedef struct {
    Objet **o;
    size_t n, cap;
} Pile_objets;

static void marquer(Pile_objets *p, const Valeur *v) {
    if ((v->type == V_ENSEMBLE || v->type == V_TABLE) && v->liste) {   /* les objets d'un ensemble, d'une table restent vivants (§ 13.9) */
        for (size_t k = 0; k < v->liste->n; k++) marquer(p, &v->liste->valeurs[k]);
        return;
    }
    if (v->type != V_OBJET || !v->objet || v->objet->marque) return;
    v->objet->marque = 1;
    if (p->n == p->cap) {
        p->cap = p->cap ? p->cap * 2 : 64;
        Objet **t = grym_allouer(p->cap * sizeof *t);
        if (p->n) memcpy(t, p->o, p->n * sizeof *t);
        free(p->o);
        p->o = t;
    }
    p->o[p->n++] = v->objet;
}

/* Racines : cases globales, pile, cases locales des cadres, anciennes valeurs du journal.
 * Le marquage suit les champs avec une pile explicite : une longue chaîne d'objets
 * ne fait pas déborder la pile du C. */


static void ramasser(Machine *m, const Pile *pile, const Cadre *cadres, size_t nb_cadres) {
    Pile_objets p = { NULL, 0, 0 };
    for (size_t i = 0; i < m->nb_cases; i++)
        if (m->cases[i].definie) marquer(&p, &m->cases[i].valeur);
    for (size_t i = 0; pile && i < pile->n; i++) marquer(&p, &pile->v[i]);
    for (size_t c = 0; c < nb_cadres; c++)
        for (int k = 0; k < cadres[c].b->nb_locaux; k++)
            if (cadres[c].definis[k]) marquer(&p, &cadres[c].locaux[k]);
    for (size_t i = 0; i < m->nb_essais; i++)   /* cases locales d'avant chaque essai (§ 18) */
        for (int k = 0; k < m->essais[i].nb_locaux; k++)
            if (m->essais[i].definis[k]) marquer(&p, &m->essais[i].locaux[k]);
    for (size_t i = 0; i < m->nb_journal; i++) {
        if (m->journal[i].etait_definie) marquer(&p, &m->journal[i].ancienne);
        if (m->journal[i].objet) {
            Valeur v = valeur_nombre(dec_zero());
            v.type = V_OBJET;
            v.objet = m->journal[i].objet;
            marquer(&p, &v);
            dec_liberer(&v.nombre);
        }
    }
    if (m->connecte) {   /* l'utilisateur connecté (3.17) */
        Valeur v = valeur_nombre(dec_zero());
        v.type = V_OBJET;
        v.objet = m->connecte;
        marquer(&p, &v);
        dec_liberer(&v.nombre);
    }
    for (EcranVM *e = m->ecran; e; e = e->dessous) {   /* l'objet de chaque écran ouvert (§ 22.1), empilés compris */
        if (!e->objet) continue;
        Valeur v = valeur_nombre(dec_zero());
        v.type = V_OBJET;
        v.objet = e->objet;
        marquer(&p, &v);
        dec_liberer(&v.nombre);
    }
    while (p.n) {
        Objet *o = p.o[--p.n];
        for (size_t k = 0; k < o->classe->nb_champs; k++)
            if (o->definis[k]) marquer(&p, &o->champs[k]);
    }
    free(p.o);
    /* balayage */
    Objet **lien = &m->tas;
    size_t vivants = 0;
    while (*lien) {
        Objet *o = *lien;
        if (o->marque) {
            o->marque = 0;
            vivants++;
            lien = &o->suivant;
            continue;
        }
        *lien = o->suivant;
        carte_retirer(m, o->id, o);
        for (size_t k = 0; k < o->classe->nb_champs; k++)
            if (o->definis[k]) valeur_liberer(&o->champs[k]);
        free(o->champs);
        free(o->definis);
        free(o->epoques);
        oublier_vus(o);
        free(o);
    }
    m->nb_objets = vivants;
    m->depuis_ramassage = 0;
    m->seuil = vivants * 2 > SEUIL_RAMASSAGE ? vivants * 2 : SEUIL_RAMASSAGE;
}

/* ---------------------------------------------------------------- */
/* Fichiers (grammaire, § 15)                                       */
/* ---------------------------------------------------------------- */

#define FICHIER_TAILLE_MAX 1000000000UL   /* SQLITE_MAX_LENGTH, pour ranger le contenu en base */

/* Format d'image reconnu à sa signature, ou NULL. Signatures : PNG (89 50 4E 47 0D 0A 1A 0A),
 * JPEG (FF D8 FF), GIF (« GIF87a », « GIF89a »), WebP (« RIFF », 4 octets, « WEBP »). */
static const char *format_image(const unsigned char *o, size_t n) {
    static const unsigned char PNG[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    if (n >= 8 && memcmp(o, PNG, 8) == 0) return "PNG";
    if (n >= 3 && o[0] == 0xFF && o[1] == 0xD8 && o[2] == 0xFF) return "JPEG";
    if (n >= 6 && (memcmp(o, "GIF87a", 6) == 0 || memcmp(o, "GIF89a", 6) == 0)) return "GIF";
    if (n >= 12 && memcmp(o, "RIFF", 4) == 0 && memcmp(o + 8, "WEBP", 4) == 0) return "WebP";
    return NULL;
}

/* Le format d'un son, à sa signature (§ 15.7) ; NULL si ce n'en est pas un. M4A : le conteneur MP4 (« ftyp »), qui
 * peut aussi porter une vidéo, dont on ne garderait que le son à l'écoute. */
static const char *format_son(const unsigned char *o, size_t n) {
    if (n >= 12 && memcmp(o, "RIFF", 4) == 0 && memcmp(o + 8, "WAVE", 4) == 0) return "WAV";
    if (n >= 3 && memcmp(o, "ID3", 3) == 0) return "MP3";
    if (n >= 2 && o[0] == 0xFF && (o[1] & 0xF6) == 0xF2) return "MP3";   /* une trame MPEG audio, couche III */
    if (n >= 2 && o[0] == 0xFF && (o[1] & 0xF6) == 0xF0) return "AAC";   /* ADTS */
    if (n >= 12 && memcmp(o + 4, "ftyp", 4) == 0) return "M4A";
    if (n >= 4 && memcmp(o, "OggS", 4) == 0) return "Ogg";
    if (n >= 4 && o[0] == 0x1A && o[1] == 0x45 && o[2] == 0xDF && o[3] == 0xA3) return "WebM";
    if (n >= 4 && memcmp(o, "fLaC", 4) == 0) return "FLAC";
    return NULL;
}

static const unsigned char *octets_du_fichier(const Fichier *f, char **erreur);

/* Ce qu'une interface sait montrer d'un fichier : le format d'une image, ou celui d'un son (§ 15.7), ou NULL. */
static const char *format_montre(const Fichier *f, char **illisible) {
    if (f->format) return f->format;
    const unsigned char *o = octets_du_fichier(f, illisible);
    return o ? format_son(o, f->taille) : NULL;
}

/* « ~/Documents/x » : le dossier de l'utilisateur (2.30) ; un chemin absolu reste tel quel ; sinon, à côté du programme. */
static int chemin_absolu_ecrit(const char *ecrit) {
    return ecrit[0] == '/' || ecrit[0] == '\\' || (ecrit[0] == '~' && (ecrit[1] == '/' || ecrit[1] == '\\'))
        || (ecrit[0] && ecrit[1] == ':' && (ecrit[2] == '/' || ecrit[2] == '\\'));
}

static char *chemin_effectif(const Machine *m, const char *ecrit) {
    if (chemin_absolu_ecrit(ecrit) || !m->dossier) return grym_chemin_utilisateur(ecrit);
    return grym_formater("%s/%s", m->dossier, ecrit);
}

/* Où s'écrit un fichier : le dossier d'écriture s'il est fixé (une application fabriquée, dont le dossier du programme
 * n'est pas modifiable), sinon à côté du programme (§ 15.2). */
static char *chemin_ecriture(const Machine *m, const char *ecrit) {
    if (chemin_absolu_ecrit(ecrit) || !m->dossier_ecriture) return chemin_effectif(m, ecrit);
    return grym_formater("%s/%s", m->dossier_ecriture, ecrit);
}

/* Lit le fichier au chemin réel `chemin` ; `ecrit` le nomme dans les messages (dans la langue l, 3.148), et donne son nom.
 * NULL et *erreur sinon. */
static Fichier *lire_au_chemin(Langue l, const char *chemin, const char *ecrit, char **erreur) {
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) { *erreur = grym_echec_dire(l, "fichier", "Fichier « %s » introuvable ou illisible.", ecrit); return NULL; }
    Fichier *x = grym_allouer(sizeof *x);
    x->base = NULL;
    x->cle = 0;
    size_t cap = 65536;
    x->octets = grym_allouer(cap);
    x->taille = 0;
    for (;;) {
        if (x->taille == cap) {
            if (cap > FICHIER_TAILLE_MAX) break;
            cap *= 2;
            unsigned char *t = grym_allouer(cap);
            memcpy(t, x->octets, x->taille);
            free(x->octets);
            x->octets = t;
        }
        size_t lu = fread(x->octets + x->taille, 1, cap - x->taille, f);
        x->taille += lu;
        if (lu == 0) break;
    }
    int illisible = ferror(f);
    fclose(f);
    if (illisible || x->taille > FICHIER_TAILLE_MAX) {
        *erreur = illisible ? grym_formater("Fichier « %s » illisible.", ecrit)
                            : grym_formater("Fichier « %s » trop grand : 1'000'000'000 octets au plus.", ecrit);
        free(x->octets);
        free(x);
        return NULL;
    }
    const char *nom = strrchr(ecrit, '/');
    x->nom = grym_dupliquer(nom ? nom + 1 : ecrit);
    x->format = format_image(x->octets, x->taille);
    x->references = 1;
    return x;
}

/* Lit un fichier du disque ; NULL et *erreur sinon. */
static Fichier *lire_fichier(const Machine *m, const char *ecrit, char **erreur) {
    if (!*ecrit) { *erreur = grym_dupliquer("Chemin de fichier vide."); return NULL; }
    char *chemin = chemin_effectif(m, ecrit);
    Fichier *x = lire_au_chemin(m->langue_rendu, chemin, ecrit, erreur);
    free(chemin);
    return x;
}

/* « 2,3 Mo » : puissances de 1000, une décimale au plus, arrondie au plus proche. */
static char *taille_lisible(size_t n) {
    static const char *const U[] = { "Ko", "Mo", "Go" };
    if (n < 1000) return grym_formater("%lu octet%s", (unsigned long)n, n > 1 ? "s" : "");
    size_t u = 0, d = 1000;
    while (u < 2 && n >= d * 1000) { d *= 1000; u++; }
    unsigned long dixiemes = (unsigned long)((n * 10 + d / 2) / d);
    if (dixiemes % 10 == 0) return grym_formater("%lu %s", dixiemes / 10, U[u]);
    return grym_formater("%lu,%lu %s", dixiemes / 10, dixiemes % 10, U[u]);
}

static char *decrire_fichier(const Fichier *f) {
    char *t = taille_lisible(f->taille);
    char *r = f->format ? grym_formater("une image %s de %s", f->format, t) : grym_formater("un fichier de %s", t);
    free(t);
    return r;
}

static void vider_ecritures(Machine *m) {
    for (size_t k = 0; k < m->nb_a_ecrire; k++) {
        Valeur v = valeur_nombre(dec_zero());
        v.fichier = m->a_ecrire[k].fichier;
        valeur_liberer(&v);
        free(m->a_ecrire[k].chemin);
        free(m->a_ecrire[k].ecrit);
    }
    free(m->a_ecrire);
    m->a_ecrire = NULL;
    m->nb_a_ecrire = 0;
}

/* Écritures différées : toutes ou aucune. Un fichier déjà écrit est retiré si une suivante échoue. */
static char *ecrire_sur_le_disque(Machine *m) {
    size_t k;
    char *erreur = NULL;
    for (k = 0; k < m->nb_a_ecrire && !erreur; k++) {
        const Ecriture_disque *e = &m->a_ecrire[k];
        FILE *existe = grym_fopen(e->chemin, "rb");
        if (existe) {
            fclose(existe);
            erreur = grym_echec("fichier", "« %s » existe déjà : il n'est jamais écrasé.", e->ecrit);
            break;
        }
        grym_creer_dossiers(e->chemin);   /* un dossier qui manque se crée (2.30) : un dossier synchronisé, une clé neuve */
        FILE *f = grym_fopen(e->chemin, "wb");
        int ok = f && fwrite(e->fichier->octets, 1, e->fichier->taille, f) == e->fichier->taille;
        if (f && fclose(f) != 0) ok = 0;
        if (!ok) {
            if (f) grym_supprimer(e->chemin);
            erreur = grym_formater("Écriture de « %s » impossible.", e->ecrit);
            break;
        }
    }
    if (erreur) while (k > 0) grym_supprimer(m->a_ecrire[--k].chemin);
    return erreur;
}

static char *decrire_valeur_pour_type(const Valeur *v) {
    if (v->type == V_NOMBRE) {
        char *n = dec_afficher(&v->nombre);
        char *r = grym_formater("%s", n);
        free(n);
        return r;
    }
    if (v->type == V_OBJET) {
        return grym_formater("%s %s", v->objet->classe->feminin ? "une" : "un", v->objet->classe->nom);
    }
    return grym_dupliquer(nom_type(v->type));
}

static char *article_classe(const ClasseVM *c);
static int statut_publie(const struct Machine *m, const ClasseVM *c, size_t q);   /* 3.57 */

/* Un nombre au style demandé (§ 4.1) : l'apostrophe des milliers devient une espace insécable
 * (française, U+202F) ou disparaît (sans séparateur). */
/* point (3.158) : la marque décimale devient un point, dans un texte rendu (TEXTE_RENDU) quand une portée de langue qui
 * l'écrit ainsi est ouverte à l'exécution (point_decimal). */
static char *nombre_au_style(const Decimal *d, int style, int point) {
    char *s = dec_afficher(d);
    if (point) for (char *p = s; *p; p++) if (*p == ',') *p = '.';
    if (!style) return s;
    Chaine c = {0};
    for (const char *p = s; *p; p++) {
        if (*p == '\'') { if (style == 1) chaine_ajouter(&c, "\u202f"); continue; }
        char m[2] = { *p, 0 };
        chaine_ajouter(&c, m);
    }
    free(s);
    return chaine_rendre(&c);
}

/* Dit à l'interface la langue de session (son code), pour l'attribut lang de ses pages. */
static void signaler_langue(const Machine *m) {
    if (m->iface.langue) m->iface.langue(m->iface.contexte, langue_code(m->langue_session));
}

/* 3.158 (conception 7, § 4.2) : les portées de langue ouvertes se ferment jusqu'à en laisser profondeur ; sans portée, la
 * langue de rendu est la langue de session. Au point d'échec rattrapé (les portées ouvertes depuis l'essai), au début
 * d'un événement et au début et à la fin d'une exécution (toutes) : rien ne reste en mode allemand. */
static void rendus_fermer(Machine *m, size_t profondeur) {
    if (m->nb_rendus > profondeur) {
        m->langue_rendu = m->rendus[profondeur];
        m->nb_rendus = profondeur;
    }
    if (!m->nb_rendus) {
        m->langue_rendu = m->langue_session;
        m->texte_rendu = 0;
    }
}

/* 3.163 : un écran (ou une fiche) s'ouvre dans la langue de session, même dans un bloc « Dans la langue de x : » : ses
 * événements partent tous de la langue de session (ÉCRAN_ATTENDRE). Les portées ouvertes se mettent de côté à l'ouverture,
 * et reprennent à la fermeture : la suite du bloc est dans la langue de x. */
static void rendus_suspendre(Machine *m, RendusSuspendus *s) {
    s->nb = m->nb_rendus;
    s->langue = m->langue_rendu;
    s->texte = m->texte_rendu;
    s->pile = NULL;
    if (!s->nb) return;
    s->pile = grym_allouer(s->nb * sizeof *s->pile);
    memcpy(s->pile, m->rendus, s->nb * sizeof *s->pile);
    rendus_fermer(m, 0);
}

static void rendus_reprendre(Machine *m, RendusSuspendus *s) {
    if (s->nb) {
        if (m->cap_rendus < s->nb) {
            free(m->rendus);
            m->cap_rendus = s->nb;
            m->rendus = grym_allouer(m->cap_rendus * sizeof *m->rendus);
        }
        memcpy(m->rendus, s->pile, s->nb * sizeof *s->pile);
        m->nb_rendus = s->nb;
        m->langue_rendu = s->langue;
        m->texte_rendu = s->texte;
    }
    free(s->pile);
    s->pile = NULL;
    s->nb = 0;
}

/* Ce qui s'écrit maintenant est-il du texte rendu dans une portée explicite (le texte d'un document, l'objet et le texte
 * d'un courriel, les cellules et les titres d'un export) ? Seul celui-là prend le style de nombres et la date en toutes
 * lettres de la langue de rendu ; « suivi de », « {…} », les clés, « = », les chemins gardent ceux d'avant (règle de
 * sûreté, conception 7, § 4.2 ; registre de l'étape 7). */
static int en_texte_rendu(const Machine *m) { return m->nb_rendus && m->texte_rendu > 0; }

/* La langue d'« en toutes lettres » : sous TEXTE_RENDU 1, la langue de rendu, celle de session hors d'une portée (un texte
 * montré : Afficher, écran, document) ; ailleurs le français, quelle que soit la session : une conversion qui fait une clé,
 * un chemin, un courriel ou un export sans portée ne dépend jamais de la session (règle de sûreté, ruling 27 précisé). */
static Langue langue_des_lettres(const Machine *m) { return m->texte_rendu > 0 ? m->langue_rendu : LANGUE_FRANCAIS; }

/* Dans une portée explicite (« , en allemand ») seulement, les nombres prennent le style de la langue de rendu : le point
 * décimal en allemand, en italien et en anglais (CLDR 47 : de_CH, it_CH, en_CH) ; GrymoiR garde son apostrophe droite
 * pour grouper. Hors d'une portée, le style d'avant, quelle que soit la langue de session (règle de sûreté, § 4.2). */
static int point_decimal(const Machine *m) {
    return en_texte_rendu(m) && m->langue_rendu > LANGUE_FRANCAIS && m->langue_rendu <= LANGUE_ANGLAIS;
}

/* La langue que t nomme (son nom ou son code), si l'application la parle (3.128, 3.158) ; sinon LANGUE_AUCUNE et
 * *probleme, de sorte langue. Sans « L'application parle … », l'application parle français. */
static Langue langue_parlee(const Machine *m, const char *t, char **probleme) {
    const Langue l = langue_par_nom(t);
    int parlee = m->nb_langues == 0 && l == LANGUE_FRANCAIS;
    for (int k = 0; k < m->nb_langues; k++) parlee |= m->langues[k] == l;
    if (l == LANGUE_AUCUNE) {
        *probleme = grym_echec("langue", "« %s » n'est pas une langue connue (français, allemand, italien ou anglais).", t);
        return LANGUE_AUCUNE;
    }
    if (!parlee) {
        Chaine noms = {0};
        if (m->nb_langues == 0) chaine_ajouter(&noms, langue_nom(LANGUE_FRANCAIS));
        for (int k = 0; k < m->nb_langues; k++) {
            if (k) chaine_ajouter(&noms, k == m->nb_langues - 1 ? " et " : ", ");
            chaine_ajouter(&noms, langue_nom(m->langues[k]));
        }
        char *liste = chaine_rendre(&noms);
        *probleme = grym_echec("langue", "L'application ne parle pas %s : elle parle %s.", langue_nom(l), liste);
        free(liste);
        return LANGUE_AUCUNE;
    }
    return l;
}

static int traduction_comparer(const void *a, const void *b) {
    return strcmp(((const TraductionVM *)a)->cle, ((const TraductionVM *)b)->cle);
}

/* CATALOGUE (3.133) : « clé␟fr␟de␟it␟en » par texte, ␞ entre deux textes ; la constante copiée, coupée en place, triée. */
static void catalogue_charger(Machine *m, const char *t) {
    free(m->catalogue);
    free(m->traductions);
    m->catalogue = grym_dupliquer(t);
    size_t n = 1;
    for (const char *p = t; *p; p++) n += *p == '\x1e';
    m->traductions = grym_allouer(n * sizeof *m->traductions);
    m->nb_traductions = 0;
    for (char *ligne = m->catalogue; ligne; ) {
        char *fin = strchr(ligne, '\x1e');
        if (fin) *fin = '\0';
        TraductionVM x = { ligne, { "", "", "", "" } };
        char *p = strchr(ligne, '\x1f');
        if (p) *p++ = '\0';
        for (int l = 0; l < 4 && p; l++) {   /* le champ fr (rang 0) reste vide : la clé est le français */
            char *f = strchr(p, '\x1f');
            if (f) *f++ = '\0';
            x.texte[l] = p;
            p = f;
        }
        if (*x.cle) m->traductions[m->nb_traductions++] = x;
        ligne = fin ? fin + 1 : NULL;
    }
    qsort(m->traductions, m->nb_traductions, sizeof *m->traductions, traduction_comparer);
}

/* Le texte du développeur dans la langue de session (3.133, conception 7, § 4.2) : sa traduction, telle quelle ; le
 * français lui-même sans catalogue, sans entrée ou sans traduction dans cette langue (le repli toujours lisible). */
static const char *traduire(const Machine *m, const char *francais) {
    if (!m->nb_traductions || !francais || m->langue_rendu <= LANGUE_FRANCAIS || m->langue_rendu > LANGUE_ANGLAIS)
        return francais;
    const TraductionVM cle = { francais, { NULL, NULL, NULL, NULL } };
    const TraductionVM *x = bsearch(&cle, m->traductions, m->nb_traductions, sizeof *m->traductions, traduction_comparer);
    return x && *x->texte[m->langue_rendu] ? x->texte[m->langue_rendu] : francais;
}

/* Un libellé que GrymoiR montre de lui-même (3.138, conception 7, étape 3) : déduit d'un nom (« Numéro RCC », « Séances »,
 * « Nouvelle séance ») ou écrit par lui (« Total », « Supprimer ») ; le catalogue du développeur d'abord, puis la table
 * livrée (libelles.c), puis le français. La clé est le libellé français tel qu'il s'affiche, la phrase entière. */
static const char *libelle_affiche(const Machine *m, const char *francais) {
    if (!francais || m->langue_rendu <= LANGUE_FRANCAIS || m->langue_rendu > LANGUE_ANGLAIS) return francais;
    const char *x = traduire(m, francais);
    if (x != francais) return x;
    const char *livre = libelle_livre(m->langue_rendu, francais);
    return livre ? livre : francais;
}

/* « {1} : aucun » (une liste vide de la fiche) : le gabarit dans la langue de session, le libellé à la place de « {1} ».
 * En français, exactement « Libellé : aucun ». Alloué. */
static char *libelle_aucun(const Machine *m, const char *libelle) {
    const char *g = libelle_affiche(m, "{1} : aucun");
    const char *t = strstr(g, "{1}");
    if (!t) return grym_dupliquer(g);   /* un gabarit traduit sans « {1} » : tel quel */
    return grym_formater("%.*s%s%s", (int)(t - g), g, libelle, t + 3);
}

/* Le texte d'une valeur NUE, tel que « Afficher » l'écrit à son lecteur (conception 7, § 4.2) : vrai, faux et absent
 * dans la langue de session ; tout le reste comme texte_valeur. Seul « Afficher » d'une valeur l'emploie : « suivi de »,
 * « {…} », « vaut », « devient » et les clés gardent texte_valeur, qui ne dépend d'aucune langue. */
static char *texte_a_lire(const Machine *m, const Valeur *v) {
    if (v->type == V_BOOLEEN) return grym_dupliquer(v->vrai ? langue_vrai(m->langue_rendu) : langue_faux(m->langue_rendu));
    if (v->type == V_ABSENT) return grym_dupliquer(langue_absent(m->langue_rendu));
    return texte_valeur(m, v);
}

/* Le texte d'une valeur, tel que « Afficher » l'écrit (grammaire, § 4). */
static char *texte_valeur(const Machine *m, const Valeur *v) {
    switch (v->type) {
    case V_TEXTE:   return grym_dupliquer(v->texte);
    case V_BOOLEEN: return grym_dupliquer(v->vrai ? "vrai" : "faux");
    case V_ABSENT:  return grym_dupliquer("absent");
    case V_FICHIER: return decrire_fichier(v->fichier);
    case V_ANNEE:   return grym_formater("%ld", v->jours);   /* « 1747 », jamais « 1'747 » (§ 14.5) */
    case V_DATE:    return date_suisse(v->jours);
    case V_HEURE:   return grym_formater("%02ld:%02ld", v->jours / 60, v->jours % 60);   /* « 08:05 » (§ 14.7) */
    case V_OBJET:   return article_classe(v->objet->classe);
    case V_ENSEMBLE: {   /* ses éléments, séparés par « , » (§ 13.9) */
        Chaine c = {0};
        for (size_t k = 0; v->liste && k < v->liste->n; k++) {
            if (k) chaine_ajouter(&c, ", ");
            char *t = texte_valeur(m, &v->liste->valeurs[k]);
            chaine_ajouter(&c, t);
            free(t);
        }
        return chaine_rendre(&c);
    }
    case V_TABLE: {   /* « 7601 : 24, 7602 : 12 » (§ 13.11) */
        Chaine c = {0};
        for (size_t k = 0; v->liste && k + 1 < v->liste->n; k += 2) {
            if (k) chaine_ajouter(&c, ", ");
            char *cle = texte_valeur(m, &v->liste->valeurs[k]), *val = texte_valeur(m, &v->liste->valeurs[k + 1]);
            chaine_ajouter(&c, cle);
            chaine_ajouter(&c, " : ");
            chaine_ajouter(&c, val);
            free(cle);
            free(val);
        }
        return chaine_rendre(&c);
    }
    case V_LIGNE: {   /* ses cellules, séparées par « ; » (§ 15.5) */
        const char *p = v->texte ? strchr(v->texte, '\x1e') : NULL;
        char *t = grym_dupliquer(p ? p + 1 : "");
        Chaine c = {0};
        char un[2] = { 0, 0 };
        for (const char *q = t; *q; q++) {
            if (*q == '\x1f') chaine_ajouter(&c, " ; ");
            else if (*q == '\x1e') chaine_ajouter(&c, " / ");
            else { un[0] = *q; chaine_ajouter(&c, un); }
        }
        free(t);
        return chaine_rendre(&c);
    }
    default:        return nombre_au_style(&v->nombre, m->style, point_decimal(m));
    }
}

/* Réponse de l'utilisateur (grammaire, § 17) : la ligne tapée, lue selon le type demandé.
 * *probleme reçoit le message de relance ; la valeur n'est pas rendue. */
/* l : la langue des messages. mots_de_session : une personne a tapé la ligne (une question, un formulaire, une zone) ; oui ou
 * non s'y écrit aussi dans la langue de session (3.148). 0 pour une valeur que le programme calcule (« en vrai ou faux »)
 * ou que l'interface code elle-même : elle ne dépend jamais de la langue de session. */
static int lire_reponse(Langue l, int mots_de_session, const char *type, const char *ligne, Valeur *v, char **probleme) {
    while (*ligne == ' ' || *ligne == '\t') ligne++;
    size_t n = strlen(ligne);
    while (n && (ligne[n - 1] == ' ' || ligne[n - 1] == '\t')) n--;
    char *t = grym_formater("%.*s", (int)n, ligne);
    if (type_textuel(type)) {
        *v = vi_texte(t);
        free(t);
        return 1;
    }
    if (!n) {
        free(t);
        *probleme = grym_dire(l, "Une réponse est attendue.");
        return 0;
    }
    if (strcmp(type, "vrai ou faux") == 0) {
        for (char *p = t; *p; p++) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
        int oui = strcmp(t, "oui") == 0 || strcmp(t, "vrai") == 0;
        int non = strcmp(t, "non") == 0 || strcmp(t, "faux") == 0;
        /* 3.148 : aussi les mots de la langue de session, que sa relance promet (« Antworten Sie mit Ja oder Nein. ») ; la
           valeur reste un booléen. « sÌ » : la capitale accentuée n'est pas abaissée ci-dessus (ASCII seulement). */
        if (!mots_de_session) {}
        else if (l == LANGUE_ALLEMAND) { oui |= strcmp(t, "ja") == 0; non |= strcmp(t, "nein") == 0; }
        else if (l == LANGUE_ITALIEN) {
            oui |= strcmp(t, "sì") == 0 || strcmp(t, "sÌ") == 0 || strcmp(t, "si") == 0;
            non |= strcmp(t, "no") == 0;
        } else if (l == LANGUE_ANGLAIS) { oui |= strcmp(t, "yes") == 0; non |= strcmp(t, "no") == 0; }
        free(t);
        if (!oui && !non) {
            /* une conversion n'accepte que oui, non, vrai, faux : sa phrase ne promet pas « Ja oder Nein » (français,
               donc enveloppée si elle arrête le programme ; la sorte reste « lecture ») */
            *probleme = grym_echec_dire(mots_de_session ? l : LANGUE_FRANCAIS, "lecture", "Réponds par oui ou non.");
            return 0;
        }
        *v = vi_booleen(oui);
        return 1;
    }
    if (strcmp(type, "heure") == 0) {   /* « 14:30 », « 8:05 » (§ 14.7) */
        long mi = 0;
        int bon = heure_lire(t, &mi);
        if (!bon) {   /* une saisie : « 13h30 », « 13.30 », « 13 30 », « 1330 », « 930 », « 13h » (2.54) */
            char h[8] = "";
            size_t n = 0, chiffres = 0, seps = 0;
            for (const char *p = t; *p && n < sizeof h - 2; p++) {
                if (*p >= '0' && *p <= '9') { h[n++] = *p; chiffres++; }
                else if ((*p == 'h' || *p == 'H' || *p == '.' || *p == ' ') && !seps && chiffres) { h[n++] = ':'; seps++; }
                else { chiffres = 99; break; }
            }
            h[n] = '\0';
            if (chiffres < 99) {
                char r[sizeof h + 2];   /* h et « 00 » : « 13h » donne « 13:00 » */
                if (seps && n > 0 && h[n - 1] == ':') snprintf(r, sizeof r, "%s00", h);              /* « 13h » */
                else if (!seps && (chiffres == 3 || chiffres == 4))                                 /* « 1330 », « 930 » */
                    snprintf(r, sizeof r, "%.*s:%s", (int)(chiffres - 2), h, h + chiffres - 2);
                else snprintf(r, sizeof r, "%s", h);
                bon = heure_lire(r, &mi);
            }
        }
        if (!bon) *probleme = grym_echec_dire(l, "lecture", "« %s » n'est pas une heure : écris heures:minutes (14:30).", t);
        else *v = valeur_heure(mi);
        free(t);
        return bon;
    }
    /* nombres et dates : les règles du lexeur (§ 1.2, § 14.1) */
    char *erreur = NULL;
    Lexeur *lx = lexeur_creer(t, strlen(t), &erreur);
    free(erreur);
    int date = strcmp(type, "date") == 0;
    int negatif = 0, bon = lx != NULL;
    Jeton j = { 0 }, f = { 0 };
    if (bon) {
        j = lexeur_suivant(lx);
        if (!date && j.type == J_MOINS) { negatif = 1; jeton_liberer(&j); j = lexeur_suivant(lx); }
        f = lexeur_suivant(lx);
        bon = j.type == (date ? J_DATE : J_NOMBRE) && f.type == J_FIN;
    }
    char *valeur = bon ? grym_dupliquer(j.valeur) : NULL;
    if (lx) { jeton_liberer(&j); jeton_liberer(&f); lexeur_detruire(lx); }
    if (!bon) {
        *probleme = grym_echec_dire(l, "lecture", date ? "« %s » n'est pas une date : écris jour.mois.année (21.09.2026)."
                                                : "« %s » n'est pas un nombre.", t);
        free(t);
        free(valeur);
        return 0;
    }
    if (date) {
        long jours = 0;
        date_lire_iso(valeur, &jours);
        *v = vi_date(jours);
    } else {
        char *canonique = negatif ? grym_formater("-%s", valeur) : grym_dupliquer(valeur);
        Decimal d = dec_depuis_canonique(canonique);
        free(canonique);
        long a = 0;
        int entier = strcmp(type, "nombre entier") == 0, an = strcmp(type, "année") == 0;
        if ((entier || an) && !dec_est_entier(&d)) {
            *probleme = grym_echec_dire(l, "lecture", "« %s » n'est pas un nombre entier.", t);
            dec_liberer(&d);
            free(t);
            free(valeur);
            return 0;
        }
        if (an && !dec_en_long_borne(&d, 1, 9999, &a)) {
            *probleme = grym_echec_dire(l, "lecture", "« %s » n'est pas une année : de 1 à 9999.", t);
            dec_liberer(&d);
            free(t);
            free(valeur);
            return 0;
        }
        if (an) { dec_liberer(&d); *v = vi_annee(a); }
        else *v = valeur_nombre(d);
    }
    free(t);
    free(valeur);
    return 1;
}

/* Une question valide ce qui la précède (grammaire, § 17) : fichiers en attente, puis base, puis
 * le journal se vide. Le verrou de la base reprend après la réponse. */
static void ranger_langue(Machine *m);   /* 3.143 */
static char *valider_jusqu_ici(Machine *m, Chaine *sortie) {
    (void)sortie;
    if (m->ecran_evenement && m->base && base_modifiee(m->base))
        /* l'événement d'un écran a écrit dans la base (« Enregistrer ») : ce qui y était saisi est gardé (2.67) ; l'écran
           peut être sous celui que l'événement vient d'ouvrir */
        for (EcranVM *e = m->ecran; e; e = e->dessous)
            if (e->numero == m->ecran_evenement) { e->modifie = 0; break; }
    if (m->nb_a_ecrire) {
        char *erreur = ecrire_sur_le_disque(m);
        if (erreur) return erreur;
        m->fichiers_prevus = 1;
        vider_ecritures(m);
    }
    if (m->base) {
        char *erreur = NULL;
        if (!base_valider(m->base, &erreur)) return erreur;
        if (m->en_echeance && m->echeance_prise) m->echeance_validee = 1;   /* 3.64 : sa marque est écrite pour de bon */
        ranger_langue(m);   /* 3.143 : hors de la transaction, qui vient d'être validée */
    }
    valider(m);
    m->epoque++;   /* ce qui s'écrit ensuite repasse au journal : une erreur l'annulera */
    return NULL;
}



/* ---------------------------------------------------------------- */
/* XML déclaré (2.46)                                               */
/* ---------------------------------------------------------------- */

static void xml_echapper(Chaine *c, const char *t, int attribut) {
    for (const char *p = t; *p; p++) {
        char x[2] = { *p, 0 };
        if (*p == '&') chaine_ajouter(c, "&amp;");
        else if (*p == '<') chaine_ajouter(c, "&lt;");
        else if (*p == '>') chaine_ajouter(c, "&gt;");
        else if (attribut && *p == '"') chaine_ajouter(c, "&quot;");
        else chaine_ajouter(c, x);
    }
}

/* Une valeur dans un XML : un texte tel quel, un nombre canonique (1234.5), une date AAAA-MM-JJ, vrai ou faux en
 * true/false. NULL et *probleme sinon. */
static char *xml_texte(const Machine *m, const Valeur *v, char **probleme) {
    switch (v->type) {
    case V_TEXTE: return grym_dupliquer(v->texte);
    case V_NOMBRE: return dec_canonique(&v->nombre);
    case V_BOOLEEN: return grym_dupliquer(v->vrai ? "true" : "false");
    case V_DATE: {
        int an, mo, jo;
        date_civile(v->jours, &an, &mo, &jo);
        return grym_formater("%04d-%02d-%02d", an, mo, jo);
    }
    default:
        (void)m;
        *probleme = grym_dupliquer("Un XML porte des textes, des nombres, des dates, vrai ou faux.");
        return NULL;
    }
}

static void xml_retrait(Machine *m) {
    chaine_ajouter(m->xml, "\n");
    for (size_t k = 0; k < m->xml_n; k++) chaine_ajouter(m->xml, "  ");
}

static void xml_ouvrir(Machine *m, const char *nom) {
    if (m->xml_balise) chaine_ajouter(m->xml, ">");
    if (m->xml_n) { m->xml_enfants[m->xml_n - 1] = 2; xml_retrait(m); }
    chaine_ajouter(m->xml, "<");
    chaine_ajouter(m->xml, nom);
    char **p = grym_allouer((m->xml_n + 1) * sizeof *p);
    int *e = grym_allouer((m->xml_n + 1) * sizeof *e);
    for (size_t k = 0; k < m->xml_n; k++) { p[k] = m->xml_pile[k]; e[k] = m->xml_enfants[k]; }
    free(m->xml_pile);
    free(m->xml_enfants);
    m->xml_pile = p;
    m->xml_enfants = e;
    m->xml_pile[m->xml_n] = grym_dupliquer(nom);
    m->xml_enfants[m->xml_n++] = 0;
    m->xml_balise = 1;
}

static void xml_fermer(Machine *m) {
    char *nom = m->xml_pile[--m->xml_n];
    const int enfants = m->xml_enfants[m->xml_n];
    if (m->xml_balise) chaine_ajouter(m->xml, "/>");
    else {
        if (enfants == 2) xml_retrait(m);
        chaine_ajouter(m->xml, "</");
        chaine_ajouter(m->xml, nom);
        chaine_ajouter(m->xml, ">");
    }
    m->xml_balise = 0;
    free(nom);
}

/* ---------------------------------------------------------------- */
/* Calendrier déclaré (3.63 ; iCalendar, RFC 5545)                  */
/* ---------------------------------------------------------------- */

/* Le calendrier en cours d'écriture. Les instructions sont celles du XML (I_XML_DEBUT … I_XML_FIN) : la « racine » qui
 * commence par \x1f annonce un calendrier, son nom derrière. Un événement se remplit ligne à ligne, puis s'écrit d'un
 * coup à sa fermeture, une fois vérifié. */
/* Un moment écrit (« 20261128T130000Z ») : 17 octets suffisent pour une vraie date ; 64 couvrent tout ce que les champs
 * d'un struct tm peuvent valoir, et gcc ne craint plus de troncature (3.64). */
enum { CAL_MOMENT = 64 };

typedef struct CalEcrit {
    Chaine sortie;
    char *nom;
    int ouvert;              /* dans « l'événement : » */
    char *uid, *titre, *lieu, *description;
    int debut, fin;          /* 0 : pas dit ; 1 : un jour entier ; 2 : un jour et une heure */
    long debut_jours, debut_minutes, fin_jours, fin_minutes;
    int a_duree;
    long duree;
} CalEcrit;

static void cal_vider_evenement(CalEcrit *c) {
    free(c->uid); free(c->titre); free(c->lieu); free(c->description);
    c->uid = c->titre = c->lieu = c->description = NULL;
    c->ouvert = c->debut = c->fin = c->a_duree = 0;
}

static void cal_oublier(Machine *m) {
    if (!m->cal) return;
    cal_vider_evenement(m->cal);
    free(chaine_rendre(&m->cal->sortie));
    free(m->cal->nom);
    free(m->cal);
    m->cal = NULL;
}

/* Une ligne « NOM:valeur », pliée à 75 octets (RFC 5545, § 3.1), jamais au milieu d'un caractère UTF-8, finie par CRLF.
 * texte : la valeur est un texte, ses « \\ », « ; », « , » et retours à la ligne s'échappent (§ 3.3.11). */
static void cal_ligne_ecrire(Chaine *c, const char *nom, const char *valeur, int texte) {
    Chaine l = {0};
    chaine_ajouter(&l, nom);
    chaine_ajouter(&l, ":");
    for (const char *p = valeur; *p; p++) {
        char u[3] = { *p, 0, 0 };
        if (texte && (*p == '\\' || *p == ';' || *p == ',')) { u[0] = '\\'; u[1] = *p; }
        else if (*p == '\n') { u[0] = '\\'; u[1] = 'n'; }
        else if (*p == '\r') continue;
        chaine_ajouter(&l, u);
    }
    size_t dans_ligne = 0;
    for (size_t k = 0; k < l.n; ) {
        size_t n = 1;   /* un caractère entier : son premier octet et ses octets de suite (10xxxxxx) */
        while (k + n < l.n && ((unsigned char)l.d[k + n] & 0xC0) == 0x80) n++;
        if (dans_ligne + n > 75) { chaine_ajouter(c, "\r\n "); dans_ligne = 1; }
        char *morceau = grym_formater("%.*s", (int)n, l.d + k);
        chaine_ajouter(c, morceau);
        free(morceau);
        dans_ligne += n;
        k += n;
    }
    chaine_ajouter(c, "\r\n");
    free(chaine_rendre(&l));
}

/* Un jour et une heure de l'ordinateur, en temps universel : « 20261128T130000Z ». *instant reçoit le moment, pour
 * comparer et ajouter. 0 si l'ordinateur ne sait pas le convertir. */
static int cal_utc(long jours, long minutes, char sortie[CAL_MOMENT], time_t *instant) {
    int an, mo, jo;
    date_civile(jours, &an, &mo, &jo);
    struct tm l;
    memset(&l, 0, sizeof l);
    l.tm_year = an - 1900;
    l.tm_mon = mo - 1;
    l.tm_mday = jo;
    l.tm_hour = (int)(minutes / 60);
    l.tm_min = (int)(minutes % 60);
    l.tm_isdst = -1;
    const time_t t = mktime(&l);
    if (t == (time_t)-1) return 0;
    if (instant) *instant = t;
    if (sortie) {
        const struct tm *u = gmtime(&t);
        if (!u) return 0;
        snprintf(sortie, CAL_MOMENT, "%04d%02d%02dT%02d%02d%02dZ", (u->tm_year + 1900) % 10000, u->tm_mon + 1, u->tm_mday, u->tm_hour,
                 u->tm_min, u->tm_sec);
    }
    return 1;
}

static void cal_instant(time_t t, char sortie[CAL_MOMENT]) {
    const struct tm *u = gmtime(&t);
    if (u) snprintf(sortie, CAL_MOMENT, "%04d%02d%02dT%02d%02d%02dZ", (u->tm_year + 1900) % 10000, u->tm_mon + 1, u->tm_mday, u->tm_hour,
                    u->tm_min, u->tm_sec);
    else sortie[0] = 0;
}

/* Une ligne d'un événement reçoit sa valeur. nom : « identifiant », « début », « début à », « durée », « fin », « fin à »,
 * « titre », « lieu », « description ». NULL, ou le refus (à libérer). */
static char *cal_poser(Machine *m, const char *nom, const Valeur *v) {
    CalEcrit *c = m->cal;
    if (!c->ouvert) return grym_formater("« %s » s'écrit dans un événement : « l'événement : ».", nom);
    const int heure_de_debut = strcmp(nom, "début à") == 0, heure_de_fin = strcmp(nom, "fin à") == 0;
    if (heure_de_debut || heure_de_fin) {   /* l'heure qui suit le jour ; absente, l'événement reste d'un jour entier */
        int *quoi = heure_de_debut ? &c->debut : &c->fin;
        if (v->type == V_ABSENT || !*quoi) return NULL;
        if (v->type != V_HEURE)
            return grym_formater("%s d'un événement est une date, ou une date et une heure : « %s : la date à 14:00 ».",
                                 heure_de_debut ? "Le début" : "La fin", heure_de_debut ? "le début" : "la fin");
        *quoi = 2;
        *(heure_de_debut ? &c->debut_minutes : &c->fin_minutes) = v->jours;
        return NULL;
    }
    if (strcmp(nom, "début") == 0 || strcmp(nom, "fin") == 0) {
        const int d = nom[0] == 'd';
        if (d ? c->debut : c->fin) return grym_formater("L'événement a déjà %s.", d ? "son début" : "sa fin");
        if (v->type == V_ABSENT) return NULL;
        if (v->type != V_DATE)
            return grym_formater("%s d'un événement est une date, ou une date et une heure : « %s : la date à 14:00 ».",
                                 d ? "Le début" : "La fin", d ? "le début" : "la fin");
        *(d ? &c->debut : &c->fin) = 1;
        *(d ? &c->debut_jours : &c->fin_jours) = v->jours;
        return NULL;
    }
    if (strcmp(nom, "durée") == 0) {
        if (c->a_duree) return grym_dupliquer("L'événement a déjà sa durée.");
        if (v->type == V_ABSENT) return NULL;
        long n = 0;
        if (v->type == V_NOMBRE && dec_est_entier(&v->nombre)) {
            char *t = dec_canonique(&v->nombre);
            char *fin = NULL;
            if (strlen(t) <= 7) n = strtol(t, &fin, 10);   /* « 60 », « 60.0 » : la partie entière suffit */
            free(t);
        }
        if (n <= 0 || n > 60L * 24 * 366)
            return grym_dupliquer("La durée d'un événement est un nombre entier de minutes, supérieur à zéro.");
        c->a_duree = 1;
        c->duree = n;
        return NULL;
    }
    if (strcmp(nom, "identifiant") == 0) {
        if (c->uid) return grym_dupliquer("L'événement a déjà son identifiant.");
        if (v->type == V_ABSENT) return NULL;
        if (v->type == V_OBJET && v->objet && v->objet->id > 0) {
            /* stable d'une écriture à l'autre : l'entité et l'identifiant en base, qui n'est jamais réattribué (§ 16.3) */
            c->uid = grym_formater("%s-%ld@grymoir", v->objet->classe->nom, v->objet->id);
            for (char *p = c->uid; *p; p++) if (*p == ' ') *p = '-';
            return NULL;
        }
        if (v->type == V_TEXTE && v->texte[0]) { c->uid = grym_dupliquer(v->texte); return NULL; }
        return grym_dupliquer("L'identifiant d'un événement est un objet conservé ou un texte.");
    }
    char **ou = strcmp(nom, "titre") == 0 ? &c->titre : strcmp(nom, "lieu") == 0 ? &c->lieu : &c->description;
    if (*ou) return grym_formater("L'événement a déjà %s.", ou == &c->titre ? "son titre" : ou == &c->lieu ? "son lieu" : "sa description");
    if (v->type == V_ABSENT) return NULL;
    if (v->type == V_OBJET || v->type == V_FICHIER || v->type == V_LISTE || v->type == V_ENSEMBLE || v->type == V_TABLE || v->type == V_LIGNE)
        return grym_formater("« %s » d'un événement est un texte, un nombre, une date ou une heure.", nom);
    *ou = texte_valeur(m, v);
    return NULL;
}

/* L'événement se ferme : vérifié, puis écrit. estampille : le moment de l'écriture, en temps universel (DTSTAMP). */
static char *cal_fermer(Machine *m, const char *estampille) {
    CalEcrit *c = m->cal;
    if (!c->uid) return grym_dupliquer("Un événement a son identifiant : sans lui, le téléphone le dédouble à chaque lecture.");
    if (!c->debut) return grym_dupliquer("Un événement a son début : « le début : la date à l'heure ».");
    if (c->a_duree && c->fin) return grym_dupliquer("Un événement a sa durée ou sa fin, pas les deux.");
    if (c->fin && c->fin != c->debut)
        return grym_dupliquer("Le début et la fin d'un événement vont ensemble : deux jours entiers, ou deux moments avec leur heure.");
    if (c->a_duree && c->debut == 1)
        return grym_dupliquer("Un événement d'un jour entier n'a pas de durée : donne l'heure de son début (« le début : la date à "
                              "14:00 »), ou sa fin.");
    char debut[CAL_MOMENT] = "", fin[CAL_MOMENT] = "";
    if (c->debut == 1) {
        int an, mo, jo;
        date_civile(c->debut_jours, &an, &mo, &jo);
        snprintf(debut, sizeof debut, "%04d%02d%02d", an % 10000, mo, jo);
        if (c->fin) {   /* le dernier jour compris : la norme veut le lendemain (DTEND est exclu, § 3.6.1) */
            if (c->fin_jours < c->debut_jours) return grym_dupliquer("La fin de l'événement précède son début.");
            date_civile(c->fin_jours + 1, &an, &mo, &jo);
            snprintf(fin, sizeof fin, "%04d%02d%02d", an % 10000, mo, jo);
        }
    } else {
        time_t t0 = 0, t1 = 0;
        if (!cal_utc(c->debut_jours, c->debut_minutes, debut, &t0)) return grym_dupliquer("Le début de l'événement ne se convertit pas en temps universel.");
        if (c->fin) {
            if (!cal_utc(c->fin_jours, c->fin_minutes, fin, &t1)) return grym_dupliquer("La fin de l'événement ne se convertit pas en temps universel.");
            if (t1 < t0) return grym_dupliquer("La fin de l'événement précède son début.");
        } else if (c->a_duree) cal_instant(t0 + (time_t)c->duree * 60, fin);
    }
    Chaine *s = &c->sortie;
    chaine_ajouter(s, "BEGIN:VEVENT\r\n");
    cal_ligne_ecrire(s, "UID", c->uid, 1);
    cal_ligne_ecrire(s, "DTSTAMP", estampille, 0);
    cal_ligne_ecrire(s, c->debut == 1 ? "DTSTART;VALUE=DATE" : "DTSTART", debut, 0);
    if (fin[0]) cal_ligne_ecrire(s, c->debut == 1 ? "DTEND;VALUE=DATE" : "DTEND", fin, 0);
    if (c->titre) cal_ligne_ecrire(s, "SUMMARY", c->titre, 1);
    if (c->lieu) cal_ligne_ecrire(s, "LOCATION", c->lieu, 1);
    if (c->description) cal_ligne_ecrire(s, "DESCRIPTION", c->description, 1);
    chaine_ajouter(s, "END:VEVENT\r\n");
    cal_vider_evenement(c);
    return NULL;
}

static void xml_oublier(Machine *m) {   /* une erreur au milieu : le XML en cours est abandonné */
    cal_oublier(m);
    while (m->xml_n) free(m->xml_pile[--m->xml_n]);
    free(m->xml_pile);
    free(m->xml_enfants);
    m->xml_pile = NULL;
    m->xml_enfants = NULL;
    if (m->xml) { free(chaine_rendre(m->xml)); free(m->xml); m->xml = NULL; }
    m->xml_balise = 0;
}


/* « Sauvegarder la base dans p, une par jour passé. » (2.53) : des copies « p-AAAA-MM-JJ-HHMM[ (n)].ext » ; pour chaque
 * jour avant aujourd'hui, la plus récente reste, les autres s'effacent ; aucun autre fichier n'est touché. */
static int copie_du_jour(const char *nom, const char *prefixe, char date[11], long *cle) {
    const size_t lp = strlen(prefixe);
    if (strncmp(nom, prefixe, lp) != 0 || nom[lp] != '-') return 0;
    const char *p = nom + lp + 1;
    for (int k = 0; k < 15; k++) {
        const int tiret = k == 4 || k == 7 || k == 10;
        if (tiret ? p[k] != '-' : !isdigit((unsigned char)p[k])) return 0;
    }
    memcpy(date, p, 10);
    date[10] = '\0';
    long rang = 1;
    const char *q = p + 15;
    if (q[0] == ' ' && q[1] == '(') {
        char *fin = NULL;
        rang = strtol(q + 2, &fin, 10);
        if (!fin || *fin != ')' || rang < 2) return 0;
        q = fin + 1;
    }
    if (strcmp(q, ".coffre") != 0 && strcmp(q, ".grymd") != 0) return 0;
    *cle = atol(p + 11) * 1000 + rang;
    return 1;
}

static void garder_une_par_jour(const char *dossier, const char *prefixe, const char *aujourdhui) {
    DIR *d = opendir(dossier);
    if (!d) return;
    char **noms = NULL, (*dates)[11] = NULL;
    long *cles = NULL;
    size_t n = 0;
    for (struct dirent *e; (e = readdir(d)) != NULL;) {
        char date[11];
        long cle;
        if (!copie_du_jour(e->d_name, prefixe, date, &cle) || strcmp(date, aujourdhui) >= 0) continue;
        noms = realloc(noms, (n + 1) * sizeof *noms);
        dates = realloc(dates, (n + 1) * sizeof *dates);
        cles = realloc(cles, (n + 1) * sizeof *cles);
        noms[n] = grym_dupliquer(e->d_name);
        memcpy(dates[n], date, 11);
        cles[n++] = cle;
    }
    closedir(d);
    for (size_t i = 0; i < n; i++) {
        int plus_recente = 0;   /* une autre copie du même jour, plus tardive : celle-ci s'efface */
        for (size_t j = 0; j < n && !plus_recente; j++) plus_recente = j != i && !strcmp(dates[i], dates[j]) && cles[j] > cles[i];
        if (plus_recente) {
            char *chemin = grym_formater("%s/%s", dossier, noms[i]);
            grym_supprimer(chemin);
            free(chemin);
        }
    }
    for (size_t i = 0; i < n; i++) free(noms[i]);
    free(noms);
    free(dates);
    free(cles);
}

/* ---------------------------------------------------------------- */
/* Envoi à un service web (2.42)                                    */
/* ---------------------------------------------------------------- */

/* https://, ou http:// vers la machine elle-même (127.0.0.1, localhost : un service local, les essais). */
static Valeur vi_texte_pris(char *t) {
    Valeur v = vi_texte(t);
    free(t);
    return v;
}

static int adresse_envoyable(const char *u) {
    if (!strncmp(u, "https://", 8)) return 1;
    return !strncmp(u, "http://127.0.0.1", 16) || !strncmp(u, "http://localhost", 16) || !strncmp(u, "http://[::1]", 12);
}

/* Une valeur envoyée, en JSON : texte, nombre, vrai ou faux, date (AAAA-MM-JJ), absent (null), un ensemble (une liste). */
static char *valeur_en_json(const Machine *m, const Valeur *v, Chaine *c) {
    switch (v->type) {
    case V_ABSENT: chaine_ajouter(c, "null"); return NULL;
    case V_BOOLEEN: chaine_ajouter(c, v->vrai ? "true" : "false"); return NULL;
    case V_NOMBRE: {
        char *t = dec_canonique(&v->nombre);
        chaine_ajouter(c, t);
        free(t);
        return NULL;
    }
    case V_DATE: {
        int an, mo, jo;
        date_civile(v->jours, &an, &mo, &jo);
        char *t = grym_formater("\"%04d-%02d-%02d\"", an, mo, jo);
        chaine_ajouter(c, t);
        free(t);
        return NULL;
    }
    case V_TEXTE: json_ecrire_texte(c, v->texte); return NULL;
    case V_ENSEMBLE: {   /* une liste JSON, dans l'ordre d'arrivée (2.79) : « « text » : les textes » pour DeepL */
        chaine_ajouter(c, "[");
        for (size_t k = 0; v->liste && k < v->liste->n; k++) {
            if (v->liste->valeurs[k].type == V_OBJET || v->liste->valeurs[k].type == V_ENSEMBLE)
                return grym_dupliquer("Un ensemble envoyé porte des textes, des nombres, des dates, vrai ou faux.");
            if (k) chaine_ajouter(c, ",");
            char *e = valeur_en_json(m, &v->liste->valeurs[k], c);
            if (e) return e;
        }
        chaine_ajouter(c, "]");
        return NULL;
    }
    default: {
        (void)m;
        return grym_dupliquer("Un envoi porte des textes, des nombres, des dates, vrai ou faux.");
    }
    }
}

static void pourcent_encoder(Chaine *c, const char *t) {
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) {
        if (isalnum(*p) || *p == '-' || *p == '_' || *p == '.' || *p == '~') {
            char x[2] = { (char)*p, 0 };
            chaine_ajouter(c, x);
        } else {
            char x[4];
            snprintf(x, sizeof x, "%%%02X", *p);
            chaine_ajouter(c, x);
        }
    }
}

/* « le champ « a.b.0 » de r » : les objets par leur clé, les tableaux par leur rang (0 le premier). Dans un XML (2.84),
 * un élément seul est aussi son propre rang 0, et un nom dans un élément répété se lit dans le premier. */
static const Json *json_suivre(const Json *j, const char *chemin, int xml) {
    char *c = grym_dupliquer(chemin);
    const Json *r = j;
    char *reste = c;
    for (char *p = reste; r && p; ) {
        char *point = strchr(p, '.');
        if (point) *point = '\0';
        char *fin = NULL;
        long k = strtol(p, &fin, 10);
        int rang = *p && fin && !*fin && k >= 0;
        if (r->type == JSON_TABLEAU) {
            if (rang) r = (size_t)k < r->nb ? r->elements[k] : NULL;
            else r = xml && r->nb ? json_champ(r->elements[0], p) : NULL;
        } else if (xml && rang) r = k == 0 ? r : NULL;
        else r = json_champ(r, p);
        p = point ? point + 1 : NULL;
    }
    free(c);
    return r;
}

/* Un moment écrit comme dans un calendrier (3.62 ; RFC 5545, § 3.3.4 et 3.3.5), en date et en minutes du jour dans le
 * fuseau de l'ordinateur : « 20261128T130000Z » (UTC, converti), « 20261128T130000 » (sans fuseau : l'heure de
 * l'ordinateur, telle quelle), « TZID=Europe/Zurich:20261128T130000 » (seulement si ce fuseau est celui de l'ordinateur),
 * « 20261128 » (un jour entier). Rend 0 si le texte n'a pas cette forme (l'appelant essaie la forme ISO 8601) ; 1 un
 * moment ; 2 un jour entier ; avec *refus (à libérer) quand la forme y est mais ne se convertit pas. */
static int moment_de_calendrier(const char *p, long *jours, long *minutes, char **refus) {
    char *fuseau = NULL;
    if (strncmp(p, "TZID=", 5) == 0) {
        const char *deux = strchr(p + 5, ':');
        if (!deux) return 0;
        fuseau = grym_formater("%.*s", (int)(deux - p - 5), p + 5);
        p = deux + 1;
    }
    size_t n = 0;
    while (p[n] >= '0' && p[n] <= '9') n++;
    int an, mo, jo, h = 0, mi = 0, s = 0;
    if (n != 8 || sscanf(p, "%4d%2d%2d", &an, &mo, &jo) != 3) { free(fuseau); return 0; }
    int sorte = 2, utc = 0;
    if (p[8] == 'T') {
        size_t k = 9;
        while (p[k] >= '0' && p[k] <= '9') k++;
        if (k != 15 || sscanf(p + 9, "%2d%2d%2d", &h, &mi, &s) != 3) { free(fuseau); return 0; }
        utc = p[15] == 'Z' || p[15] == 'z';
        if (p[15 + utc]) { free(fuseau); return 0; }
        sorte = 1;
    } else if (p[8]) { free(fuseau); return 0; }
    if (mo < 1 || mo > 12 || jo < 1 || jo > 31 || h > 23 || mi > 59 || s > 60) { free(fuseau); return 0; }
    if (fuseau && !utc) {
        char *local = grym_fuseau_local();
        if (!local) *refus = grym_formater("Le fuseau « %s » ne se compare pas à celui de l'ordinateur sur ce système : GrymoiR ne "
                                           "le convertit pas encore.", fuseau);
        else if (strcmp(local, fuseau) != 0)
            *refus = grym_formater("Le fuseau « %s » n'est pas celui de l'ordinateur (« %s ») : GrymoiR ne le convertit pas encore.",
                                   fuseau, local);
        free(local);
    }
    free(fuseau);
    if (*refus) return sorte;
    if (utc) {
        const time_t tt = (time_t)((long long)(date_jours(an, mo, jo) - date_jours(1970, 1, 1)) * 86400LL + h * 3600LL + mi * 60LL + s);
        const struct tm l = *localtime(&tt);
        *jours = date_jours(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday);
        *minutes = l.tm_hour * 60L + l.tm_min;
    } else {
        *jours = date_jours(an, mo, jo);
        *minutes = h * 60L + mi;
    }
    return sorte;
}

/* Le document que lisent « le champ » et ses listes : la réponse d'un envoi (un texte) ou un fichier ; du JSON, ou du XML
 * dès son premier caractère « < » (2.84). NULL et *probleme sinon. */
static Json *document_lu(const Valeur *r, const char *chemin, int *xml, char **probleme) {
    const char *t = NULL;
    size_t n = 0;
    if (r->type == V_TEXTE) { t = r->texte; n = strlen(t); }
    else if (r->type == V_FICHIER) {
        char *e = NULL;
        t = (const char *)octets_du_fichier(r->fichier, &e);
        if (!t) { *probleme = e ? e : grym_dupliquer("Le fichier ne se lit pas."); return NULL; }
        free(e);
        n = r->fichier->taille;
    } else {
        *probleme = grym_dupliquer("« le champ « … » de » lit un texte (la réponse d'un envoi) ou un fichier.");
        return NULL;
    }
    char *illisible = NULL;
    Json *j;
    if (json_est_icalendar(t, n)) {   /* 3.62 : un calendrier se lit comme un XML (*xml vaut 2) */
        *xml = 2;
        j = json_depuis_icalendar(t, n, &illisible);
        if (!j) { *probleme = grym_formater("Ce n'est pas un calendrier lisible : « %s » ne s'y lit pas. %s", chemin, illisible); free(illisible); }
        return j;
    }
    *xml = json_est_xml(t, n);
    if (*xml) {
        j = json_depuis_xml(t, n, &illisible);
        if (!j) { *probleme = grym_formater("Ce n'est pas un XML lisible : « %s » ne s'y lit pas. %s", chemin, illisible); free(illisible); }
        return j;
    }
    j = json_lire(t, n, &illisible);
    if (!j) {
        free(illisible);
        *probleme = grym_formater(r->type == V_FICHIER ? "Ce fichier n'est ni du JSON ni du XML : « %s » ne s'y lit pas."
                                                        : "La réponse n'est pas du JSON : « %s » ne s'y lit pas.", chemin);
    }
    return j;
}

static Valeur table_vide(void);
static long table_rang(const Valeur *t, const Valeur *x);
static void table_ajouter(Valeur *t, Valeur k, Valeur v);
static Valeur liste_vide(void);

/* Un nombre JSON (« 12.50 », « -0.05 », « 5e-7 », « 1E+3 ») dans la forme canonique du langage, exact ; NULL s'il est trop
 * grand pour s'écrire (exposant au-delà de 400). */
static char *nombre_json_canonique(const char *t) {
    int negatif = *t == '-';
    if (negatif) t++;
    Chaine ch = {0};
    long point = -1, n = 0;
    const char *p = t;
    for (; *p && *p != 'e' && *p != 'E'; p++) {
        if (*p == '.') { point = n; continue; }
        char c[2] = { *p, 0 };
        chaine_ajouter(&ch, c);
        n++;
    }
    long exp = *p ? strtol(p + 1, NULL, 10) : 0;
    if (exp > 400 || exp < -400) { free(chaine_rendre(&ch)); return NULL; }
    char *chiffres = chaine_rendre(&ch);
    long entiers = (point < 0 ? n : point) + exp;   /* chiffres avant la virgule, l'exposant appliqué */
    Chaine r = {0};
    if (negatif) chaine_ajouter(&r, "-");
    if (entiers <= 0) {
        chaine_ajouter(&r, "0.");
        for (long k = 0; k < -entiers; k++) chaine_ajouter(&r, "0");
        chaine_ajouter(&r, chiffres);
    } else if (entiers >= n) {
        chaine_ajouter(&r, chiffres);
        for (long k = n; k < entiers; k++) chaine_ajouter(&r, "0");
    } else {
        char *x = grym_formater("%.*s.%s", (int)entiers, chiffres, chiffres + entiers);
        chaine_ajouter(&r, x);
        free(x);
    }
    free(chiffres);
    char *s = chaine_rendre(&r);
    const char *q = s + (*s == '-');   /* des zéros de tête : « 007 » → « 7 », « 00.5 » → « 0.5 » */
    while (q[0] == '0' && q[1] >= '0' && q[1] <= '9') q++;
    char *propre = grym_formater("%s%s", *s == '-' ? "-" : "", q);
    free(s);
    int nul = 1;   /* « -0 », « -0.0 » : zéro, sans signe */
    for (const char *z = propre; *z; z++) if (*z >= '1' && *z <= '9') nul = 0;
    if (nul && *propre == '-') memmove(propre, propre + 1, strlen(propre));
    return propre;
}

/* Un JSON lu en valeur du langage (3.70) : un objet en table, ses clés dans leur ordre (une clé répétée garde sa dernière
 * valeur ; une clé « null » n'entre pas : une table n'a pas de valeur absente) ; un tableau en liste (« null » y est
 * refusé : il décalerait les rangs) ; un texte, un nombre exact, vrai ou faux. *probleme si une valeur ne se lit pas. */
static Valeur json_valeur(const Json *x, char **probleme) {
    switch (x->type) {
    case JSON_TEXTE: return vi_texte_pris(grym_dupliquer(x->texte ? x->texte : ""));
    case JSON_BOOLEEN: return vi_booleen(x->vrai);
    case JSON_NOMBRE: {
        char *c = nombre_json_canonique(x->texte ? x->texte : "0");
        if (!c || !dec_canonique_valide(c)) {
            *probleme = grym_formater("Le nombre JSON « %s » ne se lit pas : il est trop grand ou trop petit.", x->texte ? x->texte : "");
            free(c);
            return vi_absent(NULL);
        }
        Valeur v = vi_nombre_canonique(c);
        free(c);
        return v;
    }
    case JSON_TABLEAU: {
        Valeur l = liste_vide();
        for (size_t k = 0; k < x->nb && !*probleme; k++) {
            if (x->elements[k]->type == JSON_NUL) {
                *probleme = grym_echec("absence", "Une liste n'a pas de valeur absente : l'élément %zu de ce tableau JSON est « null ».", k + 1);
                break;
            }
            Valeur e = json_valeur(x->elements[k], probleme);
            if (*probleme) { valeur_liberer(&e); break; }
            Liste *li = l.liste;
            if (li->n == li->cap) {
                li->cap = li->cap ? li->cap * 2 : 4;
                Valeur *t = grym_allouer(li->cap * sizeof *t);
                if (li->n) memcpy(t, li->valeurs, li->n * sizeof *t);
                free(li->valeurs);
                li->valeurs = t;
            }
            li->valeurs[li->n++] = e;
        }
        return l;
    }
    case JSON_OBJET: {
        Valeur t = table_vide();
        for (size_t k = 0; k < x->nb && !*probleme; k++) {
            if (x->elements[k]->type == JSON_NUL) continue;
            Valeur e = json_valeur(x->elements[k], probleme);
            if (*probleme) { valeur_liberer(&e); break; }
            Valeur cle = vi_texte_pris(grym_dupliquer(x->cles[k]));
            long r = table_rang(&t, &cle);
            if (r >= 0) {   /* une clé répétée : la dernière valeur l'emporte, à la place de la première */
                valeur_liberer(&cle);
                valeur_liberer(&t.liste->valeurs[r + 1]);
                t.liste->valeurs[r + 1] = e;
            } else table_ajouter(&t, cle, e);
        }
        return t;
    }
    default: return vi_absent(NULL);
    }
}

/* « r en table », « r en liste » (3.70) : r, un texte ou un fichier en JSON ; objet pour une table, tableau pour une liste. */
static Valeur json_en_valeur(const Valeur *r, int table, char **probleme) {
    const char *cible = table ? "table" : "liste";
    const char *t = NULL;
    size_t n = 0;
    if (r->type == V_TEXTE) { t = r->texte; n = strlen(t); }
    else {
        char *e = NULL;
        t = (const char *)octets_du_fichier(r->fichier, &e);
        if (!t) { *probleme = e ? e : grym_dupliquer("Le fichier ne se lit pas."); return vi_absent(NULL); }
        free(e);
        n = r->fichier->taille;
    }
    if (json_est_xml(t, n) || json_est_icalendar(t, n)) {
        *probleme = grym_formater("« en %s » lit du JSON ; ceci est du %s : lis-le avec « le champ « … » de ».", cible,
                                  json_est_xml(t, n) ? "XML" : "iCalendar");
        return vi_absent(NULL);
    }
    char *illisible = NULL;
    Json *j = json_lire(t, n, &illisible);
    if (!j) {
        *probleme = grym_formater("Ce texte n'est pas du JSON : il ne se lit pas « en %s ». %s", cible, illisible ? illisible : "");
        free(illisible);
        return vi_absent(NULL);
    }
    Valeur v;   /* vi_absent alloue (un zéro décimal) : une seule valeur, faite dans sa branche */
    if (table && j->type != JSON_OBJET)
        *probleme = grym_formater("Ce JSON est %s : il se lit « en liste », pas « en table ».", j->type == JSON_TABLEAU ? "un tableau" : "une valeur seule");
    else if (!table && j->type != JSON_TABLEAU)
        *probleme = grym_formater("Ce JSON est %s : il se lit « en table », pas « en liste ».", j->type == JSON_OBJET ? "un objet" : "une valeur seule");
    if (*probleme) v = vi_absent(NULL);
    else v = json_valeur(j, probleme);
    json_liberer(j);
    return v;
}

/* Une valeur lue : un texte, absent, ou un objet ou une liste en JSON ; d'un XML, un élément en son XML, un répété par le premier. */
static Valeur valeur_lue(const Json *x, int xml) {
    if (xml && x && x->type == JSON_TABLEAU) x = x->nb ? x->elements[0] : NULL;
    if (!x || x->type == JSON_NUL) return vi_absent(NULL);
    if (x->type == JSON_TEXTE || x->type == JSON_NOMBRE) return vi_texte_pris(grym_dupliquer(x->texte ? x->texte : ""));
    if (x->type == JSON_BOOLEEN) return vi_texte_pris(grym_dupliquer(x->vrai ? "vrai" : "faux"));
    if (xml && x->texte) return vi_texte_pris(grym_dupliquer(x->texte));
    Chaine c = {0};
    json_ecrire(&c, x);
    return vi_texte_pris(chaine_rendre(&c));
}

/* ---------------------------------------------------------------- */
/* Essais (grammaire, § 18)                                         */
/* ---------------------------------------------------------------- */

static void photographier(Essai *e, const Cadre *c) {
    int nl = c->b->nb_locaux;
    e->nb_locaux = nl;
    e->locaux = grym_allouer((nl ? (size_t)nl : 1) * sizeof *e->locaux);
    e->definis = grym_allouer(nl ? (size_t)nl : 1);
    for (int k = 0; k < nl; k++) {
        e->definis[k] = c->definis[k];
        if (c->definis[k]) e->locaux[k] = valeur_copier(&c->locaux[k]);
    }
}

static void oublier_photo(Essai *e) {
    for (int k = 0; k < e->nb_locaux; k++)
        if (e->definis[k]) valeur_liberer(&e->locaux[k]);
    free(e->locaux);
    free(e->definis);
    e->locaux = NULL;
    e->definis = NULL;
    e->nb_locaux = 0;
}

/* Rend au cadre ses cases locales d'avant l'essai. */
static void restaurer_photo(const Essai *e, Cadre *c) {
    for (int k = 0; k < e->nb_locaux; k++) {
        if (c->definis[k]) valeur_liberer(&c->locaux[k]);
        c->definis[k] = e->definis[k];
        if (e->definis[k]) c->locaux[k] = valeur_copier(&e->locaux[k]);
    }
}

/* Retire les écritures sur le disque prévues après la marque. */
static void retirer_ecritures(Machine *m, size_t marque) {
    while (m->nb_a_ecrire > marque) {
        Ecriture_disque *w = &m->a_ecrire[--m->nb_a_ecrire];
        Valeur v = valeur_nombre(dec_zero());
        v.fichier = w->fichier;
        valeur_liberer(&v);
        free(w->chemin);
        free(w->ecrit);
    }
}

/* Nouvel objet du tas ; epoque : exécution où ses champs comptent comme déjà journalisés. */
static Objet *creer_objet(Machine *m, const ClasseVM *cl, unsigned long epoque) {
    Objet *o = grym_allouer(sizeof *o);
    memset(o, 0, sizeof *o);   /* un champ ajouté à Objet naît à zéro (les vues, 3.16) */
    size_t nc = cl->nb_champs ? cl->nb_champs : 1;
    o->classe = cl;
    o->champs = grym_allouer(nc * sizeof *o->champs);
    o->definis = grym_allouer(nc);
    memset(o->definis, 0, nc);
    o->epoques = grym_allouer(nc * sizeof *o->epoques);
    for (size_t q = 0; q < nc; q++) o->epoques[q] = epoque;
    o->marque = 0;
    o->id = 0;
    o->a_charger = 0;
    o->suivant = m->tas;
    m->tas = o;
    m->nb_objets++;
    m->depuis_ramassage++;
    return o;
}

/* ---------------------------------------------------------------- */
/* Services pour la base (vm_interne.h)                             */
/* ---------------------------------------------------------------- */

Valeur vi_nombre_canonique(const char *texte) { return valeur_nombre(dec_depuis_canonique(texte)); }

Valeur vi_texte(const char *texte) {
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_TEXTE;
    v.texte = grym_dupliquer(texte);
    return v;
}

Valeur vi_booleen(int vrai) {
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_BOOLEEN;
    v.vrai = vrai != 0;
    return v;
}

Valeur vi_date(long jours) { return valeur_date(jours); }
Valeur vi_annee(long annee) { return valeur_annee(annee); }
Valeur vi_heure(long minutes) { return valeur_heure(minutes); }

int heure_lire(const char *t, long *minutes) {
    int h = 0, m = 0, n = 0;
    if (!t || sscanf(t, "%d:%2d%n", &h, &m, &n) != 2 || t[n] || h < 0 || h > 23 || m < 0 || m > 59) return 0;
    const char *d = strchr(t, ':');
    if (!d || strlen(d + 1) != 2 || d - t < 1 || d - t > 2) return 0;
    *minutes = h * 60L + m;
    return 1;
}

Valeur vi_fichier(const void *octets, size_t taille, const char *nom) {
    Fichier *f = grym_allouer(sizeof *f);
    f->octets = grym_allouer(taille ? taille : 1);
    if (taille) memcpy(f->octets, octets, taille);
    f->taille = taille;
    f->nom = grym_dupliquer(nom);
    f->format = format_image(f->octets, taille);
    f->references = 1;
    f->base = NULL;
    f->cle = 0;
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_FICHIER;
    v.fichier = f;
    return v;
}

/* Les octets d'un fichier, lus en base au premier besoin (docs/vm.md, § 8) ; NULL et *erreur s'ils manquent. */
static const unsigned char *octets_du_fichier(const Fichier *f, char **erreur) {
    if (!f->octets && !base_fichier_lire((Fichier *)f, erreur)) return NULL;
    return f->octets;
}

/* Deux fichiers égaux : même contenu (§ 15) ; la même ligne de la base l'est sans rien lire. */
static int fichiers_egaux(const Fichier *a, const Fichier *b) {
    if (a == b) return 1;
    if (a->taille != b->taille) return 0;
    if (a->base && a->base == b->base && a->cle == b->cle) return 1;
    char *e = NULL;
    const unsigned char *x = octets_du_fichier(a, &e), *y = x ? octets_du_fichier(b, &e) : NULL;
    free(e);
    return x && y && memcmp(x, y, a->taille) == 0;
}

Valeur vi_fichier_en_base(struct Base *b, long cle, size_t taille, const unsigned char *debut, size_t n, const char *nom) {
    Fichier *f = grym_allouer(sizeof *f);
    f->octets = NULL;
    f->taille = taille;
    f->nom = grym_dupliquer(nom);
    f->format = debut ? format_image(debut, n) : NULL;
    f->references = 1;
    f->base = b;
    f->cle = cle;
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_FICHIER;
    v.fichier = f;
    return v;
}

Valeur vi_absent(const char *champ) {
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_ABSENT;
    v.texte = champ ? grym_dupliquer(champ) : NULL;
    return v;
}

/* « Le champ « date » est absent. » : une valeur absente ne se laisse pas utiliser par mégarde (§ 16.9). */
static char *message_absent(const Valeur *v) {
    return v->texte ? grym_echec("absence", "Le champ « %s » est absent : vérifie-le d'abord avec « est présent ».", v->texte)
                    : grym_echec("absence", "La valeur est absente : vérifie-la d'abord avec « est présent ».");
}

Valeur vi_objet(Objet *o) {
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_OBJET;
    v.objet = o;
    return v;
}

static const ClasseVM *classe_vm(const Machine *m, const char *nom);

const ClasseVM *machine_classe(const Machine *m, const char *nom) { return classe_vm(m, nom); }

void vi_liberer(Valeur *v) { valeur_liberer(v); }

Valeur vi_liste(long *ids, char **classes, size_t n) {
    Liste *l = grym_allouer(sizeof *l);
    l->references = 1;
    l->ids = ids;
    l->classes = classes;
    l->n = n;
    l->valeurs = NULL;
    l->cap = 0;
    l->doublons = 0;
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_LISTE;
    v.liste = l;
    return v;
}

Objet *machine_objet_en_base(Machine *m, long id, const char *classe, char **erreur) {
    Objet *o = carte_trouver(m, id);
    if (o && o->id == id) return o;
    const ClasseVM *c = classe_vm(m, classe);
    if (!c || !c->conserve) {
        *erreur = grym_formater("La base contient un objet « %s », que ce programme ne déclare pas comme entité.", classe);
        return NULL;
    }
    o = creer_objet(m, c, 0);   /* ses champs, une fois lus, entreront au journal à la première écriture */
    o->id = id;
    o->a_charger = 1;
    carte_mettre(m, id, o);
    return o;
}

/* Lit les champs d'un objet retrouvé, au premier accès. */
static int charger(Machine *m, Objet *o, char **erreur);

void machine_objet_efface(Machine *m, long id) {
    Objet *o = carte_trouver(m, id);
    if (!o || o->id != id) return;
    char *e = NULL;
    charger(m, o, &e);   /* ses valeurs restent en mémoire, octets des fichiers compris : leurs lignes partent */
    for (size_t k = 0; !e && k < o->classe->nb_champs; k++)
        if (o->definis[k] && o->champs[k].type == V_FICHIER) octets_du_fichier(o->champs[k].fichier, &e);
    free(e);
    ecrire_id(m, o, 0);
}

static int charger(Machine *m, Objet *o, char **erreur) {
    if (!o->a_charger) return 1;
    if (!base_charger(m->base, m, o, erreur)) return 0;
    o->a_charger = 0;
    return 1;
}

/* ---------------------------------------------------------------- */
/* Le journal des entités journalisées (2.85)                       */
/* ---------------------------------------------------------------- */

/* Ce qui désigne un objet dans le journal : son premier champ unique, sinon son premier texte, sinon son numéro. */
static char *designation_journal(Machine *m, Objet *o) {
    char *e = NULL;
    if (o->id && !charger(m, o, &e)) { free(e); return grym_formater("n° %ld", o->id); }
    const ClasseVM *c = o->classe;
    for (int passe = 0; passe < 2; passe++)
        for (size_t k = 0; k < c->nb_champs; k++) {
            if (!o->definis[k] || type_cache(c->types[k])) continue;
            const Valeur *v = &o->champs[k];
            if (passe == 0 ? (c->uniques && (c->uniques[k] & 1) && v->type != V_OBJET && v->type != V_FICHIER)
                           : v->type == V_TEXTE && v->texte && *v->texte)
                return texte_valeur(m, v);
        }
    return grym_formater("n° %ld", o->id);
}

/* La valeur d'un champ, telle que le journal la garde : NULL pour absente ; un secret ou un mot de passe, jamais. */
static char *valeur_journal(Machine *m, const ClasseVM *c, size_t k, const Objet *o) {
    if (!o->definis[k] || o->champs[k].type == V_ABSENT) return NULL;
    if (type_cache(c->types[k])) return grym_dupliquer("(caché)");
    const Valeur *v = &o->champs[k];
    if (v->type == V_FICHIER) return grym_dupliquer(v->fichier && v->fichier->nom ? v->fichier->nom : "(fichier)");
    if (v->type == V_OBJET) return designation_journal(m, v->objet);
    return texte_valeur(m, v);
}

static int journal_actif(const Machine *m, const Objet *o) {
    return m->base && o && o->id && o->classe->journal;
}

/* Une ligne au journal ; *probleme reçoit l'échec de la base, s'il y en a un. */
static void journaliser(Machine *m, Objet *o, const char *champ, const char *avant, const char *apres, char **probleme) {
    if (!journal_actif(m, o) || *probleme) return;
    char *qui = designation_journal(m, o);
    base_journaliser(m->base, o->classe->nom, o->id, qui, champ, avant, apres, m->signature, probleme);
    free(qui);
}

/* Un champ écrit : l'avant pris par l'appelant, l'après lu ici ; rien si rien n'a changé. Consomme avant. */
static void journaliser_champ(Machine *m, Objet *o, size_t k, char *avant, char **probleme) {
    if (journal_actif(m, o)) {
        char *apres = valeur_journal(m, o->classe, k, o);
        if ((avant == NULL) != (apres == NULL) || (avant && strcmp(avant, apres) != 0))
            journaliser(m, o, o->classe->champs[k], avant, apres, probleme);
        free(apres);
    }
    free(avant);
}

/* Un moment UTC du journal (« 2026-11-04T10:51:00Z ») à l'heure locale : « 04.11.2026 11:51 ». */
static char *moment_journal(const char *iso) {
    int an, mo, jo, h, mi, se;
    if (!iso || sscanf(iso, "%d-%d-%dT%d:%d:%d", &an, &mo, &jo, &h, &mi, &se) != 6) return grym_dupliquer(iso ? iso : "");
    const time_t t = (time_t)(date_jours(an, mo, jo) - date_jours(1970, 1, 1)) * 86400 + h * 3600 + mi * 60 + se;
    struct tm l = *localtime(&t);
    return grym_formater("%02d.%02d.%04d %02d:%02d", l.tm_mday, l.tm_mon + 1, l.tm_year + 1900, l.tm_hour, l.tm_min);
}

/* Une valeur du journal, pour l'historique : « (vide) » pour absente, coupée après 80 caractères. */
static void valeur_historique(Chaine *c, const char *v) {
    if (!v) { chaine_ajouter(c, "(vide)"); return; }
    size_t n = 0, octets = 0;
    while (v[octets] && n < 80) { octets++; while (((unsigned char)v[octets] & 0xC0) == 0x80) octets++; n++; }
    for (size_t k = 0; k < octets; k++) {
        char u[2] = { v[k] == '\n' || v[k] == '\r' ? ' ' : v[k], 0 };
        chaine_ajouter(c, u);
    }
    if (v[octets]) chaine_ajouter(c, "…");
}

/* L'avant d'un champ qu'on va écrire, si son entité tient un journal. */
static char *avant_journal(Machine *m, Objet *o, size_t k) {
    if (!journal_actif(m, o)) return NULL;
    char *e = NULL;
    if (!charger(m, o, &e)) { free(e); return NULL; }
    return valeur_journal(m, o->classe, k, o);
}

size_t machine_regles_verifiees(const Machine *m) { return m->regles_verifiees; }

size_t machine_objets_vivants(const Machine *m) {
    return m->nb_objets;
}

static const ClasseVM *classe_vm(const Machine *m, const char *nom) {
    for (size_t i = m->nb_classes; i > 0; i--)
        if (!m->classes[i - 1]->aptitude && strcmp(m->classes[i - 1]->nom, nom) == 0) return m->classes[i - 1];
    return NULL;
}

static const ClasseVM *aptitude_vm(const Machine *m, const char *nom) {
    for (size_t i = m->nb_classes; i > 0; i--)
        if (m->classes[i - 1]->aptitude && strcmp(m->classes[i - 1]->nom, nom) == 0) return m->classes[i - 1];
    return NULL;
}

static long index_champ(const ClasseVM *c, const char *champ) {
    for (size_t k = 0; k < c->nb_champs; k++)
        if (strcmp(c->champs[k], champ) == 0) return (long)k;
    return -1;
}

static char *decrire_valeur_pour_type(const Valeur *v);

/* Typage strict (grammaire, § 16.2) : la valeur convient-elle au type du champ ? NULL si oui, sinon le message. */
/* « « à faire », « en cours » ou « fini » » : la liste des valeurs permises, pour les messages (§ 16.15). */
static char *lister_valeurs(const char *valeurs) {
    Chaine c = {0};
    size_t nb = 1, k = 0;
    for (const char *p = valeurs; *p; p++) nb += *p == '\x1e';
    for (const char *p = valeurs; ; k++) {
        const char *q = strchr(p, '\x1e');
        if (k) chaine_ajouter(&c, k + 1 == nb ? " ou " : ", ");
        char *x = q ? grym_formater("« %.*s »", (int)(q - p), p) : grym_formater("« %s »", p);
        chaine_ajouter(&c, x);
        free(x);
        if (!q) break;
        p = q + 1;
    }
    return chaine_rendre(&c);
}

/* Les valeurs permises, une par case (pour un menu) ; *n reçoit leur nombre. */
static char **decouper_valeurs(const char *valeurs, size_t *n) {
    size_t nb = 1;
    for (const char *p = valeurs; *p; p++) nb += *p == '\x1e';
    char **r = grym_allouer(nb * sizeof *r);
    size_t k = 0;
    for (const char *p = valeurs; p; k++) {
        const char *q = strchr(p, '\x1e');
        r[k] = q ? grym_formater("%.*s", (int)(q - p), p) : grym_dupliquer(p);
        p = q ? q + 1 : NULL;
    }
    *n = nb;
    return r;
}

static int valeur_permise(const char *valeurs, const char *t) {
    size_t l = strlen(t);
    for (const char *p = valeurs; p; ) {
        const char *q = strchr(p, '\x1e');
        size_t n = q ? (size_t)(q - p) : strlen(p);
        if (n == l && strncmp(p, t, l) == 0) return 1;
        p = q ? q + 1 : NULL;
    }
    return 0;
}

/* Une valeur permise telle qu'elle s'affiche (3.138, conception 7, étape 3) : sa traduction dans la langue de session
 * (le catalogue du développeur, puis la table livrée), sinon le français. Seuls les sites d'affichage l'emploient : la
 * base, « Si », « dont », « suivi de », les clés et l'ordre d'un tri ne voient que le français. */
static const char *valeur_affichee(const Machine *m, const char *francais) {
    return libelle_affiche(m, francais);
}

/* Le texte montré d'une valeur du champ q de c (alloué, pris) : sa traduction si c'est l'une de ses valeurs permises et
 * que la session n'est pas en français ; sinon t lui-même, octet pour octet. */
static char *permise_affichee(const Machine *m, const ClasseVM *c, size_t q, char *t) {
    if (!t || m->langue_rendu <= LANGUE_FRANCAIS || !c || !c->valeurs || q >= c->nb_champs || !c->valeurs[q]
        || !valeur_permise(c->valeurs[q], t))
        return t;
    const char *x = valeur_affichee(m, t);
    if (x == t || strcmp(x, t) == 0) return t;
    char *r = grym_dupliquer(x);
    free(t);
    return r;
}

/* Le français d'une valeur reçue d'une zone ou d'un formulaire (3.138) : la valeur permise du champ dont affichee est la
 * traduction dans la langue de session ; NULL si elle n'en traduit aucune (le français envoyé tel quel, par un geste
 * d'essai ou un navigateur, ou une valeur que la vérification refusera). Le compilateur refuse deux valeurs d'un champ
 * qui s'afficheraient pareil, ou une traduction égale au français d'une autre : le retour est sans ambiguïté. Alloué. */
static char *valeur_recue(const Machine *m, const ClasseVM *c, size_t champ, const char *affichee) {
    if (!affichee || m->langue_rendu <= LANGUE_FRANCAIS || !c || !c->valeurs || champ >= c->nb_champs || !c->valeurs[champ])
        return NULL;
    if (valeur_permise(c->valeurs[champ], affichee)) return NULL;   /* déjà le français */
    size_t n = 0;
    char **vals = decouper_valeurs(c->valeurs[champ], &n);
    char *r = NULL;
    for (size_t k = 0; k < n; k++) {
        if (!r && strcmp(valeur_affichee(m, vals[k]), affichee) == 0) r = vals[k];
        else free(vals[k]);
    }
    free(vals);
    return r;
}

/* Les valeurs permises, dans un message de la machine (3.148) : chacune entre les guillemets de la langue de session,
 * telle qu'elle s'affiche, la dernière après « ou » ; en français, exactement lister_valeurs. Alloué. */
static char *lister_valeurs_dites(const Machine *m, const char *valeurs) {
    size_t n = 0;
    char **vals = decouper_valeurs(valeurs, &n);
    Chaine c = {0};
    char *r = NULL;
    for (size_t k = 0; k < n; k++) {
        char *x = message_citer(m->langue_rendu, valeur_affichee(m, vals[k]));
        if (k + 1 < n || n == 1) {
            if (k) chaine_ajouter(&c, ", ");
            chaine_ajouter(&c, x);
        } else {
            char *tete = chaine_rendre(&c);
            r = grym_dire(m->langue_rendu, "%s ou %s", tete, x);
            free(tete);
        }
        free(x);
        free(vals[k]);
    }
    free(vals);
    return r ? r : chaine_rendre(&c);
}

static char *verifier_type_champ(const Machine *m, const char *champ, const char *type, const Valeur *v, int facultatif,
                                 const char *valeurs) {
    if (v->type == V_ABSENT)
        return facultatif ? NULL : grym_echec("absence", "Le champ « %s » n'est pas facultatif : il ne devient pas absent.", champ);
    if (!type) return NULL;
    if (valeurs && v->type == V_TEXTE && !valeur_permise(valeurs, v->texte ? v->texte : "")) {
        char *l = lister_valeurs_dites(m, valeurs), *nom = grym_nom(m, champ);
        char *r = grym_dire(m->langue_rendu, "« %s » n'est pas une valeur permise de « %s » : %s.", v->texte ? v->texte : "",
                            nom, l);
        free(l);
        free(nom);
        return r;
    }
    int ok = 0;
    if (type_textuel(type)) {   /* un courriel, un téléphone, une adresse web : un texte, à la forme contrôlée */
        ok = v->type == V_TEXTE;
        const char *attendu = ok ? forme_refusee(type, v->texte) : NULL;
        if (attendu) {   /* 3.148 : une phrase entière par forme, pour la table des messages */
            const Langue l = m->langue_rendu;
            if (strcmp(type, "courriel") == 0) return grym_dire(l, "« %s » n'est pas un courriel (nom@domaine.ch).", v->texte);
            if (strcmp(type, "téléphone") == 0)
                return grym_dire(l, "« %s » n'est pas un numéro de téléphone (+41 26 912 34 56).", v->texte);
            return grym_dire(l, "« %s » n'est pas une adresse web (https://exemple.ch).", v->texte);
        }
        if (ok && type_video(type)) {
            /* 3.68, § 15.11 : le chemin d'une vidéo. Un fichier qui est là sans en être une est refusé ; un fichier
             * absent se garde (un média à relier : ses parties seront absentes). */
            if (!v->texte || !*v->texte) {
                char *nom = grym_nom(m, champ);
                char *r = grym_dire(m->langue_rendu, "Le champ « %s » attend le chemin d'une vidéo, pas un texte vide.", nom);
                free(nom);
                return r;
            }
            MesuresVideo mv;
            int introuvable = 0;
            char *chemin = chemin_effectif(m, v->texte);
            const int est_video = video_mesurer_fichier(chemin, &mv, &introuvable);
            free(chemin);
            if (!est_video && !introuvable)
                return grym_dire(m->langue_rendu, "« %s » n'est pas une vidéo (MP4, MOV, MKV ou WebM).", v->texte);
        }
    }
    else if (strcmp(type, "nombre") == 0) ok = v->type == V_NOMBRE;
    else if (strcmp(type, "nombre entier") == 0) ok = v->type == V_NOMBRE && dec_est_entier(&v->nombre);
    else if (strcmp(type, "vrai ou faux") == 0) ok = v->type == V_BOOLEEN;
    else if (strcmp(type, "date") == 0) ok = v->type == V_DATE;
    else if (strcmp(type, "heure") == 0) ok = v->type == V_HEURE;
    else if (strcmp(type, "année") == 0) {   /* une année, ou un nombre entier de 1 à 9999 (§ 14.5) */
        long a;
        ok = v->type == V_ANNEE || (v->type == V_NOMBRE && dec_en_long_borne(&v->nombre, 1, 9999, &a));
        if (!ok && v->type == V_NOMBRE) {
            char *n = dec_afficher(&v->nombre), *nom = grym_nom(m, champ);
            char *r = grym_dire(m->langue_rendu, "Le champ « %s » attend une année (de 1 à 9999), pas %s.", nom, n);
            free(n);
            free(nom);
            return r;
        }
    }
    else if (strcmp(type, "fichier") == 0) ok = v->type == V_FICHIER;
    else if (strcmp(type, "image") == 0) {
        if (v->type == V_FICHIER && !v->fichier->format)
            return grym_dire(m->langue_rendu, "« %s » n'est pas une image (PNG, JPEG, GIF ou WebP).", v->fichier->nom);
        ok = v->type == V_FICHIER;
    } else if (strcmp(type, "son") == 0) {   /* § 15.7 : la signature, lue dans les octets */
        if (v->type == V_FICHIER) {
            char *e = NULL;
            const unsigned char *o = octets_du_fichier(v->fichier, &e);
            if (!o) return e ? e : grym_dire(m->langue_rendu, "« %s » ne se lit pas.", v->fichier->nom);
            if (!format_son(o, v->fichier->taille))
                return grym_dire(m->langue_rendu, "« %s » n'est pas un son (WAV, MP3, M4A, Ogg, WebM ou FLAC).", v->fichier->nom);
        }
        ok = v->type == V_FICHIER;
    } else if (v->type == V_OBJET) {
        for (const ClasseVM *c = v->objet->classe; c && !ok; c = c->parent) ok = strcmp(c->nom, type) == 0;
    }
    if (ok) return NULL;
    const ClasseVM *e = classe_vm(m, type);
    char *attendu = strcmp(type, "vrai ou faux") == 0 ? grym_dupliquer("vrai ou faux")
                  : strcmp(type, "date") == 0 || strcmp(type, "image") == 0 || strcmp(type, "année") == 0
                    || strcmp(type, "heure") == 0 || type_video(type) ? grym_formater("une %s", type)
                  : e ? grym_formater("%s %s", e->feminin ? "une" : "un", type)
                  : grym_formater("un %s", type);
    char *vu = decrire_valeur_pour_type(v);
    char *r = grym_formater("Le champ « %s » attend %s, pas %s.", champ, attendu, vu);
    free(attendu);
    free(vu);
    return r;
}

static char *article_classe(const ClasseVM *c) {
    return grym_formater("%s %s", c->feminin ? "une" : "un", c->nom);
}

/* Version appelée (grammaire, § 13.6) : la formule sans classe si elle existe ; sinon, la version
 * dont la classe est la plus proche de celle du premier argument, en remontant sa lignée. */
static Formule *choisir_version_depuis(Machine *m, const char *nom, const Valeur *premier, const char *depuis,
                                       char **pourquoi);

static Formule *choisir_version(Machine *m, const char *nom, const Valeur *premier, char **pourquoi) {
    const char *sep = strchr(nom, '\x1e');   /* « saluer␞personne » : « Saluer m comme une personne. » (§ 13.8) */
    if (!sep) return choisir_version_depuis(m, nom, premier, NULL, pourquoi);
    char *base = grym_formater("%.*s", (int)(sep - nom), nom);
    Formule *f = choisir_version_depuis(m, base, premier, sep + 1, pourquoi);
    free(base);
    return f;
}

static Formule *choisir_version_depuis(Machine *m, const char *nom, const Valeur *premier, const char *depuis,
                                       char **pourquoi) {
    Formule *f = depuis ? NULL : formule_de(m, nom, NULL);
    if (f) return f;
    int versions = 0;
    for (size_t i = 0; i < m->nb_formules; i++) if (strcmp(m->formules[i].nom, nom) == 0) versions++;
    if (!versions) {
        *pourquoi = grym_formater("Formule « %s » inconnue.", nom);
        return NULL;
    }
    if (premier && premier->type == V_ABSENT) {
        *pourquoi = message_absent(premier);
        return NULL;
    }
    if (!premier || premier->type != V_OBJET) {
        *pourquoi = grym_echec(ABSENCE(premier ? premier->type : V_ABSENT), "« %s » choisit sa version selon la classe de son premier argument : "
                                  "celui-ci n'est pas un objet, c'est %s.", nom,
                                  premier ? nom_type(premier->type) : "absent");
        return NULL;
    }
    const ClasseVM *depart = premier->objet->classe;
    if (depuis) {   /* l'objet doit être de cette classe ; la recherche part d'elle, plus de sa classe réelle */
        const ClasseVM *c = depart;
        while (c && strcmp(c->nom, depuis) != 0) c = c->parent;
        if (!c) {
            char *qui = article_classe(depart);
            const ClasseVM *cd = classe_vm(m, depuis);
            *pourquoi = grym_formater("« %s » comme %s %s : %s n'en est pas un%s.", nom, cd && cd->feminin ? "une" : "un",
                                      depuis, qui, cd && cd->feminin ? "e" : "");
            free(qui);
            return NULL;
        }
        depart = c;
    }
    for (const ClasseVM *c = depart; c; c = c->parent) {
        f = formule_de(m, nom, c->nom);
        if (f) return f;
        /* sinon, une version d'aptitude : deux aptitudes à égalité, c'est un conflit (charte, art. 6) */
        Formule *trouvee = NULL;
        const ClasseVM *source = NULL;
        for (size_t k = 0; k < c->nb_aptitudes; k++) {
            Formule *g = formule_de(m, nom, c->aptitudes[k]->nom);
            if (!g) continue;
            if (trouvee) {
                *pourquoi = grym_formater("« %s » est défini par les aptitudes « %s » et « %s » de « %s ».",
                                          nom, source->nom, c->aptitudes[k]->nom, c->nom);
                return NULL;
            }
            trouvee = g;
            source = c->aptitudes[k];
        }
        if (trouvee) return trouvee;
    }
    char *qui = article_classe(depart);
    *pourquoi = grym_formater("Aucune version de « %s » pour %s.", nom, qui);
    free(qui);
    return NULL;
}

/* ---------------------------------------------------------------- */
/* Formulaire : « un nouveau client saisi » (grammaire, § 19)       */
/* ---------------------------------------------------------------- */

/* Avant de lire une ligne : ce qui précède est validé, la base est rendue, chaque essai repart d'ici (§ 17, § 18). */
static void relever_lies(Machine *m);
static char *ouvrir_attente(Machine *m, Chaine *sortie, Cadre *cadres) {
    relever_lies(m);
    char *probleme = valider_jusqu_ici(m, sortie);
    if (probleme) return probleme;
    m->question_posee = 1;
    for (size_t k = 0; k < m->nb_essais; k++) {
        Essai *e = &m->essais[k];
        e->journal = 0;
        e->a_ecrire = 0;
        oublier_photo(e);
        photographier(e, &cadres[e->cadre]);
    }
    return NULL;
}

static int valeurs_identiques(const Valeur *a, const Valeur *b);
static Valeur ensemble_vide(void);

static void oublier_lies(Objet *o) {
    if (!o->lies) return;
    for (size_t k = 0; k < o->classe->nb_champs; k++)
        if (o->classe->uniques[k] & 8) valeur_liberer(&o->lies[k]);
    free(o->lies);
    o->lies = NULL;
}

/* Les identifiants d'un champ multiple, en liste sans valeurs (3.19). */
static Valeur liste_des_lies(Machine *m, Objet *o, size_t k) {
    long *ids = NULL;
    size_t n = base_lies(m->base, o, k, &ids);
    Valeur l = ensemble_vide();
    l.type = V_LISTE;
    free(l.liste->valeurs);
    l.liste->valeurs = NULL;
    l.liste->ids = ids;
    l.liste->n = n;
    l.liste->classes = grym_allouer((n ? n : 1) * sizeof *l.liste->classes);   /* libérés par valeur_liberer */
    memset(l.liste->classes, 0, (n ? n : 1) * sizeof *l.liste->classes);
    return l;
}

/* Avant la question (3.19) : les champs multiples des objets lus n'ont pas de copie en mémoire ; leurs identifiants se
 * relèvent maintenant, pour savoir après coup ce que l'utilisateur a vu. */
static void relever_lies(Machine *m) {
    if (!m->base) return;
    for (Objet *o = m->tas; o; o = o->suivant) {
        if (o->id <= 0 || o->a_charger) continue;
        const ClasseVM *c = o->classe;
        int multiples = 0;
        for (size_t k = 0; k < c->nb_champs && !multiples; k++) multiples = (c->uniques[k] & 8) != 0;
        if (!multiples) continue;
        oublier_lies(o);
        o->lies = grym_allouer((c->nb_champs ? c->nb_champs : 1) * sizeof *o->lies);
        for (size_t k = 0; k < c->nb_champs; k++)
            if (c->uniques[k] & 8) o->lies[k] = liste_des_lies(m, o, k);
    }
}

static void oublier_vus(Objet *o) {
    oublier_lies(o);
    if (!o->vus) return;
    for (size_t k = 0; k < o->classe->nb_champs; k++)
        if (o->vus_definis[k]) valeur_liberer(&o->vus[k]);
    free(o->vus);
    free(o->vus_definis);
    o->vus = NULL;
    o->vus_definis = NULL;
}

/* Une valeur vue avant la question et la valeur actuelle du champ : la même ? Un lien vu est son identifiant (jours) ;
 * deux absents sont pareils (3.19 : un champ facultatif vide ne fait pas conflit). */
static int vu_pareil(const Valeur *vu, const Valeur *la) {
    if (vu->type == V_ABSENT || la->type == V_ABSENT) return vu->type == la->type;
    if (vu->type == V_OBJET) return la->type == V_OBJET && la->objet && la->objet->id == vu->jours;
    return valeurs_identiques(vu, la);
}

/* L'objet, rechargé, diffère-t-il de ce que l'utilisateur a vu (3.19) ? Champs simples et champs multiples. */
static int objet_change_depuis_les_vues(Machine *m, Objet *o) {
    for (size_t k = 0; k < o->classe->nb_champs; k++) {
        if (!o->vus_definis[k]) continue;
        const Valeur *vu = &o->vus[k];
        if (o->classe->uniques[k] & 8) {
            long *ids = NULL;
            size_t n = base_lies(m->base, o, k, &ids);
            int pareil = vu->liste && n == vu->liste->n;
            for (size_t q = 0; pareil && q < n; q++) pareil = ids[q] == vu->liste->ids[q];
            free(ids);
            if (!pareil) return 1;
            continue;
        }
        const Valeur *la = o->definis[k] ? &o->champs[k] : NULL;
        if (!la ? 0 : vu_pareil(vu, la)) continue;
        return 1;
    }
    return 0;
}

/* Un geste vient d'être défait ou refait dans la base (3.67) : les objets déjà lus se relisent au prochain accès. Ce
 * n'est pas un conflit : rien de ce qu'on avait « vu » ne reste, la base fait foi. */
static void relire_apres_un_geste(Machine *m) {
    for (Objet *o = m->tas; o; o = o->suivant) {
        if (o->id <= 0 || o->a_charger) continue;
        oublier_vus(o);
        for (size_t k = 0; k < o->classe->nb_champs; k++) {
            if (!o->definis[k]) continue;
            valeur_liberer(&o->champs[k]);
            memset(&o->champs[k], 0, sizeof o->champs[k]);   /* plus rien à libérer : le champ n'est plus défini */
            o->definis[k] = 0;
        }
        o->a_charger = 1;
    }
    /* ce que les écrans ouverts désignent : un objet que le geste défait a retiré de la base n'est plus là (« l'œuvre
     * de l'écran » redevient absente : l'écran est de nouveau celui d'une œuvre à naître) ; refait, il revient */
    for (EcranVM *e = m->ecran; e; e = e->dessous) {
        if (!e->objet) continue;
        size_t garde = 0;
        for (size_t q = 0; q < e->nb_eclipses; q++) {
            Eclipse *x = &e->eclipses[q];
            char *err = NULL;
            Objet *o = base_objet_existe(m->base, x->id)
                           && (!e->objet->definis[x->champ] || e->objet->champs[x->champ].type == V_ABSENT)
                           ? machine_objet_en_base(m, x->id, x->classe, &err) : NULL;
            free(err);
            if (o) { ecrire_champ(m, e->objet, x->champ, vi_objet(o)); free(x->classe); }
            else e->eclipses[garde++] = *x;
        }
        e->nb_eclipses = garde;
        for (size_t k = 0; k < e->objet->classe->nb_champs; k++) {
            if (!e->objet->definis[k] || e->objet->champs[k].type != V_OBJET || !e->objet->champs[k].objet) continue;
            const Objet *o = e->objet->champs[k].objet;
            if (o->id <= 0 || base_objet_existe(m->base, o->id)) continue;
            Eclipse *t = grym_allouer((e->nb_eclipses + 1) * sizeof *t);
            if (e->nb_eclipses) memcpy(t, e->eclipses, e->nb_eclipses * sizeof *t);
            free(e->eclipses);
            e->eclipses = t;
            t[e->nb_eclipses].champ = k;
            t[e->nb_eclipses].id = o->id;
            t[e->nb_eclipses].classe = grym_dupliquer(o->classe->nom);
            e->nb_eclipses++;
            ecrire_champ(m, e->objet, k, vi_absent(NULL));
        }
    }
}

/* Le geste en cours de l'écran se clôt (3.67, § 22.30), une fois validé ce qu'il a écrit : ce qui est resté dans la base
 * s'empile, et ce qui se refaisait s'oublie. Un geste réussi qui a fait ce qui ne se défait pas (m->irreversibles) ne
 * s'empile pas, et vide la pile : on ne remonte pas au-delà. Un geste refusé qui n'a rien laissé ne compte pas. */
static void clore_le_geste(Machine *m, EcranVM *e) {
    if (!e->geste) return;
    unsigned char *octets = NULL;
    int taille = 0;
    const int lu = base_geste_clore(m->base, e->geste, &octets, &taille);
    e->geste = NULL;
    const int sans_retour = m->irreversibles != e->geste_irreversibles && (taille || !e->geste_rate);
    e->geste_rate = 0;
    if (!lu || sans_retour) {
        base_geste_liberer(octets);
        gestes_vider(&e->defaire, &e->nb_defaire);
        gestes_vider(&e->refaire, &e->nb_refaire);
        return;
    }
    if (!taille) return;
    gestes_empiler(&e->defaire, &e->nb_defaire, octets, taille);
    gestes_vider(&e->refaire, &e->nb_refaire);
    eclipses_vider(e);   /* plus rien ne se refait : ce qui avait quitté la base ne reviendra pas */
}

/* « Annuler » ou « Refaire » dans l'écran ouvert (3.67), dans la transaction que l'attente vient de rouvrir. Le message
 * à montrer, à libérer, ou NULL : c'est fait. */
static char *defaire_ou_refaire(Machine *m, EcranVM *e, int refaire) {
    if (!e->annulable) return grym_formater("L'écran %s ne permet pas d'annuler : « L'écran %s permet d'annuler. » le lui permet.",
                                            e->nom ? e->nom : "", e->nom ? e->nom : "");
    GesteFait **d = refaire ? &e->refaire : &e->defaire, **vers = refaire ? &e->defaire : &e->refaire;
    size_t *nd = refaire ? &e->nb_refaire : &e->nb_defaire, *nv = refaire ? &e->nb_defaire : &e->nb_refaire;
    if (!*nd || !m->base) return grym_dupliquer(refaire ? "Rien à refaire." : "Rien à annuler.");
    GesteFait g = (*d)[*nd - 1];
    char *erreur = NULL;
    if (!base_geste_appliquer(m->base, g.octets, g.taille, !refaire, &erreur)) {
        /* la base ne contient plus ce que le geste avait laissé (un autre poste a écrit) : rien n'est fait, et ni ce
         * geste ni ceux d'avant ne se défont plus */
        gestes_vider(&e->defaire, &e->nb_defaire);
        gestes_vider(&e->refaire, &e->nb_refaire);
        return erreur;
    }
    (*nd)--;
    if (!*nd) { free(*d); *d = NULL; }
    gestes_empiler(vers, nv, g.octets, g.taille);
    relire_apres_un_geste(m);
    return NULL;
}

/* Après la ligne lue : le verrou de la base reprend, avec les points de reprise des essais. */
static char *fermer_attente(Machine *m) {
    char *probleme = NULL;
    if (m->base && !base_commencer(m->base, &probleme)) return probleme;
    /* ce qui a été vu avant la question précédente ne compte plus : cette question-ci a montré l'état d'alors ; les
     * identifiants relevés juste avant cette question-ci (lies) restent pour la suite */
    for (Objet *o = m->tas; o; o = o->suivant) {
        Valeur *lies = o->lies;
        o->lies = NULL;
        oublier_vus(o);
        o->lies = lies;
    }
    if (base_changee_ailleurs(m->base) && !m->nb_essais) {
        /* un autre programme (l'atelier, une autre fenêtre, une autre session : 3.16) a écrit pendant l'attente : les
         * objets déjà lus se relisent au prochain accès, au lieu de montrer ce que la base ne contient plus
         * (docs/vm.md, § 8). Leurs valeurs d'avant, celles que l'utilisateur a eues sous les yeux, restent comme
         * « vues » : écrire un champ que l'autre programme a changé entre-temps est un conflit, jamais un écrasement. */
        for (Objet *o = m->tas; o; o = o->suivant) {
            if (o->id <= 0 || o->a_charger) continue;
            const size_t nc = o->classe->nb_champs ? o->classe->nb_champs : 1;
            o->vus = grym_allouer(nc * sizeof *o->vus);
            o->vus_definis = grym_allouer(nc);
            memset(o->vus_definis, 0, nc);
            for (size_t k = 0; k < o->classe->nb_champs; k++) {
                if (o->classe->uniques[k] & 8) {   /* un champ multiple (3.19) : les identifiants relevés avant la question */
                    if (!o->lies) continue;
                    o->vus[k] = o->lies[k];   /* passe aux vues, sans copie */
                    o->vus_definis[k] = 1;
                    continue;
                }
                if (!o->definis[k]) continue;
                o->vus[k] = o->champs[k];   /* la valeur passe aux vues, sans copie */
                if (o->vus[k].type == V_OBJET) {   /* un lien : son identifiant, l'objet pouvant être ramassé */
                    o->vus[k].jours = o->vus[k].objet ? o->vus[k].objet->id : 0;
                    o->vus[k].objet = NULL;
                }
                o->vus_definis[k] = 1;
                o->definis[k] = 0;
            }
            o->a_charger = 1;
            free(o->lies);   /* ses listes sont passées aux vues */
            o->lies = NULL;
        }
    }
    for (Objet *o = m->tas; o; o = o->suivant) oublier_lies(o);   /* rien d'écrit ailleurs : les relevés ne servent plus */
    for (size_t k = 0; m->base && k < m->nb_essais && !probleme; k++) base_point(m->base, k + 1, &probleme);
    return probleme;
}

/* « date d'inscription » → « Date d'inscription » : première lettre en capitale (ASCII, Latin-1, œ) ;
 * les sigles du programme en capitales (§ 2.4) : « numéro rcc » → « Numéro RCC ». */
static char *capitale(const char *s) { return libelle_capitale(s); }

/* capitale, puis libelle_affiche (3.138) : le libellé déduit tel qu'il s'affiche dans la langue de session. Alloué. */
static char *capitale_affichee(const Machine *m, const char *s) {
    char *fr = capitale(s);
    const char *x = libelle_affiche(m, fr);
    if (x == fr) return fr;
    char *r = grym_dupliquer(x);
    free(fr);
    return r;
}

/* Le nom d'un champ cité dans un message de la machine (3.148, conception 7, § 4.4) : en français, le nom tel quel (les
 * messages ne changent pas d'un octet) ; dans une autre langue, son libellé tel qu'il s'affiche (capitale_affichee : le
 * catalogue, la table livrée, sinon le français), jamais décliné. Alloué. */
static char *grym_nom(const Machine *m, const char *nom) {
    if (m->langue_rendu <= LANGUE_FRANCAIS || m->langue_rendu > LANGUE_ANGLAIS) return grym_dupliquer(nom ? nom : "");
    return capitale_affichee(m, nom ? nom : "");
}

/* Valeur de départ d'un champ (§ 16.7), depuis sa forme canonique. */
static Valeur valeur_de_depart(const char *type, const char *canonique) {
    long j = 0;
    if (strcmp(type, "nombre") == 0 || strcmp(type, "nombre entier") == 0) return vi_nombre_canonique(canonique);
    if (strcmp(type, "vrai ou faux") == 0) return vi_booleen(strcmp(canonique, "vrai") == 0);
    if (strcmp(type, "date") == 0 && date_lire_iso(canonique, &j)) return vi_date(j);
    if (strcmp(type, "année") == 0) return vi_annee(atol(canonique));
    if (strcmp(type, "heure") == 0 && heure_lire(canonique, &j)) return valeur_heure(j);
    return vi_texte(canonique);
}

/* Champ texte unique qui désigne un objet de l'entité (le premier), ou NULL (§ 19). */
static const char *champ_cle(const ClasseVM *c) {
    for (size_t k = 0; k < c->nb_champs; k++)
        if (c->types[k] && type_textuel(c->types[k]) && (c->uniques[k] & 1)) return c->champs[k];
    return NULL;
}

/* Objets conservés (mode 0 : liste ; 2 : nombre ; 5 : nombre dans la corbeille) dont le champ vaut v. */
static int chercher_valeur(Machine *m, const char *entite, int mode, const char *champ, const Valeur *v,
                           Valeur *r, char **erreur) {
    char *d = grym_formater("%s\x1f%d\x1f\x1f" "0\x1f(=[%s]?1)", entite, mode, champ);
    int ok = base_chercher(m->base, m, d, v, 1, r, erreur);
    free(d);
    return ok;
}

static long nombre_de(const Valeur *v) {
    long n = 0;
    if (v->type == V_NOMBRE) dec_en_long_borne(&v->nombre, 0, LONG_MAX, &n);
    return n;
}

/* Le champ saute-t-il le formulaire ? liste : champs initialisés dans le bloc, séparés par « , ». */
static int initialise(const char *liste, const char *champ) {
    size_t n = strlen(champ);
    for (const char *p = liste; *p; ) {
        const char *f = strstr(p, ", ");
        size_t l = f ? (size_t)(f - p) : strlen(p);
        if (l == n && strncmp(p, champ, n) == 0) return 1;
        p += l + (f ? 2 : 0);
    }
    return 0;
}

/* Valeur actuelle d'un champ, telle que le formulaire de modification la montre : un lien par sa clé,
 * un fichier par son nom d'origine. NULL : rien à montrer. */
static char *valeur_montree(Machine *m, const Valeur *v, const char *cle) {
    if (v->type == V_ABSENT) return NULL;
    if (v->type == V_FICHIER) return grym_dupliquer(v->fichier->nom);
    if (v->type == V_OBJET && cle) {
        char *erreur = NULL;
        if (!charger(m, v->objet, &erreur)) { free(erreur); return NULL; }
        long q = index_champ(v->objet->classe, cle);
        if (q < 0 || !v->objet->definis[q]) return NULL;
        return texte_valeur(m, &v->objet->champs[q]);
    }
    return texte_valeur(m, v);
}

typedef struct { size_t k; Valeur v; } Modification;

static void oublier_modifications(Modification *t, size_t n) {
    for (size_t q = 0; q < n; q++) valeur_liberer(&t[q].v);
    free(t);
}

/* État commun des validations : le motif d'un arrêt, et s'il est rattrapable. */
typedef struct {
    Machine *m;
    int fatal;
    char *motif;
} Attente;

/* Pose des champs par l'interface, avec la discipline des questions (§ 17) : ce qui précède est validé
 * avant, le verrou de la base repris après. NULL : tout est répondu ; sinon le motif, et a->fatal dit
 * s'il échappe aux essais. */
static char *poser(Machine *m, Chaine *sortie, Cadre *cadres, Champ *champs, size_t n,
                   Validation valider, void *vcontexte, Attente *a) {
    if (!m->iface.disponible(m->iface.contexte)) {
        a->fatal = 1;
        return grym_dupliquer("Aucune entrée : la question ne peut pas être posée ici.");
    }
    char *probleme = ouvrir_attente(m, sortie, cadres);
    if (probleme) { a->fatal = 1; return probleme; }
    size_t k = 0;
    Issue issue = m->iface.formulaire(m->iface.contexte, sortie, champs, n, &k, valider, vcontexte);
    if (issue == ISSUE_ARRET) {
        probleme = a->motif;
        a->motif = NULL;
        return probleme ? probleme : grym_dupliquer("Saisie interrompue.");
    }
    if (issue == ISSUE_INTERROMPU) {
        grym_interruption = 0;
        a->fatal = 1;
        return grym_dupliquer("Interrompu (Ctrl+C).");
    }
    if (issue == ISSUE_FIN) {
        char *invite = champ_invite(&champs[k]);
        probleme = grym_formater("Plus rien à lire : la réponse à « %s » manque.", invite);
        free(invite);
        a->fatal = 1;
        return probleme;
    }
    probleme = fermer_attente(m);   /* le verrou reprend : l'essai qui rattrape retrouve une transaction */
    if (probleme) { a->fatal = 1; return probleme; }
    if (issue == ISSUE_ANNULE) return grym_echec_dire(m->langue_rendu, "saisie", "Saisie annulée.");
    return NULL;
}

/* ---------- La connexion (3.17, grammaire § 16.20) ---------- */

static void prendre_langue_utilisateur(Machine *m);   /* 3.153 */

static int accepter_reponse(void *c, size_t k, char **message) { (void)c; (void)k; (void)message; return 0; }

static void effacer_texte(char *s) {
    if (s) { memset(s, 0, strlen(s)); free(s); }
}

/* « Les utilisateurs se connectent. » : le nom et le mot de passe, vérifiés contre les utilisateurs conservés ; s'il
 * n'y en a aucun, le premier compte se crée. Les variables GRYM_UTILISATEUR et GRYM_MOT_DE_PASSE_UTILISATEUR les donnent
 * sans rien demander (essais, serveur), comme GRYM_MOT_DE_PASSE_BASE pour la base. NULL : connecté. */
static char *connecter(Machine *m, Chaine *sortie, Cadre *cadres, int *fatal) {
    const ClasseVM *cu = classe_vm(m, "utilisateur");
    const long kn = cu ? index_champ(cu, "nom") : -1, km = cu ? index_champ(cu, "mot de passe") : -1;
    if (!cu || !cu->conserve || kn < 0 || km < 0 || !m->base) {
        *fatal = 1;
        return grym_dupliquer("La connexion demande l'entité « utilisateur », conservée, avec un nom et un mot de passe.");
    }
    const char *env_n = getenv("GRYM_UTILISATEUR"), *env_m = getenv("GRYM_MOT_DE_PASSE_UTILISATEUR");
    const int auto_ = env_n && env_m;
    /* 3.60, « grym servir --public » : la session dit chaque essai à l'aiguilleur, sur sa sortie, qu'il lit ; lui seul
     * connaît l'adresse du visiteur et freine les essais par adresse (aiguilleur.c, MARQUE_REFUS, MARQUE_CONNECTE) */
    const char *env_p = getenv("GRYM_PUBLIC");
    const int en_public = env_p && *env_p;
    for (int essai = 0; essai < 5; essai++) {
        Valeur nb;
        char *e = NULL;
        if (!base_chercher(m->base, m, "utilisateur\x1f" "2\x1f\x1f" "0\x1f", NULL, 0, &nb, &e)) { *fatal = 1; return e; }
        const int premier = nb.nombre.n == 0;   /* aucun utilisateur : le premier compte */
        valeur_liberer(&nb);
        if (premier && en_public) {   /* 3.60 : sur internet, le premier venu deviendrait le premier compte */
            *fatal = 1;
            return grym_dupliquer("Aucun utilisateur n'est conservé : le premier compte se crée sur le poste, pas sur un site "
                                  "public.");
        }
        char *nom = NULL, *mdp = NULL, *mdp2 = NULL;
        const Langue l = m->langue_rendu;   /* 3.153 : la langue de départ ; l'utilisateur n'est pas encore connu */
        if (auto_) {
            nom = grym_dupliquer(env_n);
            mdp = grym_dupliquer(env_m);
            mdp2 = grym_dupliquer(env_m);
        } else {
            Champ c[3];
            memset(c, 0, sizeof c);
            for (int q = 0; q < 3; q++) { c[q].question = 1; c[q].type = q ? "mot de passe" : "texte"; }
            char *libelles[3] = { premier ? grym_dire(l, "Premier compte : ton nom d'utilisateur ?") : grym_dire(l, "Nom d'utilisateur ?"),
                                  premier ? grym_dire(l, "Ton mot de passe (huit caractères au moins) ?") : grym_dire(l, "Mot de passe ?"),
                                  grym_dire(l, "Le même, encore ?") };
            for (int q = 0; q < 3; q++) c[q].libelle = libelles[q];
            Attente at = { m, 0, NULL };
            char *p = poser(m, sortie, cadres, c, premier ? 3 : 2, accepter_reponse, NULL, &at);
            for (int q = 0; q < 3; q++) free(libelles[q]);
            if (p) {
                for (int q = 0; q < 3; q++) effacer_texte(c[q].ligne);
                free(at.motif);
                *fatal = 1;   /* sans connexion, le programme ne va pas plus loin */
                return p;
            }
            nom = c[0].ligne;
            mdp = c[1].ligne;
            mdp2 = premier ? c[2].ligne : NULL;
        }
        char *refus = NULL;
        char *probleme = NULL;
        if (premier) {
            if (!nom || !*nom) refus = grym_dire(l, "Le nom est vide.");
            else if (!mdp || strlen(mdp) < 8) refus = grym_dire(l, "Le mot de passe a huit caractères au moins.");
            else if (!mdp2 || strcmp(mdp, mdp2) != 0) refus = grym_dire(l, "Les deux mots de passe diffèrent.");
            else {
                Objet *o = creer_objet(m, cu, m->epoque);
                ecrire_champ(m, o, (size_t)kn, vi_texte(nom));
                Valeur emp = vi_texte("");
                free(emp.texte);
                emp.texte = empreinte_creer(mdp);
                ecrire_champ(m, o, (size_t)km, emp);
                long id = 0;
                if (base_conserver(m->base, o, &id, &probleme)) {
                    ecrire_id(m, o, id);
                    journaliser(m, o, NULL, NULL, "créé", &probleme);
                }
                if (!probleme) m->connecte = o;
            }
        } else {
            Valeur pn = vi_texte(nom ? nom : ""), r;
            /* compter d'abord : « l'utilisateur conservé dont … » (mode 1) échoue s'il n'y en a aucun */
            if (base_chercher(m->base, m, "utilisateur\x1f" "2\x1f\x1f" "0\x1f(=[nom]?1)", &pn, 1, &r, &probleme)) {
                const int un = r.type == V_NOMBRE && r.nombre.n == 1 && r.nombre.ch && r.nombre.ch[0] == 1 && r.nombre.exp == 0;
                valeur_liberer(&r);
                if (un && base_chercher(m->base, m, "utilisateur\x1f" "1\x1f\x1f" "0\x1f(=[nom]?1)", &pn, 1, &r, &probleme)) {
                    Objet *o = r.type == V_OBJET ? r.objet : NULL;
                    if (o && charger(m, o, &probleme) && o->definis[km] && o->champs[km].type == V_TEXTE
                        && empreinte_verifier(mdp ? mdp : "", o->champs[km].texte))
                        m->connecte = o;
                    valeur_liberer(&r);
                }
            }
            valeur_liberer(&pn);
            if (!m->connecte && !probleme) refus = grym_dire(l, "Nom ou mot de passe faux.");
        }
        effacer_texte(mdp);
        effacer_texte(mdp2);
        if (en_public && !probleme) {
            fputs(m->connecte ? "[grym-public] connecté\n" : "[grym-public] refus\n", stdout);
            fflush(stdout);
        }
        if (m->connecte) {   /* le journal porte son nom (2.87) */
            free(m->signature);
            m->signature = nom;
            free(refus);
            prendre_langue_utilisateur(m);   /* 3.153 : après le mot de passe vérifié, jamais avant */
            return NULL;
        }
        free(nom);
        if (probleme) { free(refus); *fatal = 1; return probleme; }
        if (auto_) { *fatal = 1; return refus; }
        chaine_ajouter(sortie, refus);
        chaine_ajouter(sortie, "\n");
        free(refus);
    }
    *fatal = 1;
    return grym_dire(m->langue_rendu, "Cinq essais sans connexion : le programme s'arrête.");
}

/* Une réponse refusée pendant un Ctrl+C : l'arrêt l'emporte sur la relance. */
static int interrompu(Attente *a, char **message) {
    if (!grym_interruption) return 0;
    grym_interruption = 0;
    free(*message);
    *message = NULL;
    a->motif = grym_dupliquer("Interrompu (Ctrl+C).");
    a->fatal = 1;
    return 1;
}

/* « la réponse à » : un champ, lu selon son type (§ 17). */
typedef struct {
    Attente a;
    Champ *champ;
    const char *type;
    Valeur r;
} Demande;

static int valider_demande(void *vcontexte, size_t k, char **message) {
    (void)k;
    Demande *d = vcontexte;
    char *ligne = d->champ->ligne;
    d->champ->ligne = NULL;
    Valeur v;
    char *pb = NULL;
    int lu = lire_reponse(d->a.m->langue_rendu, 1, d->type, ligne, &v, &pb);
    free(ligne);
    if (lu) {
        valeur_liberer(&d->r);
        d->r = v;
        return 0;
    }
    *message = pb;
    return interrompu(&d->a, message) ? -1 : 1;
}

/* Un champ du formulaire, vu par la machine. */
typedef struct {
    size_t k;               /* rang du champ dans la classe */
    const ClasseVM *lie;    /* lien : l'entité liée ; sa clé */
    const char *cle;
    int fichier, facultatif, unique;
    char *actuel;           /* modification : la valeur actuelle montrée ; NULL sinon */
    int a_depart;
    Valeur depart;
} ChampMachine;

typedef struct {
    Attente a;
    Objet *o;
    int modifier;
    Chaine *sortie;
    Cadre *cadres;
    Champ *champs;
    ChampMachine *infos;
    Modification *attente;   /* modification : écrite après la dernière réponse (tout ou rien) */
    size_t nb_attente;
} Formulaire;

static void en_attente(Formulaire *f, size_t k, Valeur v) {
    f->attente[f->nb_attente].k = k;
    f->attente[f->nb_attente++].v = v;
}

/* Lit la réponse au champ q : 0 acceptée, 1 relance (*message), -1 arrêt (f->a.motif). */
static int lire_champ(Formulaire *f, size_t q, char **message) {
    Machine *m = f->a.m;
    const ChampMachine *ci = &f->infos[q];
    const ClasseVM *cl = f->o->classe;
    size_t k = ci->k;
    const char *champ = cl->champs[k], *type = cl->types[k];
    char *ligne = f->champs[q].ligne ? f->champs[q].ligne : grym_dupliquer("");
    f->champs[q].ligne = NULL;
    char *t = ligne;
    while (*t == ' ' || *t == '\t') t++;
    size_t n = strlen(t);
    while (n && (t[n - 1] == ' ' || t[n - 1] == '\t')) t[--n] = '\0';
    Fichier *recu = NULL;   /* un fichier téléversé par l'interface (docs/v2.md, § 10), au lieu d'un chemin */
    if (f->champs[q].fichier_recu) {
        recu = grym_allouer(sizeof *recu);
        recu->base = NULL;
        recu->cle = 0;
        recu->octets = f->champs[q].octets;
        recu->taille = f->champs[q].taille;
        recu->nom = f->champs[q].nom_fichier ? f->champs[q].nom_fichier : grym_dupliquer("fichier");
        recu->format = format_image(recu->octets, recu->taille);
        recu->references = 1;
        f->champs[q].octets = NULL;
        f->champs[q].nom_fichier = NULL;
        f->champs[q].fichier_recu = 0;
        n = 1;   /* une réponse, même si la ligne est vide */
    }
    if (f->champs[q].vider) {   /* « - » : le champ devient absent (§ 19) */
        if (recu) { Valeur x = valeur_nombre(dec_zero()); x.fichier = recu; x.type = V_FICHIER; valeur_liberer(&x); }
        free(ligne);
        en_attente(f, k, vi_absent(champ));
        return 0;
    }
    if (ci->actuel && !n) { free(ligne); return 0; }   /* ligne vide : la valeur actuelle reste */
    Valeur v;
    int pris = 0;
    char *relance = NULL;
    if (!n) {
        if (ci->facultatif) { free(ligne); return 0; }   /* reste absent */
        if (ci->a_depart) { v = valeur_copier(&ci->depart); pris = 1; }
        else relance = grym_dire(m->langue_rendu, "Une réponse est attendue.");
    } else if (ci->lie) {
        Valeur cherche = vi_texte(t), l;
        char *erreur = NULL;
        if (!chercher_valeur(m, ci->lie->nom, 0, ci->cle, &cherche, &l, &erreur)) {
            valeur_liberer(&cherche);
            free(ligne);
            f->a.motif = erreur;
            return -1;
        }
        if (l.type == V_LISTE && l.liste->n) {
            Objet *x = machine_objet_en_base(m, l.liste->ids[0], l.liste->classes[0], &erreur);
            if (x) { v = vi_objet(x); pris = 1; }
            else relance = erreur;
        } else {
            char *nom = grym_nom(m, ci->cle);   /* 3.148 : le champ clé tel qu'il s'affiche, hors du français */
            relance = ci->lie->feminin
                    ? grym_dire(m->langue_rendu, "Aucune %s conservée n'a « %s » pour %s.", ci->lie->nom, t, nom)
                    : grym_dire(m->langue_rendu, "Aucun %s conservé n'a « %s » pour %s.", ci->lie->nom, t, nom);
            free(nom);
        }
        valeur_liberer(&l);
        valeur_liberer(&cherche);
    } else if (ci->fichier) {
        char *erreur = NULL;
        Fichier *fi = recu ? recu : lire_fichier(m, t, &erreur);
        recu = NULL;
        if (fi) {
            v = valeur_nombre(dec_zero());
            v.type = V_FICHIER;
            v.fichier = fi;
            pris = 1;
        } else {
            relance = erreur;
        }
    } else {
        char *fr = valeur_recue(m, cl, k, t);   /* 3.138 : « bezahlt » choisi revient « payée », avant toute écriture */
        pris = lire_reponse(m->langue_rendu, 1, type, fr ? fr : t, &v, &relance);
        free(fr);
    }
    free(ligne);
    if (pris) relance = verifier_type_champ(m, champ, type, &v, ci->facultatif, cl->valeurs[k]);
    if (pris && !relance && ci->unique && m->base && ci->actuel) {
        char *x = valeur_montree(m, &v, ci->cle);   /* garder sa propre valeur n'est pas un doublon */
        int meme = x && strcmp(x, ci->actuel) == 0;
        free(x);
        if (meme) { en_attente(f, k, v); return 0; }
    }
    if (pris && !relance && ci->unique && m->base) {
        /* une valeur unique déjà prise, même dans la corbeille, se refuse dès la réponse */
        const char *table = cl->proprietaires[k]->nom;
        Valeur r1, r2;
        char *erreur = NULL;
        if (!chercher_valeur(m, table, 2, champ, &v, &r1, &erreur)) {
            valeur_liberer(&v);
            f->a.motif = erreur;
            return -1;
        }
        if (!chercher_valeur(m, table, 5, champ, &v, &r2, &erreur)) {
            valeur_liberer(&r1);
            valeur_liberer(&v);
            f->a.motif = erreur;
            return -1;
        }
        if (nombre_de(&r1) + nombre_de(&r2) > 0) {
            char *x = texte_valeur(m, &v);
            relance = grym_dire(m->langue_rendu, "« %s » est déjà pris.", x);
            free(x);
        }
        valeur_liberer(&r1);
        valeur_liberer(&r2);
    }
    if (pris && !relance) {
        if (f->modifier) en_attente(f, k, v);
        else ecrire_champ(m, f->o, k, v);
        return 0;
    }
    if (pris) valeur_liberer(&v);
    *message = relance;
    return interrompu(&f->a, message) ? -1 : 1;
}

/* Validation d'un champ du formulaire : le verrou reprend le temps de la vérifier (liens, unicité),
 * puis se rend avant la question suivante (§ 17). */
static int valider_champ(void *vcontexte, size_t q, char **message) {
    Formulaire *f = vcontexte;
    char *probleme = fermer_attente(f->a.m);
    if (probleme) {
        free(f->champs[q].ligne);
        f->champs[q].ligne = NULL;
        f->a.motif = probleme;
        f->a.fatal = 1;
        return -1;
    }
    int r = lire_champ(f, q, message);
    if (r < 0) return -1;
    probleme = ouvrir_attente(f->a.m, f->sortie, f->cadres);
    if (probleme) {
        free(*message);
        *message = NULL;
        f->a.motif = probleme;
        f->a.fatal = 1;
        return -1;
    }
    return r;
}

/* Remplit l'objet par un formulaire (grammaire, § 19). modifier : « Saisir à nouveau », chaque valeur
 * actuelle montrée, les champs écrits seulement après la dernière réponse (tout ou rien).
 * *fatal : erreur qu'aucun essai ne rattrape (entrée épuisée, base perdue, Ctrl+C). */
static char *saisir_formulaire(Machine *m, Objet *o, const char *deja, Chaine *sortie, Cadre *cadres, int *fatal,
                               int modifier) {
    const ClasseVM *cl = o->classe;
    if (modifier) {
        char *erreur = NULL;
        if (o->id && !charger(m, o, &erreur)) return erreur;
        if (o->id && m->base && base_est_supprime(m->base, o->id)) {
            char *qui = article_classe(cl);
            char *r = grym_formater("Cet objet (%s) est dans la corbeille : rétablis-le d'abord.", qui);
            free(qui);
            return r;
        }
    }
    size_t cap = cl->nb_champs ? cl->nb_champs : 1;
    Formulaire f = { { m, 0, NULL }, o, modifier, sortie, cadres,
                     grym_allouer(cap * sizeof(Champ)), grym_allouer(cap * sizeof(ChampMachine)),
                     grym_allouer(cap * sizeof(Modification)), 0 };
    size_t n = 0;
    char *probleme = NULL;
    /* les champs à demander, décrits d'avance : un lien impossible à demander se signale avant toute question */
    for (size_t k = 0; k < cl->nb_champs && !probleme; k++) {
        const char *champ = cl->champs[k], *type = cl->types[k];
        if ((cl->uniques[k] & 8) || initialise(deja, champ) || !type) continue;
        ChampMachine ci = { k, NULL, NULL, 0, (cl->uniques[k] & 2) != 0, (cl->uniques[k] & 1) != 0, NULL, 0, vi_absent(champ) };
        ci.fichier = type_fichier(type);
        static const char *const BASE[] = { "texte", "nombre", "nombre entier", "vrai ou faux", "date", "année", "heure" };
        int de_base = ci.fichier;
        for (size_t q = 0; q < sizeof BASE / sizeof *BASE; q++) de_base |= strcmp(type, BASE[q]) == 0;
        /* courriel, téléphone, adresse web : des textes ; un mot de passe ne passe pas par le formulaire, qui ne le hacherait pas,
         * ni un secret, qu'il montrerait en clair */
        de_base |= type_textuel(type) && !type_cache(type);
        if (!de_base) {
            ci.lie = classe_vm(m, type);
            ci.cle = ci.lie ? champ_cle(ci.lie) : NULL;
            if (!ci.cle) {
                if (ci.facultatif) { valeur_liberer(&ci.depart); continue; }
                valeur_liberer(&ci.depart);
                probleme = grym_formater("Le champ « %s » ne se demande pas : « %s » n'a aucun champ texte unique qui "
                                         "désigne un objet. Donne-lui sa valeur dans le bloc du nouvel objet.", champ, type);
                break;
            }
        }
        /* un mot de passe ne se propose pas en valeur actuelle : vide, il est gardé ; tapé, il est remplacé (§ 16.1) */
        ci.actuel = modifier && o->definis[k] && !type_cache(o->classe->types[k]) ? valeur_montree(m, &o->champs[k], ci.cle) : NULL;
        ci.a_depart = !modifier && cl->departs[k] != NULL;
        if (ci.a_depart) {
            valeur_liberer(&ci.depart);
            ci.depart = valeur_de_depart(type, cl->departs[k]);
        }
        Champ c;
        memset(&c, 0, sizeof c);
        /* 3.138 : dans une interface, le libellé dans la langue de session ; la question de la console reste en français */
        c.libelle = m->iface.riche ? capitale_affichee(m, champ) : capitale(champ);
        c.type = type;
        if (cl->valeurs[k]) {   /* valeurs permises (§ 16.15) : un menu complet ; en console, la liste dans la question */
            char **vals = decouper_valeurs(cl->valeurs[k], &c.nb_suggestions);
            /* 3.138 : dans une interface, les valeurs dans la langue de session ; la réponse revient en français
             * (lire_champ). La question de la console reste en français. */
            for (size_t v = 0; m->iface.riche && v < c.nb_suggestions; v++) vals[v] = permise_affichee(m, cl, k, vals[v]);
            c.suggestions = (const char *const *)vals;
            c.suggestions_completes = 1;
            if (!m->iface.riche) {
                char *l = lister_valeurs(cl->valeurs[k]);
                char *x = grym_formater("%s (%s)", c.libelle, l);
                free(l);
                free((char *)c.libelle);
                c.libelle = x;
            }
        }
        c.videable = ci.actuel && ci.facultatif;
        c.facultatif = ci.facultatif;
        if (ci.lie && m->iface.riche && m->base) {   /* un lien : les clés existantes en suggestions (§ 10) */
            char **vals = NULL;
            size_t nv = 0;
            char *erreur = NULL;
            long kc = index_champ(ci.lie, ci.cle);
            /* 1001 demandées : la millième et unième dit que la liste n'est pas complète (docs/v2.md, § 10) */
            if (kc >= 0 && base_valeurs(m->base, ci.lie->nom, ci.lie->proprietaires[kc]->nom, ci.cle, 1001, &vals, &nv, &erreur)) {
                c.suggestions_completes = nv <= 1000;
                if (nv > 1000) { free(vals[1000]); nv = 1000; }
                c.suggestions = (const char *const *)vals;
                c.nb_suggestions = nv;
            } else {
                free(erreur);
            }
        }
        c.valeur = ci.actuel ? grym_dupliquer(ci.actuel) : ci.a_depart ? texte_valeur(m, &ci.depart) : NULL;
        if (m->iface.riche && cl->valeurs[k]) c.valeur = permise_affichee(m, cl, k, (char *)c.valeur);   /* 3.138 */
        f.champs[n] = c;
        f.infos[n++] = ci;
    }
    if (!probleme && n) {
        probleme = poser(m, sortie, cadres, f.champs, n, valider_champ, &f, &f.a);
        if (f.a.fatal) *fatal = 1;
    }
    if (!probleme && modifier) {
        /* toutes les réponses sont là : les champs s'écrivent maintenant, et la base les suit (§ 16.3) */
        for (size_t q = 0; q < f.nb_attente && !probleme; q++) {
            char *avant = avant_journal(m, o, f.attente[q].k);   /* 2.85 */
            ecrire_champ(m, o, f.attente[q].k, f.attente[q].v);
            f.attente[q].v = vi_absent("");
            if (o->id) base_ecrire_champ(m->base, o, f.attente[q].k, &probleme);
            if (!probleme) journaliser_champ(m, o, f.attente[q].k, avant, &probleme);
            else free(avant);
        }
    }
    for (size_t q = 0; q < n; q++) {
        for (size_t k2 = 0; k2 < f.champs[q].nb_suggestions; k2++) free((char *)f.champs[q].suggestions[k2]);
        free((void *)f.champs[q].suggestions);
        free(f.champs[q].octets);
        free(f.champs[q].nom_fichier);
        free((char *)f.champs[q].libelle);
        free((char *)f.champs[q].valeur);
        free(f.champs[q].ligne);
        free(f.infos[q].actuel);
        valeur_liberer(&f.infos[q].depart);
    }
    free(f.champs);
    free(f.infos);
    oublier_modifications(f.attente, f.nb_attente);
    free(f.a.motif);
    return probleme;
}

/* 3.163, revue finale : un formulaire posé à l'employé dans un bloc « Dans la langue de x : » (ou une portée) parle la
 * langue de session, ses libellés comme ses refus, comme un écran ou une fiche ; la portée reprend ensuite, l'échec ou
 * l'annulation compris. */
static char *saisir(Machine *m, Objet *o, const char *deja, Chaine *sortie, Cadre *cadres, int *fatal, int modifier) {
    RendusSuspendus suspendus;
    rendus_suspendre(m, &suspendus);
    char *r = saisir_formulaire(m, o, deja, sortie, cadres, fatal, modifier);
    rendus_reprendre(m, &suspendus);
    return r;
}

/* ---------------------------------------------------------------- */
/* Fiche d'un objet (grammaire, § 20)                               */
/* ---------------------------------------------------------------- */

static size_t largeur_utf8(const char *s) {
    size_t n = 0;
    for (; *s; s++) if (((unsigned char)*s & 0xC0) != 0x80) n++;
    return n;
}

/* Un objet tel qu'une fiche le nomme : par sa clé, sinon « un compositeur ». */
static int filtre_de_zone(const Machine *m, size_t k) {   /* 2.48 : le rang du filtre de la zone k, ou −1 */
    for (size_t q = 0; q < m->nb_filtres; q++) if (m->filtres_k[q] == k) return (int)q;
    return -1;
}

static void oublier_filtres(Machine *m) {
    for (size_t q = 0; q < m->nb_filtres; q++) valeur_liberer(&m->filtres[q]);
    free(m->filtres);
    free(m->filtres_k);
    m->filtres = NULL;
    m->filtres_k = NULL;
    m->nb_filtres = 0;
}

static char *nom_objet(Machine *m, Objet *x) {
    const char *cle = champ_cle(x->classe);
    if (cle && m->publication && m->site_politique && statut_publie(m, x->classe, (size_t)index_champ(x->classe, cle)))
        return article_classe(x->classe);   /* 3.57 : une clé cachée ne se montre pas, même pour nommer l'objet */
    Valeur v = vi_objet(x);
    char *r = cle ? valeur_montree(m, &v, cle) : NULL;
    valeur_liberer(&v);
    return r ? r : article_classe(x->classe);
}

/* « Afficher la fiche de p. » : chaque champ et sa valeur, un lien par sa clé, un multiple par ses objets. */
/* La couleur d'étiquette d'une valeur permise (§ 16.15) : sa lettre, ou 0 si elle n'en a pas. */
static char lettre_etiquette(const ClasseVM *cl, size_t q, const char *t) {
    if (!cl->couleurs || !cl->couleurs[q] || !cl->valeurs || !cl->valeurs[q] || !t || !*t) return 0;
    size_t rang = 0;
    for (const char *p = cl->valeurs[q]; p;) {
        const char *f = strchr(p, '\x1e');
        const size_t l = f ? (size_t)(f - p) : strlen(p);
        if (l == strlen(t) && strncmp(p, t, l) == 0) {
            const char lettre = rang < strlen(cl->couleurs[q]) ? cl->couleurs[q][rang] : '-';
            return lettre == '-' ? 0 : lettre;
        }
        rang++;
        p = f ? f + 1 : NULL;
    }
    return 0;
}

/* Un courriel s'écrit, une adresse web s'ouvre (§ 22.13) : la sorte de lien qu'en fait une fiche. */
static int lien_du_type(const char *type) {
    if (!type) return 0;
    if (strcmp(type, "courriel") == 0) return LIEN_COURRIEL;
    if (strcmp(type, "adresse web") == 0) return LIEN_WEB;
    return 0;
}

static char *afficher_fiche(Machine *m, Objet *o, Chaine *sortie) {
    char *erreur = NULL;
    if (o->id && !charger(m, o, &erreur)) return erreur;
    const ClasseVM *cl = o->classe;
    size_t n = cl->nb_champs;
    LigneFiche *l = grym_allouer((n ? n : 1) * sizeof *l);
    char **textes = grym_allouer((n ? n : 1) * sizeof *textes);
    char **libelles = grym_allouer((n ? n : 1) * sizeof *libelles);
    for (size_t k = 0; k < n && !erreur; k++) {
        memset(&l[k], 0, sizeof l[k]);
        libelles[k] = capitale_affichee(m, cl->champs[k]);   /* 3.138 */
        textes[k] = NULL;
        if (cl->uniques[k] & 8) {   /* un champ multiple : ses objets, dans l'ordre où ils ont été gagnés */
            Chaine c = {0};
            long *ids = NULL;
            char **classes = NULL;
            size_t nm = 0;
            if (o->id && m->base && base_membres(m->base, cl, k, o->id, &ids, &classes, &nm, &erreur)) {
                for (size_t q = 0; q < nm && !erreur; q++) {
                    Objet *x = machine_objet_en_base(m, ids[q], classes[q], &erreur);
                    if (!x) break;
                    char *t = nom_objet(m, x);
                    if (q) chaine_ajouter(&c, ", ");
                    chaine_ajouter(&c, t);
                    free(t);
                }
            }
            for (size_t q = 0; q < nm; q++) free(classes[q]);
            free(classes);
            free(ids);
            textes[k] = c.n ? chaine_rendre(&c) : (free(c.d), grym_dupliquer("aucun"));
        } else if (!o->definis[k] || o->champs[k].type == V_ABSENT) {
            textes[k] = grym_dupliquer("absent");
        } else if (o->champs[k].type == V_OBJET) {
            textes[k] = nom_objet(m, o->champs[k].objet);
        } else if (type_cache(o->classe->types[k])) {
            textes[k] = grym_dupliquer("••••••");   /* un mot de passe, un secret ne se montrent pas (§ 16.1, § 22.17) */
        } else {
            textes[k] = texte_valeur(m, &o->champs[k]);
            l[k].etiquette = lettre_etiquette(cl, k, textes[k]);   /* « payée » en vert (§ 16.15) */
            if (o->champs[k].type == V_TEXTE) textes[k] = permise_affichee(m, cl, k, textes[k]);   /* 3.138 : « bezahlt » */
            l[k].lien = o->champs[k].type == V_TEXTE ? lien_du_type(cl->types[k]) : 0;
            char *illisible = NULL;
            const char *montre = o->champs[k].type == V_FICHIER ? format_montre(o->champs[k].fichier, &illisible) : NULL;
            if (montre && octets_du_fichier(o->champs[k].fichier, &illisible)) {   /* une image, ou un son (§ 15.7) */
                l[k].octets = o->champs[k].fichier->octets;
                l[k].taille = o->champs[k].fichier->taille;
                l[k].format = montre;
            }
            free(illisible);
        }
        l[k].libelle = libelles[k];
        l[k].texte = textes[k];
    }
    if (!erreur) {
        const char *cle = champ_cle(cl);
        char *nom = capitale_affichee(m, cl->nom);
        char *clef = NULL;
        if (cle) { long kc = index_champ(cl, cle); if (kc >= 0 && o->definis[kc]) clef = texte_valeur(m, &o->champs[kc]); }
        char *titre = clef ? grym_formater("%s %s", nom, clef) : grym_dupliquer(nom);
        if (m->iface.afficher_fiche) {
            m->iface.afficher_fiche(m->iface.contexte, sortie, titre, l, n);
        } else {   /* la console : le titre, puis une colonne de libellés alignés */
            size_t large = 0;
            for (size_t k = 0; k < n; k++) if (largeur_utf8(l[k].libelle) > large) large = largeur_utf8(l[k].libelle);
            chaine_ajouter(sortie, titre);
            chaine_ajouter(sortie, "\n");
            for (size_t k = 0; k < n; k++) {
                chaine_ajouter(sortie, "  ");
                chaine_ajouter(sortie, l[k].libelle);
                for (size_t e = largeur_utf8(l[k].libelle); e < large + 2; e++) chaine_ajouter(sortie, " ");
                chaine_ajouter(sortie, l[k].texte);
                chaine_ajouter(sortie, "\n");
            }
        }
        free(titre);
        free(clef);
        free(nom);
    }
    for (size_t k = 0; k < n; k++) { free(textes[k]); free(libelles[k]); }
    free(textes);
    free(libelles);
    free(l);
    return erreur;
}

/* ---------------------------------------------------------------- */
/* Écrans (grammaire, § 22)                                          */
/* ---------------------------------------------------------------- */



static void html_echapper(Chaine *c, const char *t);

/* Les octets en base64, pour une image dans la page (data:). */
static void ajouter_base64(Chaine *c, const unsigned char *o, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char q[5] = {0};
    for (size_t i = 0; i < n; i += 3) {
        const unsigned v = (unsigned)o[i] << 16 | (i + 1 < n ? (unsigned)o[i + 1] << 8 : 0) | (i + 2 < n ? o[i + 2] : 0);
        q[0] = T[v >> 18 & 63];
        q[1] = T[v >> 12 & 63];
        q[2] = i + 1 < n ? T[v >> 6 & 63] : '=';
        q[3] = i + 2 < n ? T[v & 63] : '=';
        chaine_ajouter(c, q);
    }
}

/* Les éléments de k jusqu'à la fin du bloc qui les contient ; rend l'indice qui suit. Un « côte à côte » est un tableau
 * d'une ligne, une cellule par élément ou par bloc qu'il contient (2.25). */
static size_t document_elements(const EcranVM *e, size_t k, Chaine *c, int cote);

static size_t document_un(const EcranVM *e, size_t k, Chaine *c) {
    const ElementEcran *el = &e->elements[k];
    switch (el->sorte) {
    case ELEMENT_TEXTE: {
        const char *t = e->textes[k] ? e->textes[k] : (el->texte ? el->texte : "");
        if (el->capitales == 2) {
            /* la section paiement (2.28) : les lignes du Swiss QR Code, que la mise en page dessine en bas de la
             * dernière page ; rien sans elles (un cabinet sans IBAN) */
            if (*t && strcmp(t, "…") != 0) {
                chaine_ajouter(c, "<p class=\"grym-paiement\" title=\"");
                ajouter_base64(c, (const unsigned char *)t, strlen(t));
                chaine_ajouter(c, "\"></p>\n");
            }
            return k + 1;
        }
        if (el->capitales) {
            char *m = texte_majuscules(t);
            chaine_ajouter(c, "<p class=\"capitales\">");
            html_echapper(c, m);
            free(m);
        } else {
            chaine_ajouter(c, "<p>");
            for (const char *p = t; *p; p++) {   /* un retour à la ligne reste un retour à la ligne */
                if (*p == '\n') { chaine_ajouter(c, "<br>"); continue; }
                char u[2] = { *p, 0 };
                html_echapper(c, u);
            }
        }
        chaine_ajouter(c, "</p>\n");
        return k + 1;
    }
    case ELEMENT_IMAGE:
        if (el->octets && el->taille) {
            char *a = el->largeur > 0 ? grym_formater(" width=\"%d\"", el->largeur) : grym_dupliquer("");
            char *h = el->hauteur > 0 ? grym_formater(" height=\"%d\"", el->hauteur) : grym_dupliquer("");
            const char *mime = el->format && strcmp(el->format, "JPEG") == 0 ? "image/jpeg" : el->format && strcmp(el->format, "GIF") == 0
                             ? "image/gif" : el->format && strcmp(el->format, "WebP") == 0 ? "image/webp" : "image/png";
            chaine_ajouter(c, "<p><img");
            chaine_ajouter(c, a);
            chaine_ajouter(c, h);
            chaine_ajouter(c, " src=\"data:");
            chaine_ajouter(c, mime);
            chaine_ajouter(c, ";base64,");
            ajouter_base64(c, el->octets, el->taille);
            chaine_ajouter(c, "\"></p>\n");
            free(a);
            free(h);
        }
        return k + 1;
    case ELEMENT_LISTE: {
        const size_t nc = e->nb_colonnes[k], nl = e->doc_lignes ? e->doc_lignes[k] : 0;
        chaine_ajouter(c, "<table class=\"liste\" width=\"100%\" cellspacing=\"0\" cellpadding=\"4\"><thead><tr>");
        for (size_t q = 0; q < nc; q++) {
            chaine_ajouter(c, "<th align=\"left\">");
            html_echapper(c, e->colonnes[k][q]);
            chaine_ajouter(c, "</th>");
        }
        chaine_ajouter(c, "</tr></thead><tbody>\n");
        for (size_t r = 0; r < nl; r++) {
            chaine_ajouter(c, "<tr>");
            for (size_t q = 0; q < nc; q++) {
                chaine_ajouter(c, "<td>");
                html_echapper(c, e->doc_cellules[k][r * nc + q]);
                chaine_ajouter(c, "</td>");
            }
            chaine_ajouter(c, "</tr>\n");
        }
        chaine_ajouter(c, "</tbody></table>\n");
        return k + 1;
    }
    case ELEMENT_COTE_A_COTE:
        chaine_ajouter(c, "<table class=\"cote\" width=\"100%\" cellspacing=\"0\" cellpadding=\"0\"><tr>");
        k = document_elements(e, k + 1, c, 1);
        chaine_ajouter(c, "</tr></table>\n");
        return k;
    case ELEMENT_L_UN_SOUS_L_AUTRE: case ELEMENT_LIBRE: case ELEMENT_ONGLETS: case ELEMENT_ONGLET:
        chaine_ajouter(c, "<div>");
        k = document_elements(e, k + 1, c, 0);
        chaine_ajouter(c, "</div>\n");
        return k;
    case ELEMENT_GROUPE:
        chaine_ajouter(c, "<div class=\"groupe\"><p class=\"capitales\">");
        if (el->texte) { char *m = texte_majuscules(el->texte); html_echapper(c, m); free(m); }
        chaine_ajouter(c, "</p>");
        k = document_elements(e, k + 1, c, 0);
        chaine_ajouter(c, "</div>\n");
        return k;
    default:   /* bouton, zone, graphique, menu : rien sur le papier */
        if (el->sorte == ELEMENT_MENU) {
            size_t p = 1;
            for (k++; k < e->n && p; k++) {
                const int s = e->elements[k].sorte;
                if (s == ELEMENT_FIN_DE_BLOC) p--;
                else if (s == ELEMENT_COTE_A_COTE || s == ELEMENT_L_UN_SOUS_L_AUTRE || s == ELEMENT_GROUPE || s == ELEMENT_LIBRE
                         || s == ELEMENT_ONGLETS || s == ELEMENT_ONGLET || s == ELEMENT_MENU) p++;
            }
            return k;
        }
        return k + 1;
    }
}

static size_t document_elements(const EcranVM *e, size_t k, Chaine *c, int cote) {
    while (k < e->n && e->elements[k].sorte != ELEMENT_FIN_DE_BLOC) {
        if (cote) chaine_ajouter(c, "<td valign=\"top\">");
        k = document_un(e, k, c);
        if (cote) chaine_ajouter(c, "</td>");
    }
    return k < e->n ? k + 1 : k;   /* la fin du bloc */
}

/* La page d'un document (2.25) : A4, le titre, puis les éléments dans l'ordre ; les listes en tableaux. lang : le code de la
 * langue de rendu (1.143), que le PDF lit pour son pied de page et les intitulés de la QR-facture. */
static char *document_html(const EcranVM *e, const char *lang, const char *sans_titre) {
    Chaine c = {0};
    chaine_ajouter(&c, "<!DOCTYPE html>\n<html lang=\"");
    chaine_ajouter(&c, lang);
    chaine_ajouter(&c, "\"><head><meta charset=\"utf-8\"><title>");
    html_echapper(&c, e->titre ? e->titre : sans_titre);   /* « Document », dans la langue de rendu (3.138, 3.158) */
    chaine_ajouter(&c, "</title><style>@page{size:A4;margin:18mm 15mm}"
                       "body{font-family:Helvetica,Arial,sans-serif;font-size:10pt;color:#111}"
                       "h1{font-size:18pt;margin:0 0 12px}p{margin:0 0 6px}"
                       "p.capitales{font-size:8pt;letter-spacing:1px;color:#555;margin-top:10px}"
                       "table.liste{border-collapse:collapse;width:100%;margin:6px 0 10px}"
                       "table.liste th{text-align:left;border-bottom:1.5pt solid #333;padding:4px 6px}"
                       "table.liste td{border-bottom:0.5pt solid #bbb;padding:4px 6px}"
                       "table.cote td{vertical-align:top;padding-right:12px}"
                       "div.groupe{margin:8px 0}</style></head><body>\n");
    if (e->titre && *e->titre) {   /* le titre, en style écrit sur la balise : QTextDocument ne lit pas toujours h1{…} */
        chaine_ajouter(&c, "<p style=\"font-size:20pt;font-weight:bold;margin:4px 0 14px\">");
        html_echapper(&c, e->titre);
        chaine_ajouter(&c, "</p>\n");
    }
    size_t k = 0;
    while (k < e->n) k = document_un(e, k, &c);
    chaine_ajouter(&c, "</body></html>\n");
    return chaine_rendre(&c);
}

static void ecran_detruire(EcranVM *e) {
    if (!e) return;
    free(e->rendus.pile);   /* 3.163 : jamais reprises (l'écran fermé autrement que par ÉCRAN_FERMER) */
    base_geste_abandonner(e->geste);   /* 3.67 : la pile ne survit pas à l'écran */
    gestes_vider(&e->defaire, &e->nb_defaire);
    gestes_vider(&e->refaire, &e->nb_refaire);
    eclipses_vider(e);
    for (size_t k = 0; e->fr && k < e->n; k++) {   /* 3.143 */
        free(e->fr[k].zone);
        free(e->fr[k].indication);
        free(e->fr[k].unite);
        for (size_t c = 0; c < e->fr[k].nb_colonnes; c++) free(e->fr[k].colonnes[c]);
        free(e->fr[k].colonnes);
    }
    free(e->fr);
    for (size_t k = 0; k < e->n; k++) {
        if (e->images) valeur_liberer(&e->images[k]);
        free(e->textes[k]);
        if (e->textes_source) free(e->textes_source[k]);
        for (size_t c = 0; c < e->nb_colonnes[k]; c++) free(e->colonnes[k][c]);
        free(e->colonnes[k]);
        free(e->champs[k]);
        valeur_liberer(&e->listes[k]);
        free(e->types[k]);
        free(e->indications[k]);
        free(e->bornes[k]);
        free(e->unites[k]);
        if (e->chemins[k]) {
            for (size_t c = 0; c < e->nb_colonnes[k]; c++) free(e->chemins[k][c]);
            free(e->chemins[k]);
        }
        if (e->choix_montres && e->choix_montres[k]) {
            for (size_t c = 0; c < e->nb_choix[k]; c++) free(e->choix_montres[k][c]);
            free(e->choix_montres[k]);
        }
        for (size_t c = 0; c < e->nb_choix[k]; c++) free(e->choix[k][c]);
        free(e->choix[k]);
    }
    free(e->choix_montres);
    free(e->types);
    free(e->indications);
    free(e->bornes);
    free(e->unites);
    free(e->chemins);
    free(e->choix);
    free(e->nb_choix);
    free(e->champ);
    free(e->etats);
    free(e->images);
    free(e->calcules);
    free(e->sons);
    free(e->tailles_sons);
    for (size_t k = 0; e->grilles && k < e->n; k++) free(e->grilles[k]);
    free(e->grilles);
    for (size_t k = 0; e->doc_cellules && k < e->n; k++) {
        for (size_t x = 0; e->doc_cellules[k] && x < e->doc_lignes[k] * e->nb_colonnes[k]; x++) free(e->doc_cellules[k][x]);
        free(e->doc_cellules[k]);
    }
    free(e->doc_cellules);
    free(e->doc_lignes);
    free(e->titre);
    free(e->titre_source);
    free(e->nom);
    free(e->elements);
    free(e->textes);
    free(e->textes_source);
    free(e->colonnes);
    free(e->nb_colonnes);
    free(e->champs);
    free(e->listes);
    free(e);
}

/* « des compositeurs » → « Compositeurs » ; « d'accueil » → « Accueil » (grammaire, § 22.1). */
static char *titre_d_ecran(const char *nom) {
    const char *p = nom;
    static const char *const debuts[] = { "des ", "du ", "de la ", "de l'", "de ", "d'" };
    for (size_t k = 0; k < sizeof debuts / sizeof *debuts; k++)
        if (strncmp(p, debuts[k], strlen(debuts[k])) == 0 && p[strlen(debuts[k])]) { p += strlen(debuts[k]); break; }
    return capitale(p);
}

/* Le titre d'un écran qui n'en dit pas (« des factures » → « Factures »), alloué ; « grym textes » le liste comme la machine
 * le cherche dans le catalogue (3.133). */
char *ecran_titre_defaut(const char *nom) { return titre_d_ecran(nom); }

/* La description compilée (« nom ␟ titre ␟ Lentité ␟ Bbouton ␟ Ttexte ») devient un écran prêt à montrer. */
/* Une allocation remise à zéro : un écran dont la lecture échoue en chemin (une image introuvable) se détruit sans
   toucher aux éléments pas encore lus (1er novembre 2026 ; avant : des pointeurs jamais écrits, libérés). */
static void *allouer_a_zero(size_t taille) {
    void *p = grym_allouer(taille);
    memset(p, 0, taille ? taille : 1);
    return p;
}

/* La publication (3.57, grammaire § 24.5) : ce qu'une page fait du champ q de la classe c. 0 : il se montre ; 1 : il est omis
 * (« Le site ne montre pas … », un mot de passe, un secret) ; 2 : il est refusé (un courriel, un téléphone, un fichier, une
 * image ou un son sans sa phrase). Toujours 0 hors de la publication, ou sans machine_champs_du_site. Une phrase vaut pour
 * l'entité nommée et ses héritières. */
static int statut_publie(const Machine *m, const ClasseVM *c, size_t q) {
    if (!m->publication || !m->site_politique || !c || !c->conserve || q >= c->nb_champs) return 0;
    const char *ty = c->types[q];
    if (type_cache(ty)) return 1;
    for (const ClasseVM *x = c; x; x = x->parent)
        for (size_t k = 0; k < m->nb_site; k++)
            if (strcmp(x->nom, m->site_entites[k]) == 0 && strcmp(c->champs[q], m->site_champs[k]) == 0)
                return m->site_montres[k] ? 0 : 1;
    if (ty && (strcmp(ty, "courriel") == 0 || strcmp(ty, "téléphone") == 0 || type_fichier(ty))) return 2;
    return 0;
}

/* Le message d'un champ que la publication omet (1) ou refuse (2) là où on le lit. À libérer. */
static char *message_publie(const ClasseVM *c, size_t q, int statut) {
    if (statut == 2)
        return grym_formater("Le champ « %s » de l'entité « %s » n'a pas sa phrase : écris « Le site ne montre pas … » ou « Le site "
                             "montre … » (grammaire, § 24.5).", c->champs[q], c->nom);
    if (type_cache(c->types[q]))
        return grym_formater("« %s » ne se lit pas à la publication : un mot de passe ou un secret n'est jamais publié.", c->champs[q]);
    return grym_formater("« %s » ne se lit pas à la publication : le site ne montre pas ce champ de l'entité « %s ».", c->champs[q], c->nom);
}

/* Une colonne « compositeur␜nom » d'une liste de la classe c : le plus fort statut des champs du chemin (un lien caché ne
 * se trahit pas par un champ de l'objet qu'il désigne) ; *c_ et *q_ : le champ en cause. */
static int statut_chemin(const Machine *m, const ClasseVM *c, const char *chemin, const ClasseVM **c_, size_t *q_) {
    int pire = 0;
    for (const char *p = chemin; c && p && *p;) {
        const char *fin = strchr(p, '\x1c');
        char *champ = grym_formater("%.*s", (int)(fin ? fin - p : (long)strlen(p)), p);
        const long q = index_champ(c, champ);
        free(champ);
        if (q < 0) break;
        const int st = statut_publie(m, c, (size_t)q);
        if (st > pire) { pire = st; *c_ = c; *q_ = (size_t)q; }
        c = fin && c->types[q] ? classe_vm(m, c->types[q]) : NULL;
        p = fin ? fin + 1 : NULL;
    }
    return pire;
}

static EcranVM *ecran_lire(const Machine *m, const char *desc, char **erreur) {
    size_t nb = 1;
    for (const char *p = desc; *p; p++) nb += *p == '\x1f';
    char **parts = grym_allouer(nb * sizeof *parts);
    size_t np = 0;
    const char *debut = desc;
    for (const char *p = desc;; p++) {
        if (*p == '\x1f' || !*p) {
            parts[np++] = grym_formater("%.*s", (int)(p - debut), debut);
            if (!*p) break;
            debut = p + 1;
        }
    }
    EcranVM *e = grym_allouer(sizeof *e);
    memset(e, 0, sizeof *e);
    if (np > 1 && strchr(parts[1], '\x1d')) {   /* « Recherche␝g » : la taille du titre (§ 22.5) */
        char *t = strchr(parts[1], '\x1d');
        e->taille_titre = t[1] == 'g' ? 1 : t[1] == 'p' ? -1 : 0;
        for (const char *q = t; q; q = strchr(q + 1, '\x1d'))   /* « ␝a » : l'écran permet d'annuler (3.67) */
            if (q[1] == 'a') e->annulable = 1;
        *t = 0;
    }
    e->titre = np > 1 && parts[1][0] ? grym_dupliquer(parts[1]) : titre_d_ecran(parts[0]);
    e->nom = grym_dupliquer(parts[0]);
    e->n = np > 2 ? np - 2 : 0;
    size_t t = e->n ? e->n : 1;
    e->elements = allouer_a_zero(t * sizeof *e->elements);
    memset(e->elements, 0, t * sizeof *e->elements);   /* type, choix : seulement pour une zone */
    e->textes = allouer_a_zero(t * sizeof *e->textes);
    e->colonnes = allouer_a_zero(t * sizeof *e->colonnes);
    e->nb_colonnes = allouer_a_zero(t * sizeof *e->nb_colonnes);
    e->champs = allouer_a_zero(t * sizeof *e->champs);
    e->listes = allouer_a_zero(t * sizeof *e->listes);
    e->champ = allouer_a_zero(t * sizeof *e->champ);
    e->types = allouer_a_zero(t * sizeof *e->types);
    e->indications = allouer_a_zero(t * sizeof *e->indications);
    e->bornes = allouer_a_zero(t * sizeof *e->bornes);
    e->unites = allouer_a_zero(t * sizeof *e->unites);
    e->choix = allouer_a_zero(t * sizeof *e->choix);
    e->nb_choix = allouer_a_zero(t * sizeof *e->nb_choix);
    e->chemins = allouer_a_zero(t * sizeof *e->chemins);
    e->etats = allouer_a_zero(t);
    memset(e->etats, 0, t);
    e->images = allouer_a_zero(t * sizeof *e->images);
    for (size_t k = 0; k < t; k++) e->images[k] = vi_absent(NULL);
    e->calcules = allouer_a_zero(t);
    memset(e->calcules, 0, t);
    e->sons = allouer_a_zero(t * sizeof *e->sons);
    e->tailles_sons = allouer_a_zero(t * sizeof *e->tailles_sons);
    e->grilles = allouer_a_zero(t * sizeof *e->grilles);
    if (m->nb_langues > 1 && !m->publication) e->fr = allouer_a_zero(t * sizeof *e->fr);   /* 3.143 : de quoi retraduire */
    char *nom_classe = grym_formater("écran %s", parts[0]);
    const ClasseVM *ce = classe_vm(m, nom_classe);
    free(nom_classe);
    char **coupes = NULL;   /* 3.106 : par élément, le nom du bouton de la coupe */
    /* 3.138 : le libellé français de chaque zone (« Nom »), NULL ailleurs : une coupe ou un aperçu s'y lie par lui, jamais
     * par sa traduction, que deux zones peuvent partager (« Nom » et « Prénom » → « Name ») */
    char **zones_fr = allouer_a_zero(t * sizeof *zones_fr);
    for (size_t k = 0; k < e->n; k++) {
        char *nak = strchr(parts[k + 2], '\x15');   /* « … ␕ c » : une liste en cartes (2.19), lue puis retirée */
        const int cartes = nak && nak[1] == 'c';
        const int agenda = nak && nak[1] == 'a';                  /* « ␕ a » : une liste en agenda (2.74) */
        const int support = nak && nak[1] == 's';                 /* « ␕ s » : la liste des pistes d'une ligne de temps (3.109) */
        int en_temps = nak && nak[1] == 't' ? 1 : 0;   /* 3.97 : des drapeaux, 2 les pistes nommées, 4 les couleurs */
        /* « ␕ tncff ␖ Couper » : après « t », « n », « c », puis « f » (8 : deux colonnes de fondus, 3.124) ou « ff »
           (8 + 16 : quatre, deux paires), dans cet ordre, jusqu'au bouton de la coupe ou à la fin */
        for (const char *q = en_temps ? nak + 2 : NULL; q && *q && *q != '\x16'; q++)
            en_temps |= *q == 'n' ? 2 : *q == 'c' ? 4 : *q == 'f' ? ((en_temps & 8) ? 16 : 8) : *q == 'd' ? 32 : *q == 'k' ? 64 : 0;   /* « d » : 3.136 ; « k » : 3.151 */
        const int apercu = nak && nak[1] == 'p';                  /* « ␕ p tête » : l'aperçu, et sa zone (3.76) */
        e->elements[k].tete = -1;
        /* « ␕ tnc ␖ Couper » (3.106) : le bouton que clique l'onglet de la tête d'une ligne de temps, relié plus bas */
        if (en_temps && strchr(nak, '\x16') && !coupes) coupes = calloc(e->n, sizeof *coupes);
        if (en_temps && strchr(nak, '\x16') && coupes) coupes[k] = grym_dupliquer(strchr(nak, '\x16') + 1);
        const int ecoutes = nak && nak[1] == 'u';                 /* « ␕ u 3000 » : des écoutes, le silence en ms (2.70) */
        const int silence_ecoutes = ecoutes ? atoi(nak + 2) : 0;
        if (nak) *nak = '\0';
        const char *x = parts[k + 2];
        if (x[0] == '\x1d') {   /* « ␝96,16,240,0␝ » : la place d'un élément en position libre (§ 22.9) */
            int g = 0, h = 0, l = 0, ht = 0;
            if (sscanf(x + 1, "%d,%d,%d,%d", &g, &h, &l, &ht) == 4) {
                e->elements[k].place = 1;
                e->elements[k].gauche = g;
                e->elements[k].haut = h;
                e->elements[k].largeur = l;
                e->elements[k].hauteur = ht;
            }
            const char *f2 = strchr(x + 1, '\x1d');
            x = f2 ? f2 + 1 : x + strlen(x);
        }
        e->champ[k] = -1;
        e->types[k] = NULL;
        e->indications[k] = NULL;
        e->bornes[k] = NULL;
        e->unites[k] = NULL;
        e->chemins[k] = NULL;
        e->choix[k] = NULL;
        e->nb_choix[k] = 0;
        if (x[0] == 'C') {   /* « un choix de langue » (3.143) : les codes des langues de l'application ; son texte, celui de la
                                langue de session */
            e->elements[k].sorte = ELEMENT_LANGUE;
            e->textes[k] = grym_dupliquer(langue_code(m->langue_session));
            e->elements[k].texte = e->textes[k];
            e->choix[k] = allouer_a_zero((m->nb_langues ? (size_t)m->nb_langues : 1) * sizeof **e->choix);
            for (int q = 0; q < m->nb_langues; q++) e->choix[k][q] = grym_dupliquer(langue_code(m->langues[q]));
            e->nb_choix[k] = (size_t)m->nb_langues;
            e->elements[k].choix = (const char *const *)e->choix[k];
            e->elements[k].nb_choix = e->nb_choix[k];
            e->listes[k] = vi_absent(NULL);
            continue;
        }
        if (x[0] == 'H' || x[0] == 'V' || x[0] == 'F' || x[0] == 'G' || x[0] == 'P' || x[0] == 'O' || x[0] == 'Q' || x[0] == 'M') {
            /* un bloc de disposition (§ 22.1), un groupe (§ 22.7), un bloc en position libre (§ 22.9), les onglets et
             * un onglet (§ 22.10) */
            e->textes[k] = grym_dupliquer(x[0] == 'G' || x[0] == 'Q' || x[0] == 'M' ? x + 1 : "");
            if (x[0] == 'G') {   /* « Gprix ␞ i » : en couleur inversée (2.18) */
                char *o = strchr(e->textes[k], '\x1e');
                if (o) { e->elements[k].inverse = strchr(o + 1, 'i') != NULL; *o = '\0'; }
            }
            e->elements[k].sorte = x[0] == 'H' ? ELEMENT_COTE_A_COTE : x[0] == 'V' ? ELEMENT_L_UN_SOUS_L_AUTRE
                                 : x[0] == 'G' ? ELEMENT_GROUPE : x[0] == 'P' ? ELEMENT_LIBRE : x[0] == 'O' ? ELEMENT_ONGLETS
                                 : x[0] == 'Q' ? ELEMENT_ONGLET : x[0] == 'M' ? ELEMENT_MENU : ELEMENT_FIN_DE_BLOC;
            e->elements[k].texte = e->textes[k];
            e->listes[k] = vi_absent(NULL);
            e->colonnes[k] = NULL;
            e->nb_colonnes[k] = 0;
            e->champs[k] = NULL;
            continue;
        }
        if (x[0] == 'U') {   /* « UStryker ␞ 3000 » : une écoute, et le silence qui coupe un passage, en ms (2.69) */
            if (!m->iface.ecouter) {
                *erreur = grym_formater("L'écoute « %.*s » capte le son de l'ordinateur : elle vit dans l'atelier et les "
                                        "applications fabriquées, pas dans la console ni le navigateur.",
                                        (int)strcspn(x + 1, "\x1e"), x + 1);
                break;
            }
            const char *s1 = strchr(x, '\x1e');
            e->textes[k] = grym_formater("%.*s", (int)(s1 ? s1 - x - 1 : (long)strlen(x + 1)), x + 1);
            e->elements[k].sorte = ELEMENT_ECOUTE;
            e->elements[k].texte = e->textes[k];
            e->elements[k].silence = s1 ? atoi(s1 + 1) : 0;
            e->listes[k] = vi_absent(NULL);
            e->colonnes[k] = NULL;
            e->nb_colonnes[k] = 0;
            e->champs[k] = NULL;
            continue;
        }
        if (x[0] == 'Z') {   /* « Zpays ␞ texte ␞ f » : une zone de saisie */
            const char *s1 = strchr(x, '\x1e'), *s2 = s1 ? strchr(s1 + 1, '\x1e') : NULL;
            char *nomz = grym_formater("%.*s", (int)(s1 ? s1 - x - 1 : (long)strlen(x + 1)), x + 1);
            e->types[k] = s1 ? grym_formater("%.*s", (int)(s2 ? s2 - s1 - 1 : (long)strlen(s1 + 1)), s1 + 1) : grym_dupliquer("texte");
            e->textes[k] = capitale_affichee(m, nomz);   /* 3.138 : le libellé dans la langue de session */
            zones_fr[k] = capitale(nomz);
            if (e->fr) e->fr[k].zone = grym_dupliquer(nomz);   /* 3.143 */
            e->champ[k] = ce ? index_champ(ce, nomz) : -1;
            e->elements[k].sorte = ELEMENT_ZONE;
            e->elements[k].texte = e->textes[k];
            e->elements[k].colonnes = NULL;
            e->elements[k].nb_colonnes = 0;
            e->elements[k].type = e->types[k];
            /* « Zpays ␞ texte ␞ fms ␝ 4 chiffres » : les lettres des options, puis l'indication (§ 22.6) */
            /* après les lettres des options, des morceaux, chacun derrière son séparateur : « ␜ 1 ␛ 99 » les bornes,
             * « ␚ < CHF » l'unité, « ␝ 4 chiffres » l'indication (§ 22.6) */
            const size_t nopt = s2 ? strcspn(s2 + 1, "\x1c\x1a\x1d") : 0;
            e->indications[k] = morceau_de_zone(s2, '\x1d');
            e->elements[k].indication = e->indications[k];
            e->unites[k] = morceau_de_zone(s2, '\x1a');
            e->elements[k].unite = e->unites[k] && e->unites[k][0] ? e->unites[k] + 1 : NULL;
            e->elements[k].unite_devant = e->unites[k] && e->unites[k][0] == '<';
            e->bornes[k] = morceau_de_zone(s2, '\x1c');   /* coupées en deux ci-dessous (« 1 », « 99 ») */
            e->elements[k].borne_min = e->elements[k].borne_max = NULL;
            e->elements[k].pas = NULL;
            if (e->bornes[k]) {
                char *sep = strchr(e->bornes[k], '\x1b');
                if (sep) *sep = 0;
                e->elements[k].borne_min = *e->bornes[k] ? e->bornes[k] : NULL;
                e->elements[k].borne_max = sep && sep[1] ? sep + 1 : NULL;
                char *pas = sep ? strchr(sep + 1, '\x13') : NULL;   /* « ␓ 0.05 », dans le morceau des bornes : le pas d'un curseur (3.141) */
                if (pas) { *pas = 0; e->elements[k].pas = pas[1] ? pas + 1 : NULL; }
            }
            e->elements[k].facultatif = s2 && s2[1] == 'f';
            e->elements[k].plusieurs_lignes = s2 && memchr(s2 + 1, 'm', nopt) != NULL;
            e->elements[k].lecture_seule = s2 && memchr(s2 + 1, 's', nopt) != NULL;
            e->elements[k].interrupteur = s2 && memchr(s2 + 1, 'i', nopt) != NULL;   /* § 22.6 */
            e->elements[k].multiple = s2 && memchr(s2 + 1, 'p', nopt) != NULL;   /* « des genres (genre) » */
            e->elements[k].recherche = s2 && memchr(s2 + 1, 'r', nopt) != NULL;   /* « avec recherche » */
            e->elements[k].masque = (s2 && memchr(s2 + 1, 'c', nopt) != NULL) || type_cache(e->types[k]);   /* « masqué », ou un mot de passe */
            e->elements[k].dossier = s2 && memchr(s2 + 1, 'd', nopt) != NULL;   /* « avec le choix d'un dossier » (2.32) */
            e->elements[k].curseur = s2 && memchr(s2 + 1, 'g', nopt) != NULL;   /* « en curseur » (3.141) */
            {   /* « large de 12 caractères » (2.34) : « ␙12 » parmi les options */
                const char *w = s2 ? memchr(s2 + 1, '\x19', nopt) : NULL;
                e->elements[k].largeur_caracteres = w ? atoi(w + 1) : 0;
            }
            e->elements[k].choix = NULL;
            e->elements[k].nb_choix = 0;
            const ClasseVM *lie = classe_vm(m, e->types[k]);
            e->elements[k].objets = lie && lie->conserve && m->base;
            if (ce && e->champ[k] >= 0 && ce->valeurs[e->champ[k]]) {   /* valeurs permises : leur menu (§ 16.15) */
                size_t nv = 0;
                char **vals = decouper_valeurs(ce->valeurs[e->champ[k]], &nv);
                e->choix[k] = vals;
                e->nb_choix[k] = nv;
                e->elements[k].choix = (const char *const *)vals;
                e->elements[k].nb_choix = nv;
                /* 3.138 : le menu dans la langue de session ; e->choix garde le français, que vise un geste d'essai, et
                 * la valeur choisie revient en français (valeur_recue) */
                int traduit = 0;
                for (size_t c = 0; c < nv && !traduit; c++) traduit = valeur_affichee(m, vals[c]) != vals[c];
                if (traduit) {
                    if (!e->choix_montres) e->choix_montres = allouer_a_zero(e->n * sizeof *e->choix_montres);
                    e->choix_montres[k] = grym_allouer(nv * sizeof **e->choix_montres);
                    for (size_t c = 0; c < nv; c++) e->choix_montres[k][c] = grym_dupliquer(valeur_affichee(m, vals[c]));
                    e->elements[k].choix = (const char *const *)e->choix_montres[k];
                }
            } else if (lie && lie->conserve && m->base && filtre_de_zone(m, k) >= 0) {
                /* « un patient (patient dont l'archivage est absent) » (2.48) : les clés des objets que le filtre a trouvés */
                e->elements[k].objets = 2;   /* filtrée : le filtre n'est lu qu'à l'ouverture, ses clés ne se relisent pas */
                Machine *mm = (Machine *)m;   /* charger les objets : la lecture de l'écran ne change rien d'autre */
                const Valeur *l = &mm->filtres[filtre_de_zone(m, k)];
                char **vals = grym_allouer((l->liste->n ? l->liste->n : 1) * sizeof *vals);
                size_t nv = 0;
                for (size_t r = 0; r < l->liste->n; r++) {
                    char *err = NULL;
                    Objet *o = machine_objet_en_base(mm, l->liste->ids[r], l->liste->classes[r], &err);
                    free(err);
                    err = NULL;
                    if (!o || (o->id && !charger(mm, o, &err))) { free(err); continue; }
                    vals[nv++] = nom_objet(mm, o);
                }
                e->choix[k] = vals;
                e->nb_choix[k] = nv;
                e->elements[k].choix = (const char *const *)vals;
                e->elements[k].nb_choix = nv;
            } else if (lie && lie->conserve && m->base) {   /* un menu des clés, comme les formulaires (docs/v2.md, § 10) */
                const char *cle = champ_cle(lie);
                long kc = cle ? index_champ(lie, cle) : -1;
                char **vals = NULL;
                size_t nv = 0;
                char *err = NULL;
                if (kc >= 0 && base_valeurs(m->base, lie->nom, lie->proprietaires[kc]->nom, cle, 1000, &vals, &nv, &err)) {
                    e->choix[k] = vals;
                    e->nb_choix[k] = nv;
                    e->elements[k].choix = (const char *const *)vals;
                    e->elements[k].nb_choix = nv;
                } else free(err);
            }
            free(nomz);
            e->listes[k] = vi_absent(NULL);
            e->colonnes[k] = NULL;
            e->nb_colonnes[k] = 0;
            e->champs[k] = NULL;
            continue;
        }
        const char *colonnes_choisies = strchr(x, '\x1b');
        const char *options_bouton = x[0] == 'B' ? strchr(x, '\x1e') : NULL;   /* « Bfermer ␞ p » : principal (2.14) */
        if (options_bouton) colonnes_choisies = options_bouton;
        const char *options_texte = x[0] == 'T' ? strchr(x, '\x1e') : NULL;   /* « Taujourd'hui ␞ s » (2.20) */
        if (options_texte) colonnes_choisies = options_texte;
        /* « Rb+ » : la forme et la période dans la deuxième lettre (§ 22.11) */
        const char *pf = x[0] == 'R' ? strchr("bcdestuv", x[1]) : NULL;
        const int rang_f = pf ? (int)(pf - "bcdestuv") : 0;
        const int graphe = x[0] == 'R' ? 1 | (rang_f >= 4 ? 2 : 0) | (x[2] == '+' ? 4 : 0) | ((rang_f % 4) ? 4 << (rang_f % 4) : 0) : 0;
        const char *nom_l = x + 1 + (graphe ? 2 : 0);
        e->textes[k] = colonnes_choisies ? grym_formater("%.*s", (int)(colonnes_choisies - nom_l), nom_l) : grym_dupliquer(nom_l);
        e->colonnes[k] = NULL;
        e->nb_colonnes[k] = 0;
        e->champs[k] = NULL;
        e->listes[k] = vi_absent(NULL);
        e->elements[k].texte = e->textes[k];
        e->elements[k].colonnes = NULL;
        e->elements[k].nb_colonnes = 0;
        e->elements[k].graphique = graphe;
        e->elements[k].capitales = options_texte && strchr(options_texte + 1, 's') != NULL;
        if (options_texte && strchr(options_texte + 1, 'q')) e->elements[k].capitales = 2;   /* la section paiement (2.28) */
        if (options_bouton) {   /* « ␞ pt ␝ description ␚ image » (2.14, 2.15) */
            const size_t nopt = strcspn(options_bouton + 1, "\x1c\x1a\x1d\x19\x18\x17\x16\x14");
            e->elements[k].principal = memchr(options_bouton + 1, 'p', nopt) != NULL;
            e->elements[k].tuile = memchr(options_bouton + 1, 't', nopt) != NULL;
            e->elements[k].a_cote_du_titre = memchr(options_bouton + 1, 'e', nopt) != NULL;   /* 2.17 */
            e->elements[k].confirmation_si_modifie = memchr(options_bouton + 1, 'm', nopt) != NULL;   /* 2.67 */
            e->elements[k].destructif = memchr(options_bouton + 1, 'd', nopt) != NULL;   /* 2.72 */
            e->elements[k].mobile = memchr(options_bouton + 1, 'b', nopt) != NULL;   /* 3.118 */
            e->indications[k] = morceau_de_zone(options_bouton, '\x1d');
            e->elements[k].indication = e->indications[k];
            const char *raccourci = strchr(options_bouton, '\x17');   /* « ␗ N » (2.68) */
            e->elements[k].raccourci = raccourci && raccourci[1] ? raccourci[1] : 0;
            const char *touche = strchr(options_bouton, '\x16');   /* « ␖ S » : la touche seule (3.103) */
            e->elements[k].touche = touche && touche[1] ? touche[1] : 0;
            /* « ␔ dépôt de fichiers » (3.112) : la zone qui reçoit les fichiers que ce bouton fait choisir, reliée plus bas */
            const char *choix = strchr(options_bouton, '\x14');
            if (choix && choix[1] && !coupes) coupes = calloc(e->n, sizeof *coupes);
            if (choix && choix[1] && coupes) coupes[k] = grym_dupliquer(choix + 1);
            /* à confirmer (2.65) : la question et le mot, gardés ensemble dans « unites », que les boutons n'ont pas */
            char *question = morceau_de_zone(options_bouton, '\x19');
            if (question) {
                char *mot = morceau_de_zone(options_bouton, '\x18');
                const size_t lq = strlen(question);
                e->unites[k] = grym_formater("%s%c%s", question, 0, mot ? mot : "");
                e->elements[k].confirmation = e->unites[k];
                e->elements[k].confirmation_mot = mot && *mot ? e->unites[k] + lq + 1 : NULL;
                free(question);
                free(mot);
            }
            char *image = morceau_de_zone(options_bouton, '\x1a');
            if (image) {   /* relue à chaque ouverture, comme « l'image « … » » (§ 22.8) */
                Fichier *f = lire_fichier(m, image, erreur);
                free(image);
                if (!f) break;
                e->images[k].type = V_FICHIER;
                e->images[k].fichier = f;
                char *illisible = NULL;
                if (octets_du_fichier(f, &illisible)) {
                    const char *o = (const char *)f->octets;
                    size_t d = 0;
                    while (d < f->taille && (o[d] == ' ' || o[d] == '\n' || o[d] == '\r' || o[d] == '\t')) d++;
                    e->elements[k].octets = f->octets;
                    e->elements[k].taille = f->taille;
                    e->elements[k].format = f->format ? f->format : "SVG";
                }
                free(illisible);
            }
        }
        e->elements[k].cartes = cartes && x[0] == 'L';
        e->elements[k].agenda = agenda && x[0] == 'L';
        e->elements[k].support = support && x[0] == 'L';
        e->elements[k].ligne_de_temps = x[0] == 'L' ? en_temps : 0;
        e->elements[k].apercu = apercu && x[0] == 'L';
        if (e->elements[k].apercu) e->indications[k] = grym_dupliquer(nak + 2);   /* le nom de la zone de la tête, lu plus bas */
        if (ecoutes && x[0] == 'L' && !m->iface.ecouter) {
            *erreur = grym_formater("Les écoutes des « %s » captent le son de l'ordinateur : elles vivent dans l'atelier et les "
                                    "applications fabriquées, pas dans la console ni le navigateur.", e->textes[k]);
            break;
        }
        e->elements[k].silence = silence_ecoutes;
        e->elements[k].sorte = ecoutes && x[0] == 'L' ? ELEMENT_ECOUTES : graphe ? ELEMENT_GRAPHIQUE : x[0] == 'L' ? ELEMENT_LISTE : x[0] == 'B' ? ELEMENT_BOUTON
                             : x[0] == 'I' || x[0] == 'J' ? ELEMENT_IMAGE : ELEMENT_TEXTE;
        if (x[0] == 'J') { e->elements[k].calculee = 1; continue; }   /* image calculée : ÉCRAN_IMAGE la donne (§ 22.8) */
        if (x[0] == 'I') {   /* « l'image « plan.png » » (§ 22.8) : relue à chaque ouverture, elle a pu changer depuis l'analyse */
            Fichier *f = lire_fichier(m, x + 1, erreur);
            if (!f) break;
            e->images[k].type = V_FICHIER;
            e->images[k].fichier = f;
            if (!f->format) { *erreur = grym_formater("« %s » n'est pas une image (PNG, JPEG, GIF ou WebP).", x + 1); break; }
            e->elements[k].octets = f->octets;
            e->elements[k].taille = f->taille;
            e->elements[k].format = f->format;
            continue;
        }
        if (x[0] != 'L' && !graphe) continue;
        /* Colonnes par défaut : les champs simples, dans l'ordre ; ni fichiers, ni images, ni « plusieurs » (§ 22.1) */
        const ClasseVM *c = classe_vm(m, e->textes[k]);
        if (!c) { *erreur = grym_formater("Entité « %s » inconnue.", e->textes[k]); break; }
        if (ce && !e->elements[k].apercu) {   /* le champ « … choisi » de la classe de l'écran ; « … capté » pour des écoutes (2.70) ;
                                                  pas l'aperçu (3.76) : il ne se choisit pas, la ligne de temps garde le choix */
            char *choisi = grym_formater("%s %s", c->nom, ecoutes ? (c->feminin ? "captée" : "capté") : c->feminin ? "choisie" : "choisi");
            e->champ[k] = index_champ(ce, choisi);
            free(choisi);
        }
        if (colonnes_choisies) {   /* « avec le titre et la naissance du compositeur » : les colonnes écrites (§ 22.1) */
            size_t nb = 1;
            for (const char *q = colonnes_choisies + 1; *q; q++) nb += *q == '\x1e';
            e->colonnes[k] = grym_allouer(nb * sizeof(char *));
            e->chemins[k] = grym_allouer(nb * sizeof(char *));
            e->champs[k] = grym_allouer(nb * sizeof(size_t));
            const char *q = colonnes_choisies + 1;
            if (e->fr) {   /* 3.143 : le titre français de chaque colonne */
                e->fr[k].colonnes = allouer_a_zero(nb * sizeof *e->fr[k].colonnes);
                e->fr[k].nb_colonnes = nb;
            }
            for (size_t col = 0; col < nb; col++) {
                const char *fin = strchr(q, '\x1e');
                if (!fin) fin = q + strlen(q);
                const char *sep = memchr(q, '\x1d', (size_t)(fin - q));
                char *ecrit = grym_formater("%.*s", (int)((sep ? sep : fin) - q), q);
                const char *sans = ecrit;   /* le titre : l'écrit sans son article */
                if (!strncmp(sans, "le ", 3) || !strncmp(sans, "la ", 3)) sans += 3;
                else if (!strncmp(sans, "l'", 2)) sans += 2;
                e->colonnes[k][col] = capitale_affichee(m, sans);
                if (e->fr) e->fr[k].colonnes[col] = grym_dupliquer(sans);
                e->chemins[k][col] = sep ? grym_formater("%.*s", (int)(fin - sep - 1), sep + 1) : grym_dupliquer("");
                e->champs[k][col] = 0;
                free(ecrit);
                q = *fin ? fin + 1 : fin;
            }
            if (m->publication && m->site_politique) {   /* 3.57 : une colonne cachée n'est pas dans la page, pas même son titre */
                size_t garde = 0;
                for (size_t col = 0; col < nb; col++) {
                    const ClasseVM *cc = NULL;
                    size_t qq = 0;
                    const int st = statut_chemin(m, c, e->chemins[k][col], &cc, &qq);
                    if ((st == 2 || (st && graphe)) && !*erreur)
                        *erreur = st == 2 ? message_publie(cc, qq, 2)
                                          : grym_formater("Le graphique groupe par « %s », que le site ne montre pas.", cc->champs[qq]);
                    if (st) { free(e->colonnes[k][col]); free(e->chemins[k][col]); continue; }
                    e->colonnes[k][garde] = e->colonnes[k][col];
                    e->chemins[k][garde] = e->chemins[k][col];
                    garde++;
                }
                nb = garde;
                if (*erreur) { e->nb_colonnes[k] = nb; break; }
            }
            e->nb_colonnes[k] = nb;
            if (graphe && nb == 1) {   /* compté : une seconde colonne, « Nombre », pour l'interface (§ 22.11) */
                char **deux = grym_allouer(2 * sizeof(char *));
                deux[0] = e->colonnes[k][0];
                /* une constante (la libération s'arrête à nb_colonnes), dans la langue de session (3.138) */
                deux[1] = (char *)libelle_affiche(m, "Nombre");
                free(e->colonnes[k]);
                e->colonnes[k] = deux;
            }
            e->elements[k].colonnes = (const char *const *)e->colonnes[k];
            e->elements[k].nb_colonnes = graphe ? 2 : nb;
            if (ce && !e->elements[k].apercu) {   /* « … capté » pour des écoutes (2.70) ; l'aperçu ne se choisit pas (3.76) */
                char *choisi = grym_formater("%s %s", c->nom, ecoutes ? (c->feminin ? "captée" : "capté") : c->feminin ? "choisie" : "choisi");
                e->champ[k] = index_champ(ce, choisi);
                free(choisi);
            }
            continue;
        }
        e->colonnes[k] = grym_allouer((c->nb_champs ? c->nb_champs : 1) * sizeof(char *));
        e->champs[k] = grym_allouer((c->nb_champs ? c->nb_champs : 1) * sizeof(size_t));
        for (size_t q = 0; q < c->nb_champs; q++) {
            const char *ty = c->types[q];
            if ((c->uniques[q] & 8) || (ty && (type_fichier(ty)))) continue;
            const int st = statut_publie(m, c, q);   /* 3.57 : omise, ou refusée */
            if (st == 2 && !*erreur) *erreur = message_publie(c, q, 2);
            if (st) continue;
            e->champs[k][e->nb_colonnes[k]] = q;
            e->colonnes[k][e->nb_colonnes[k]++] = capitale_affichee(m, c->champs[q]);
        }
        e->elements[k].colonnes = (const char *const *)e->colonnes[k];
        e->elements[k].nb_colonnes = e->nb_colonnes[k];
    }
    for (size_t k = 0; coupes && k < e->n; k++) {   /* la coupe (3.106) : son bouton, un élément de l'écran */
        if (!coupes[k]) continue;
        if (e->elements[k].sorte == ELEMENT_BOUTON) {   /* 3.112 : un bouton qui choisit des fichiers, et sa zone */
            char *libelle = capitale(coupes[k]);   /* la zone se cherche par son libellé français (3.138) */
            for (size_t z = 0; z < e->n; z++)
                if (e->elements[z].sorte == ELEMENT_ZONE && zones_fr[z] && strcmp(zones_fr[z], libelle) == 0) {
                    e->elements[k].tete = (long)z;
                    e->elements[k].choisit = 1;
                }
            free(libelle);
            free(coupes[k]);
            continue;
        }
        for (size_t z = 0; z < e->n && !*erreur; z++)
            if (e->elements[z].sorte == ELEMENT_BOUTON && e->textes[z] && strcmp(e->textes[z], coupes[k]) == 0) e->elements[k].tete = (long)z;
        free(coupes[k]);
    }
    free(coupes);
    for (size_t k = 0; k < e->n && !*erreur; k++) {   /* l'aperçu (3.76) : sa tête, une zone de l'écran */
        if (!e->elements[k].apercu || !e->indications[k]) continue;
        char *voix = strchr(e->indications[k], '\x16');   /* « ␖ prise de voix » (3.115) : la zone (son) de la voix */
        if (voix) *voix++ = '\0';
        /* une zone se cherche par son nom, la majuscule en tête, en français : sa traduction peut être celle d'une autre
         * zone (3.138) */
        char *libelle = capitale(e->indications[k]);
        char *libelle_voix = voix ? capitale(voix) : NULL;
        for (size_t z = 0; z < e->n; z++) {
            if (e->elements[z].sorte != ELEMENT_ZONE || !zones_fr[z]) continue;
            if (strcmp(zones_fr[z], libelle) == 0) e->elements[k].tete = (long)z;
            if (libelle_voix && strcmp(zones_fr[z], libelle_voix) == 0) e->elements[k].voix = (long)z + 1;
        }
        free(libelle_voix);
        free(libelle);
    }
    for (size_t k = 0; k < e->n; k++) free(zones_fr[k]);
    free(zones_fr);
    for (size_t k = 0; e->fr && !*erreur && k < e->n; k++) {   /* 3.143 : l'indication, l'unité, la confirmation, en français */
        const SorteElement so = e->elements[k].sorte;
        if ((so == ELEMENT_ZONE || so == ELEMENT_BOUTON) && e->indications[k])
            e->fr[k].indication = grym_dupliquer(e->indications[k]);
        if (so == ELEMENT_ZONE && e->unites[k]) {
            e->fr[k].unite = grym_dupliquer(e->unites[k]);
            e->fr[k].taille_unite = strlen(e->unites[k]) + 1;
        }
        if (so == ELEMENT_BOUTON && e->elements[k].confirmation) {   /* « question ␀ mot ␀ » */
            const size_t lq = strlen(e->unites[k]), lw = strlen(e->unites[k] + lq + 1);
            e->fr[k].taille_unite = lq + lw + 2;
            e->fr[k].unite = grym_allouer(e->fr[k].taille_unite);
            memcpy(e->fr[k].unite, e->unites[k], e->fr[k].taille_unite);
        }
    }
    for (size_t k = 0; k < np; k++) free(parts[k]);
    free(parts);
    if (*erreur) { ecran_detruire(e); return NULL; }
    return e;
}

/* Un texte possédé remplacé par sa traduction (3.133) ; rend 1 s'il a changé. */
static int traduire_en_place(const Machine *m, char **t) {
    const char *x = *t ? traduire(m, *t) : NULL;
    if (!x || x == *t) return 0;
    char *nouveau = grym_dupliquer(x);
    free(*t);
    *t = nouveau;
    return 1;
}

/* L'écran dans la langue de session (3.133, conception 7, § 4.2), juste après sa lecture : le titre ; le texte d'un bouton,
 * d'un texte fixe, d'un onglet, d'un groupe, d'un menu ; l'indication et l'unité d'une zone ; l'indication (la description
 * d'une tuile), la question et le mot à taper d'un bouton à confirmer. Une liste garde son entité. L'identité d'un
 * élément reste son rang ; le français d'un texte traduit reste dans textes_source, que `source` montre à l'interface :
 * les gestes cherchent un bouton par ce nom-là. Les textes des éléments passent par libelle_affiche (3.138) : sans
 * traduction du développeur, un mot de la table livrée (« Supprimer », « Fermer ») se traduit aussi. Les zones et les
 * colonnes, elles, ont pris leur libellé à la lecture (capitale_affichee). En français, rien ne change. */
static void ecran_traduire(const Machine *m, EcranVM *e) {
    if (m->langue_rendu <= LANGUE_FRANCAIS || m->langue_rendu > LANGUE_ANGLAIS) return;
    if (e->titre && traduire(m, e->titre) != e->titre) {   /* le français gardé : la clé du rangement des boutons (3.118) */
        e->titre_source = e->titre;
        e->titre = grym_dupliquer(traduire(m, e->titre_source));
    }
    for (size_t k = 0; k < e->n; k++) {
        ElementEcran *el = &e->elements[k];
        const SorteElement s = el->sorte;
        if ((s == ELEMENT_BOUTON || s == ELEMENT_TEXTE || s == ELEMENT_ONGLET || s == ELEMENT_GROUPE || s == ELEMENT_MENU)
            && e->textes[k] && !el->calculee) {
            char *francais = e->textes[k];
            const char *x = libelle_affiche(m, francais);
            if (x != francais) {
                if (!e->textes_source) e->textes_source = allouer_a_zero((e->n ? e->n : 1) * sizeof *e->textes_source);
                e->textes_source[k] = francais;
                e->textes[k] = grym_dupliquer(x);
                el->texte = e->textes[k];
                el->source = e->textes_source[k];
            }
        }
        if (s == ELEMENT_ZONE || s == ELEMENT_BOUTON) {
            if (traduire_en_place(m, &e->indications[k])) el->indication = e->indications[k];
        }
        if (s == ELEMENT_ZONE && e->unites[k] && e->unites[k][0]) {   /* « <CHF » : le côté, puis l'unité */
            const char *x = traduire(m, e->unites[k] + 1);
            if (x != e->unites[k] + 1) {
                char *nouveau = grym_formater("%c%s", e->unites[k][0], x);
                free(e->unites[k]);
                e->unites[k] = nouveau;
                el->unite = nouveau + 1;
            }
        }
        if (s == ELEMENT_BOUTON && el->confirmation) {   /* « question ␀ mot », gardés ensemble dans unites (2.65) */
            const char *q = traduire(m, el->confirmation);
            const char *w = el->confirmation_mot ? traduire(m, el->confirmation_mot) : "";
            const size_t lq = strlen(q), lw = strlen(w);
            char *nouveau = grym_allouer(lq + lw + 2);
            memcpy(nouveau, q, lq + 1);
            memcpy(nouveau + lq + 1, w, lw + 1);
            free(e->unites[k]);
            e->unites[k] = nouveau;
            el->confirmation = nouveau;
            el->confirmation_mot = *w ? nouveau + lq + 1 : NULL;
        }
    }
}

/* Un écran ouvert, retraduit dans la langue de session (3.143, conception 7, § 9.2) : chaque texte revient à son français
 * (textes_source, titre_source, les sources gardées à la lecture), puis ecran_traduire refait ce qu'elle fait à l'ouverture ;
 * jamais une traduction de traduction. Les libellés des zones, les titres des colonnes, les choix des valeurs permises se
 * relisent comme à la lecture. L'identité des éléments reste leur rang ; l'objet de l'écran, ses listes, ses états, sa pile
 * d'annulation ne bougent pas. Sans sources (une application d'une langue), rien. */
static void ecran_retraduire(const Machine *m, EcranVM *e) {
    if (!e->fr) return;
    if (e->titre_source) {
        free(e->titre);
        e->titre = e->titre_source;
        e->titre_source = NULL;
    }
    const ClasseVM *ce = e->objet ? e->objet->classe : NULL;
    for (size_t k = 0; k < e->n; k++) {
        ElementEcran *el = &e->elements[k];
        const SourcesFr *f = &e->fr[k];
        if (e->textes_source && e->textes_source[k]) {
            free(e->textes[k]);
            e->textes[k] = e->textes_source[k];
            e->textes_source[k] = NULL;
            el->texte = e->textes[k];
            el->source = NULL;
        }
        if (el->sorte == ELEMENT_ZONE && f->zone) {
            free(e->textes[k]);
            e->textes[k] = capitale_affichee(m, f->zone);
            el->texte = e->textes[k];
        }
        if ((el->sorte == ELEMENT_ZONE || el->sorte == ELEMENT_BOUTON) && f->indication) {
            free(e->indications[k]);
            e->indications[k] = grym_dupliquer(f->indication);
            el->indication = e->indications[k];
        }
        if (el->sorte == ELEMENT_ZONE && f->unite) {
            free(e->unites[k]);
            e->unites[k] = grym_dupliquer(f->unite);
            el->unite = e->unites[k][0] ? e->unites[k] + 1 : NULL;
        }
        if (el->sorte == ELEMENT_BOUTON && f->unite) {   /* la confirmation : « question ␀ mot ␀ » */
            free(e->unites[k]);
            e->unites[k] = grym_allouer(f->taille_unite);
            memcpy(e->unites[k], f->unite, f->taille_unite);
            const size_t lq = strlen(e->unites[k]);
            el->confirmation = e->unites[k];
            el->confirmation_mot = e->unites[k][lq + 1] ? e->unites[k] + lq + 1 : NULL;
        }
        if (el->sorte == ELEMENT_LANGUE) {
            free(e->textes[k]);
            e->textes[k] = grym_dupliquer(langue_code(m->langue_session));
            el->texte = e->textes[k];
        }
        if ((el->sorte == ELEMENT_LISTE || el->sorte == ELEMENT_GRAPHIQUE || el->sorte == ELEMENT_ECOUTES) && e->colonnes[k]) {
            /* les titres des colonnes : écrites (« avec le titre et … »), depuis leur français ; sinon les champs de l'entité */
            const ClasseVM *c = f->colonnes ? NULL : classe_vm(m, e->textes[k]);
            for (size_t col = 0; col < e->nb_colonnes[k]; col++) {
                const char *fr = f->colonnes && col < f->nb_colonnes ? f->colonnes[col]
                               : c && e->champs[k] && e->champs[k][col] < c->nb_champs ? c->champs[e->champs[k][col]] : NULL;
                if (!fr) continue;
                free(e->colonnes[k][col]);
                e->colonnes[k][col] = capitale_affichee(m, fr);
            }
            if (el->graphique && e->nb_colonnes[k] == 1 && el->nb_colonnes == 2)   /* « Nombre », une constante (§ 22.11) */
                e->colonnes[k][1] = (char *)libelle_affiche(m, "Nombre");
        }
        if (el->sorte == ELEMENT_ZONE && ce && e->champ[k] >= 0 && (size_t)e->champ[k] < ce->nb_champs
            && ce->valeurs[e->champ[k]] && e->choix[k]) {   /* les valeurs permises, montrées dans la langue de session (3.138) */
            if (e->choix_montres && e->choix_montres[k]) {
                for (size_t c = 0; c < e->nb_choix[k]; c++) free(e->choix_montres[k][c]);
                free(e->choix_montres[k]);
                e->choix_montres[k] = NULL;
            }
            el->choix = (const char *const *)e->choix[k];
            int traduit = 0;
            for (size_t c = 0; c < e->nb_choix[k] && !traduit; c++) traduit = valeur_affichee(m, e->choix[k][c]) != e->choix[k][c];
            if (traduit) {
                if (!e->choix_montres) e->choix_montres = allouer_a_zero(e->n * sizeof *e->choix_montres);
                e->choix_montres[k] = grym_allouer((e->nb_choix[k] ? e->nb_choix[k] : 1) * sizeof **e->choix_montres);
                for (size_t c = 0; c < e->nb_choix[k]; c++) e->choix_montres[k][c] = grym_dupliquer(valeur_affichee(m, e->choix[k][c]));
                el->choix = (const char *const *)e->choix_montres[k];
            }
        }
    }
    ecran_traduire(m, e);
}

/* Le choix de langue se range-t-il dans la base (3.143, conception 7, § 9.3) ? Une base ouverte, ni scénario (sa base est
 * neuve, la langue de départ le rend reproductible), ni publication (lecture seule), ni « grym servir --sessions » : la base
 * est alors celle de tous les postes, le choix vaut pour la session seulement. */
static int reglage_permis(const Machine *m) {
    const char *s = getenv("GRYM_SESSION");
    /* une échéance, une arrivée, un courriel (grym veiller) : personne devant l'écran, la langue de départ */
    return m->base && !m->scenario && !m->publication && !m->echeance_cle && !m->en_echeance && !(s && *s);
}

/* Le champ « langue » de l'utilisateur (3.153, conception 7, § 3.3, 2) : reconnu par son nom, comme les champs de la
 * messagerie (§ 22.27), sur l'entité qui sert à la connexion, s'il est un texte (valeurs permises comprises) et que
 * l'application déclare ses langues ; son rang, ou -1. Sans « L'application parle … », jamais : rien ne change. */
static long champ_langue(const Machine *m) {
    if (!m->nb_langues) return -1;
    const ClasseVM *cu = classe_vm(m, "utilisateur");
    const long k = cu && cu->conserve ? index_champ(cu, "langue") : -1;
    return k >= 0 && cu->types[k] && strcmp(cu->types[k], "texte") == 0 ? k : -1;
}

static void changer_langue(Machine *m, Langue l, int ranger);

/* Après la connexion (3.153) : la langue de l'utilisateur, si l'application la parle ; sinon (absente, inconnue, plus
 * parlée) la langue de départ, sans refuser la connexion. GRYM_LANGUE, si l'application la parle, l'emporte (un essai).
 * Rien ne se range : la langue vient de la base. */
static void prendre_langue_utilisateur(Machine *m) {
    const long k = m->connecte ? champ_langue(m) : -1;
    if (k < 0) return;
    const char *g = getenv("GRYM_LANGUE");
    const Langue voulue = g && *g ? langue_par_nom(g) : LANGUE_AUCUNE;
    for (int q = 0; q < m->nb_langues; q++)
        if (m->langues[q] == voulue) return;
    const Objet *o = m->connecte;
    if (!o->definis[k] || o->champs[k].type != V_TEXTE || !o->champs[k].texte) return;
    const Langue l = langue_par_nom(o->champs[k].texte);
    for (int q = 0; q < m->nb_langues; q++)
        if (m->langues[q] == l) { changer_langue(m, l, 0); return; }
}

/* Le choix de langue d'un utilisateur connecté qui a le champ (3.153) : il écrit ce champ, hors de la transaction du
 * programme, comme le réglage. Un champ texte reçoit le nom français (« allemand ») ; un champ à valeurs permises, celle
 * qui nomme la langue (par son nom ou son code) ; aucune : le choix vaut pour la session seulement. Ni scénario, ni
 * publication, ni échéance ; « grym servir --sessions » écrit, chaque poste son utilisateur. Une écriture refusée va au
 * journal de l'hôte ; la session garde son choix, et l'événement va au bout. */
static void ranger_langue_utilisateur(Machine *m, size_t k) {
    if (!m->base || m->scenario || m->publication || m->echeance_cle || m->en_echeance) return;
    Objet *o = m->connecte;
    const ClasseVM *cu = o->classe;
    char *valeur = NULL;
    if (!cu->valeurs || !cu->valeurs[k]) valeur = grym_dupliquer(langue_nom(m->langue_session));
    else
        for (const char *p = cu->valeurs[k]; *p && !valeur;) {
            const char *f = strchr(p, '\x1e');
            char *v = grym_formater("%.*s", (int)(f ? f - p : (long)strlen(p)), p);
            if (langue_par_nom(v) == m->langue_session) valeur = v;
            else free(v);
            p = f ? f + 1 : p + strlen(p);
        }
    if (!valeur) return;
    if (o->definis[k] && o->champs[k].type == V_TEXTE && o->champs[k].texte && strcmp(o->champs[k].texte, valeur) == 0) {
        free(valeur);
        return;
    }
    /* l'utilisateur doit exister encore : un premier compte créé par une exécution qui a échoué est reparti avec elle */
    if (!o->id || !base_objet_existe(m->base, o->id)) { free(valeur); return; }
    char *avant_j = avant_journal(m, o, k);   /* § 16.19 : une entité journalisée inscrit le changement */
    Valeur avant = o->champs[k];
    const unsigned char defini = o->definis[k];
    o->champs[k] = vi_texte(valeur);
    o->definis[k] = 1;
    free(valeur);
    char *err = NULL;
    /* le champ et sa ligne du journal ensemble, dans une petite transaction à elle (celle du programme est close : les
     * deux appelants de ranger_langue viennent de la valider ou de l'annuler), signée comme une phrase l'aurait signée */
    int ok = base_commencer(m->base, &err) && base_ecrire_champ(m->base, o, k, &err);
    if (ok) {
        journaliser_champ(m, o, k, avant_j, &err);
        avant_j = NULL;
        ok = !err;
    }
    if (ok) ok = base_valider(m->base, &err);
    else base_annuler(m->base);   /* le journal refusé : le champ part avec lui */
    free(avant_j);
    if (ok) valeur_liberer(&avant);
    else {
        valeur_liberer(&o->champs[k]);
        o->champs[k] = avant;
        o->definis[k] = defini;
        if (m->noter) {
            char *t = grym_formater("Le choix de langue ne s'est pas écrit dans l'utilisateur connecté : %s",
                                    err ? err : "écriture refusée.");
            m->noter(m->contexte_noter, t);
            free(t);
        }
    }
    free(err);
}

/* La langue choisie, rangée hors de la transaction du programme : juste après sa validation (une attente, une question)
 * ou après la fin de l'exécution, validée ou annulée. Un passage ne se défait pas (§ 26) : ni un `Essayer` rattrapé, ni un
 * événement raté, ni une exécution qui échoue n'effacent le réglage. Une écriture refusée (base occupée, disque plein) va au
 * journal de l'hôte, s'il en a un ; la session garde son choix. */
static void ranger_langue(Machine *m) {
    if (!m->langue_a_ranger) return;
    m->langue_a_ranger = 0;
    const long k = m->connecte ? champ_langue(m) : -1;
    if (k >= 0) { ranger_langue_utilisateur(m, (size_t)k); return; }   /* 3.153 : la langue suit la personne */
    if (!reglage_permis(m)) return;
    char *err = NULL;
    if (!base_reglage_ecrire(m->base, "langue", langue_nom(m->langue_session), &err) && m->noter) {
        char *t = grym_formater("Le choix de langue ne s'est pas rangé dans la base : %s", err ? err : "écriture refusée.");
        m->noter(m->contexte_noter, t);
        free(t);
    }
    free(err);
}

void machine_journal(Machine *m, void (*noter)(void *contexte, const char *texte), void *contexte) {
    m->noter = noter;
    m->contexte_noter = contexte;
}

/* La langue de session devient l ; rangée dans la base, si l'application en a une et qu'un seul poste s'en sert (3.143,
 * conception 7, § 9.3) ; les écrans ouverts, retraduits sur-le-champ, du dessus au plus profond, et redessinés par
 * l'interface. Une langue déjà en cours : rien, ni écriture ni dessin (point 5). */
static void basculer_langue(Machine *m, Langue l) { changer_langue(m, l, 1); }

/* ranger : 0 pour la langue lue de l'utilisateur à sa connexion (3.153), qui vient de la base et ne s'y range pas. */
static void changer_langue(Machine *m, Langue l, int ranger) {
    if (l == m->langue_session) return;
    m->langue_session = l;
    rendus_fermer(m, m->nb_rendus);   /* 3.158 : hors d'une portée, la langue de rendu suit */
    signaler_langue(m);
    if (ranger) m->langue_a_ranger = 1;   /* rangée hors de la transaction du programme (ranger_langue) */
    /* une interface qui ne redessine pas garde ses écrans tels qu'ouverts (elle peut tenir les textes de la machine) ; le
     * scénario, lui, lit les écrans de la machine */
    if (!m->iface.ecran_redessiner && !m->scenario) return;
    size_t profondeur = 0;
    for (EcranVM *e = m->ecran; e; e = e->dessous) {
        if (e->document) continue;   /* un document ne se montre pas : il n'a pas de place dans la pile de l'interface */
        ecran_retraduire(m, e);
        if (m->iface.ecran_redessiner && e->fr)
            m->iface.ecran_redessiner(m->iface.contexte, profondeur, e->titre, e->elements, e->n);
        profondeur++;
    }
}

const char *machine_libelle_affiche(const Machine *m, const char *francais) { return libelle_affiche(m, francais); }

char *machine_motif_affiche(const Machine *m, const char *motif) {
    return message_pour_affichage(m->langue_session, motif ? motif : "", m->echec_traduit);
}

const char *machine_ecran_titre_source(const Machine *m) {
    if (!m->ecran) return NULL;
    return m->ecran->titre_source ? m->ecran->titre_source : m->ecran->titre;
}

/* Les cellules d'une liste, ligne par ligne : chaque objet est lu, un lien montre la clé de l'objet désigné,
 * un champ absent reste vide (§ 22.1). */
/* Un fichier à écrire à la fin de l'exécution réussie (§ 15.2) : jamais par-dessus un fichier existant, jamais deux
 * fois le même chemin. NULL si accepté (le fichier passe à l'écriture), sinon le message. */
static char *planifier_ecriture(Machine *m, const char *ecrit, Fichier *f) {
    char *probleme = NULL;
    if (!octets_du_fichier(f, &probleme)) return probleme;   /* lu maintenant : la base peut changer d'ici la fin */
    char *chemin = chemin_ecriture(m, ecrit);
    FILE *existe = grym_fopen(chemin, "rb");
    if (existe) {
        fclose(existe);
        probleme = grym_echec("fichier", "« %s » existe déjà : il n'est jamais écrasé.", ecrit);
    }
    for (size_t k = 0; k < m->nb_a_ecrire && !probleme; k++)
        if (strcmp(m->a_ecrire[k].chemin, chemin) == 0)
            probleme = grym_formater("« %s » est déjà enregistré par cette exécution.", ecrit);
    if (probleme) { free(chemin); return probleme; }
    Ecriture_disque *t = grym_allouer((m->nb_a_ecrire + 1) * sizeof *t);
    if (m->nb_a_ecrire) memcpy(t, m->a_ecrire, m->nb_a_ecrire * sizeof *t);
    free(m->a_ecrire);
    m->a_ecrire = t;
    t[m->nb_a_ecrire].chemin = chemin;
    t[m->nb_a_ecrire].ecrit = grym_dupliquer(ecrit);
    t[m->nb_a_ecrire].fichier = f;
    m->nb_a_ecrire++;
    m->irreversibles++;   /* 3.67 : un fichier écrit ne se défait pas */
    return NULL;
}

/* La durée d'un WAV en millisecondes (3.115), lue dans son en-tête : les octets du bloc « data » sur le débit du bloc
 * « fmt » ; −1 si ce n'est pas un WAV lisible. Les autres formats se mesurent par l'interface (duree_son). */
static long duree_wav(const unsigned char *o, size_t n) {
    if (!o || n < 12 || memcmp(o, "RIFF", 4) != 0 || memcmp(o + 8, "WAVE", 4) != 0) return -1;
    unsigned long debit = 0;
    for (size_t p = 12; p + 8 <= n;) {
        const unsigned long t = (unsigned long)o[p + 4] | ((unsigned long)o[p + 5] << 8) | ((unsigned long)o[p + 6] << 16)
                              | ((unsigned long)o[p + 7] << 24);
        if (memcmp(o + p, "fmt ", 4) == 0 && t >= 16 && p + 8 + 16 <= n)
            debit = (unsigned long)o[p + 16] | ((unsigned long)o[p + 17] << 8) | ((unsigned long)o[p + 18] << 16)
                  | ((unsigned long)o[p + 19] << 24);
        else if (memcmp(o + p, "data", 4) == 0) {
            if (!debit) return -1;
            unsigned long octets = t;
            if (octets > n - p - 8) octets = (unsigned long)(n - p - 8);   /* un enregistreur interrompu laisse une taille fausse */
            return (long)(((unsigned long long)octets * 1000u + debit / 2) / debit);
        }
        p += 8 + (size_t)t + (t & 1);
    }
    return -1;
}

/* « Enregistrer … dans …, sur-le-champ. » (3.115) : le fichier est sur le disque à la phrase suivante, qui peut le lire, le
 * mesurer ou le passer à une commande. Jamais par-dessus un fichier, ni par-dessus une écriture déjà prévue. Il ne se
 * défait pas : si la suite de l'exécution échoue, il reste. */
static char *ecrire_sur_le_champ(Machine *m, const char *ecrit, Fichier *f) {
    char *probleme = NULL;
    if (!octets_du_fichier(f, &probleme)) return probleme;
    char *chemin = chemin_ecriture(m, ecrit);
    FILE *existe = grym_fopen(chemin, "rb");
    if (existe) {
        fclose(existe);
        probleme = grym_echec("fichier", "« %s » existe déjà : il n'est jamais écrasé.", ecrit);
    }
    for (size_t k = 0; k < m->nb_a_ecrire && !probleme; k++)
        if (strcmp(m->a_ecrire[k].chemin, chemin) == 0)
            probleme = grym_formater("« %s » est déjà enregistré par cette exécution.", ecrit);
    if (!probleme) {
        grym_creer_dossiers(chemin);
        FILE *s = grym_fopen(chemin, "wb");
        int ok = s && fwrite(f->octets, 1, f->taille, s) == f->taille;
        if (s && fclose(s) != 0) ok = 0;
        if (!ok) {
            if (s) grym_supprimer(chemin);
            probleme = grym_formater("Écriture de « %s » impossible.", ecrit);
        } else m->irreversibles++;   /* 3.67 : un fichier écrit ne se défait pas */
    }
    free(chemin);
    return probleme;
}

/* « le fichier « x » existe » (3.115) : sur le disque, là où il serait lu ou là où il serait écrit. Un fichier qu'un
 * « Enregistrer » sans « sur-le-champ » écrira à la fin de l'exécution n'existe pas encore. */
static int fichier_existe(const Machine *m, const char *ecrit) {
    if (!*ecrit) return 0;
    int oui = 0;
    char *lu = chemin_effectif(m, ecrit), *ecr = chemin_ecriture(m, ecrit);
    FILE *x = grym_fopen(lu, "rb");
    if (!x) x = grym_fopen(ecr, "rb");
    if (x) { fclose(x); oui = 1; }
    free(lu);
    free(ecr);
    return oui;
}

/* La valeur d'une cellule de tableau (§ 15.4) : un nombre en forme canonique à virgule, sans séparateur de milliers ;
 * une date jour.mois.année ; vrai, faux ; un lien par sa clé ; absent : vide. */
static char *cellule_csv(Machine *m, const Valeur *v) {
    if (v->type == V_NOMBRE) {   /* la virgule ; le point dans une portée de langue qui l'écrit ainsi (3.158) */
        char *x = dec_canonique(&v->nombre);
        if (!point_decimal(m)) for (char *p = x; *p; p++) if (*p == '.') *p = ',';
        return x;
    }
    if (v->type == V_BOOLEEN) return grym_dupliquer(v->vrai ? "vrai" : "faux");
    if (v->type == V_OBJET) return nom_objet(m, v->objet);
    if (v->type == V_FICHIER) return grym_dupliquer(v->fichier->nom ? v->fichier->nom : "");
    /* les marques invisibles de relecture d'un texte transcrit (U+2062 à U+2064, § 15.8) n'ont rien à faire dans un
     * tableur : retirées */
    char *t = texte_valeur(m, v), *w = t;
    for (const char *r = t; *r;) {
        if ((unsigned char)r[0] == 0xE2 && (unsigned char)r[1] == 0x81 && (unsigned char)r[2] >= 0xA2 && (unsigned char)r[2] <= 0xA4) r += 3;
        else *w++ = *r++;
    }
    *w = 0;
    return t;
}

/* Le tableau d'un export (§ 15.4) : « entité ␛ écrit ␝ a ␟ b ␞ … » ; sans colonnes, tous les champs simples de
 * l'entité. UTF-8 avec marque d'ordre (pour les tableurs), séparateur « ; », lignes CRLF. */
/* Le format d'un export, par l'extension du fichier (§ 15.4, § 15.6) : 0 CSV, 1 page HTML, 2 PDF. */
static int format_export(const char *nom) {
    const char *p = strrchr(nom, '.');
    if (!p) return 0;
    char x[8] = "";
    for (int i = 0; i < 7 && p[i + 1]; i++) x[i] = (char)(p[i + 1] >= 'A' && p[i + 1] <= 'Z' ? p[i + 1] + 32 : p[i + 1]);
    return !strcmp(x, "html") || !strcmp(x, "htm") ? 1 : !strcmp(x, "pdf") ? 2 : 0;
}

static void html_echapper(Chaine *c, const char *t) {
    for (; *t; t++) {
        if (*t == '&') chaine_ajouter(c, "&amp;");
        else if (*t == '<') chaine_ajouter(c, "&lt;");
        else if (*t == '>') chaine_ajouter(c, "&gt;");
        else if (*t == '"') chaine_ajouter(c, "&quot;");
        else { char u[2] = {*t, 0}; chaine_ajouter(c, u); }
    }
}

/* Un export (§ 15.4) : un tableau CSV, ou un rapport (§ 15.6), page HTML prête à imprimer ou PDF fabriqué par
 * l'interface. « entité ␛ colonnes [␚ titre] [␙ totaux] ». */
static char *tableau_csv_ecrire(Machine *m, const char *descripteur, const Valeur *l, Fichier *f);

/* 3.158 (registre de l'étape 7) : un export sans portée explicite reste en français, quelle que soit la langue de session
 * (un fichier exporté se relit : un import, un autre programme) ; dans une portée, ses titres, sa ligne « Total » et ses
 * cellules sont du texte rendu, dans la langue de rendu et à son style. */
static char *tableau_csv(Machine *m, const char *descripteur, const Valeur *l, Fichier *f) {
    const Langue avant = m->langue_rendu;
    if (!m->nb_rendus) m->langue_rendu = LANGUE_FRANCAIS;
    m->texte_rendu++;
    char *r = tableau_csv_ecrire(m, descripteur, l, f);
    m->texte_rendu--;
    m->langue_rendu = avant;
    return r;
}

static char *tableau_csv_ecrire(Machine *m, const char *descripteur, const Valeur *l, Fichier *f) {
    const char *esc = strchr(descripteur, '\x1b');
    if (!esc) return grym_dupliquer("Export invalide.");
    char *entite = grym_formater("%.*s", (int)(esc - descripteur), descripteur);
    const ClasseVM *e = classe_vm(m, entite);
    free(entite);
    if (!e) return grym_dupliquer("Export invalide : entité inconnue.");
    const int format = format_export(f->nom);
    const char *ptitre = strchr(esc, '\x1a'), *ptot = strchr(esc, '\x19');
    const size_t lcols = strcspn(esc + 1, "\x1a\x19");
    char *cols_desc = grym_formater("%.*s", (int)lcols, esc + 1);
    char *titre_rapport = ptitre ? grym_formater("%.*s", (int)strcspn(ptitre + 1, "\x19"), ptitre + 1) : NULL;
    char *totaux_desc = ptot ? grym_dupliquer(ptot + 1) : NULL;
    size_t nc = 0;
    char **titres = NULL, **chemins = NULL;
    if (*cols_desc) {
        for (const char *q = cols_desc; *q; ) {
            const char *fin = strchr(q, '\x1e');
            if (!fin) fin = q + strlen(q);
            const char *sep = memchr(q, '\x1d', (size_t)(fin - q));
            titres = realloc(titres, (nc + 1) * sizeof *titres);
            chemins = realloc(chemins, (nc + 1) * sizeof *chemins);
            const char *t = q, *tf = sep ? sep : fin;
            /* le titre : tel qu'écrit, sans l'article du début (« le nom » → « Nom ») */
            if ((size_t)(tf - t) > 3 && (strncmp(t, "le ", 3) == 0 || strncmp(t, "la ", 3) == 0)) t += 3;
            else if ((size_t)(tf - t) > 4 && strncmp(t, "les ", 4) == 0) t += 4;
            else if ((size_t)(tf - t) > 2 && strncmp(t, "l'", 2) == 0) t += 2;
            char *brut = grym_formater("%.*s", (int)(tf - t), t);
            titres[nc] = capitale_affichee(m, brut);   /* 3.158 : dans la langue de rendu ; le français sans traduction */
            free(brut);
            chemins[nc] = sep ? grym_formater("%.*s", (int)(fin - sep - 1), sep + 1) : grym_dupliquer("");
            nc++;
            q = *fin ? fin + 1 : fin;
        }
    } else {
        for (size_t k = 0; k < e->nb_champs; k++) {
            if ((e->uniques[k] & 8) || !e->types[k] || type_fichier(e->types[k]))
                continue;
            titres = realloc(titres, (nc + 1) * sizeof *titres);
            chemins = realloc(chemins, (nc + 1) * sizeof *chemins);
            titres[nc] = capitale_affichee(m, e->champs[k]);   /* 3.158 */
            chemins[nc] = grym_dupliquer(e->champs[k]);
            nc++;
        }
    }
    /* les colonnes totalisées (§ 15.6) : leur somme, sur une dernière ligne « Total » */
    int *totalise = grym_allouer((nc ? nc : 1) * sizeof *totalise);
    Decimal *sommes = grym_allouer((nc ? nc : 1) * sizeof *sommes);
    int numerique_vu = 0;
    for (size_t k = 0; k < nc; k++) {
        totalise[k] = 0;
        sommes[k] = dec_zero();
        for (const char *q = totaux_desc; q && *q && !totalise[k];) {
            const char *fin = strchr(q, '\x1e');
            if (!fin) fin = q + strlen(q);
            const char *sep = memchr(q, '\x1d', (size_t)(fin - q));
            totalise[k] = sep && strlen(chemins[k]) == (size_t)(fin - sep - 1) && strncmp(sep + 1, chemins[k], strlen(chemins[k])) == 0;
            q = *fin ? fin + 1 : fin;
        }
    }
    Chaine c = {0};
    if (format == 0) {
        chaine_ajouter(&c, "\xEF\xBB\xBF");   /* marque d'ordre : les tableurs lisent alors l'UTF-8 */
        for (size_t k = 0; k < nc; k++) {
            if (k) chaine_ajouter(&c, ";");
            csv_cellule(&c, titres[k]);
        }
        chaine_ajouter(&c, "\r\n");
    } else {   /* une page A4 : l'en-tête du tableau se répète à chaque page, la date d'édition en pied */
        chaine_ajouter(&c, "<!DOCTYPE html>\n<html lang=\"");
        chaine_ajouter(&c, langue_code(m->langue_rendu));   /* 1.143 : le français sans portée, quelle que soit la session */
        chaine_ajouter(&c, "\"><head><meta charset=\"utf-8\"><title>");
        html_echapper(&c, titre_rapport ? titre_rapport : f->nom);
        chaine_ajouter(&c, "</title><style>@page{size:A4;margin:18mm 15mm}"
                           "body{font-family:Helvetica,Arial,sans-serif;font-size:10pt;color:#111}"
                           "h1{font-size:16pt;margin:0 0 12px}table{border-collapse:collapse;width:100%}"
                           "thead{display:table-header-group}th{text-align:left;border-bottom:1.5pt solid #333;padding:4px 6px}"
                           "td{border-bottom:0.5pt solid #bbb;padding:4px 6px}.n{text-align:right}"
                           "tr.total td{border-top:1.5pt solid #333;border-bottom:none;font-weight:bold}"
                           ".edite{margin-top:16px;font-size:8pt;color:#555}</style></head><body>\n");
        if (titre_rapport) { chaine_ajouter(&c, "<h1>"); html_echapper(&c, titre_rapport); chaine_ajouter(&c, "</h1>\n"); }
        chaine_ajouter(&c, "<table width=\"100%\" cellspacing=\"0\" cellpadding=\"4\"><thead><tr>");
        for (size_t k = 0; k < nc; k++) {
            chaine_ajouter(&c, totalise[k] ? "<th class=\"n\" align=\"right\">" : "<th align=\"left\">");
            html_echapper(&c, titres[k]);
            chaine_ajouter(&c, "</th>");
        }
        chaine_ajouter(&c, "</tr></thead><tbody>\n");
    }
    char *erreur = NULL;
    for (size_t r = 0; r < l->liste->n && !erreur; r++) {
        Objet *o = machine_objet_en_base(m, l->liste->ids[r], l->liste->classes[r], &erreur);
        if (!o || (o->id && !charger(m, o, &erreur))) break;
        if (format) chaine_ajouter(&c, "<tr>");
        for (size_t k = 0; k < nc && !erreur; k++) {
            Objet *x = o;
            long q = -1;
            for (const char *p = chemins[k];;) {   /* « compositeur␟naissance » : suivre les liens (§ 22.1) */
                const char *fin = strchr(p, '\x1f');
                char *champ = grym_formater("%.*s", (int)(fin ? fin - p : (long)strlen(p)), p);
                q = x ? index_champ(x->classe, champ) : -1;
                free(champ);
                if (!fin || q < 0) break;
                if (!x->definis[q] || x->champs[q].type != V_OBJET) { x = NULL; break; }
                x = x->champs[q].objet;
                if (x->id && !charger(m, x, &erreur)) { x = NULL; break; }
                p = fin + 1;
            }
            const int present = x && q >= 0 && (size_t)q < x->classe->nb_champs && x->definis[q] && x->champs[q].type != V_ABSENT;
            const Valeur *v = present ? &x->champs[q] : NULL;
            if (v && totalise[k] && v->type == V_NOMBRE) {
                Decimal s2;   /* dec_addition l'écrit : un zéro de départ fuyait */
                dec_addition(&sommes[k], &v->nombre, &s2);
                dec_liberer(&sommes[k]);
                sommes[k] = s2;
                numerique_vu = 1;
            }
            if (format == 0) {
                if (k) chaine_ajouter(&c, ";");
                if (v) {   /* 3.158 : une valeur permise dans la langue de rendu (la base garde le français) */
                    char *t = type_cache(x->classe->types[q]) ? grym_dupliquer("") : permise_affichee(m, x->classe, (size_t)q, cellule_csv(m, v));
                    csv_cellule(&c, t);
                    free(t);
                }
            } else {
                chaine_ajouter(&c, v && v->type == V_NOMBRE ? "<td class=\"n\" align=\"right\">" : "<td>");
                if (v) {
                    char *t = type_cache(x->classe->types[q]) ? grym_dupliquer("••••••")
                            : v->type == V_OBJET ? nom_objet(m, v->objet) : permise_affichee(m, x->classe, (size_t)q, texte_valeur(m, v));
                    html_echapper(&c, t);
                    free(t);
                }
                chaine_ajouter(&c, "</td>");
            }
        }
        chaine_ajouter(&c, format ? "</tr>\n" : "\r\n");
    }
    (void)numerique_vu;
    if (!erreur && totaux_desc) {   /* la ligne des totaux : « Total » dans la première colonne qui n'en est pas un */
        int libelle = 0;
        if (format) chaine_ajouter(&c, "<tr class=\"total\">");
        for (size_t k = 0; k < nc; k++) {
            char *t = NULL;
            if (totalise[k]) {
                Valeur vs = valeur_nombre(dec_copier(&sommes[k]));
                t = format ? texte_valeur(m, &vs) : cellule_csv(m, &vs);
                valeur_liberer(&vs);
            } else if (!libelle) { t = grym_dupliquer(libelle_affiche(m, "Total")); libelle = 1; }   /* 3.158 */
            if (format == 0) {
                if (k) chaine_ajouter(&c, ";");
                if (t) csv_cellule(&c, t);
            } else {
                chaine_ajouter(&c, totalise[k] ? "<td class=\"n\" align=\"right\"><b>" : "<td><b>");
                if (t) html_echapper(&c, t);
                chaine_ajouter(&c, "</b></td>");
            }
            free(t);
        }
        chaine_ajouter(&c, format ? "</tr>\n" : "\r\n");
    }
    if (format) {
        char *jour = date_suisse(date_aujourdhui());
        chaine_ajouter(&c, "</tbody></table>\n<p class=\"edite\">");
        chaine_ajouter(&c, chrome(m->langue_rendu, CH_EDITE_LE));   /* 1.143 : « Édité le », dans la langue du rapport */
        chaine_ajouter(&c, jour);
        chaine_ajouter(&c, "</p>\n</body></html>\n");
        free(jour);
    }
    for (size_t k = 0; k < nc; k++) { free(titres[k]); free(chemins[k]); dec_liberer(&sommes[k]); }
    free(titres);
    free(chemins);
    free(totalise);
    free(sommes);
    free(cols_desc);
    free(titre_rapport);
    free(totaux_desc);
    char *t = chaine_rendre(&c);
    if (erreur) { free(t); return erreur; }
    if (format == 2) {   /* le PDF : la page, mise en page par l'interface (l'atelier, une application fabriquée) */
        if (!m->iface.rendre_pdf) {
            free(t);
            return grym_formater("Un PDF se fabrique dans l'atelier ou dans une application fabriquée ; ici, exporte en "
                                 "« .html » et imprime la page depuis le navigateur.");
        }
        size_t taille = 0;
        char *probleme = NULL;
        unsigned char *pdf = m->iface.rendre_pdf(m->iface.contexte, t, &taille, &probleme);
        free(t);
        if (!pdf) return probleme ? probleme : grym_dupliquer("Le PDF n'a pas pu être fabriqué.");
        f->taille = taille;
        f->octets = pdf;
        return NULL;
    }
    f->taille = strlen(t);
    f->octets = (unsigned char *)t;
    return NULL;
}

/* Une ligne du tableau (lire_csv, par csv_lignes) : autant de cellules que de titres ; ␞ et ␟ deviennent des espaces. */
typedef struct { const char *nom; Chaine c; size_t lignes, colonnes; char *probleme; } LectureCsv;

static int ligne_csv(void *ctx, char **cellules, size_t nb, size_t premiere, size_t derniere) {
    (void)premiere;
    LectureCsv *l = ctx;
    if (!l->lignes) l->colonnes = nb;
    else if (nb != l->colonnes) {
        l->probleme = grym_formater("« %s », ligne %lu : %lu cellule%s pour %lu colonne%s.", l->nom, (unsigned long)derniere,
                                    (unsigned long)nb, nb > 1 ? "s" : "", (unsigned long)l->colonnes, l->colonnes > 1 ? "s" : "");
        return 1;
    }
    if (l->lignes) chaine_ajouter(&l->c, "\x1e");
    for (size_t k = 0; k < nb; k++) {
        for (char *p = cellules[k]; *p; p++)
            if (*p == '\x1e' || *p == '\x1f') *p = ' ';
        if (k) chaine_ajouter(&l->c, "\x1f");
        chaine_ajouter(&l->c, cellules[k]);
    }
    l->lignes++;
    return 0;
}

/* Un tableau CSV lu (§ 15.5) : « titres ␞ cellules ␞ … », cellules séparées par ␟. Marque d'ordre ignorée ;
 * séparateur deviné sur la ligne des titres (« ; », « , » ou tabulation, le plus fréquent hors guillemets) ;
 * guillemets RFC 4180 ; lignes vides ignorées. NULL et *probleme si le fichier n'est pas un tableau. */
static char *lire_csv(const Fichier *f, char **probleme) {
    const char *s = (const char *)f->octets, *fin = s + f->taille;
    if (f->taille >= 3 && memcmp(s, "\xEF\xBB\xBF", 3) == 0) s += 3;
    for (const char *p = s; p < fin; p++)
        if (*p == '\0') { *probleme = grym_formater("« %s » n'est pas un tableau : il contient des données binaires.", f->nom); return NULL; }
    char sep = ';';
    {
        size_t nb[3] = { 0, 0, 0 };
        int g = 0;
        for (const char *p = s; p < fin && (g || (*p != '\n' && *p != '\r')); p++) {
            if (*p == '"') g = !g;
            else if (!g) nb[0] += *p == ';', nb[1] += *p == ',', nb[2] += *p == '\t';
        }
        sep = nb[1] > nb[0] && nb[1] >= nb[2] ? ',' : nb[2] > nb[0] && nb[2] > nb[1] ? '\t' : ';';
    }
    LectureCsv l = { f->nom, {0}, 0, 0, NULL };
    const int r = csv_lignes(s, (size_t)(fin - s), sep, ligne_csv, &l);
    if (r) {
        free(chaine_rendre(&l.c));
        *probleme = r < 0 ? grym_formater("« %s » : un guillemet n'est pas refermé.", f->nom) : l.probleme;
        return NULL;
    }
    if (!l.lignes) {
        free(chaine_rendre(&l.c));
        *probleme = grym_formater("« %s » est vide : un tableau commence par la ligne des titres.", f->nom);
        return NULL;
    }
    return chaine_rendre(&l.c);
}

/* Ensembles (§ 13.9) : partagés et comptés ; une modification copie d'abord un ensemble partagé. */
static int valeurs_identiques(const Valeur *a, const Valeur *b) {
    if (a->type != b->type) return 0;
    switch (a->type) {
    case V_NOMBRE: return dec_comparer(&a->nombre, &b->nombre) == 0;
    case V_TEXTE: return strcmp(a->texte ? a->texte : "", b->texte ? b->texte : "") == 0;
    case V_BOOLEEN: return a->vrai == b->vrai;
    case V_DATE: case V_ANNEE: case V_HEURE: return a->jours == b->jours;
    case V_OBJET: return a->objet == b->objet;
    case V_FICHIER: return a->fichier == b->fichier;
    case V_TABLE: {   /* les mêmes clés, aux mêmes valeurs, dans un ordre quelconque (§ 13.11) */
        if (a->liste->n != b->liste->n) return 0;
        for (size_t k = 0; k + 1 < a->liste->n; k += 2) {
            int trouve = 0;
            for (size_t q = 0; q + 1 < b->liste->n && !trouve; q += 2)
                if (valeurs_identiques(&a->liste->valeurs[k], &b->liste->valeurs[q]))
                    trouve = 1 + valeurs_identiques(&a->liste->valeurs[k + 1], &b->liste->valeurs[q + 1]);
            if (trouve != 2) return 0;
        }
        return 1;
    }
    case V_ENSEMBLE: {
        if (a->liste->n != b->liste->n) return 0;
        if (a->liste->doublons || b->liste->doublons) {   /* deux listes : dans l'ordre, doublons compris (§ 13.10) */
            if (!a->liste->doublons || !b->liste->doublons) return 0;
            for (size_t k = 0; k < a->liste->n; k++)
                if (!valeurs_identiques(&a->liste->valeurs[k], &b->liste->valeurs[k])) return 0;
            return 1;
        }
        for (size_t k = 0; k < a->liste->n; k++) {
            int trouve = 0;
            for (size_t q = 0; q < b->liste->n && !trouve; q++) trouve = valeurs_identiques(&a->liste->valeurs[k], &b->liste->valeurs[q]);
            if (!trouve) return 0;
        }
        return 1;
    }
    default: return 0;
    }
}

static Valeur ensemble_vide(void) {
    Liste *l = grym_allouer(sizeof *l);
    l->references = 1;
    l->ids = NULL;
    l->classes = NULL;
    l->n = 0;
    l->cap = 4;
    l->doublons = 0;
    l->valeurs = grym_allouer(l->cap * sizeof *l->valeurs);
    Valeur v = valeur_nombre(dec_zero());
    v.type = V_ENSEMBLE;
    v.liste = l;
    return v;
}

/* Le nombre de caractères d'un texte UTF-8, et l'octet où commence le k-ième (0 pour le premier ; la fin du texte au-delà)
 * (§ 4.5, § 4.6). */
static size_t caracteres_compter(const char *s) {
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) n += (*p & 0xC0) != 0x80;
    return n;
}
/* Le nombre de caractères des n premiers octets de s. */
static size_t caracteres_compter_n(const char *s, size_t n) {
    size_t c = 0;
    for (size_t i = 0; i < n && s[i]; i++) c += ((unsigned char)s[i] & 0xC0) != 0x80;
    return c;
}
static size_t caractere_octet(const char *s, size_t k) {
    const unsigned char *p = (const unsigned char *)s;
    size_t vu = 0, i = 0;
    for (; p[i]; i++) {
        if ((p[i] & 0xC0) == 0x80) continue;
        if (vu == k) return i;
        vu++;
    }
    return i;
}
/* Le texte des caractères a à b (0 pour le premier, b exclu) de s. */
static char *caracteres_extraire(const char *s, size_t a, size_t b) {
    const size_t d = caractere_octet(s, a), f = caractere_octet(s, b);
    char *r = grym_allouer(f - d + 1);
    memcpy(r, s + d, f - d);
    r[f - d] = 0;
    return r;
}

static void ensemble_seul(Valeur *e);

/* Une clé dans un message : un texte entre guillemets, le reste comme Afficher l'écrit (§ 13.11). */
static char *cle_ecrite(const Machine *m, const Valeur *x) {
    if (x->type == V_TEXTE) return grym_formater("« %s »", x->texte ? x->texte : "");
    return texte_valeur(m, x);
}

/* Le tri des listes (§ 13.12) : deux clés de même sorte, nombres, dates, heures ou textes (ordre de la base). */
static int cle_comparer(const Valeur *a, const Valeur *b) {
    if (a->type == V_NOMBRE) return dec_comparer(&a->nombre, &b->nombre);
    if (a->type == V_TEXTE) return base_comparer_textes(a->texte ? a->texte : "", b->texte ? b->texte : "");
    return (a->jours > b->jours) - (a->jours < b->jours);   /* une date, une heure */
}

/* Tri par fusion, stable : idx[d..f) selon cles, à l'envers si decroissant ; tmp de même taille. */
static void trier_indices(size_t *idx, size_t *tmp, size_t d, size_t f, const Valeur *const *cles, int decroissant) {
    if (f - d < 2) return;
    const size_t m = d + (f - d) / 2;
    trier_indices(idx, tmp, d, m, cles, decroissant);
    trier_indices(idx, tmp, m, f, cles, decroissant);
    size_t i = d, j = m, k = d;
    while (i < m && j < f) {
        const int c = cle_comparer(cles[idx[j]], cles[idx[i]]);
        /* le second ne passe devant que s'il est strictement avant : à égalité, l'ordre d'arrivée reste */
        if (decroissant ? c > 0 : c < 0) tmp[k++] = idx[j++];
        else tmp[k++] = idx[i++];
    }
    while (i < m) tmp[k++] = idx[i++];
    while (j < f) tmp[k++] = idx[j++];
    memcpy(idx + d, tmp + d, (f - d) * sizeof *idx);
}

/* ---------- Les lignes, le JSON (§ 15.9) ---------- */

/* Vrai si les n octets sont de l'UTF-8 bien formé (sans octet nul). */
static int utf8_bien_forme(const unsigned char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        const unsigned char c = s[i];
        size_t l = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
        if (!l || c == 0 || (l == 2 && c < 0xC2) || i + l > n) return 0;
        for (size_t k = 1; k < l; k++) if ((s[i + k] & 0xC0) != 0x80) return 0;
        i += l;
    }
    return 1;
}

static void json_chaine(Chaine *c, const char *s) {
    chaine_ajouter(c, "\"");
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        char u[8];
        if (*p == '"') chaine_ajouter(c, "\\\"");
        else if (*p == '\\') chaine_ajouter(c, "\\\\");
        else if (*p == '\n') chaine_ajouter(c, "\\n");
        else if (*p == '\r') chaine_ajouter(c, "\\r");
        else if (*p == '\t') chaine_ajouter(c, "\\t");
        else if (*p < 0x20) { snprintf(u, sizeof u, "\\u%04x", *p); chaine_ajouter(c, u); }
        else { u[0] = (char)*p; u[1] = 0; chaine_ajouter(c, u); }
    }
    chaine_ajouter(c, "\"");
}

/* Une valeur en JSON ; rend un message d'erreur, ou NULL. */
static char *json_de_valeur(Chaine *c, const Valeur *v, int profondeur) {
    if (profondeur > 64) return grym_dupliquer("Le JSON s'arrête à 64 niveaux d'imbrication.");
    switch (v->type) {
    case V_ABSENT: chaine_ajouter(c, "null"); return NULL;
    case V_BOOLEEN: chaine_ajouter(c, v->vrai ? "true" : "false"); return NULL;
    case V_NOMBRE: { char *s = dec_canonique(&v->nombre); chaine_ajouter(c, s); free(s); return NULL; }
    case V_TEXTE: json_chaine(c, v->texte ? v->texte : ""); return NULL;
    case V_DATE: { char *s = date_iso(v->jours); json_chaine(c, s); free(s); return NULL; }
    case V_HEURE: { char h[48]; snprintf(h, sizeof h, "%02ld:%02ld", v->jours / 60, v->jours % 60); json_chaine(c, h); return NULL; }
    case V_ENSEMBLE: {
        chaine_ajouter(c, "[");
        for (size_t k = 0; k < v->liste->n; k++) {
            if (k) chaine_ajouter(c, ", ");
            char *e = json_de_valeur(c, &v->liste->valeurs[k], profondeur + 1);
            if (e) return e;
        }
        chaine_ajouter(c, "]");
        return NULL;
    }
    case V_TABLE: {
        chaine_ajouter(c, "{");
        for (size_t k = 0; k + 1 < v->liste->n; k += 2) {
            const Valeur *cl = &v->liste->valeurs[k];
            if (k) chaine_ajouter(c, ", ");
            if (cl->type == V_TEXTE) json_chaine(c, cl->texte ? cl->texte : "");
            else if (cl->type == V_NOMBRE) { char *s = dec_canonique(&cl->nombre); json_chaine(c, s); free(s); }
            else if (cl->type == V_DATE) { char *s = date_iso(cl->jours); json_chaine(c, s); free(s); }
            else return grym_echec(ABSENCE(cl->type), "Une clé JSON est un texte, un nombre ou une date, pas %s.", nom_type(cl->type));
            chaine_ajouter(c, ": ");
            char *e = json_de_valeur(c, &v->liste->valeurs[k + 1], profondeur + 1);
            if (e) return e;
        }
        chaine_ajouter(c, "}");
        return NULL;
    }
    case V_OBJET: return grym_dupliquer("Un objet ne s'écrit pas en JSON : range ses champs dans une table.");
    default: return grym_echec(ABSENCE(v->type), "%s ne s'écrit pas en JSON.", nom_type(v->type));
    }
}

/* Une table vide (§ 13.11) : clé, valeur, clé, valeur… dans la liste d'un ensemble. */
static Valeur table_vide(void) {
    Valeur v = ensemble_vide();
    v.type = V_TABLE;
    return v;
}

/* Le rang de la paire de clé x dans la table t (0, 2, 4…), ou −1. */
static long table_rang(const Valeur *t, const Valeur *x) {
    for (size_t k = 0; k + 1 < t->liste->n; k += 2) if (valeurs_identiques(&t->liste->valeurs[k], x)) return (long)k;
    return -1;
}

/* Ajoute la paire (k, v), dont elle prend possession, à la fin de la table, qu'elle rend seule à la tenir. */
static void table_ajouter(Valeur *t, Valeur k, Valeur v) {
    ensemble_seul(t);
    Liste *l = t->liste;
    if (l->n + 2 > l->cap) {
        l->cap = l->cap * 2 + 2;
        Valeur *nv = grym_allouer(l->cap * sizeof *nv);
        if (l->n) memcpy(nv, l->valeurs, l->n * sizeof *nv);
        free(l->valeurs);
        l->valeurs = nv;
    }
    l->valeurs[l->n++] = k;
    l->valeurs[l->n++] = v;
}

/* Une liste vide : un ensemble qui garde ses doublons (§ 13.10). */
static Valeur liste_vide(void) {
    Valeur v = ensemble_vide();
    v.liste->doublons = 1;
    return v;
}

static long ensemble_rang(const Valeur *e, const Valeur *x) {
    for (size_t k = 0; k < e->liste->n; k++) if (valeurs_identiques(&e->liste->valeurs[k], x)) return (long)k;
    return -1;
}

/* Rend un ensemble que l'appelant peut modifier : le même s'il est seul à le tenir, sinon une copie. */
static void ensemble_seul(Valeur *e) {
    if (e->liste->references == 1) return;
    Valeur c = ensemble_vide();
    c.type = e->type;   /* un ensemble, une liste ou une table (§ 13.11) */
    c.liste->doublons = e->liste->doublons;
    for (size_t k = 0; k < e->liste->n; k++) {
        if (c.liste->n == c.liste->cap) {
            c.liste->cap *= 2;
            Valeur *t = grym_allouer(c.liste->cap * sizeof *t);
            memcpy(t, c.liste->valeurs, c.liste->n * sizeof *t);
            free(c.liste->valeurs);
            c.liste->valeurs = t;
        }
        c.liste->valeurs[c.liste->n++] = valeur_copier(&e->liste->valeurs[k]);
    }
    valeur_liberer(e);
    *e = c;
}

/* Ajoute x (dont il prend possession) à la fin, sauf s'il y est déjà ; une liste le prend toujours (§ 13.10). */
static void ensemble_gagner(Valeur *e, Valeur x) {
    if (!e->liste->doublons && ensemble_rang(e, &x) >= 0) { valeur_liberer(&x); return; }
    ensemble_seul(e);
    Liste *l = e->liste;
    if (l->n == l->cap) {
        l->cap = l->cap ? l->cap * 2 : 4;
        Valeur *t = grym_allouer(l->cap * sizeof *t);
        if (l->n) memcpy(t, l->valeurs, l->n * sizeof *t);
        free(l->valeurs);
        l->valeurs = t;
    }
    l->valeurs[l->n++] = x;
}

/* Le jour de la semaine d'une date : 0 lundi … 6 dimanche ; le 1er janvier 2024 était un lundi (§ 14.8). */
static int jour_semaine(long jours) {
    const long r = (jours - date_jours(2024, 1, 1)) % 7;
    return (int)(r < 0 ? r + 7 : r);
}

/* Le morceau d'une description de zone qui suit le séparateur sep, jusqu'au séparateur suivant ; NULL s'il n'y est pas. */
static char *morceau_de_zone(const char *s2, char sep) {
    const char *p = s2 ? strchr(s2, sep) : NULL;
    if (!p) return NULL;
    p++;
    return grym_formater("%.*s", (int)strcspn(p, "\x1c\x1a\x1d\x19\x18\x17\x16\x14"), p);
}

/* La saisie d'une zone qui a une unité, l'unité ôtée si on l'a tapée (« 12 CHF », « CHF 12 ») ; à libérer. */
static char *sans_unite(const char *t, const char *unite) {
    size_t d = 0, f = strlen(t), u = unite ? strlen(unite) : 0;
    while (d < f && t[d] == ' ') d++;
    while (f > d && t[f - 1] == ' ') f--;
    if (u && f - d >= u && strncmp(t + f - u, unite, u) == 0) f -= u;
    else if (u && f - d >= u && strncmp(t + d, unite, u) == 0) d += u;
    while (d < f && t[d] == ' ') d++;
    while (f > d && t[f - 1] == ' ') f--;
    return grym_formater("%.*s", (int)(f - d), t + d);
}

/* Une valeur hors des bornes d'une zone : le message qui dit la règle ; NULL si elle les respecte (§ 22.6). Un texte
 * se mesure en caractères, un nombre se compare. */
static char *ecrire_borne(const char *canon) {
    const int neg = canon[0] == '-';
    Decimal d = dec_depuis_canonique(neg ? canon + 1 : canon);
    char *s = dec_formater(&d);
    dec_liberer(&d);
    if (!neg) return s;
    char *t = grym_formater("−%s", s);
    free(s);
    return t;
}

static char *hors_bornes(Langue l, const ElementEcran *el, const Valeur *v) {
    if (!el->borne_min && !el->borne_max) return NULL;
    int dessous = 0, dessus = 0;
    if (v->type == V_TEXTE) {
        size_t n = 0;
        for (const unsigned char *p = (const unsigned char *)v->texte; *p; p++) n += (*p & 0xC0) != 0x80;
        if (el->borne_min && n < (size_t)atol(el->borne_min)) dessous = 1;
        if (el->borne_max && n > (size_t)atol(el->borne_max)) dessus = 1;
    } else if (v->type == V_NOMBRE) {
        for (int i = 0; i < 2; i++) {
            const char *b = i ? el->borne_max : el->borne_min;
            if (!b) continue;
            Decimal d = b[0] == '-' ? dec_depuis_canonique(b + 1) : dec_depuis_canonique(b);
            if (b[0] == '-') { Decimal z = dec_zero(), r = dec_zero(); dec_soustraction(&z, &d, &r); dec_liberer(&d); dec_liberer(&z); d = r; }
            const int c = dec_comparer(&v->nombre, &d);
            if (!i && c < 0) dessous = 1;
            if (i && c > 0) dessus = 1;
            dec_liberer(&d);
        }
    } else return NULL;
    if (!dessous && !dessus) return NULL;
    const int car = v->type == V_TEXTE;
    char *a = el->borne_min ? ecrire_borne(el->borne_min) : NULL, *b = el->borne_max ? ecrire_borne(el->borne_max) : NULL, *r;
    /* le texte de la zone est déjà son libellé dans la langue de session (capitale_affichee, à la lecture de l'écran) */
    if (a && b && car && strcmp(a, b) == 0) r = grym_dire(l, "« %s » a %s caractères.", el->texte, a);
    else if (a && b) r = grym_dire(l, car ? "« %s » a de %s à %s caractères." : "« %s » va de %s à %s.", el->texte, a, b);
    else if (a) r = grym_dire(l, car ? "« %s » a au moins %s caractères." : "« %s » vaut au moins %s.", el->texte, a);
    else r = grym_dire(l, car ? "« %s » a au plus %s caractères." : "« %s » vaut au plus %s.", el->texte, b);
    free(a);
    free(b);
    return r;
}

static char *ecran_montrer_liste(Machine *m, EcranVM *e, size_t k, Valeur *l) {
    char *erreur = NULL;
    const size_t nc = e->nb_colonnes[k], nl = l->liste->n;
    char **cellules = grym_allouer((nc * nl > 0 ? nc * nl : 1) * sizeof *cellules);
    const int graphe = e->elements[k].graphique;
    Decimal *valeurs = graphe ? grym_allouer((nl ? nl : 1) * sizeof *valeurs) : NULL;   /* la valeur additionnée de chaque ligne */
    for (size_t r = 0; graphe && r < nl; r++) valeurs[r] = dec_zero();
    size_t faites = 0;
    for (size_t r = 0; r < nl && !erreur; r++) {
        Objet *o = machine_objet_en_base(m, l->liste->ids[r], l->liste->classes[r], &erreur);
        if (!o || (o->id && !charger(m, o, &erreur))) break;
        for (size_t c = 0; c < nc; c++) {
            Objet *x = o;
            long q = e->chemins[k] ? -1 : (long)e->champs[k][c];
            if (e->chemins[k]) {   /* suivre le chemin : « compositeur␜naissance » (§ 22.1) */
                const char *p = e->chemins[k][c];
                for (;;) {
                    const char *fin = strchr(p, '\x1c');
                    char *champ = grym_formater("%.*s", (int)(fin ? fin - p : (long)strlen(p)), p);
                    q = x ? index_champ(x->classe, champ) : -1;
                    free(champ);
                    if (!fin || q < 0) break;
                    if (!x->definis[q] || x->champs[q].type != V_OBJET) { x = NULL; break; }   /* lien absent : vide */
                    x = x->champs[q].objet;
                    if (x->id && !charger(m, x, &erreur)) { x = NULL; break; }
                    p = fin + 1;
                }
            }
            char *t;
            if ((graphe & 4) && c == 1 && x && q >= 0 && (size_t)q < x->classe->nb_champs && x->definis[q]) {
                if (x->champs[q].type == V_NOMBRE) { dec_liberer(&valeurs[r]); valeurs[r] = dec_copier(&x->champs[q].nombre); }
                else if (x->champs[q].type != V_ABSENT)
                    erreur = grym_dupliquer("« avec la somme de » additionne un champ nombre (§ 22.11).");
            }
            const int st = x && q >= 0 ? statut_publie(m, x->classe, (size_t)q) : 0;   /* 3.57 : une héritière qui cache */
            if (st == 2 && !erreur) erreur = message_publie(x->classe, (size_t)q, 2);
            if (st || !x || q < 0 || (size_t)q >= x->classe->nb_champs || !x->definis[q] || x->champs[q].type == V_ABSENT)
                t = grym_dupliquer("");
            else if (x->champs[q].type == V_OBJET) t = nom_objet(m, x->champs[q].objet);
            else if (type_cache(x->classe->types[q])) t = grym_dupliquer("••••••");   /* § 16.1 */
            else t = texte_valeur(m, &x->champs[q]);
            if ((graphe & 56) && faites % nc == 0 && x && q >= 0 && x->definis[q] && x->champs[q].type == V_DATE) {
                /* la clé d'un graphique par période : triable dans l'ordre du calendrier, lisible plus tard (§ 22.11) */
                int an, mo, jo;
                date_civile(x->champs[q].jours, &an, &mo, &jo);
                free(t);
                if (graphe & 8) t = grym_formater("%04d-%02d", an, mo);
                else if (graphe & 32) t = grym_formater("%04d", an);
                else {   /* semaine ISO 8601 : celle de son jeudi */
                    const long jeudi = x->champs[q].jours - jour_semaine(x->champs[q].jours) + 3;
                    int aj, mj, jj;
                    date_civile(jeudi, &aj, &mj, &jj);
                    t = grym_formater("%04d-%02ld", aj, (jeudi - date_jours(aj, 1, 1)) / 7 + 1);
                }
            }
            /* une valeur permise colorée : « ␝v payée », une étiquette verte dans l'interface (§ 16.15) ; la couleur se lit
             * sur le français, le texte montré est sa traduction (3.138) */
            const char lettre = !graphe && x && q >= 0 ? lettre_etiquette(x->classe, (size_t)q, t) : 0;
            if (x && q >= 0 && !st && (size_t)q < x->classe->nb_champs && x->definis[q] && x->champs[q].type == V_TEXTE)
                t = permise_affichee(m, x->classe, (size_t)q, t);
            if (lettre) {
                char *e2 = grym_formater("\x1d%c%s", lettre, t);
                free(t);
                t = e2;
            }
            cellules[faites++] = t;
        }
    }
    if (!erreur && graphe) {
        /* un graphique : une ligne par valeur de la clé, dans l'ordre où elle apparaît ; « — » pour une clé vide ; le
         * nombre de lignes, ou la somme de leurs valeurs (§ 22.11) */
        char **cles = grym_allouer((nl ? nl : 1) * sizeof *cles);
        Decimal *totaux = grym_allouer((nl ? nl : 1) * sizeof *totaux);
        size_t ng = 0;
        for (size_t r = 0; r < faites / (nc ? nc : 1); r++) {
            const char *cle = *cellules[r * nc] ? cellules[r * nc] : "—";
            size_t g = 0;
            while (g < ng && strcmp(cles[g], cle) != 0) g++;
            if (g == ng) { cles[ng] = grym_dupliquer(cle); totaux[ng] = dec_zero(); ng++; }
            Decimal un = graphe & 4 ? dec_copier(&valeurs[r]) : dec_depuis_canonique("1"), s;   /* l'addition l'écrit */
            dec_addition(&totaux[g], &un, &s);
            dec_liberer(&totaux[g]);
            dec_liberer(&un);
            totaux[g] = s;
        }
        if (graphe & 56) {   /* l'ordre du calendrier, les dates absentes à la fin ; puis « octobre 2026 » (§ 22.11) */
            for (size_t i = 1; i < ng; i++)
                for (size_t j = i; j > 0; j--) {
                    const int a0 = strcmp(cles[j - 1], "—") == 0, b0 = strcmp(cles[j], "—") == 0;
                    if (!(a0 && !b0) && (a0 || b0 || strcmp(cles[j - 1], cles[j]) <= 0)) break;
                    char *tc = cles[j]; cles[j] = cles[j - 1]; cles[j - 1] = tc;
                    Decimal td = totaux[j]; totaux[j] = totaux[j - 1]; totaux[j - 1] = td;
                }
            for (size_t g = 0; g < ng; g++) {
                int an = 0, n = 0;
                if (strcmp(cles[g], "—") == 0 || sscanf(cles[g], "%d-%d", &an, &n) < 1) continue;
                char *lisible = (graphe & 8) && n >= 1 && n <= 12 ? grym_formater("%s %d", langue_mois(LANGUE_FRANCAIS, n), an)
                              : (graphe & 16) ? grym_formater("semaine %d, %d", n, an) : grym_formater("%d", an);
                free(cles[g]);
                cles[g] = lisible;
            }
        }
        char **lignes = grym_allouer((ng ? 2 * ng : 1) * sizeof *lignes);
        for (size_t g = 0; g < ng; g++) {
            Valeur v = valeur_nombre(totaux[g]);
            lignes[2 * g] = cles[g];
            lignes[2 * g + 1] = texte_valeur(m, &v);
            valeur_liberer(&v);
        }
        m->iface.ecran_lignes(m->iface.contexte, k, (const char *const *)lignes, ng);
        for (size_t g = 0; g < 2 * ng; g++) free(lignes[g]);
        free(lignes);
        free(cles);
        free(totaux);
        valeur_liberer(&e->listes[k]);
        e->listes[k] = valeur_copier(l);
    } else if (!erreur && e->document) {   /* un document (2.25) : les cellules restent, pour la page */
        for (size_t x = 0; e->doc_cellules[k] && x < e->doc_lignes[k] * nc; x++) free(e->doc_cellules[k][x]);
        free(e->doc_cellules[k]);
        e->doc_cellules[k] = grym_allouer((faites ? faites : 1) * sizeof **e->doc_cellules);
        for (size_t x = 0; x < faites; x++) {   /* une étiquette colorée (« ␝v faite ») devient son texte */
            const char *t = cellules[x];
            e->doc_cellules[k][x] = grym_dupliquer(t[0] == '\x1d' && t[1] ? t + 2 : t);
        }
        e->doc_lignes[k] = nc ? faites / nc : 0;
    } else if (!erreur) {
        /* seulement les lignes remplies : un objet qui ne se charge plus (une ligne coupée) laissait des cellules au hasard */
        m->iface.ecran_lignes(m->iface.contexte, k, (const char *const *)cellules, nc ? faites / nc : 0);
        if (m->identifiants && nc)   /* 3.56 : l'objet de chaque ligne envoyée, pour une page fixe qui la lie à la sienne */
            m->identifiants(m->iface.contexte, k, l->liste->ids, (const char *const *)l->liste->classes, faites / nc);
        valeur_liberer(&e->listes[k]);
        e->listes[k] = valeur_copier(l);
    }
    for (size_t r = 0; graphe && r < nl; r++) dec_liberer(&valeurs[r]);
    free(valeurs);
    for (size_t x = 0; x < faites; x++) free(cellules[x]);
    free(cellules);
    return erreur;
}

/* Les tableaux d'une fiche (grammaire, § 22.3) : pour chaque lien d'une entité qui peut désigner l'objet de la fiche,
 * les objets qui le désignent, en liste, sous ses champs. Une entité « hors des fiches » n'en a pas. */
typedef struct {
    const ClasseVM *entite;
    size_t lien;          /* le champ qui désigne l'objet de la fiche */
    size_t element;       /* rang de la liste parmi les éléments de la fiche */
    size_t bouton;        /* rang du bouton « Nouvelle … » */
    size_t *champs;       /* les colonnes : des champs de l'entité */
    char **titres;
    size_t nb_colonnes;
    size_t nb_objets;     /* lignes d'objets ; la ligne « Total », s'il y en a une, les suit */
    Valeur objets;        /* les objets montrés, une liste ; absent avant la première lecture */
    char *titre;          /* « Séances », « Séances (client) » */
    char *nouveau;        /* « Nouvelle séance » : le nom français du bouton */
    char *nouveau_affiche;   /* le même, dans la langue de session (3.138) */
} TableauFiche;

/* Vrai si un champ de ce type désigne un objet de la classe c (la sienne, ou celle d'un ancêtre). */
static int lien_vers(const Machine *m, const char *type, const ClasseVM *c) {
    const ClasseVM *cible = type ? classe_vm(m, type) : NULL;
    for (; cible && c; c = c->parent)
        if (c == cible) return 1;
    return 0;
}

/* « séance » → « séances », « ligne de commande » → « lignes de commande » : le pluriel déclaré, sinon un s au premier
 * mot, sauf s'il finit par s, x ou z (même règle que « la somme des débits », § 16.4). À libérer. */
static char *pluriel_classe(const ClasseVM *c) { return libelle_pluriel(c->nom, c->pluriel); }

/* « Nouvelle séance », « Nouveau client », « Nouvel achat » : le libellé du bouton qui crée un objet. À libérer. */
static char *libelle_nouveau(const ClasseVM *c) { return libelle_de_creation(c->nom, c->feminin); }

/* Les tableaux de la fiche de o : un par lien qui peut le désigner, dans l'ordre des déclarations. */
static TableauFiche *tableaux_fiche(Machine *m, const Objet *o, size_t *nb) {
    *nb = 0;
    if (!o->id || !m->base) return NULL;
    TableauFiche *t = NULL;
    size_t cap = 0;
    for (size_t i = 0; i < m->nb_classes; i++) {
        const ClasseVM *c = m->classes[i];
        if (!c->conserve || c->aptitude || c->hors_fiches || classe_vm(m, c->nom) != c) continue;
        size_t herites = c->parent ? c->parent->nb_champs : 0;   /* un lien hérité : le tableau du parent les montre */
        size_t liens = 0;
        for (size_t q = herites; q < c->nb_champs; q++)
            if (!(c->uniques[q] & 8) && lien_vers(m, c->types[q], o->classe)) liens++;
        for (size_t q = herites; q < c->nb_champs; q++) {
            if ((c->uniques[q] & 8) || !lien_vers(m, c->types[q], o->classe)) continue;
            if (*nb == cap) {
                cap = cap ? cap * 2 : 4;
                TableauFiche *x = grym_allouer(cap * sizeof *x);
                if (*nb) memcpy(x, t, *nb * sizeof *x);
                free(t);
                t = x;
            }
            TableauFiche *f = &t[(*nb)++];
            memset(f, 0, sizeof *f);
            f->entite = c;
            f->lien = q;
            f->objets = vi_absent(NULL);
            f->champs = grym_allouer((c->nb_champs ? c->nb_champs : 1) * sizeof *f->champs);
            f->titres = grym_allouer((c->nb_champs ? c->nb_champs : 1) * sizeof *f->titres);
            for (size_t r = 0; r < c->nb_champs; r++) {
                const char *ty = c->types[r];
                if (r == q || (c->uniques[r] & 8) || !ty || type_fichier(ty) || type_cache(ty)) continue;
                f->champs[f->nb_colonnes] = r;
                f->titres[f->nb_colonnes++] = capitale_affichee(m, c->champs[r]);
            }
            /* 3.138 : « Séances » et « Nouvelle séance » se traduisent en phrases entières ; le nom français du bouton reste
               dans nouveau, que « clic=Nouvelle séance » vise */
            char *pl = pluriel_classe(c), *grand = capitale(pl), *nv = libelle_nouveau(c);
            const char *grand_a = libelle_affiche(m, grand), *nv_a = libelle_affiche(m, nv);
            f->titre = liens > 1 ? grym_formater("%s (%s)", grand_a, c->champs[q]) : grym_dupliquer(grand_a);
            f->nouveau = liens > 1 ? grym_formater("%s (%s)", nv, c->champs[q]) : grym_dupliquer(nv);
            f->nouveau_affiche = liens > 1 ? grym_formater("%s (%s)", nv_a, c->champs[q]) : grym_dupliquer(nv_a);
            free(pl);
            free(grand);
            free(nv);
        }
    }
    return t;
}

static void tableaux_liberer(TableauFiche *t, size_t nb) {
    for (size_t k = 0; k < nb; k++) {
        for (size_t c = 0; c < t[k].nb_colonnes; c++) free(t[k].titres[c]);
        free(t[k].titres);
        free(t[k].champs);
        free(t[k].titre);
        free(t[k].nouveau);
        free(t[k].nouveau_affiche);
        valeur_liberer(&t[k].objets);
    }
    free(t);
}

/* Relit les objets d'un tableau et les montre : tri par la première date, la plus récente en tête, sinon par la clé ;
 * une ligne « Total » additionne chaque colonne (nombre), s'il y en a une. NULL, ou l'erreur (à libérer). */
static char *tableau_montrer(Machine *m, Objet *o, TableauFiche *t) {
    const ClasseVM *c = t->entite;
    const char *tri = NULL;
    for (size_t k = 0; k < t->nb_colonnes && !tri; k++)
        if (strcmp(c->types[t->champs[k]], "date") == 0) tri = c->champs[t->champs[k]];
    const int decroissant = tri != NULL;
    if (!tri) tri = champ_cle(c);
    char *d = grym_formater("%s\x1f" "0\x1f%s\x1f%c\x1f(=[%s]?1)", c->nom, tri ? tri : "", decroissant ? '1' : '0',
                            c->champs[t->lien]);
    Valeur soi = vi_objet(o), liste;
    char *erreur = NULL;
    int ok = base_chercher(m->base, m, d, &soi, 1, &liste, &erreur);
    valeur_liberer(&soi);
    free(d);
    if (!ok) return erreur;
    valeur_liberer(&t->objets);
    t->objets = liste;
    const size_t nc = t->nb_colonnes, nl = liste.type == V_LISTE ? liste.liste->n : 0;
    int total = 0;
    for (size_t k = 0; k < nc; k++) total |= strcmp(c->types[t->champs[k]], "nombre") == 0;
    total = total && nl > 0 && nc > 0;
    Decimal *sommes = grym_allouer((nc ? nc : 1) * sizeof *sommes);
    for (size_t k = 0; k < nc; k++) sommes[k] = dec_zero();
    char **cellules = grym_allouer(((nl + 1) * nc != 0 ? (nl + 1) * nc : 1) * sizeof *cellules);
    size_t faites = 0, montres = 0;
    for (size_t r = 0; r < nl && !erreur; r++) {
        Objet *x = machine_objet_en_base(m, liste.liste->ids[r], liste.liste->classes[r], &erreur);
        if (!x || (x->id && !charger(m, x, &erreur))) break;
        for (size_t k = 0; k < nc; k++) {
            const size_t q = t->champs[k];
            const Valeur *v = q < x->classe->nb_champs && x->definis[q] ? &x->champs[q] : NULL;
            char *s;
            if (!v || v->type == V_ABSENT) s = grym_dupliquer("");
            else if (v->type == V_OBJET) s = nom_objet(m, v->objet);
            else s = texte_valeur(m, v);
            if (v && v->type == V_NOMBRE) {
                Decimal somme;   /* dec_addition l'écrit : un zéro de départ fuyait */
                dec_addition(&sommes[k], &v->nombre, &somme);
                dec_liberer(&sommes[k]);
                sommes[k] = somme;
            }
            const char lettre = v && v->type == V_TEXTE ? lettre_etiquette(x->classe, q, s) : 0;
            if (v && v->type == V_TEXTE) s = permise_affichee(m, x->classe, q, s);   /* 3.138 */
            if (lettre) {   /* une valeur permise colorée, comme dans une liste d'écran (§ 16.15) */
                char *e2 = grym_formater("\x1d%c%s", lettre, s);
                free(s);
                s = e2;
            }
            cellules[faites++] = s;
        }
        montres++;
    }
    t->nb_objets = montres;
    if (!erreur && total && montres) {
        for (size_t k = 0; k < nc; k++) {
            if (strcmp(c->types[t->champs[k]], "nombre") == 0) {
                Valeur v = valeur_nombre(dec_copier(&sommes[k]));
                cellules[faites++] = texte_valeur(m, &v);
                valeur_liberer(&v);
            } else cellules[faites++] = grym_dupliquer(k == 0 ? libelle_affiche(m, "Total") : "");
        }
        char *marquee = grym_formater("\x1c%s", cellules[faites - nc]);   /* « ␜ » : une ligne de total (interface.h) */
        free(cellules[faites - nc]);
        cellules[faites - nc] = marquee;
    }
    if (!erreur && m->iface.ecran_lignes)
        m->iface.ecran_lignes(m->iface.contexte, t->element, (const char *const *)cellules, faites / (nc ? nc : 1));
    for (size_t x = 0; x < faites; x++) free(cellules[x]);
    free(cellules);
    for (size_t k = 0; k < nc; k++) dec_liberer(&sommes[k]);
    free(sommes);
    return erreur;
}

/* « Nouvelle séance » depuis la fiche de o : le formulaire de l'entité, son lien vers o déjà rempli, puis l'objet
 * conservé. NULL, ou ce qui l'a empêché (« Saisie annulée », une valeur refusée), à libérer. */
static char *tableau_nouveau(Machine *m, Objet *o, const TableauFiche *t, Chaine *sortie, Cadre *cadres, int *fatal) {
    Objet *x = creer_objet(m, t->entite, m->epoque);
    x->champs[t->lien] = vi_objet(o);
    x->definis[t->lien] = 1;
    char *r = saisir(m, x, t->entite->champs[t->lien], sortie, cadres, fatal, 0);
    if (r) return r;
    long id = 0;
    if (base_conserver(m->base, x, &id, &r)) ecrire_id(m, x, id);
    return r;
}

/* La fiche d'un objet, en écran (grammaire, § 22.3) : ses champs, un bouton par lien vers la fiche de l'objet
 * désigné (empilée par-dessus), un tableau par lien d'une entité qui le désigne (ses objets, « Nouvelle … »),
 * « Modifier » (le formulaire de « Saisir à nouveau »), « Fermer ».
 * Chaque attente valide ce qui précède : chaque geste est une transaction, comme un événement. */
/* Les règles du programme (§ 16.14), vérifiées par la machine elle-même, là où elle valide une saisie hors du code
 * compilé : « Modifier » et « Nouvelle … » d'une fiche déduite. NULL si elles tiennent (ou s'il n'y en a pas),
 * sinon le motif. L'action NOM_REGLES s'exécute dans l'exécution en cours, sans rien valider ni annuler. */
static char *verifier_regles_machine(Machine *m, Chaine *sortie) {
    if (!formule_de(m, NOM_REGLES, NULL)) return NULL;
    Module *mod = module_creer();
    Bloc *p = bloc_creer();
    long k = bloc_nom(p, NOM_REGLES);
    bloc_emettre_appel(p, (uint16_t)k, 0, 0, 0, 0);
    bloc_emettre(p, I_RETOUR, 0, 0, 0);
    module_ajouter(mod, p);
    Diagnostic d = { NULL, 0, 0, NULL, 0, 0 };
    m->imbrique++;
    const int ok = machine_executer(m, mod, sortie, &d);
    m->imbrique--;
    module_detruire(mod);
    free(d.fichier);
    if (ok) { free(d.message); return NULL; }
    return d.message ? d.message : grym_dupliquer("Une règle n'est pas vérifiée.");
}

static char *fiche_ecran(Machine *m, Objet *o, Chaine *sortie, Cadre *cadres, int *fatal, int profondeur) {
    if (profondeur > 50) return grym_dupliquer("Trop de fiches empilées : plus de 50.");
    /* Les éléments montrés restent valides tant que la fiche est ouverte (src/interface.h) : ils ne se
       refont qu'à la relecture, après « Modifier ». */
    ElementEcran *el = NULL;
    char **textes = NULL;
    Objet **liens = NULL;
    TableauFiche *tableaux = NULL;
    size_t n = 0, modifier = 0, fermer = 0, nb_tableaux = 0;
    int relire = 1, ouverte = 0;
    char *resultat = NULL, *a_dire = NULL;
    for (;;) {
        if (relire) {
            for (size_t k = 0; k < n; k++) free(textes[k]);
            free(textes);
            free(el);
            free(liens);
            tableaux_liberer(tableaux, nb_tableaux);
            n = 0;
            char *erreur = NULL;
            tableaux = tableaux_fiche(m, o, &nb_tableaux);
            if (o->id && !charger(m, o, &erreur)) { resultat = erreur; textes = NULL; el = NULL; liens = NULL; break; }
            const ClasseVM *c = o->classe;
            /* les champs « plusieurs » (§ 16.13) : leurs éléments, lus d'abord, pour dimensionner la fiche */
            Valeur *plusieurs = grym_allouer((c->nb_champs ? c->nb_champs : 1) * sizeof *plusieurs);
            for (size_t q = 0; q < c->nb_champs; q++) plusieurs[q] = vi_absent(NULL);   /* toutes, avant tout échec */
            size_t en_plus = 0;
            for (size_t q = 0; q < c->nb_champs && !erreur; q++) {
                if (!(c->uniques[q] & 8) || !o->id || !m->base) continue;
                char *d = grym_formater("%s\x1f" "0\x1f\x1f" "0\x1f(M?1[%s])", c->types[q], c->champs[q]);
                Valeur soi = vi_objet(o), liste;
                if (base_chercher(m->base, m, d, &soi, 1, &liste, &erreur)) {   /* la recherche écrit une valeur neuve */
                    valeur_liberer(&plusieurs[q]);
                    plusieurs[q] = liste;
                    if (liste.type == V_LISTE) en_plus += liste.liste->n + 2;
                }
                valeur_liberer(&soi);   /* le décimal de la valeur ; l'objet reste au ramasse-miettes */
                free(d);
            }
            if (erreur) {
                for (size_t q = 0; q < c->nb_champs; q++) valeur_liberer(&plusieurs[q]);
                free(plusieurs);
                resultat = erreur; textes = NULL; el = NULL; liens = NULL;
                break;
            }
            size_t cap = c->nb_champs + 3 + en_plus + 3 * nb_tableaux;
            el = grym_allouer(cap * sizeof *el);
            textes = grym_allouer(cap * sizeof *textes);
            liens = grym_allouer(cap * sizeof *liens);
            memset(el, 0, cap * sizeof *el);
            for (size_t q = 0; q < c->nb_champs; q++) {
                if (c->uniques[q] & 8) {   /* « plusieurs » : le libellé, puis un bouton par élément, vers sa fiche */
                    char *libelle = capitale_affichee(m, c->champs[q]);
                    const Liste *l = plusieurs[q].type == V_LISTE ? plusieurs[q].liste : NULL;
                    liens[n] = NULL;
                    el[n].sorte = ELEMENT_TEXTE;
                    textes[n] = l && l->n ? grym_formater("%s :", libelle) : libelle_aucun(m, libelle);
                    el[n].texte = textes[n];
                    n++;
                    free(libelle);
                    if (!l || !l->n) continue;
                    liens[n] = NULL;
                    textes[n] = NULL;
                    el[n++].sorte = ELEMENT_COTE_A_COTE;
                    for (size_t i = 0; i < l->n; i++) {
                        char *err = NULL;
                        Objet *x = machine_objet_en_base(m, l->ids[i], l->classes[i], &err);
                        free(err);
                        if (!x) continue;
                        textes[n] = nom_objet(m, x);
                        el[n].sorte = ELEMENT_BOUTON;
                        el[n].texte = textes[n];
                        liens[n] = x;
                        n++;
                    }
                    liens[n] = NULL;
                    textes[n] = NULL;
                    el[n++].sorte = ELEMENT_FIN_DE_BLOC;
                    continue;
                }
                char *libelle = capitale_affichee(m, c->champs[q]);
                const Valeur *v = &o->champs[q];
                liens[n] = NULL;
                if (o->definis[q] && v->type == V_OBJET) {   /* un lien : un bouton vers sa fiche */
                    char *cle = nom_objet(m, v->objet);
                    textes[n] = grym_formater("%s : %s", libelle, cle);
                    free(cle);
                    el[n].sorte = ELEMENT_BOUTON;
                    liens[n] = v->objet;
                } else {
                    char *t = !o->definis[q] || v->type == V_ABSENT ? grym_dupliquer("") : texte_valeur(m, v);
                    /* 3.138 : une valeur permise montrée traduite ; sa couleur se lit sur le français (t) */
                    char *montre = o->definis[q] && v->type == V_TEXTE ? permise_affichee(m, c, q, grym_dupliquer(t)) : grym_dupliquer(t);
                    textes[n] = grym_formater("%s : %s", libelle, montre);
                    free(montre);
                    el[n].sorte = ELEMENT_TEXTE;
                    if (*t) {   /* la valeur en étiquette (§ 16.15), le courriel à écrire, l'adresse à ouvrir (§ 22.13) */
                        el[n].etiquette = lettre_etiquette(c, q, t);
                        el[n].lien = v->type == V_TEXTE ? lien_du_type(c->types[q]) : 0;
                        if (o->definis[q] && v->type == V_FICHIER) {   /* une image, un son (§ 15.7) : ses octets, montrés */
                            char *illisible = NULL;
                            const char *montre = format_montre(v->fichier, &illisible);
                            if (montre && octets_du_fichier(v->fichier, &illisible)) {
                                el[n].octets = v->fichier->octets;
                                el[n].taille = v->fichier->taille;
                                el[n].format = montre;
                            }
                            free(illisible);
                        }
                        if (el[n].etiquette || el[n].lien || el[n].octets) el[n].valeur_depuis = strlen(libelle) + 3;
                    }
                    free(t);
                }
                free(libelle);
                el[n].texte = textes[n];
                n++;
            }
            for (size_t q = 0; q < c->nb_champs; q++) valeur_liberer(&plusieurs[q]);
            free(plusieurs);
            for (size_t k = 0; k < nb_tableaux; k++) {   /* « Séances », la liste, « Nouvelle séance » */
                TableauFiche *t = &tableaux[k];
                textes[n] = grym_dupliquer(t->titre);
                el[n].sorte = ELEMENT_TEXTE; el[n].texte = textes[n]; liens[n] = NULL; n++;
                t->element = n;
                textes[n] = grym_dupliquer(t->entite->nom);
                el[n].sorte = ELEMENT_LISTE; el[n].texte = textes[n]; liens[n] = NULL;
                el[n].colonnes = (const char *const *)t->titres;
                el[n].nb_colonnes = t->nb_colonnes;
                n++;
                t->bouton = n;
                textes[n] = grym_dupliquer(t->nouveau_affiche);
                el[n].sorte = ELEMENT_BOUTON; el[n].texte = textes[n]; liens[n] = NULL;
                if (strcmp(t->nouveau_affiche, t->nouveau) != 0) el[n].source = t->nouveau;   /* le geste vise le français (3.138) */
                n++;
            }
            modifier = n;
            fermer = n + 1;
            static const char *const fixes[2] = { "Modifier", "Fermer" };
            for (size_t kf = 0; kf < 2; kf++) {   /* 3.138 : dans la langue de session ; le geste vise toujours le français */
                textes[n] = grym_dupliquer(libelle_affiche(m, fixes[kf]));
                el[n].sorte = ELEMENT_BOUTON; el[n].texte = textes[n]; liens[n] = NULL;
                if (strcmp(textes[n], fixes[kf]) != 0) el[n].source = fixes[kf];
                n++;
            }
            char *titre = nom_objet(m, o);
            if (ouverte) m->iface.ecran_fermer(m->iface.contexte, sortie);
            m->iface.ecran_ouvrir(m->iface.contexte, sortie, titre, el, n);
            free(titre);
            ouverte = 1;
            relire = 0;
            for (size_t k = 0; k < nb_tableaux && !erreur; k++) erreur = tableau_montrer(m, o, &tableaux[k]);
            if (erreur) { resultat = erreur; break; }
        }
        if (a_dire) {   /* le motif d'une saisie refusée, sur la fiche relue */
            if (m->iface.ecran_erreur) m->iface.ecran_erreur(m->iface.contexte, sortie, a_dire);
            free(a_dire);
            a_dire = NULL;
        }
        char *probleme = ouvrir_attente(m, sortie, cadres);
        Evenement ev = { EVENEMENT_FERMETURE, 0, 0, NULL, NULL, 0, NULL, 0 };
        Issue issue = ISSUE_REPONDU;
        if (!probleme) issue = m->iface.ecran_attendre(m->iface.contexte, sortie, &ev);
        char *reprise = probleme ? NULL : fermer_attente(m);
        if (!probleme) probleme = reprise;
        if (!probleme && issue != ISSUE_REPONDU) {
            probleme = grym_dupliquer("Interrompu (Ctrl+C).");
            *fatal = 1;
        }
        if (probleme || ev.sorte == EVENEMENT_FERMETURE || (ev.sorte == EVENEMENT_CLIC && ev.element == fermer)) {
            resultat = probleme;
            break;
        }
        char *r = NULL;
        int retableau = 0;   /* un geste qui a pu changer ce que montrent les tableaux */
        if (ev.sorte == EVENEMENT_CLIC && ev.element < n && liens[ev.element]) {
            r = fiche_ecran(m, liens[ev.element], sortie, cadres, fatal, profondeur + 1);   /* la fiche du lien, par-dessus */
            retableau = 1;
        } else if (ev.sorte == EVENEMENT_CLIC && ev.element == modifier) {
            r = saisir(m, o, "", sortie, cadres, fatal, 1);
            relire = 1;
        } else {
            for (size_t k = 0; k < nb_tableaux; k++) {
                TableauFiche *t = &tableaux[k];
                if (ev.sorte == EVENEMENT_CLIC && ev.element == t->bouton) {
                    r = tableau_nouveau(m, o, t, sortie, cadres, fatal);
                    retableau = 1;
                } else if (ev.sorte == EVENEMENT_CHOIX && ev.element == t->element && ev.ligne < t->nb_objets
                           && t->objets.type == V_LISTE && ev.ligne < t->objets.liste->n) {
                    /* la ligne « Total » ne mène nulle part ; un objet, à sa fiche, par-dessus */
                    char *err = NULL;
                    Objet *x = machine_objet_en_base(m, t->objets.liste->ids[ev.ligne], t->objets.liste->classes[ev.ligne], &err);
                    if (x) r = fiche_ecran(m, x, sortie, cadres, fatal, profondeur + 1);
                    else r = err;
                    retableau = 1;
                }
            }
        }
        if (retableau && !relire && !*fatal && ouverte) {
            /* ce qui a changé par-dessus (une séance modifiée, ajoutée) se voit au retour ; une erreur de lecture se dit */
            for (size_t k = 0; k < nb_tableaux; k++) {
                char *e2 = tableau_montrer(m, o, &tableaux[k]);
                if (e2 && !r) r = e2;
                else free(e2);
            }
        }
        if (!r && !*fatal && m->base && base_modifiee(m->base)) {
            /* une saisie de la fiche a écrit : les règles se vérifient avant la validation, comme à la fin d'un
             * événement ; refusée, la saisie s'annule tout entière, en base comme en mémoire, et la fiche le dit */
            r = verifier_regles_machine(m, sortie);
            if (r) {
                char *e = NULL;
                base_annuler(m->base);
                annuler(m);
                if (!base_commencer(m->base, &e)) { free(r); resultat = e; *fatal = 1; break; }
                relire = 1;
                retableau = 1;
            }
        }
        if (r && *fatal) { resultat = r; break; }
        if (r && relire) { a_dire = r; continue; }   /* dit après la relecture, qui referait l'écran par-dessus */
        if (r) {   /* « Saisie annulée », une valeur refusée : la fiche le dit, et reste ouverte */
            if (m->iface.ecran_erreur) m->iface.ecran_erreur(m->iface.contexte, sortie, r);
            free(r);
        }
    }
    if (ouverte) m->iface.ecran_fermer(m->iface.contexte, sortie);
    free(a_dire);
    for (size_t k = 0; k < n; k++) free(textes[k]);
    free(textes);
    free(el);
    free(liens);
    tableaux_liberer(tableaux, nb_tableaux);
    return resultat;
}

/* Vrai si un bloc du module contient cette instruction. */
static int module_contient(const Module *module, CodeInstruction cherchee) {
    for (size_t b = 0; b < module->nb; b++) {
        const Bloc *bl = module->blocs[b];
        for (size_t d = 0; d < bl->taille_code;) {
            CodeInstruction c = (CodeInstruction)bl->code[d];
            if (c == cherchee) return 1;
            d += instruction_taille(c);
        }
    }
    return 0;
}

/* ---------------------------------------------------------------- */
/* Les échéances jouées (3.52, grammaire § 23.6)                    */
/* ---------------------------------------------------------------- */

#define PREFIXE_ECHEANCE "\x01échéance "

/* Le module a-t-il des échéances (des actions « \x01échéance … ») ? */
static int module_a_echeances(const Module *module) {
    for (size_t k = 1; k < module->nb; k++)
        if (module->blocs[k] && module->blocs[k]->nom
            && strncmp(module->blocs[k]->nom, PREFIXE_ECHEANCE, sizeof PREFIXE_ECHEANCE - 1) == 0) return 1;
    return 0;
}

/* Le fichier de la base existe-t-il déjà ? (Une base en mémoire n'existe pas d'avance.) */
static int base_existe(const Machine *m) {
    if (!m->chemin_base || strcmp(m->chemin_base, ":memory:") == 0) return 0;
    FILE *f = grym_fopen(m->chemin_base, "rb");
    if (f) fclose(f);
    return f != NULL;
}

/* « L'application parle … » (3.128) : t, « fr de », donne les langues parlées, dans l'ordre écrit ; rend la langue de
 * session de départ : la première, sauf la langue rangée si l'application la parle encore (3.143 : sans message, la
 * langue de départ sinon ; la base est ouverte, une base chiffrée après son mot de passe), sauf GRYM_LANGUE parlée. */
static Langue langues_lire(const Machine *m, const char *t, Langue langues[4], int *nb) {
    *nb = 0;
    for (const char *p = t; *p && *nb < 4; ) {
        const char *f = strchr(p, ' ');
        char *mot = grym_formater("%.*s", (int)(f ? f - p : (long)strlen(p)), p);
        const Langue l = langue_par_nom(mot);
        if (l != LANGUE_AUCUNE) langues[(*nb)++] = l;
        free(mot);
        p = f ? f + 1 : p + strlen(p);
    }
    Langue session = *nb ? langues[0] : LANGUE_FRANCAIS;
    if (reglage_permis(m)) {
        char *rangee = NULL, *err = NULL;
        if (base_reglage_lire(m->base, "langue", &rangee, &err) && rangee) {
            const Langue r = langue_par_nom(rangee);
            for (int k = 0; k < *nb; k++)
                if (langues[k] == r) session = r;
        }
        free(rangee);
        free(err);
    }
    const char *g = getenv("GRYM_LANGUE");   /* « grym servir --langue » la pose ; inconnue ou non parlée : ignorée */
    const Langue voulue = g && *g ? langue_par_nom(g) : LANGUE_AUCUNE;
    for (int k = 0; k < *nb; k++)
        if (langues[k] == voulue) session = voulue;
    return session;
}

/* La langue de session que l'exécution prendra, lue d'avance dans le module (son « L'application parle … ») ; sans elle,
 * celle de la machine. Les échecs montrés à l'ouverture passent avant que LANGUES ne s'exécute (3.148). */
static Langue langue_a_venir(const Machine *m, const Module *module) {
    for (size_t k = 0; k < module->nb; k++) {
        const Bloc *b = module->blocs[k];
        for (size_t ip = 0; b && ip < b->taille_code;) {
            const CodeInstruction c = (CodeInstruction)b->code[ip];
            if (c == I_LANGUES && ip + 2 < b->taille_code) {
                const unsigned op = (unsigned)b->code[ip + 1] | ((unsigned)b->code[ip + 2] << 8);
                if (op < b->nb_constantes && b->constantes[op].texte) {
                    Langue langues[4];
                    int nb = 0;
                    return langues_lire(m, b->constantes[op].texte, langues, &nb);
                }
            }
            ip += instruction_taille(c);
        }
    }
    return m->langue_session;
}

/* À l'ouverture (grym lancer) : les échecs que la base n'a pas encore montrés passent à l'hôte, puis sont notés montrés
 * dans la transaction qui commence ; si l'exécution échoue, ils se montreront encore la fois suivante. Une lecture qui
 * échoue ne montre rien et n'arrête pas le programme. 3.148 : un motif qui n'est pas un message de la machine traduit
 * se montre enveloppé, hors du français. */
static void montrer_les_echecs(Machine *m, const Module *module) {
    char ***l = NULL, *erreur = NULL;
    size_t n = 0;
    long dernier = 0;
    if (base_echecs_a_montrer(m->base, &l, &n, &erreur)) {
        const Langue langue = n ? langue_a_venir(m, module) : LANGUE_FRANCAIS;
        for (size_t k = 0; k < n; k++) {
            char *motif = message_pour_affichage(langue, l[k][3] ? l[k][3] : "", l[k][6] && atoi(l[k][6]));
            char *t = echeance_texte_echec(l[k][1] ? l[k][1] : "", l[k][2], l[k][3] ? motif : NULL, l[k][4],
                                           l[k][5] ? atol(l[k][5]) : 0);
            m->montrer_echecs(m->contexte_echecs, t);
            free(t);
            free(motif);
            dernier = l[k][0] ? atol(l[k][0]) : dernier;
        }
        if (n && !base_echecs_montres(m->base, dernier, &erreur)) { free(erreur); erreur = NULL; }
    }
    free(erreur);
    for (size_t k = 0; k < n; k++) {
        for (int q = 0; q < 7; q++) free(l[k][q]);
        free(l[k]);
    }
    free(l);
}

/* L'horloge du scénario à l'instant t : « aujourd'hui », « maintenant », et le moment d'où partira le geste suivant. */
static int regler_horloge(Machine *m, time_t t, long *aujourdhui, long *maintenant) {
    Moment mo;
    if (!moment_local(t, &mo)) return 0;
    m->horloge = t;
    *aujourdhui = m->jour_fixe = mo.jour;
    *maintenant = m->minute_fixe = mo.minute;
    return 1;
}

/* « 35'040 » : un entier, les milliers séparés à la suisse (§ 4.1). */
static char *entier_groupe(unsigned long n) {
    char brut[32], r[48];
    snprintf(brut, sizeof brut, "%lu", n);
    const size_t l = strlen(brut);
    size_t j = 0;
    for (size_t k = 0; k < l; k++) {
        if (k && (l - k) % 3 == 0) r[j++] = '\'';
        r[j++] = brut[k];
    }
    r[j] = '\0';
    return grym_dupliquer(r);
}

/* Les clés que le geste nomme (« chaque jour à 07:00␞toutes les 15 minutes ») : celles des échéances du programme, par
 * rang. */
static void lire_cles_scenario(Machine *m, const char *cles) {
    for (size_t k = 0; k < m->nb_cles_scenario; k++) free(m->cles_scenario[k]);
    free(m->cles_scenario);
    m->cles_scenario = NULL;
    m->nb_cles_scenario = 0;
    if (!cles || !*cles) return;
    size_t n = 1;
    for (const char *p = cles; *p; p++) n += *p == '\x1e';
    m->cles_scenario = grym_allouer(n * sizeof *m->cles_scenario);
    const char *p = cles;
    for (;;) {
        const char *f = strchr(p, '\x1e');
        m->cles_scenario[m->nb_cles_scenario++] = f ? grym_formater("%.*s", (int)(f - p), p) : grym_dupliquer(p);
        if (!f) break;
        p = f + 1;
    }
}

/* La naissance des échéances au moment t (« On est le … à … ») : celle que la base ne connaît pas note sa dernière
 * occurrence passée comme faite, sans la jouer. NULL, ou le motif d'un échec. */
static char *noter_naissances(Machine *m, time_t t) {
    for (size_t k = 0; k < m->nb_cles_scenario; k++) {
        char *faite = NULL, *erreur = NULL;
        Echeance e;
        Moment d;
        if (!base_echeance_lire(m->base, m->cles_scenario[k], &faite, &erreur)) return erreur;
        const int connue = faite != NULL;
        free(faite);
        if (connue || !echeance_lire_cle(m->cles_scenario[k], &e) || !echeance_derniere(&e, t, &d, NULL)) continue;
        char iso[17];
        moment_iso(d, iso);
        if (!base_echeance_noter(m->base, m->cles_scenario[k], iso, "née", &erreur)) return erreur;
    }
    return NULL;
}

static int ordre_occurrences(const void *a, const void *b) {
    const OccurrenceScenario *x = a, *y = b;
    if (x->ordre != y->ordre) return x->ordre < y->ordre ? -1 : 1;
    return x->rang < y->rang ? -1 : x->rang > y->rang;
}

#define OCCURRENCES_MAX 1000      /* par geste du temps, dans un scénario */
#define OCCURRENCES_COMPTEES 1000000   /* au-delà, le message ne compte plus */

/* Les occurrences qu'un geste du temps joue, de l'horloge du scénario jusqu'à l'instant a : chaque occurrence due
 * entre les deux, dans l'ordre du temps (attendre), ou la dernière due de chaque échéance, une seule (rallumer). NULL, ou
 * le motif d'un refus. */
static char *preparer_attente(Machine *m, time_t a, int rallumer) {
    oublier_echeances_scenario(m, 0);
    size_t cap = 0, compte = 0;
    for (size_t k = 0; k < m->nb_cles_scenario; k++) {
        Echeance e;
        if (!echeance_lire_cle(m->cles_scenario[k], &e)) continue;
        Moment occ;
        time_t joue;
        if (rallumer) {
            if (!echeance_derniere(&e, a, &occ, &joue)) continue;
            if (m->nb_file == cap) {
                cap = cap ? 2 * cap : 8;
                OccurrenceScenario *t = grym_allouer(cap * sizeof *t);
                if (m->nb_file) memcpy(t, m->file, m->nb_file * sizeof *t);
                free(m->file);
                m->file = t;
            }
            OccurrenceScenario *o = &m->file[m->nb_file++];
            o->rang = k + 1;
            o->occurrence = occ;
            o->ordre = joue;
            o->horloge = a;   /* l'ordinateur rallumé : aujourd'hui et maintenant sont ceux du réveil */
            compte++;
            continue;
        }
        time_t t = m->horloge;
        while (compte < OCCURRENCES_COMPTEES && echeance_prochaine(&e, t, &occ, &joue) && joue <= a) {
            t = joue;
            if (++compte > OCCURRENCES_MAX) continue;   /* on compte encore, pour le dire */
            if (m->nb_file == cap) {
                cap = cap ? 2 * cap : 16;
                OccurrenceScenario *n = grym_allouer(cap * sizeof *n);
                if (m->nb_file) memcpy(n, m->file, m->nb_file * sizeof *n);
                free(m->file);
                m->file = n;
            }
            OccurrenceScenario *o = &m->file[m->nb_file++];
            o->rang = k + 1;
            o->occurrence = occ;
            o->ordre = joue;
            o->horloge = joue;   /* l'ordinateur allumé : chaque occurrence à son heure */
        }
    }
    if (compte > OCCURRENCES_MAX) {
        oublier_echeances_scenario(m, 0);
        char *n = entier_groupe(compte);
        char *r = compte >= OCCURRENCES_COMPTEES
            ? grym_formater("Ce temps ferait jouer plus de %s occurrences : un scénario en joue 1'000 au plus.", n)
            : grym_formater("Ce temps ferait jouer %s occurrences : un scénario en joue 1'000 au plus.", n);
        free(n);
        return r;
    }
    if (m->nb_file > 1) qsort(m->file, m->nb_file, sizeof *m->file, ordre_occurrences);
    return NULL;
}

/* Un échec que nul « On voit l'échec » n'a lu : le scénario s'arrête, avec son texte. */
static char *echec_non_vu(const EchecScenario *e) {
    return grym_formater("%s Un échec attendu s'écrit « On voit l'échec « … ». », juste après.", e->texte);
}

static void retirer_premier_echec(Machine *m) {
    if (!m->nb_echecs_scenario) return;
    free(m->echecs_scenario[0].phrase);
    free(m->echecs_scenario[0].motif);
    free(m->echecs_scenario[0].texte);
    memmove(m->echecs_scenario, m->echecs_scenario + 1, (m->nb_echecs_scenario - 1) * sizeof *m->echecs_scenario);
    m->nb_echecs_scenario--;
}

/* La publication (3.57, grammaire § 24.6) : la page d'un objet, sa fiche déduite rendue pour une page fixe. Ses champs, sauf
 * ceux que le site ne montre pas, les mots de passe et les secrets ; un lien (ou un élément d'un champ multiple) est un bouton
 * vers la page de l'objet désigné si cet objet en a une (publie), du texte sinon ; ni tableaux d'objets liés, ni « Modifier »,
 * ni « Nouvelle … », ni « Fermer ». cibles reçoit, avant l'ouverture, l'objet de chaque élément (identifiant 0 : aucun). La
 * base, déjà ouverte en lecture seule par un module de compilateur_mode_publication(""), n'est que lue. */
int machine_publier_fiche(Machine *m, const char *entite, long id, int (*publie)(void *contexte, const char *entite, long id),
                          void (*cibles)(void *contexte, const long *ids, const char *const *entites, size_t n), void *contexte,
                          Chaine *sortie, char **erreur) {
    *erreur = NULL;
    if (!m->base || !m->publication) { *erreur = grym_dupliquer("La fiche se publie après les déclarations, base ouverte."); return 0; }
    if (!base_commencer(m->base, erreur)) return 0;
    Objet *o = machine_objet_en_base(m, id, entite, erreur);
    if (o && !charger(m, o, erreur)) o = NULL;
    if (o && base_est_supprime(m->base, o->id)) {   /* jamais demandé : une liste n'en montre pas ; mais pas de page, sûrement */
        *erreur = grym_formater("L'objet n° %ld est à la corbeille : il n'a pas de page.", id);
        o = NULL;
    }
    if (!o) { base_annuler(m->base); if (!*erreur) *erreur = grym_formater("Aucun objet n° %ld.", id); return 0; }
    const ClasseVM *c = o->classe;
    Valeur *plusieurs = grym_allouer((c->nb_champs ? c->nb_champs : 1) * sizeof *plusieurs);
    for (size_t q = 0; q < c->nb_champs; q++) plusieurs[q] = vi_absent(NULL);
    size_t en_plus = 0;
    for (size_t q = 0; q < c->nb_champs && !*erreur; q++) {   /* les champs « plusieurs » (§ 16.13), comme fiche_ecran */
        if (!(c->uniques[q] & 8)) continue;
        char *d = grym_formater("%s\x1f" "0\x1f\x1f" "0\x1f(M?1[%s])", c->types[q], c->champs[q]);
        Valeur soi = vi_objet(o), liste;
        if (base_chercher(m->base, m, d, &soi, 1, &liste, erreur)) {
            valeur_liberer(&plusieurs[q]);
            plusieurs[q] = liste;
            if (liste.type == V_LISTE) en_plus += liste.liste->n + 2;
        }
        valeur_liberer(&soi);
        free(d);
    }
    const size_t cap = c->nb_champs + 1 + en_plus;
    ElementEcran *el = grym_allouer(cap * sizeof *el);
    memset(el, 0, cap * sizeof *el);
    char **textes = grym_allouer(cap * sizeof *textes);
    long *ids = grym_allouer(cap * sizeof *ids);
    const char **entites = grym_allouer(cap * sizeof *entites);
    size_t n = 0;
    for (size_t q = 0; q < c->nb_champs && !*erreur; q++) {
        const int st = statut_publie(m, c, q);
        if (st == 2) { *erreur = message_publie(c, q, 2); break; }
        if (st) continue;   /* caché par sa phrase, mot de passe, secret : omis, pas masqué */
        char *libelle = capitale_affichee(m, c->champs[q]);   /* 3.138 */
        if (c->uniques[q] & 8) {   /* « plusieurs » : le libellé, puis un élément par objet */
            const Liste *l = plusieurs[q].type == V_LISTE ? plusieurs[q].liste : NULL;
            ids[n] = 0; entites[n] = NULL;
            el[n].sorte = ELEMENT_TEXTE;
            textes[n] = l && l->n ? grym_formater("%s :", libelle) : libelle_aucun(m, libelle);
            el[n].texte = textes[n];
            n++;
            free(libelle);
            if (!l || !l->n) continue;
            ids[n] = 0; entites[n] = NULL; textes[n] = NULL;
            el[n++].sorte = ELEMENT_COTE_A_COTE;
            for (size_t i = 0; i < l->n; i++) {
                char *err = NULL;
                Objet *x = machine_objet_en_base(m, l->ids[i], l->classes[i], &err);
                free(err);
                if (!x) continue;
                textes[n] = nom_objet(m, x);
                el[n].texte = textes[n];
                const int lie = publie(contexte, x->classe->nom, x->id);
                el[n].sorte = lie ? ELEMENT_BOUTON : ELEMENT_TEXTE;
                ids[n] = lie ? x->id : 0;
                entites[n] = lie ? x->classe->nom : NULL;
                n++;
            }
            ids[n] = 0; entites[n] = NULL; textes[n] = NULL;
            el[n++].sorte = ELEMENT_FIN_DE_BLOC;
            continue;
        }
        const Valeur *v = &o->champs[q];
        ids[n] = 0; entites[n] = NULL;
        if (o->definis[q] && v->type == V_OBJET) {   /* un lien : vers la page de l'objet, s'il en a une */
            char *cle = nom_objet(m, v->objet);
            textes[n] = grym_formater("%s : %s", libelle, cle);
            free(cle);
            const int lie = publie(contexte, v->objet->classe->nom, v->objet->id);
            el[n].sorte = lie ? ELEMENT_BOUTON : ELEMENT_TEXTE;
            if (lie) { ids[n] = v->objet->id; entites[n] = v->objet->classe->nom; }
        } else {
            char *t = !o->definis[q] || v->type == V_ABSENT ? grym_dupliquer("") : texte_valeur(m, v);
            char *montre = o->definis[q] && v->type == V_TEXTE ? permise_affichee(m, c, q, grym_dupliquer(t)) : grym_dupliquer(t);   /* 3.138 */
            textes[n] = grym_formater("%s : %s", libelle, montre);
            free(montre);
            el[n].sorte = ELEMENT_TEXTE;
            if (*t) {
                el[n].etiquette = lettre_etiquette(c, q, t);
                el[n].lien = v->type == V_TEXTE ? lien_du_type(c->types[q]) : 0;
                if (o->definis[q] && v->type == V_FICHIER) {
                    /* 3.58 : une image, un son, tout autre fichier : ses octets, que la publication copie (format NULL :
                     * ni image ni son, un lien qui le télécharge) ; illisible, la page ne se publie pas */
                    char *illisible = NULL;
                    const unsigned char *octets = octets_du_fichier(v->fichier, &illisible);
                    if (octets) {
                        el[n].octets = octets;
                        el[n].taille = v->fichier->taille;
                        el[n].format = format_montre(v->fichier, &illisible);
                        el[n].indication = v->fichier->nom;   /* une fiche publiée : le nom d'origine (l'extension, le lien) */
                    } else
                        *erreur = grym_formater("Le fichier « %s » du champ « %s » ne se lit pas : %s", t, c->champs[q],
                                                illisible ? illisible : "il manque.");
                    free(illisible);
                }
                if (el[n].etiquette || el[n].lien || el[n].octets) el[n].valeur_depuis = strlen(libelle) + 3;
            }
            free(t);
        }
        free(libelle);
        el[n].texte = textes[n];
        n++;
    }
    for (size_t q = 0; q < c->nb_champs; q++) valeur_liberer(&plusieurs[q]);
    free(plusieurs);
    if (!*erreur) {
        if (cibles) cibles(contexte, ids, entites, n);
        char *titre = nom_objet(m, o);
        m->iface.ecran_ouvrir(m->iface.contexte, sortie, titre, el, n);
        free(titre);
        Evenement ev = { EVENEMENT_FERMETURE, 0, 0, NULL, NULL, 0, NULL, 0 };
        m->iface.ecran_attendre(m->iface.contexte, sortie, &ev);   /* l'interface de publication rend la page, sans attendre */
        m->iface.ecran_fermer(m->iface.contexte, sortie);
    }
    for (size_t k = 0; k < n; k++) free(textes[k]);
    free(textes);
    free(el);
    free(ids);
    free(entites);
    base_annuler(m->base);
    return *erreur == NULL;
}

/* La publication (3.56, grammaire § 24) : ce qu'une page fixe ne reproduirait pas à l'identique, ou qui toucherait le monde,
 * refusé à sa ligne avant de s'exécuter ; NULL : l'instruction se fait. Une écriture dans la base qui passerait ailleurs (un
 * champ d'objet conservé, le journal) est refusée par la base elle-même, ouverte en lecture seule. « aujourd'hui » se lit :
 * la page dira le jour de sa publication. */
static const char *refus_de_publication(CodeInstruction code) {
    switch (code) {
    case I_HASARD: return "Le hasard ne se tire pas à la publication : une page fixe montre toujours la même chose.";
    case I_MAINTENANT: return "« maintenant » ne se lit pas à la publication : une page fixe n'a pas d'heure (« aujourd'hui » se lit).";
    case I_DEMANDER: case I_SAISIR: case I_RESAISIR: case I_CONNEXION:
        return "Une question ne se pose pas à la publication : personne n'est là pour répondre.";
    case I_ENVOI_DEBUT: case I_ENVOI: return "Un envoi ne se fait pas à la publication : une page fixe ne lit rien sur le réseau.";
    case I_COURRIEL: return "Un courriel ne s'envoie pas à la publication.";
    case I_COMMANDE: return "Une commande ne se lance pas à la publication.";
    case I_NATIF: return "Une fonction C ne s'appelle pas à la publication.";
    case I_PORTS: case I_PORT_SERIE: case I_WSJTX: return "Un port ne s'interroge pas à la publication.";
    case I_ENREGISTRER: case I_ENREGISTRER_ICI: case I_EXPORTER: case I_SAUVEGARDER: case I_SAUVEGARDER_COFFRE: case I_SAUVEGARDER_JOUR:
        return "Un fichier ne s'écrit pas à la publication.";
    case I_RESTAURER: return "La base ne se restaure pas à la publication : elle est ouverte en lecture seule.";
    case I_CHANGER_MDP_BASE: return "Le mot de passe de la base ne change pas à la publication : elle est ouverte en lecture seule.";
    case I_CONSERVER: return "« Conserver » ne se fait pas à la publication : la base est ouverte en lecture seule.";
    case I_SUPPRIMER: return "« Supprimer » ne se fait pas à la publication : la base est ouverte en lecture seule.";
    case I_SUPPRIMER_DEFINITIVEMENT:
        return "« Supprimer définitivement » ne se fait pas à la publication : la base est ouverte en lecture seule.";
    case I_RETABLIR: return "« Rétablir » ne se fait pas à la publication : la base est ouverte en lecture seule.";
    case I_GAGNER: case I_PERDRE: return "« gagnent » et « perdent » ne se font pas à la publication : la base est ouverte en lecture seule.";
    default: return NULL;
    }
}

int machine_executer(Machine *m, Module *module, Chaine *sortie, Diagnostic *diag) {
    diag->message = NULL;
    diag->ligne = diag->colonne = 0;
    diag->fichier = NULL;
    diag->origine_ligne = diag->origine_colonne = 0;

    char *erreur = NULL;
    if (!module_verifier(module, &erreur)) {
        diag->message = grym_formater("Bytecode invalide : %s", erreur);
        free(erreur);
        return 0;
    }
    /* un essai de migration n'exécute rien (A2-c) : qu'il y ait des écrans ne l'empêche pas */
    if (!m->essai_migration && !m->scenario && !m->iface.ecran_ouvrir && !m->echeance_cle   /* une échéance : refusé à sa ligne */
        && (module_contient(module, I_ECRAN_OUVRIR) || module_contient(module, I_FICHE_ECRAN))) {
        diag->message = grym_dupliquer("Ce programme ouvre des écrans ou des documents : lance-le dans une fenêtre, avec grym-atelier.");
        return 0;
    }

    /* Classes du module : ajoutées à la machine ; une redéclaration l'emporte pour la suite.
     * Les champs hérités sont recopiés en tête : un champ garde le même rang dans toute la lignée. */
    for (size_t k = 0; k < module->nb_classes; k++) {
        const ClasseModule *cm = &module->classes[k];
        const ClasseVM *parent = NULL;
        char *probleme = NULL;
        if (cm->parent) {
            parent = classe_vm(m, cm->parent);
            if (!parent) probleme = grym_formater("Classe parente « %s » inconnue.", cm->parent);
        }
        const ClasseVM **aptitudes = grym_allouer((cm->nb_aptitudes ? cm->nb_aptitudes : 1) * sizeof *aptitudes);
        for (size_t q = 0; q < cm->nb_aptitudes && !probleme; q++) {
            aptitudes[q] = aptitude_vm(m, cm->aptitudes[q]);
            if (!aptitudes[q]) probleme = grym_formater("Aptitude « %s » inconnue.", cm->aptitudes[q]);
        }
        /* Champs, dans l'ordre : hérités, apportés par les aptitudes, propres. Aucun nom en double. */
        size_t total = (parent ? parent->nb_champs : 0) + cm->nb_champs;
        for (size_t q = 0; q < cm->nb_aptitudes && !probleme; q++) total += aptitudes[q]->nb_champs;
        char **champs = grym_allouer((total ? total : 1) * sizeof *champs);
        char **types = grym_allouer((total ? total : 1) * sizeof *types);
        char **departs = grym_allouer((total ? total : 1) * sizeof *departs);
        char **valeurs = grym_allouer((total ? total : 1) * sizeof *valeurs);
        char **types_libres = grym_allouer((total ? total : 1) * sizeof *types_libres);   /* « texte », découpé */
        char **valeurs_libres = grym_allouer((total ? total : 1) * sizeof *valeurs_libres);
        char **couleurs = grym_allouer((total ? total : 1) * sizeof *couleurs);   /* leurs étiquettes (§ 16.15) */
        char **transcrits = grym_allouer((total ? total : 1) * sizeof *transcrits);   /* « transcrite du mémo » (§ 15.8) */
        unsigned char *uniques = grym_allouer(total ? total : 1);
        size_t n = 0;
        for (size_t q = 0; q < total; q++) { valeurs[q] = NULL; types_libres[q] = NULL; valeurs_libres[q] = NULL; couleurs[q] = NULL; transcrits[q] = NULL; }
        for (size_t q = 0; parent && q < parent->nb_champs; q++) {
            couleurs[n] = parent->couleurs ? parent->couleurs[q] : NULL;
            transcrits[n] = parent->transcrit_de ? parent->transcrit_de[q] : NULL;
            valeurs[n] = parent->valeurs[q];
            types[n] = parent->types[q];
            departs[n] = parent->departs[q];
            uniques[n] = parent->uniques[q];
            champs[n++] = parent->champs[q];
        }
        for (size_t q = 0; q < cm->nb_aptitudes && !probleme; q++)
            for (size_t r = 0; r < aptitudes[q]->nb_champs; r++) {
                types[n] = aptitudes[q]->types[r];
                valeurs[n] = aptitudes[q]->valeurs[r];
                couleurs[n] = aptitudes[q]->couleurs ? aptitudes[q]->couleurs[r] : NULL;
                departs[n] = aptitudes[q]->departs[r];
                uniques[n] = aptitudes[q]->uniques[r] & 2;   /* une aptitude n'a pas de champ unique */
                champs[n++] = aptitudes[q]->champs[r];
            }
        const size_t debut_propres = n;   /* les champs propres, ceux qui peuvent avoir un nom d'avant (§ 16.7) */
        for (size_t q = 0; q < cm->nb_champs && !probleme; q++) {
            types[n] = cm->types ? cm->types[q] : NULL;
            if (types[n] && strchr(types[n], '\x1c')) {   /* « texte␜mémo » : transcrit d'un champ (son) (§ 15.8) */
                const char *s = strchr(types[n], '\x1c');
                types_libres[n] = grym_formater("%.*s", (int)(s - types[n]), types[n]);
                transcrits[n] = (char *)(s + 1);
                types[n] = types_libres[n];
            } else if (types[n] && strchr(types[n], '\x1e')) {   /* « texte␞à faire␞fini » : valeurs permises (§ 16.15) */
                const char *s = strchr(types[n], '\x1e');
                types_libres[n] = grym_formater("%.*s", (int)(s - types[n]), types[n]);
                const char *c2 = strchr(s + 1, '\x1d');   /* « ␝vr » : les couleurs, une lettre par valeur */
                valeurs_libres[n] = grym_formater("%.*s", (int)(c2 ? c2 - s - 1 : (long)strlen(s + 1)), s + 1);
                valeurs[n] = valeurs_libres[n];
                couleurs[n] = c2 ? (char *)(c2 + 1) : NULL;
                types[n] = types_libres[n];
                if (strcmp(types[n], "texte") != 0 || !s[1])
                    probleme = grym_formater("« %s » : des valeurs permises sur un champ %s.", cm->champs[q], types[n]);
            }
            departs[n] = cm->departs ? cm->departs[q] : NULL;
            uniques[n] = cm->uniques ? cm->uniques[q] : 0;
            champs[n++] = cm->champs[q];
        }
        /* Un type désigne un type de base ou une entité connue (ou la classe elle-même). */
        static const char *const BASE[] = { "texte", "nombre", "nombre entier", "vrai ou faux", "date", "fichier", "image", "son",
                                            "année", "heure" };
        for (size_t q = 0; q < n && !probleme; q++) {
            if (!types[q]) continue;
            int ok_type = strcmp(types[q], cm->nom) == 0 && cm->conserve;
            for (size_t r = 0; r < sizeof BASE / sizeof *BASE; r++) ok_type |= strcmp(types[q], BASE[r]) == 0;
            ok_type |= type_textuel(types[q]);   /* courriel, téléphone, adresse web (types.h) */
            const ClasseVM *e = classe_vm(m, types[q]);
            if (!ok_type && !(e && e->conserve))
                probleme = grym_formater("« %s » : type « %s » inconnu.", champs[q], types[q]);
        }
        for (size_t q = 0; q < n && !probleme; q++)
            for (size_t r = 0; r < q && !probleme; r++)
                if (strcmp(champs[q], champs[r]) == 0)
                    probleme = grym_formater("« %s » : champ fourni deux fois dans « %s ».", champs[q], cm->nom);
        if (probleme) {
            diag->message = grym_formater("Bytecode invalide : %s", probleme);
            free(probleme);
            free(champs);
            for (size_t q = 0; q < total; q++) { free(types_libres[q]); free(valeurs_libres[q]); }
            free(types_libres);
            free(valeurs_libres);
            free(couleurs);
            free(transcrits);
            free(valeurs);
            free(types);
            free(departs);
            free(uniques);
            free(aptitudes);
            return 0;   /* rien n'est encore enregistré : aucune formule, aucun cadre */
        }
        ClasseVM *c = grym_allouer(sizeof *c);
        c->nom = grym_dupliquer(cm->nom);
        c->feminin = cm->feminin;
        c->aptitude = cm->aptitude;
        c->parent = parent;
        c->aptitudes = aptitudes;
        c->nb_aptitudes = cm->nb_aptitudes;
        c->nb_champs = n;
        c->conserve = cm->conserve;
        c->hors_fiches = cm->hors_fiches;
        c->journal = cm->journal;
        c->pluriel = cm->pluriel ? grym_dupliquer(cm->pluriel) : NULL;
        c->ancien = cm->ancien ? grym_dupliquer(cm->ancien) : NULL;
        c->nb_abandonnes = cm->nb_abandonnes;   /* 2.49 */
        c->abandonnes = grym_allouer((cm->nb_abandonnes ? cm->nb_abandonnes : 1) * sizeof *c->abandonnes);
        for (size_t q = 0; q < cm->nb_abandonnes; q++) c->abandonnes[q] = grym_dupliquer(cm->abandonnes[q]);
        c->anciens = NULL;
        for (size_t q = 0; cm->anciens && q < cm->nb_champs; q++) {
            if (!cm->anciens[q]) continue;
            if (!c->anciens) {
                c->anciens = grym_allouer((n ? n : 1) * sizeof *c->anciens);
                for (size_t r = 0; r < n; r++) c->anciens[r] = NULL;
            }
            if (debut_propres + q < n) c->anciens[debut_propres + q] = grym_dupliquer(cm->anciens[q]);
        }
        c->champs = grym_allouer((n ? n : 1) * sizeof *c->champs);
        c->types = grym_allouer((n ? n : 1) * sizeof *c->types);
        c->departs = grym_allouer((n ? n : 1) * sizeof *c->departs);
        c->valeurs = grym_allouer((n ? n : 1) * sizeof *c->valeurs);
        c->couleurs = grym_allouer((n ? n : 1) * sizeof *c->couleurs);
        c->transcrit_de = grym_allouer((n ? n : 1) * sizeof *c->transcrit_de);
        c->uniques = uniques;
        for (size_t q = 0; q < n; q++) {
            c->champs[q] = grym_dupliquer(champs[q]);
            c->types[q] = types[q] ? grym_dupliquer(types[q]) : NULL;
            c->departs[q] = departs[q] ? grym_dupliquer(departs[q]) : NULL;
            c->valeurs[q] = valeurs[q] ? grym_dupliquer(valeurs[q]) : NULL;
            c->couleurs[q] = couleurs[q] ? grym_dupliquer(couleurs[q]) : NULL;
            c->transcrit_de[q] = transcrits[q] ? grym_dupliquer(transcrits[q]) : NULL;
        }
        free(champs);
        for (size_t q = 0; q < total; q++) { free(types_libres[q]); free(valeurs_libres[q]); }
        free(types_libres);
        free(valeurs_libres);
        free(couleurs);
        free(transcrits);
        free(valeurs);
        free(types);
        free(departs);
        /* Table qui porte chaque champ : celle de la classe parente pour un champ hérité, la sienne sinon. */
        c->proprietaires = grym_allouer((n ? n : 1) * sizeof *c->proprietaires);
        for (size_t q = 0; q < n; q++)
            c->proprietaires[q] = parent && q < parent->nb_champs ? parent->proprietaires[q] : c;
        ClasseVM **t = grym_allouer((m->nb_classes + 1) * sizeof *t);
        if (m->nb_classes) memcpy(t, m->classes, m->nb_classes * sizeof *t);
        free(m->classes);
        m->classes = t;
        m->classes[m->nb_classes++] = c;
    }
    /* Base des entités (§ 16.5, § 16.6) : ouverte au premier besoin, une transaction par exécution. */
    int entites = 0;
    for (size_t i = 0; i < m->nb_classes; i++) entites |= m->classes[i]->conserve;
    if (m->essai_migration) {   /* essai : la base est préparée puis rendue telle quelle, rien ne s'exécute */
        Chaine *r = m->essai_migration;
        m->essai_migration = NULL;
        if (!entites) { chaine_ajouter(r, "Aucune entité conservée : aucune base.\n"); return 1; }
        FILE *existe = m->chemin_base ? grym_fopen(m->chemin_base, "rb") : NULL;
        if (m->chemin_base && !existe) {   /* ne pas créer la base pour un essai */
            size_t n = 0;
            for (size_t i = m->nb_classes - module->nb_classes; i < m->nb_classes; i++) n += m->classes[i]->conserve;
            char *l = grym_formater("La base n'existe pas encore : le premier lancement la créera, avec %lu table%s.\n",
                                    (unsigned long)n, n > 1 ? "s" : "");
            chaine_ajouter(r, l);
            free(l);
            return 1;
        }
        if (existe) fclose(existe);
        char *erreur = NULL;
        if (!m->base) m->base = ouvrir_la_base(m, module, &erreur);
        int pret = m->base && base_commencer(m->base, &erreur);
        if (pret) base_rapport(m->base, r);
        if (pret) pret = base_renommer_entites(m->base, m->classes, m->nb_classes, &erreur);   /* § 16.7 */
        for (size_t i = m->nb_classes - module->nb_classes; pret && i < m->nb_classes; i++)
            pret = base_preparer(m->base, m->classes[i], &erreur);
        if (m->base) { base_rapport(m->base, NULL); base_annuler(m->base); }
        if (!pret) { diag->message = erreur; return 0; }
        if (!r->n) chaine_ajouter(r, "La base est à jour : rien ne changera.\n");
        return 1;
    }
    const int imbrique = m->imbrique > 0;
    /* une échéance jouée tient sa marque dans la base, même sans entité ; un scénario aussi, si le programme en a ; et les
     * échecs d'une base qui existe se montrent à l'ouverture (3.52) */
    if (!imbrique && !entites && !m->publication   /* une publication ne lit que les entités (3.56) */
        && (m->echeance_cle || (m->scenario && module_a_echeances(module))
            || (m->montrer_echecs && !m->scenario && module_a_echeances(module) && base_existe(m))))
        entites = 1;
    const size_t nb_essais_dehors = m->nb_essais;
    const size_t seuil_dehors = m->seuil;
    if (imbrique) {
        /* le ramasse-miettes ne voit que la pile de cette exécution : les objets de celle qui l'appelle
         * (la fiche ouverte, sa pile) ne doivent pas être pris pour des déchets */
        m->seuil = (size_t)-1;
        entites = 0;
    } else {
        m->base_engagee = entites;
        m->fichiers_prevus = 0;
        m->question_posee = 0;
        rendus_fermer(m, 0);   /* 3.158 : une exécution part dans la langue de session */
    }
    if (entites) {
        char *erreur = NULL;
        const int premiere_ouverture = !m->base;
        if (!m->base) m->base = ouvrir_la_base(m, module, &erreur);
        int pret = m->base != NULL;
        /* un programme mis à jour qui va changer les tables d'une base qui a des données : d'abord une copie du fichier,
         * à côté, que rien n'efface ; sans elle, rien ne change (25 octobre 2026) */
        if (pret && premiere_ouverture && !m->publication && !getenv("GRYM_SANS_COPIE_DE_MISE_A_JOUR")
            && base_schema_change(m->base, m->classes, m->nb_classes)) {
            char *copie = base_copie_avant_mise_a_jour(m->base, &erreur);
            pret = copie != NULL;
            free(copie);
        }
        pret = pret && base_commencer(m->base, &erreur);
        const int preparation = pret;   /* la base est ouverte, la transaction commencée : les tables se préparent */
        if (pret) pret = base_renommer_entites(m->base, m->classes, m->nb_classes, &erreur);   /* § 16.7 */
        for (size_t i = m->nb_classes - module->nb_classes; pret && i < m->nb_classes; i++)
            pret = base_preparer(m->base, m->classes[i], &erreur);
        if (!pret && preparation && m->publication) {
            /* 3.56 : la préparation, la même qu'au lancement, n'a rien pu écrire dans la base ouverte en lecture seule ; si
             * elle a voulu le faire (une table, un champ, un renommage, un index), la base n'est pas à jour */
            free(erreur);
            erreur = base_message_pas_a_jour(m->base);
        }
        if (!pret) {
            if (m->base) base_annuler(m->base);
            diag->message = erreur;
            return 0;
        }
        if (m->montrer_echecs && !m->scenario && !m->echeance_cle && !m->publication) montrer_les_echecs(m, module);   /* 3.52 */
    }
    /* Enregistrement des formules (docs/vm.md, § 5) : une formule du même nom est remplacée. */
    size_t nb_avant = m->nb_formules;
    Remplacement *remplaces = grym_allouer(module->nb * sizeof *remplaces);
    size_t nb_remplaces = 0;
    for (size_t k = 1; k < module->nb; k++) {
        Bloc *f = module->blocs[k];
        module->blocs[k] = NULL;
        Formule *ex = formule_de(m, f->nom, f->classe);
        if (ex) {
            remplaces[nb_remplaces].index = (size_t)(ex - m->formules);
            remplaces[nb_remplaces].bloc = ex->bloc;
            remplaces[nb_remplaces].liaison = ex->liaison;
            nb_remplaces++;
            ex->bloc = f;
            ex->liaison = lier(m, f);
        } else {
            Formule *t = grym_allouer((m->nb_formules + 1) * sizeof *t);
            if (m->nb_formules) memcpy(t, m->formules, m->nb_formules * sizeof *t);
            free(m->formules);
            m->formules = t;
            Formule *nf = &m->formules[m->nb_formules++];
            m->index_pour = (size_t)-1;   /* la table des noms est à refaire */
            nf->nom = grym_dupliquer(f->nom);
            nf->bloc = f;
            nf->liaison = lier(m, f);
        }
    }

    if (m->seuil == 0) m->seuil = SEUIL_RAMASSAGE;
    if (imbrique) m->seuil = (size_t)-1;

    m->epoque++;
    long aujourdhui = m->jour_fixe ? m->jour_fixe : date_aujourdhui();   /* un écran ouvert après « On est le … » aussi */
    long maintenant;
    if (m->minute_fixe >= 0) maintenant = m->minute_fixe;   /* « On est le … à 6:00 » d'un scénario (3.52) */
    else {
        time_t t = time(NULL);
        struct tm *l = localtime(&t);
        maintenant = l ? l->tm_hour * 60L + l->tm_min : 0;
    }
    const Bloc *principal = module->blocs[0];
    size_t *liaison_principale = lier(m, principal);
    Cadre *cadres = grym_allouer(8 * sizeof *cadres);
    size_t nb_cadres = 1, cap_cadres = 8;
    cadres[0].b = principal;
    cadres[0].liaison = liaison_principale;
    cadres[0].ip = 0;
    cadres[0].rend = 0;
    {
        int nl = principal->nb_locaux;
        cadres[0].locaux = grym_allouer((nl ? (size_t)nl : 1) * sizeof *cadres[0].locaux);
        cadres[0].definis = grym_allouer(nl ? (size_t)nl : 1);
        memset(cadres[0].definis, 0, nl ? (size_t)nl : 1);
    }

    Pile pile = { NULL, 0, 0 };
    int ok = 1;
    int fatal = 0;   /* erreur qu'aucun « Essayer » ne rattrape : Ctrl+C, entrée épuisée, base perdue (§ 18) */
    m->sorte_fixee = NULL;   /* une sorte laissée par un échec qui n'a pas été rattrapé (§ 18.2) */
    for (;;) {
        Cadre *cadre = &cadres[nb_cadres - 1];
        const Bloc *b = cadre->b;
        const size_t *liaison = cadre->liaison;
        size_t ip = cadre->ip;
        size_t debut = ip;
        CodeInstruction code = (CodeInstruction)b->code[ip];
        unsigned op = 0;
        size_t cible = 0;
        if (instruction_a_operande(code))
            op = (unsigned)b->code[ip + 1] | ((unsigned)b->code[ip + 2] << 8);
        if (code == I_SAUTER || code == I_SAUTER_SI_FAUX || code == I_ESSAYER)
            cible = (size_t)b->code[ip + 1] | ((size_t)b->code[ip + 2] << 8)
                  | ((size_t)b->code[ip + 3] << 16) | ((size_t)b->code[ip + 4] << 24);
        ip += instruction_taille(code);
        cadre->ip = ip;

        if (code == I_RETOUR || code == I_RENDRE) {
            /* un essai du cadre qui se termine se referme sans échec (bytecode écrit à la main) */
            while (m->nb_essais && m->essais[m->nb_essais - 1].cadre >= nb_cadres - 1) {
                Essai *e = &m->essais[--m->nb_essais];
                oublier_photo(e);
                char *probleme = NULL;
                if (m->base && !base_lacher(m->base, m->nb_essais + 1, &probleme)) {
                    ok = echouer(diag, b, debut, probleme);
                    fatal = 1;
                }
            }
            if (!ok) break;
            if (nb_cadres == 1) break;                  /* fin du programme */
            /* une action (2.57) : appelée en phrase, ce qu'elle rend s'oublie ; appelée « , qui donne … » sans avoir
             * rendu, elle donne absent */
            if (code == I_RENDRE && !cadre->rend) { Valeur v = depiler(&pile); valeur_liberer(&v); }
            else if (code == I_RETOUR && cadre->rend) empiler(&pile, vi_absent(NULL));
            liberer_cadre(cadre);
            nb_cadres--;                                /* la valeur rendue reste au sommet de la pile */
            continue;
        }

        /* TRADUIRE_VALEUR (3.138) : LIRE_CHAMP, puis la valeur montrée traduite si c'est l'une des valeurs permises de ce
         * champ dans la classe de l'objet lu (jamais celles d'un champ homonyme d'une autre entité) */
        const ClasseVM *classe_a_traduire = NULL;
        const size_t cadres_avant = nb_cadres;
        if (code == I_TRADUIRE_VALEUR) {
            if (pile.n && pile.v[pile.n - 1].type == V_OBJET && pile.v[pile.n - 1].objet)
                classe_a_traduire = pile.v[pile.n - 1].objet->classe;
            code = I_LIRE_CHAMP;
        }
        if (m->publication) {   /* 3.56 : refusé à sa ligne, sans rattrapage : la publication s'arrête */
            const char *refus = refus_de_publication(code);
            if (refus) { ok = echouer(diag, b, debut, grym_dupliquer(refus)); fatal = 1; break; }
        }
        switch (code) {
        case I_CONSTANTE: {
            const Constante *k = &b->constantes[op];
            Valeur v;
            if (k->type == C_NOMBRE) {
                v = valeur_nombre(dec_depuis_canonique(k->texte));
            } else if (k->type == C_DATE) {
                long j = 0;
                date_lire_iso(k->texte, &j);   /* vérifiée au chargement */
                v = valeur_date(j);
            } else if (k->type == C_BOOLEEN) {
                v = valeur_booleen(strcmp(k->texte, "vrai") == 0);
            } else {
                v = valeur_nombre(dec_zero());
                v.type = V_TEXTE;
                v.texte = grym_dupliquer(k->texte);
            }
            empiler(&pile, v);
            break;
        }
        case I_LIRE: {
            Case *c = &m->cases[liaison[op]];
            if (!c->definie) {
                ok = echouer(diag, b, debut, grym_formater("« %s » n'a pas de valeur.", c->nom));
                break;
            }
            empiler(&pile, valeur_copier(&c->valeur));
            break;
        }
        case I_ECRIRE:
            ecrire(m, liaison[op], depiler(&pile));
            break;
        case I_NEGATION: {
            Valeur *x = &pile.v[pile.n - 1];
            if (x->type == V_ABSENT) { ok = echouer(diag, b, debut, message_absent(x)); break; }
            if (x->type == V_ANNEE) { ok = echouer(diag, b, debut, grym_dupliquer("On ne prend pas l'opposé d'une année.")); break; }
            if (x->type != V_NOMBRE) {
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(x->type), "Opposé impossible : la valeur est %s.",
                                                           nom_type(x->type)));
                break;
            }
            Decimal d = dec_negation(&x->nombre);
            dec_liberer(&x->nombre);
            x->nombre = d;
            break;
        }
        case I_ADDITION: case I_SOUSTRACTION: case I_MULTIPLICATION:
        case I_DIVISION: case I_PUISSANCE: {
            Valeur vb = depiler(&pile), va = depiler(&pile);
            if (va.type == V_ABSENT || vb.type == V_ABSENT) {
                char *m = message_absent(va.type == V_ABSENT ? &va : &vb);
                valeur_liberer(&va);
                valeur_liberer(&vb);
                ok = echouer(diag, b, debut, m);
                break;
            }
            if (va.type == V_ANNEE || vb.type == V_ANNEE) {
                /* année ± nombre entier, nombre entier + année, année − année (§ 14.5) */
                char *probleme = NULL;
                Valeur r = valeur_nombre(dec_zero());
                long n = 0;
                const Valeur *an = va.type == V_ANNEE ? &va : &vb, *x = va.type == V_ANNEE ? &vb : &va;
                if (code == I_MULTIPLICATION) probleme = grym_dupliquer("On ne multiplie pas une année.");
                else if (code == I_DIVISION) probleme = grym_dupliquer("On ne divise pas une année.");
                else if (code == I_PUISSANCE) probleme = grym_dupliquer("On n'élève pas une année à une puissance.");
                else if (va.type == V_ANNEE && vb.type == V_ANNEE) {
                    if (code == I_ADDITION) probleme = grym_dupliquer("On n'additionne pas deux années.");
                    else { dec_liberer(&r.nombre); r = valeur_nombre(dec_depuis_long(va.jours - vb.jours)); }
                } else if (x->type != V_NOMBRE)
                    probleme = grym_echec(ABSENCE(x->type), "%s impossible entre une année et %s.", instruction_nom(code), nom_type(x->type));
                else if (code == I_SOUSTRACTION && vb.type == V_ANNEE)
                    probleme = grym_dupliquer("On ne soustrait pas une année d'un nombre.");
                else if (!dec_en_long_borne(&x->nombre, -99999, 99999, &n))
                    probleme = grym_dupliquer("Une année se décale d'un nombre entier d'années.");
                else {
                    long a = code == I_ADDITION ? an->jours + n : an->jours - n;
                    if (a < 1 || a > 9999) probleme = grym_dupliquer("Année hors du calendrier : de 1 à 9999.");
                    else { valeur_liberer(&r); r = valeur_annee(a); }
                }
                valeur_liberer(&va);
                valeur_liberer(&vb);
                if (probleme) {
                    valeur_liberer(&r);
                    ok = echouer(diag, b, debut, probleme);
                    break;
                }
                empiler(&pile, r);
                break;
            }
            if ((va.type == V_HEURE || vb.type == V_HEURE) && code == I_SOUSTRACTION && va.type == V_HEURE && vb.type == V_HEURE) {
                /* h2 − h1 : des minutes, négatives si h2 précède (§ 14.7) */
                Valeur r = valeur_nombre(dec_depuis_long(va.jours - vb.jours));
                valeur_liberer(&va);
                valeur_liberer(&vb);
                empiler(&pile, r);
                break;
            }
            if (va.type == V_HEURE || vb.type == V_HEURE) {
                char *mp = grym_formater("%s impossible avec une heure : écris « h + 15 minutes », « h2 − h1 ».", instruction_nom(code));
                valeur_liberer(&va);
                valeur_liberer(&vb);
                ok = echouer(diag, b, debut, mp);
                break;
            }
            if ((va.type == V_DATE || vb.type == V_DATE) && (code == I_ADDITION || code == I_SOUSTRACTION)) {
                /* date ± jours, jours + date, date − date (§ 14.2) */
                char *probleme = NULL;
                Valeur r = valeur_nombre(dec_zero());
                long j = 0;
                if (va.type == V_DATE && vb.type == V_DATE) {
                    if (code == I_ADDITION) probleme = grym_dupliquer("On n'additionne pas deux dates.");
                    else { dec_liberer(&r.nombre); r = valeur_nombre(dec_depuis_long(va.jours - vb.jours)); }
                } else {
                    const Valeur *d = va.type == V_DATE ? &va : &vb, *x = va.type == V_DATE ? &vb : &va;
                    if (x->type != V_NOMBRE)
                        probleme = grym_echec(ABSENCE(x->type), "%s impossible entre une date et %s.", instruction_nom(code),
                                                 nom_type(x->type));
                    else if (code == I_SOUSTRACTION && vb.type == V_DATE)
                        probleme = grym_dupliquer("On ne soustrait pas une date d'un nombre.");
                    else if (!dec_en_jours(&x->nombre, &j))
                        probleme = grym_dupliquer("Une date se décale d'un nombre entier de jours.");
                    else {
                        long n = code == I_ADDITION ? d->jours + j : d->jours - j;
                        if (n < DATE_MIN || n > DATE_MAX)
                            probleme = grym_dupliquer("Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
                        else { valeur_liberer(&r); r = valeur_date(n); }
                    }
                }
                valeur_liberer(&va);
                valeur_liberer(&vb);
                if (probleme) {
                    valeur_liberer(&r);
                    ok = echouer(diag, b, debut, probleme);
                    break;
                }
                empiler(&pile, r);
                break;
            }
            if (va.type != V_NOMBRE || vb.type != V_NOMBRE) {
                valeur_liberer(&va);
                valeur_liberer(&vb);
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(va.type != V_NOMBRE ? va.type : vb.type),
                    "%s impossible : un des opérandes est %s.", instruction_nom(code),
                    nom_type(va.type != V_NOMBRE ? va.type : vb.type)));
                break;
            }
            Decimal r;
            StatutDecimal st =
                code == I_ADDITION       ? dec_addition(&va.nombre, &vb.nombre, &r) :
                code == I_SOUSTRACTION   ? dec_soustraction(&va.nombre, &vb.nombre, &r) :
                code == I_MULTIPLICATION ? dec_multiplication(&va.nombre, &vb.nombre, &r) :
                code == I_DIVISION       ? dec_division(&va.nombre, &vb.nombre, &r) :
                                           dec_puissance(&va.nombre, &vb.nombre, &r);
            valeur_liberer(&va);
            valeur_liberer(&vb);
            if (st != DEC_OK) {
                dec_liberer(&r);
                ok = echouer(diag, b, debut, message_statut(st));
                break;
            }
            empiler(&pile, valeur_nombre(r));
            break;
        }
        case I_ESSAYER: {
            /* « Essayer : » : point de reprise (grammaire, § 18 ; docs/vm.md, § 6) */
            if (m->nb_essais == m->cap_essais) {
                m->cap_essais = m->cap_essais ? m->cap_essais * 2 : 8;
                Essai *t = grym_allouer(m->cap_essais * sizeof *t);
                if (m->nb_essais) memcpy(t, m->essais, m->nb_essais * sizeof *t);
                free(m->essais);
                m->essais = t;
            }
            Essai *e = &m->essais[m->nb_essais];
            e->cadre = nb_cadres - 1;
            e->pile = pile.n;
            e->journal = m->nb_journal;
            e->a_ecrire = m->nb_a_ecrire;
            e->cible = cible;
            e->ecran = m->ecran ? m->ecran->numero : 0;
            e->rendus = m->nb_rendus;   /* 3.158 */
            e->texte_rendu = m->texte_rendu;
            e->ecrans = m->ecrans_ouverts;   /* 3.163 */
            photographier(e, cadre);
            char *probleme = NULL;
            if (m->base && !base_point(m->base, m->nb_essais + 1, &probleme)) {
                oublier_photo(e);
                ok = echouer(diag, b, debut, probleme);
                fatal = 1;
                break;
            }
            m->nb_essais++;
            m->epoque++;   /* une case déjà écrite repasse au journal : l'échec saura la rendre */
            break;
        }
        case I_FIN_ESSAI: {
            /* fin du bloc « Essayer » sans échec : ce qu'il a fait est gardé */
            if (!m->nb_essais || m->essais[m->nb_essais - 1].cadre != nb_cadres - 1) {
                ok = echouer(diag, b, debut, grym_dupliquer("FIN_ESSAI sans essai ouvert."));
                fatal = 1;
                break;
            }
            Essai *e = &m->essais[--m->nb_essais];
            oublier_photo(e);
            char *probleme = NULL;
            if (m->base && !base_lacher(m->base, m->nb_essais + 1, &probleme)) {
                ok = echouer(diag, b, debut, probleme);
                fatal = 1;
            }
            break;
        }
        case I_EFFACER:   /* « Effacer l'écran. » (§ 4.3) : hors d'un terminal, rien n'est écrit */
            m->iface.effacer(m->iface.contexte, sortie);   /* hors d'un terminal, la console n'écrit rien */
            break;
        case I_STYLE:   /* « Les nombres s'affichent à la française. » (§ 4.1) */
            m->style = (int)op;
            break;
        case I_COLLER:
        case I_ELIDER: {
            /* « a suivi de b » : les deux textes collés ; « de x » : « de x » ou « d'x » (§ 4.4) */
            Valeur vb = depiler(&pile), va = code == I_COLLER ? depiler(&pile) : vi_texte("");
            if (va.type == V_ABSENT || vb.type == V_ABSENT) {
                char *probleme = message_absent(va.type == V_ABSENT ? &va : &vb);
                valeur_liberer(&va);
                valeur_liberer(&vb);
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            char *ta = texte_valeur(m, &va), *tb = texte_valeur(m, &vb), *r;
            if (code == I_COLLER) {
                r = grym_formater("%s%s", ta, tb);
            } else {
                /* voyelle, accentuée ou non, œ, æ, y : jamais le h (muet ou aspiré, l'orthographe ne le dit pas) */
                static const char *const V[] = { "a", "e", "i", "o", "u", "y", "A", "E", "I", "O", "U", "Y",
                    "à", "â", "ä", "é", "è", "ê", "ë", "î", "ï", "ô", "ö", "ù", "û", "ü", "ÿ", "œ", "æ",
                    "À", "Â", "Ä", "É", "È", "Ê", "Ë", "Î", "Ï", "Ô", "Ö", "Ù", "Û", "Ü", "Œ", "Æ" };
                int voy = 0;
                for (size_t k = 0; k < sizeof V / sizeof *V && !voy; k++) voy = strncmp(tb, V[k], strlen(V[k])) == 0;
                const char *prep = op ? (voy ? "qu'" : "que ") : (voy ? "d'" : "de ");
                r = grym_formater("%s%s", prep, tb);
            }
            free(ta);
            free(tb);
            valeur_liberer(&va);
            valeur_liberer(&vb);
            empiler(&pile, vi_texte(r));
            free(r);
            break;
        }
        case I_CADRER: {
            /* « le nom sur 20 », « le solde sur 10 à droite » (§ 4.2) */
            Valeur vl = depiler(&pile), vv = depiler(&pile);
            long largeur = 0;
            char *probleme = NULL;
            if (vl.type == V_ABSENT || vv.type == V_ABSENT)
                probleme = message_absent(vl.type == V_ABSENT ? &vl : &vv);
            else if (vl.type != V_NOMBRE || !dec_en_long_borne(&vl.nombre, 1, 1000, &largeur))
                probleme = grym_dupliquer("Largeur invalide : un nombre entier de 1 à 1000 est attendu.");
            if (probleme) {
                valeur_liberer(&vl);
                valeur_liberer(&vv);
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            int droite = op == 2 || (op == 0 && (vv.type == V_NOMBRE || vv.type == V_ANNEE));
            char *t = texte_valeur(m, &vv);
            size_t n = 0, octets = 0;
            for (const char *p = t; *p; p++) {   /* caractères, pas octets : « é » compte pour un */
                if (((unsigned char)*p & 0xC0) == 0x80) continue;
                if (n == (size_t)largeur) break;
                n++;
                octets = (size_t)(p - t) + 1;
                while (((unsigned char)p[1] & 0xC0) == 0x80) { p++; octets++; }
            }
            Chaine c = {0};
            if (droite) for (size_t k = n; k < (size_t)largeur; k++) chaine_ajouter(&c, " ");
            if ((vv.type == V_NOMBRE || vv.type == V_ANNEE) && t[octets]) {
                /* un nombre qui ne tient pas (3.45) : des croisillons, comme dans un tableur ; coupé, « 12' » passait pour
                 * un nombre. Un texte, lui, reste coupé. */
                for (long k = 0; k < largeur; k++) chaine_ajouter(&c, "#");
            } else {
                char *coupe = grym_formater("%.*s", (int)octets, t);
                chaine_ajouter(&c, coupe);
                free(coupe);
            }
            if (!droite) for (size_t k = n; k < (size_t)largeur; k++) chaine_ajouter(&c, " ");
            free(t);
            valeur_liberer(&vl);
            valeur_liberer(&vv);
            char *r = chaine_rendre(&c);
            Valeur v = vi_texte(r);
            free(r);
            empiler(&pile, v);
            break;
        }
        case I_AFFICHER:
        case I_AFFICHER_SANS_LIGNE: {
            /* Les éléments sont dans la pile, du premier au dernier. */
            size_t base = pile.n - op;
            for (size_t k = 0; k < op; k++) {
                if (k) chaine_ajouter(sortie, " ");
                const Valeur *v = &pile.v[base + k];
                char *t = texte_a_lire(m, v);
                char *illisible = NULL;
                const char *montre = v->type == V_FICHIER && m->iface.afficher_image ? format_montre(v->fichier, &illisible) : NULL;
                if (v->type == V_FICHIER && m->iface.afficher_image && (illisible || (montre && !octets_du_fichier(v->fichier, &illisible)))) {
                    chaine_ajouter(sortie, illisible);   /* une image disparue se dit, au lieu d'arrêter l'affichage */
                    free(illisible);
                } else if (montre)   /* une image, ou un son à écouter (docs/v2.md, § 10 ; § 15.7) */
                    m->iface.afficher_image(m->iface.contexte, sortie, v->fichier->octets, v->fichier->taille, montre, t);
                else
                    chaine_ajouter(sortie, t);
                free(t);
            }
            if (code == I_AFFICHER) chaine_ajouter(sortie, "\n");
            while (pile.n > base) valeur_liberer(&pile.v[--pile.n]);
            break;
        }
        case I_EGAL: case I_DIFFERENT: case I_INFERIEUR: case I_SUPERIEUR:
        case I_INFERIEUR_OU_EGAL: case I_SUPERIEUR_OU_EGAL: {
            Valeur vb = depiler(&pile), va = depiler(&pile);
            if (va.type == V_ABSENT || vb.type == V_ABSENT) {
                char *m = message_absent(va.type == V_ABSENT ? &va : &vb);
                valeur_liberer(&va);
                valeur_liberer(&vb);
                ok = echouer(diag, b, debut, m);
                break;
            }
            int egalite = code == I_EGAL || code == I_DIFFERENT;
            int resultat = 0;
            if ((va.type == V_ANNEE && vb.type == V_DATE) || (va.type == V_DATE && vb.type == V_ANNEE)) {
                valeur_liberer(&va);
                valeur_liberer(&vb);
                ok = echouer(diag, b, debut, grym_dupliquer("Une année ne se compare pas à une date : "
                                                            "compare l'année de la date, « l'année de d »."));
                break;
            }
            /* une année se compare à une année ou à un nombre, par valeur (§ 14.5) */
            if (va.type == V_ANNEE && (vb.type == V_ANNEE || vb.type == V_NOMBRE)) {
                va.type = V_NOMBRE;
                dec_liberer(&va.nombre);
                va.nombre = dec_depuis_long(va.jours);
            }
            if (vb.type == V_ANNEE && va.type == V_NOMBRE) {
                vb.type = V_NOMBRE;
                dec_liberer(&vb.nombre);
                vb.nombre = dec_depuis_long(vb.jours);
            }
            if (va.type != vb.type || (!egalite && va.type != V_NOMBRE && va.type != V_DATE && va.type != V_HEURE)) {
                ok = echouer(diag, b, debut, va.type != vb.type
                    ? grym_echec(ABSENCE_2(va.type, vb.type), "Comparaison impossible entre %s et %s.",
                                    nom_type(va.type), nom_type(vb.type))
                    : grym_echec(ABSENCE(va.type), "Seuls deux nombres ou deux dates se comparent par ordre : la valeur est %s.",
                                    nom_type(va.type)));
            } else if (va.type == V_NOMBRE || va.type == V_DATE || va.type == V_HEURE) {
                int c = va.type != V_NOMBRE ? (va.jours > vb.jours) - (va.jours < vb.jours)
                                          : dec_comparer(&va.nombre, &vb.nombre);
                resultat = code == I_EGAL ? c == 0 : code == I_DIFFERENT ? c != 0
                         : code == I_INFERIEUR ? c < 0 : code == I_SUPERIEUR ? c > 0
                         : code == I_INFERIEUR_OU_EGAL ? c <= 0 : c >= 0;
            } else {
                int egaux = va.type == V_BOOLEEN ? va.vrai == vb.vrai
                          : va.type == V_OBJET  ? va.objet == vb.objet       /* identité */
                          : va.type == V_FICHIER ? fichiers_egaux(va.fichier, vb.fichier)
                          : va.type == V_ENSEMBLE || va.type == V_TABLE ? valeurs_identiques(&va, &vb)   /* § 13.9, § 13.10 ; plantait avant la 2.89 */
                          : strcmp(va.texte ? va.texte : "", vb.texte ? vb.texte : "") == 0;
                resultat = code == I_EGAL ? egaux : !egaux;
            }
            valeur_liberer(&va);
            valeur_liberer(&vb);
            if (ok) empiler(&pile, valeur_booleen(resultat));
            break;
        }
        case I_NON: {
            Valeur *x = &pile.v[pile.n - 1];
            if (x->type != V_BOOLEEN) {
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(x->type), "Négation impossible : la valeur est %s, "
                                                           "ni vraie ni fausse.", nom_type(x->type)));
                break;
            }
            x->vrai = !x->vrai;
            break;
        }
        case I_SAUTER:
            if (cible <= debut && grym_interruption) {
                grym_interruption = 0;
                ok = echouer(diag, b, debut, grym_dupliquer("Interrompu (Ctrl+C)."));
                fatal = 1;
                break;
            }
            cadre->ip = cible;
            break;
        case I_ECHOUER:
            ok = echouer(diag, b, debut, grym_dupliquer(b->constantes[op].texte));
            break;
        case I_EXIGER_ENTIER_NATUREL: {
            Valeur *x = &pile.v[pile.n - 1];
            if (x->type != V_NOMBRE || x->nombre.negatif || !dec_est_entier(&x->nombre)) {
                char *v = x->type == V_NOMBRE ? dec_afficher(&x->nombre) : grym_dupliquer(nom_type(x->type));
                ok = echouer(diag, b, debut, grym_formater(
                    "Nombre de tours invalide : un entier positif ou nul est attendu, pas %s.", v));
                free(v);
            }
            break;
        }
        case I_SAUTER_SI_FAUX: {
            Valeur v = depiler(&pile);
            if (v.type != V_BOOLEEN) {
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(v.type),
                    "Condition ni vraie ni fausse : la valeur est %s.", nom_type(v.type)));
            } else if (!v.vrai) {
                cadre->ip = cible;
            }
            valeur_liberer(&v);
            break;
        }
        case I_LIRE_FICHIER: {
            Valeur c = depiler(&pile);
            if (c.type != V_TEXTE) {
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(c.type), "Le chemin d'un fichier est un texte, pas %s.",
                                                           nom_type(c.type)));
                valeur_liberer(&c);
                break;
            }
            char *erreur = NULL;
            Fichier *f = lire_fichier(m, c.texte, &erreur);
            valeur_liberer(&c);
            if (!f) { ok = echouer(diag, b, debut, erreur); break; }
            Valeur v = valeur_nombre(dec_zero());
            v.type = V_FICHIER;
            v.fichier = f;
            empiler(&pile, v);
            break;
        }
        case I_ENREGISTRER: case I_ENREGISTRER_ICI: {
            Valeur c = depiler(&pile), v = depiler(&pile);
            char *probleme = NULL;
            if (v.type != V_FICHIER) probleme = grym_echec(ABSENCE(v.type), "Seul un fichier s'enregistre : la valeur est %s.",
                                                              nom_type(v.type));
            else if (c.type != V_TEXTE) probleme = grym_echec(ABSENCE(c.type), "Le chemin d'un fichier est un texte, pas %s.",
                                                                  nom_type(c.type));
            else if (!*c.texte) probleme = grym_dupliquer("Chemin de fichier vide.");
            if (!probleme && code == I_ENREGISTRER_ICI) probleme = ecrire_sur_le_champ(m, c.texte, v.fichier);   /* 3.115 : la valeur reste à l'appelant */
            else if (!probleme) {
                probleme = planifier_ecriture(m, c.texte, v.fichier);
                if (!probleme) v.fichier = NULL;   /* la référence passe à l'écriture */
            }
            valeur_liberer(&c);
            valeur_liberer(&v);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_SAUVEGARDER:
        case I_SAUVEGARDER_JOUR:
        case I_SAUVEGARDER_COFFRE: {   /* « Sauvegarder la base dans « Cabinet.grymd » [avec le mot de passe m]. » (2.29, 2.30) */
            Valeur mdp = code == I_SAUVEGARDER_COFFRE ? depiler(&pile) : vi_absent(NULL);   /* une absente écrasée fuyait */
            m->irreversibles++;   /* 3.67 */
            Valeur c = depiler(&pile);
            char *probleme = NULL;
            if (code == I_SAUVEGARDER_COFFRE && (mdp.type != V_TEXTE || !mdp.texte || !*mdp.texte))
                probleme = grym_dupliquer("Le mot de passe d'une sauvegarde est un texte, et pas vide.");
            if (c.type != V_TEXTE) probleme = grym_echec(ABSENCE(c.type), "Le chemin d'un fichier est un texte, pas %s.", nom_type(c.type));
            else if (!*c.texte) probleme = grym_dupliquer("Chemin de fichier vide.");
            else if (!m->base) probleme = grym_dupliquer("Ce programme n'a pas de base : il ne conserve aucune entité.");
            char *prefixe = NULL, aujourdhui_t[11] = "";
            if (!probleme && code == I_SAUVEGARDER_JOUR) {   /* « , une par jour passé » (2.53) : le chemin reçoit la date et l'heure */
                const time_t t = time(NULL);
                const struct tm l = *localtime(&t);
                strftime(aujourdhui_t, sizeof aujourdhui_t, "%Y-%m-%d", &l);
                prefixe = grym_dupliquer(c.texte);
                char *horodate = grym_formater("%s-%s-%02d%02d%s", c.texte, aujourdhui_t, l.tm_hour, l.tm_min,
                                               code == I_SAUVEGARDER_COFFRE || base_est_chiffree(m->base) ? ".coffre" : ".grymd");
                free(c.texte);
                c.texte = horodate;
            }
            Fichier *f = NULL;
            char *libre = NULL;
            if (!probleme) {
                /* jamais par-dessus un fichier, ni deux fois le même chemin : « copie (2).grymd », « copie (3).grymd »… */
                const char *point = strrchr(c.texte, '.'), *barre = strrchr(c.texte, '/');
                const size_t radical = point && (!barre || point > barre) ? (size_t)(point - c.texte) : strlen(c.texte);
                for (int rang = 1; !libre && rang < 1000; rang++) {
                    char *essai = rang == 1 ? grym_dupliquer(c.texte)
                                            : grym_formater("%.*s (%d)%s", (int)radical, c.texte, rang, c.texte + radical);
                    char *chemin = chemin_ecriture(m, essai);
                    FILE *existe = grym_fopen(chemin, "rb");
                    int pris = existe != NULL;
                    if (existe) fclose(existe);
                    for (size_t k = 0; k < m->nb_a_ecrire && !pris; k++) pris = strcmp(m->a_ecrire[k].chemin, chemin) == 0;
                    free(chemin);
                    if (pris) free(essai);
                    else libre = essai;
                }
                if (!libre) probleme = grym_formater("« %s » : plus de mille sauvegardes de ce nom.", c.texte);
                else {
                    /* le dossier se crée et s'essaie dès maintenant : une sauvegarde impossible (un dossier synchronisé
                     * absent, un disque plein) se dit ici, où un « Essayer » la rattrape, pas à la fin de l'exécution */
                    char *chemin = chemin_ecriture(m, libre), *essai = grym_formater("%s.essai", chemin);
                    grym_creer_dossiers(chemin);
                    FILE *t = grym_fopen(essai, "wb");
                    if (t) { fclose(t); grym_supprimer(essai); }
                    else probleme = grym_formater("Sauvegarde impossible dans « %s » : le dossier ne s'écrit pas.", libre);
                    free(essai);
                    free(chemin);
                }
            }
            if (!probleme) {
                f = grym_allouer(sizeof *f);
                f->references = 1;
                f->format = NULL;
                f->base = NULL;
                f->cle = 0;
                f->octets = NULL;
                f->taille = 0;
                if (base_est_chiffree(m->base)) {   /* 2.37 : le coffre de format 2, avec les clés de la base */
                    if (code == I_SAUVEGARDER_COFFRE)
                        probleme = grym_dupliquer("La base est chiffrée : sa sauvegarde l'est d'office, avec ses clés. "
                                                  "Écris « Sauvegarder la base dans … » sans mot de passe.");
                    else f->octets = base_coffre(m->base, &f->taille, &probleme);
                } else f->octets = base_copie(m->base, &f->taille, &probleme);
                if (!probleme && code == I_SAUVEGARDER_COFFRE) {   /* le coffre : rien ne s'ouvre sans le mot de passe */
                    size_t n = 0;
                    unsigned char *ferme = coffre_fermer(f->octets, f->taille, mdp.texte, &n, &probleme);
                    memset(f->octets, 0, f->taille);
                    free(f->octets);
                    f->octets = ferme;
                    f->taille = ferme ? n : 0;
                }
                const char *barre = strrchr(libre, '/');
                f->nom = grym_dupliquer(barre ? barre + 1 : libre);
                if (!probleme) probleme = planifier_ecriture(m, libre, f);
                if (probleme) { free(f->octets); free(f->nom); free(f); }
            }
            if (!probleme && prefixe) {   /* les jours passés : une copie chacun, la plus récente */
                char *chemin = chemin_ecriture(m, prefixe);
                char *barre = strrchr(chemin, '/');
                const char *base_nom = barre ? barre + 1 : chemin;
                char *dossier = barre ? grym_formater("%.*s", (int)(barre - chemin), chemin) : grym_dupliquer(".");
                garder_une_par_jour(dossier, base_nom, aujourdhui_t);
                free(dossier);
                free(chemin);
            }
            free(prefixe);
            free(libre);
            valeur_liberer(&c);
            valeur_liberer(&mdp);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_RESTAURER: {   /* « Restaurer la base depuis f [avec le mot de passe m]. » (2.30) ; « Vérifier la sauvegarde f » (2.85) */
            const int verifier = (op & 2) != 0;
            op &= 1;
            if (!verifier) m->irreversibles++;   /* 3.67 : une base restaurée ne se « défait » pas geste par geste */
            Valeur mdp = op ? depiler(&pile) : vi_absent(NULL);   /* une absente écrasée fuyait */
            Valeur src = depiler(&pile);
            char *probleme = NULL;
            const unsigned char *o = NULL;
            size_t n = 0;
            Fichier *lu = NULL;
            if (!m->base && !verifier) probleme = grym_dupliquer("Ce programme n'a pas de base : rien à restaurer.");
            else if (src.type == V_TEXTE) {
                lu = lire_fichier(m, src.texte ? src.texte : "", &probleme);
                if (lu) o = octets_du_fichier(lu, &probleme), n = lu->taille;
            } else if (src.type == V_FICHIER && src.fichier) {
                o = octets_du_fichier(src.fichier, &probleme);
                n = src.fichier->taille;
            } else if (src.type == V_ABSENT) probleme = grym_dupliquer(verifier ? "Aucune sauvegarde à vérifier."
                                                                               : "Choisis d'abord la sauvegarde à restaurer.");
            else probleme = grym_echec(ABSENCE(src.type), verifier ? "On vérifie une sauvegarde par son chemin ou son fichier, pas %s."
                                                   : "On restaure depuis un chemin ou un fichier, pas %s.", nom_type(src.type));
            unsigned char *clair = NULL;
            size_t nc = 0;
            if (!probleme && o) {
                if (coffre_est(o, n)) {
                    if (!op || mdp.type != V_TEXTE) probleme = grym_dupliquer("Cette sauvegarde est chiffrée : il faut son mot de passe.");
                    else clair = coffre_ouvrir(o, n, mdp.texte, &nc, &probleme);
                } else if (coffre2_est(o, n)) {   /* 2.37 : une sauvegarde d'une base chiffrée, par ses propres clés */
                    const char *secret = op && mdp.type == V_TEXTE ? mdp.texte : m->mdp_base;
                    if (!secret) probleme = grym_dupliquer("Cette sauvegarde est chiffrée : il faut son mot de passe.");
                    else clair = coffre2_ouvrir(o, n, secret, &nc, NULL, NULL, NULL, &probleme);
                } else {
                    clair = malloc(n ? n : 1);
                    if (clair) { memcpy(clair, o, n); nc = n; }
                    else probleme = grym_dupliquer("Mémoire insuffisante pour lire la sauvegarde.");
                }
            }
            if (!probleme && clair && !base_verifier_copie(clair, nc, &probleme)) { /* probleme rempli */ }
            if (verifier) {   /* 2.85 : ouverte, déchiffrée, intacte : rien d'autre à faire */
                if (clair) { memset(clair, 0, nc); free(clair); }
                if (lu) { free(lu->octets); free(lu->nom); free(lu); }
                valeur_liberer(&src);
                valeur_liberer(&mdp);
                if (probleme) ok = echouer(diag, b, debut, probleme);
                break;
            }
            if (!probleme && clair && !m->chemin_base) probleme = grym_dupliquer("Cette base vit en mémoire : rien à remplacer.");
            if (!probleme && clair && base_est_chiffree(m->base)) {
                /* 2.37 : rien en clair sur le disque ; l'attente est un coffre de format 2, celui qu'on a choisi tel quel,
                 * sinon la copie enfermée sous les clés de la base ; elle s'ouvrira avec le mot de passe de sa copie */
                size_t nf = 0;
                unsigned char *ferme = coffre2_est(o, n) ? malloc(n ? n : 1) : base_coffre_depuis(m->base, clair, nc, &nf, &probleme);
                if (ferme && coffre2_est(o, n)) { memcpy(ferme, o, n); nf = n; }
                memset(clair, 0, nc);
                free(clair);
                clair = ferme;
                nc = nf;
                if (!clair && !probleme) probleme = grym_dupliquer("Mémoire insuffisante pour la restauration.");
            }
            if (!probleme && clair) {
                /* à côté de la base, en attente : elle prend sa place à la prochaine ouverture, l'ancienne gardée */
                char *absolu = chemin_absolu(m->chemin_base);
                char *attente = grym_formater("%s.restaurer", absolu ? absolu : m->chemin_base);
                free(absolu);
                grym_supprimer(attente);   /* une restauration demandée plus tôt est remplacée */
                Fichier *f = grym_allouer(sizeof *f);
                f->references = 1;
                f->format = NULL;
                f->base = NULL;
                f->cle = 0;
                f->octets = clair;
                f->taille = nc;
                const char *barre = strrchr(attente, '/');
                f->nom = grym_dupliquer(barre ? barre + 1 : attente);
                clair = NULL;
                probleme = planifier_ecriture(m, attente, f);
                if (probleme) { free(f->octets); free(f->nom); free(f); }
                free(attente);
            }
            if (clair) { memset(clair, 0, nc); free(clair); }
            if (lu) { free(lu->octets); free(lu->nom); free(lu); }
            valeur_liberer(&src);
            valeur_liberer(&mdp);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_HISTORIQUE: {   /* « l'historique de x », « l'historique de la base » (2.85) : une ligne par changement */
            Valeur x = op ? vi_absent(NULL) : depiler(&pile);
            char *probleme = NULL;
            if (!op && x.type == V_ABSENT) { empiler(&pile, x); break; }
            if (!op && x.type != V_OBJET)
                probleme = grym_echec(ABSENCE(x.type), "« l'historique de » attend un objet, pas %s.", nom_type(x.type));
            else if (!op && !x.objet->classe->journal) {
                char *qui = article_classe(x.objet->classe);
                qui[0] = (char)(qui[0] - 32);
                probleme = grym_formater("%s n'a pas d'historique : écris « , journalisé%s, » dans la déclaration de son entité.",
                                         qui, x.objet->classe->feminin ? "e" : "");
                free(qui);
            }
            Chaine c = {0};
            chaine_ajouter(&c, "");
            if (!probleme && m->base && (op || x.objet->id)) {
                char ***l = NULL;
                size_t n = 0;
                if (base_journal(m->base, op ? NULL : x.objet->classe->nom, op ? 0 : x.objet->id, op ? 500 : 200, &l, &n, &probleme)) {
                    for (size_t q = 0; q < n; q++) {
                        char *quand = moment_journal(l[q][0]);
                        if (q) chaine_ajouter(&c, "\n");
                        chaine_ajouter(&c, quand);
                        free(quand);
                        if (l[q][6]) {   /* signé (2.87) : « 05.11.2026 09:14 (Direction) » */
                            chaine_ajouter(&c, " (");
                            chaine_ajouter(&c, l[q][6]);
                            chaine_ajouter(&c, ")");
                        }
                        if (op) {   /* toute la base : l'entité et l'objet */
                            chaine_ajouter(&c, " · ");
                            chaine_ajouter(&c, l[q][1] ? l[q][1] : "");
                            chaine_ajouter(&c, " « ");
                            chaine_ajouter(&c, l[q][2] ? l[q][2] : "");
                            chaine_ajouter(&c, " »");
                        }
                        chaine_ajouter(&c, " · ");
                        const char *ch = l[q][3];
                        const int ajout = ch && ch[0] == '+', retrait = ch && !strncmp(ch, "−", strlen("−"));
                        if (ajout || retrait) {   /* « gagner », « perdre » : un élément de plus ou de moins */
                            chaine_ajouter(&c, ch + (ajout ? 1 : strlen("−")));
                            chaine_ajouter(&c, ajout ? " : + " : " : − ");
                            valeur_historique(&c, l[q][5]);
                        } else if (ch) {
                            chaine_ajouter(&c, ch);
                            chaine_ajouter(&c, " : ");
                            valeur_historique(&c, l[q][4]);
                            chaine_ajouter(&c, " → ");
                            valeur_historique(&c, l[q][5]);
                        } else chaine_ajouter(&c, l[q][5] ? l[q][5] : "");
                        for (int k = 0; k < 7; k++) free(l[q][k]);
                        free(l[q]);
                    }
                    free(l);
                }
            }
            valeur_liberer(&x);
            if (probleme) { free(chaine_rendre(&c)); ok = echouer(diag, b, debut, probleme); break; }
            empiler(&pile, vi_texte_pris(chaine_rendre(&c)));
            break;
        }
        case I_DERNIERE_SAUVEGARDE: {   /* « la dernière sauvegarde de « Sauvegardes/Praxis » » (2.85) */
            Valeur p = depiler(&pile);
            if (p.type != V_TEXTE || !p.texte || !*p.texte) {
                valeur_liberer(&p);
                ok = echouer(diag, b, debut, grym_dupliquer("« la dernière sauvegarde de » attend le chemin d'une sauvegarde "
                                                            "« une par jour passé », un texte (« Sauvegardes/Praxis »)."));
                break;
            }
            char *chemin = chemin_ecriture(m, p.texte);
            char *barre = strrchr(chemin, '/');
            const char *prefixe = barre ? barre + 1 : chemin;
            char *dossier = barre ? grym_formater("%.*s", (int)(barre - chemin), chemin) : grym_dupliquer(".");
            char *meilleur = NULL, meilleure_date[11] = "";
            long meilleure_cle = -1;
            DIR *d = opendir(dossier);
            for (struct dirent *e; d && (e = readdir(d)) != NULL;) {
                char date[11];
                long cle;
                if (!copie_du_jour(e->d_name, prefixe, date, &cle)) continue;
                const int c = strcmp(date, meilleure_date);
                if (meilleur && (c < 0 || (c == 0 && cle <= meilleure_cle))) continue;
                free(meilleur);
                meilleur = grym_dupliquer(e->d_name);
                memcpy(meilleure_date, date, 11);
                meilleure_cle = cle;
            }
            if (d) closedir(d);
            Valeur v = meilleur ? vi_texte_pris(grym_formater("%s/%s", dossier, meilleur)) : vi_absent(NULL);
            free(meilleur);
            free(dossier);
            free(chemin);
            valeur_liberer(&p);
            empiler(&pile, v);
            break;
        }
        case I_CHANGER_MDP_BASE: {   /* « Changer le mot de passe de la base pour n, l'ancien étant a. » (2.37) */
            Valeur nouveau = depiler(&pile), ancien = depiler(&pile);
            char *probleme = NULL;
            if (!m->base) probleme = grym_dupliquer("Ce programme n'a pas de base : il ne conserve aucune entité.");
            else if (!base_est_chiffree(m->base))
                probleme = grym_dupliquer("Cette base n'est pas chiffrée : écris « La base est chiffrée. » en tête du programme.");
            else if (ancien.type != V_TEXTE || !ancien.texte || !*ancien.texte)
                probleme = grym_dupliquer("Donne d'abord le mot de passe actuel.");
            else if (nouveau.type != V_TEXTE || !nouveau.texte || !*nouveau.texte)
                probleme = grym_dupliquer("Le nouveau mot de passe est un texte, et pas vide.");
            else if (base_changer_mot_de_passe(m->base, ancien.texte, nouveau.texte, &probleme))
                machine_mot_de_passe_base(m, nouveau.texte);
            valeur_liberer(&nouveau);
            valeur_liberer(&ancien);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_EXPORTER: {   /* « Exporter les membres conservés … dans « m.csv ». » (§ 15.4) */
            Valeur c = depiler(&pile), l = depiler(&pile);
            char *probleme = NULL;
            if (c.type != V_TEXTE) probleme = grym_echec(ABSENCE(c.type), "Le chemin d'un fichier est un texte, pas %s.", nom_type(c.type));
            else if (!*c.texte) probleme = grym_dupliquer("Chemin de fichier vide.");
            else if (l.type != V_LISTE) probleme = grym_dupliquer("Export invalide.");
            Fichier *f = NULL;
            if (!probleme) {
                f = grym_allouer(sizeof *f);
                f->references = 1;
                f->format = NULL;
                f->base = NULL;
                f->cle = 0;
                f->octets = NULL;
                const char *barre = strrchr(c.texte, '/');
                f->nom = grym_dupliquer(barre ? barre + 1 : c.texte);
                probleme = tableau_csv(m, b->constantes[op].texte, &l, f);
                if (!probleme) probleme = planifier_ecriture(m, c.texte, f);
                if (probleme) { free(f->octets); free(f->nom); free(f); }
            }
            valeur_liberer(&c);
            valeur_liberer(&l);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_CHERCHER: {
            /* recherche dans la base (§ 16.4) : les valeurs comparées sont au sommet de la pile */
            long np = requete_parametres(b->constantes[op].texte);
            {   /* « Pour chaque genre de l'écran », « le nombre de genres de l'écran » : « parmi les genres » d'un objet en
                 * mémoire, jamais conservé (un écran) ; sa liste est dans son champ, pas en base (§ 22.1) */
                const char *rq = b->constantes[op].texte, *cond = strrchr(rq, '\x1f');   /* champs séparés par U+001F */
                const Valeur *p1 = np == 1 ? &pile.v[pile.n - 1] : NULL;
                char champ[256] = "";
                if (cond) {   /* « (M…1[genres]) », seule condition : le champ entre crochets */
                    const char *o = cond + 1;
                    while (*o == ' ') o++;
                    const char *g = o[0] == '(' && o[1] == 'M' ? strchr(o, '[') : NULL, *d = g ? strchr(g, ']') : NULL;
                    if (g && d && d[1] == ')' && !d[2] && (size_t)(d - g - 1) < sizeof champ) {
                        memcpy(champ, g + 1, (size_t)(d - g - 1));
                        champ[d - g - 1] = 0;
                    }
                }
                if (p1 && p1->type == V_OBJET && !p1->objet->id && *champ) {
                    const char *mode = strchr(rq, '\x1f');
                    const int compte = mode && atoi(mode + 1) == 2;
                    const long q = index_champ(p1->objet->classe, champ);
                    Valeur r;
                    if (q >= 0 && p1->objet->definis[q] && p1->objet->champs[q].type == V_LISTE) r = valeur_copier(&p1->objet->champs[q]);
                    else r = vi_liste(NULL, NULL, 0);
                    if (compte) {
                        char t[32];
                        snprintf(t, sizeof t, "%lu", (unsigned long)r.liste->n);
                        valeur_liberer(&r);
                        r = valeur_nombre(dec_depuis_canonique(t));
                    }
                    Valeur x = depiler(&pile);
                    valeur_liberer(&x);
                    empiler(&pile, r);
                    break;
                }
            }
            Valeur r;
            char *erreur = NULL;
            /* sans paramètre, la pile peut être vide : aucune adresse calculée sur un pointeur nul */
            int trouve = base_chercher(m->base, m, b->constantes[op].texte, np ? &pile.v[pile.n - (size_t)np] : NULL,
                                       (size_t)np, &r, &erreur);
            for (long q = 0; q < np; q++) {
                Valeur x = depiler(&pile);
                valeur_liberer(&x);
            }
            if (!trouve) { ok = echouer(diag, b, debut, erreur); break; }
            empiler(&pile, r);
            break;
        }
        case I_TAILLE_LISTE: {
            Valeur l = depiler(&pile);
            char t[32];
            size_t nb = l.type == V_LISTE || l.type == V_ENSEMBLE ? l.liste->n : 0;
            if (l.type == V_LIGNE && l.texte) for (const char *p = l.texte; *p; p++) nb += *p == '\x1e';   /* ses lignes */
            snprintf(t, sizeof t, "%lu", (unsigned long)nb);
            valeur_liberer(&l);
            empiler(&pile, valeur_nombre(dec_depuis_canonique(t)));
            break;
        }
        case I_ELEMENT: {
            /* un parcours de la base crée une coquille par objet : il ramasse aussi, sinon une boucle qui ne fait
             * que lire garderait en mémoire tout ce qu'elle a lu jusqu'à la fin de l'exécution (docs/vm.md, § 9) */
            if (m->depuis_ramassage >= m->seuil) ramasser(m, &pile, cadres, nb_cadres);
            if (pile.v[pile.n - 2].type == V_ENSEMBLE) {   /* « Pour chaque couleur parmi les couleurs » (§ 13.9) */
                Valeur rang = depiler(&pile), l = depiler(&pile);
                long k = -1;
                if (rang.type == V_NOMBRE) dec_en_jours(&rang.nombre, &k);
                int dedans = k >= 0 && (size_t)k < l.liste->n;
                Valeur r = dedans ? valeur_copier(&l.liste->valeurs[k]) : vi_absent(NULL);
                valeur_liberer(&rang);
                valeur_liberer(&l);
                if (!dedans) { valeur_liberer(&r); ok = echouer(diag, b, debut, grym_dupliquer("Rang hors de l'ensemble.")); break; }
                empiler(&pile, r);
                break;
            }
            if (pile.v[pile.n - 2].type == V_LIGNE) {   /* la ligne r d'un tableau : ses titres, puis ses cellules (§ 15.5) */
                Valeur rang = depiler(&pile), l = depiler(&pile);
                long k = -1;
                if (rang.type == V_NOMBRE) dec_en_jours(&rang.nombre, &k);
                const char *p = l.texte ? strchr(l.texte, '\x1e') : NULL;
                for (long q = 0; p && q < k; q++) p = strchr(p + 1, '\x1e');
                const char *fin = p ? strchr(p + 1, '\x1e') : NULL;
                Valeur r = vi_texte("");
                if (p && l.texte) {
                    free(r.texte);
                    r.texte = grym_formater("%.*s%.*s", (int)(strchr(l.texte, '\x1e') - l.texte), l.texte,
                                            (int)(fin ? fin - p : (long)strlen(p)), p);
                    r.type = V_LIGNE;
                }
                valeur_liberer(&rang);
                valeur_liberer(&l);
                if (r.type != V_LIGNE) { valeur_liberer(&r); ok = echouer(diag, b, debut, grym_dupliquer("Rang hors du tableau.")); break; }
                empiler(&pile, r);
                break;
            }
            Valeur rang = depiler(&pile), l = depiler(&pile);
            long k = -1;
            if (l.type == V_LISTE && rang.type == V_NOMBRE && dec_en_jours(&rang.nombre, &k)) {}
            char *erreur = NULL;
            Objet *o = k >= 0 && l.type == V_LISTE && (size_t)k < l.liste->n
                     ? machine_objet_en_base(m, l.liste->ids[k], l.liste->classes[k], &erreur) : NULL;
            valeur_liberer(&rang);
            valeur_liberer(&l);
            if (!o) {
                ok = echouer(diag, b, debut, erreur ? erreur : grym_dupliquer("Rang hors de la liste."));
                break;
            }
            empiler(&pile, vi_objet(o));
            break;
        }
        case I_CONSERVER:
        case I_SUPPRIMER:
        case I_SUPPRIMER_DEFINITIVEMENT:
        case I_RETABLIR: {
            Valeur v = depiler(&pile);
            const char *verbe = code == I_CONSERVER ? "conserve" : code == I_RETABLIR ? "rétablit" : "supprime";
            char *probleme = NULL;
            if (v.type != V_OBJET)
                probleme = grym_echec(ABSENCE(v.type), "Seul un objet se %s : la valeur est %s.", verbe, nom_type(v.type));
            else if (!v.objet->classe->conserve)
                probleme = grym_formater("« %s » n'est pas une entité : ses objets ne se %s pas. "
                                         "Déclare « %s %s, %s, a : ».", v.objet->classe->nom,
                                         code == I_CONSERVER ? "conservent" : code == I_RETABLIR ? "rétablissent" : "suppriment",
                                         v.objet->classe->feminin ? "Une" : "Un", v.objet->classe->nom,
                                         v.objet->classe->feminin ? "conservée" : "conservé");
            else if (code == I_CONSERVER && v.objet->id) {
                char *qui = article_classe(v.objet->classe);
                qui[0] = (char)(qui[0] - 32);
                probleme = grym_dire(m->langue_rendu, "%s déjà conservé%s ne se conserve pas deux fois.", qui,
                                     v.objet->classe->feminin ? "e" : "");
                free(qui);
            } else if (code != I_CONSERVER && !v.objet->id) {
                char *qui = article_classe(v.objet->classe);
                qui[0] = (char)(qui[0] - 32);
                probleme = grym_formater("%s qui n'est pas conservé%s ne se %s pas.", qui,
                                         v.objet->classe->feminin ? "e" : "", verbe);
                free(qui);
            } else if (code == I_CONSERVER) {
                /* un secret donné avant « Conserver » : la même règle qu'à l'écriture du champ (§ 22.17) */
                for (size_t q = 0; q < v.objet->classe->nb_champs && !probleme && !module->base_chiffree; q++)
                    if (type_secret(v.objet->classe->types[q]) && v.objet->definis[q] && v.objet->champs[q].type == V_TEXTE)
                        probleme = grym_formater("« %s » est un secret : il se range dans une base chiffrée. Écris « La base "
                                                 "est chiffrée. » dans le programme.", v.objet->classe->champs[q]);
                long id = 0;
                if (!probleme && base_conserver(m->base, v.objet, &id, &probleme)) {
                    ecrire_id(m, v.objet, id);
                    journaliser(m, v.objet, NULL, NULL, "créé", &probleme);   /* 2.85 */
                }
            } else if (code == I_RETABLIR) {
                if (charger(m, v.objet, &probleme)
                    && base_retablir(m->base, v.objet, m->classes, m->nb_classes, &probleme))
                    journaliser(m, v.objet, NULL, NULL, "rétabli", &probleme);
            } else if (charger(m, v.objet, &probleme)) {   /* l'objet reste en mémoire, avec ses valeurs */
                if (v.objet->vus && objet_change_depuis_les_vues(m, v.objet)) {   /* 3.19 : l'autre l'a modifié pendant la question */
                    m->sorte_fixee = "conflit";
                    char *qui = article_classe(v.objet->classe);
                    qui[0] = (char)(qui[0] - 32);
                    probleme = grym_formater("%s a changé dans la base depuis sa lecture : un autre programme ou une autre session "
                                             "l'a modifié%s entre-temps. Relis-%s avant de %s supprimer.", qui,
                                             v.objet->classe->feminin ? "e" : "", v.objet->classe->feminin ? "la" : "le",
                                             v.objet->classe->feminin ? "la" : "le");
                    free(qui);
                }
                /* simple : mis de côté ; définitive : effacé, et ceux qui disparaissent avec lui (§ 16.12) */
                if (!probleme)
                    journaliser(m, v.objet, NULL, NULL, code == I_SUPPRIMER_DEFINITIVEMENT ? "effacé" : "supprimé", &probleme);
                if (!probleme)
                    base_supprimer(m->base, m, v.objet, m->classes, m->nb_classes, code == I_SUPPRIMER_DEFINITIVEMENT,
                                   &probleme);
            }
            valeur_liberer(&v);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_DEMANDER: {
            /* « la réponse en nombre à « Âge ? » » (grammaire, § 17) : un formulaire d'un seul champ */
            if (m->en_echeance) { ok = echouer(diag, b, debut, grym_dupliquer("Personne n'est devant l'écran : une échéance ne pose pas de question.")); break; }   /* 3.52 */
            Valeur q = depiler(&pile);
            if (q.type != V_TEXTE) {
                char *m2 = grym_echec(ABSENCE(q.type), "La question se pose en texte : la valeur est %s.", nom_type(q.type));
                valeur_liberer(&q);
                ok = echouer(diag, b, debut, m2);
                break;
            }
            Champ c;
            memset(&c, 0, sizeof c);
            c.libelle = q.texte;
            c.question = 1;
            c.type = b->noms[op];
            Demande d = { { m, 0, NULL }, &c, b->noms[op], vi_absent("réponse") };
            RendusSuspendus suspendus;   /* 3.163, revue finale : la question, dans la langue de session ; la portée reprend */
            rendus_suspendre(m, &suspendus);
            char *probleme = poser(m, sortie, cadres, &c, 1, valider_demande, &d, &d.a);
            rendus_reprendre(m, &suspendus);
            free(c.ligne);
            valeur_liberer(&q);
            if (probleme) {
                valeur_liberer(&d.r);
                if (d.a.fatal) fatal = 1;
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            empiler(&pile, d.r);
            break;
        }
        case I_SAISIR: {
            /* « un nouveau client saisi » : l'objet neuf est au sommet, il y reste (grammaire, § 19) */
            if (m->en_echeance) { ok = echouer(diag, b, debut, grym_dupliquer("Personne n'est devant l'écran : une échéance ne pose pas de question.")); break; }   /* 3.52 */
            Valeur *vo = &pile.v[pile.n - 1];
            if (vo->type != V_OBJET || !vo->objet->classe->conserve) {
                ok = echouer(diag, b, debut, grym_dupliquer("Seul un objet d'une entité se saisit."));
                break;
            }
            char *probleme = saisir(m, vo->objet, b->constantes[op].texte, sortie, cadres, &fatal, 0);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_ECRAN_OUVRIR: {
            /* « Ouvrir l'écran X. » (grammaire, § 22.3) : l'écran se montre ; la boucle compilée attend ensuite */
            if (m->en_echeance && strncmp(b->constantes[op].texte, "document ", 9) != 0) {   /* un document se fabrique (3.52) */
                ok = echouer(diag, b, debut, grym_dupliquer("Personne n'est devant l'écran : « Ouvrir » ne se fait pas dans une échéance."));
                break;
            }
            char *probleme = NULL;
            RendusSuspendus suspendus = { NULL, 0, LANGUE_FRANCAIS, 0 };   /* 3.163 : un écran, pas un document */
            if (strncmp(b->constantes[op].texte, "document ", 9) != 0) rendus_suspendre(m, &suspendus);
            EcranVM *e = ecran_lire(m, b->constantes[op].texte, &probleme);
            if (e) { e->rendus = suspendus; ecran_traduire(m, e); }   /* 3.133 : dans la langue de session, avant que l'interface ne le voie */
            else rendus_reprendre(m, &suspendus);
            oublier_filtres(m);   /* servis à la lecture de l'écran (2.48) */
            if (e) {
                /* l'objet de l'écran : ses zones vivent le temps de l'écran, jamais conservées */
                const char *fin_nom = strchr(b->constantes[op].texte, '\x1f');
                char *nc = grym_formater("écran %.*s", (int)(fin_nom ? fin_nom - b->constantes[op].texte
                                                                   : (long)strlen(b->constantes[op].texte)),
                                         b->constantes[op].texte);
                const ClasseVM *ce = classe_vm(m, nc);
                free(nc);
                if (m->depuis_ramassage >= m->seuil) ramasser(m, &pile, cadres, nb_cadres);
                e->objet = ce ? creer_objet(m, ce, m->epoque) : NULL;
                e->dessous = m->ecran;   /* par-dessus l'écran ouvert, s'il y en a un (§ 22.3) */
                e->numero = ++m->ecrans_ouverts;   /* 2.67 */
                e->cadre = nb_cadres;
                m->ecran = e;
                /* un document (2.25) : son nom commence par « document » ; l'interface ne le voit jamais */
                e->document = strncmp(b->constantes[op].texte, "document ", 9) == 0;
                if (e->document) {
                    e->doc_cellules = grym_allouer((e->n ? e->n : 1) * sizeof *e->doc_cellules);
                    e->doc_lignes = grym_allouer((e->n ? e->n : 1) * sizeof *e->doc_lignes);
                    for (size_t k = 0; k < e->n; k++) { e->doc_cellules[k] = NULL; e->doc_lignes[k] = 0; }
                } else {
                    m->fermer_ecran = 0;
                    if (m->iface.ecran_taille_titre) m->iface.ecran_taille_titre(m->iface.contexte, e->taille_titre);
                    m->iface.ecran_ouvrir(m->iface.contexte, sortie, e->titre, e->elements, e->n);
                }
            }
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_ECRAN_LISTE: {
            Valeur l = depiler(&pile);
            char *probleme = NULL;
            if (!m->ecran || op >= m->ecran->n || l.type != V_LISTE)
                probleme = grym_dupliquer("Liste d'écran invalide.");
            else
                probleme = ecran_montrer_liste(m, m->ecran, op, &l);
            valeur_liberer(&l);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_ECRAN_ETAT: {
            /* « actif si … », « visible si … » (§ 22.6) : la condition, relue à chaque tour de l'écran */
            Valeur v = depiler(&pile);
            const size_t k = op / 2;
            char *probleme = NULL;
            if (!m->ecran || k >= m->ecran->n) probleme = grym_dupliquer("État d'écran invalide.");
            else if (v.type != V_BOOLEEN)
                probleme = grym_formater("« %s si » : la condition n'est ni vraie ni fausse.", op % 2 ? "visible" : "actif");
            else {
                const unsigned char bit = op % 2 ? 2 : 1;
                if (v.vrai) m->ecran->etats[k] &= (unsigned char)~bit;
                else m->ecran->etats[k] |= bit;
            }
            valeur_liberer(&v);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_LANGUES:   /* « L'application parle … » (3.128) : « fr de », la première de départ, sauf GRYM_LANGUE parlée */
            m->langue_session = langues_lire(m, b->constantes[op].texte, m->langues, &m->nb_langues);
            rendus_fermer(m, m->nb_rendus);   /* 3.158 */
            signaler_langue(m);
            break;
        case I_PASSER_LANGUE: {   /* 3.128 : 0 « Passer l'application en allemand. » ; 1 « la langue de l'application » */
            if (op == 1) {
                empiler(&pile, vi_texte(langue_nom(m->langue_session)));
                break;
            }
            Valeur v = depiler(&pile);
            if (v.type != V_TEXTE) {
                valeur_liberer(&v);
                ok = echouer(diag, b, debut, grym_echec("langue", "« Passer l'application » attend le nom d'une langue."));
                break;
            }
            char *probleme = NULL;
            const Langue l = langue_parlee(m, v.texte, &probleme);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            else if (l == m->langue_session) signaler_langue(m);
            else basculer_langue(m, l);   /* 3.143 : rangée, et les écrans ouverts redessinés */
            valeur_liberer(&v);
            break;
        }
        case I_LANGUE_RENDU: {   /* 3.158 : « , en allemand », « , dans la langue de x » : la langue de rendu, gardée sur sa pile */
            Valeur v = depiler(&pile);
            char *probleme = NULL;
            const char *nom = NULL;
            int absente = v.type == V_ABSENT;
            if (v.type == V_TEXTE) nom = v.texte ? v.texte : "";
            else if (v.type == V_OBJET) {   /* « dans la langue du patient » : son champ « langue » */
                Objet *o = v.objet;
                const long q = index_champ(o->classe, "langue");
                if (q < 0)
                    probleme = grym_echec("langue", "« %s » n'a pas de langue : « , dans la langue de … » attend un texte ou un objet qui "
                                                    "a une langue.", o->classe->nom);
                else if (o->id && !charger(m, o, &probleme)) { /* probleme posé */ }
                else if (!o->definis[q] || o->champs[q].type == V_ABSENT) absente = 1;
                else if (o->champs[q].type == V_TEXTE) nom = o->champs[q].texte ? o->champs[q].texte : "";
                else probleme = grym_echec("langue", "« , dans la langue de … » attend le nom d'une langue, pas %s.",
                                           nom_type(o->champs[q].type));
            } else if (!absente)
                probleme = grym_echec("langue", "« , dans la langue de … » attend le nom d'une langue, pas %s.", nom_type(v.type));
            if (!probleme && absente)
                probleme = grym_echec_dire(m->langue_rendu, "langue", "La langue %s est absente.", b->constantes[op].texte);
            Langue l = LANGUE_AUCUNE;
            if (!probleme) l = langue_parlee(m, nom, &probleme);
            valeur_liberer(&v);
            if (probleme) { ok = echouer(diag, b, debut, probleme); break; }
            if (m->nb_rendus == m->cap_rendus) {
                m->cap_rendus = m->cap_rendus ? m->cap_rendus * 2 : 4;
                Langue *t = grym_allouer(m->cap_rendus * sizeof *t);
                if (m->nb_rendus) memcpy(t, m->rendus, m->nb_rendus * sizeof *t);
                free(m->rendus);
                m->rendus = t;
            }
            m->rendus[m->nb_rendus++] = m->langue_rendu;
            m->langue_rendu = l;
            break;
        }
        case I_LANGUE_FIN:   /* 3.158 : la langue de rendu d'avant */
            rendus_fermer(m, m->nb_rendus ? m->nb_rendus - 1 : 0);
            break;
        case I_TEXTE_RENDU:   /* 3.158 : 1 une conversion rendue commence, 0 elle finit, 2 un morceau rendu ; 3, 4 (3.163) */
            if (op == 2) {   /* seul un nombre change de style : le reste, texte compris, reste tel quel pour COLLER */
                Valeur *v = &pile.v[pile.n - 1];
                if (v->type == V_NOMBRE) {
                    m->texte_rendu++;
                    char *t = texte_valeur(m, v);
                    m->texte_rendu--;
                    valeur_liberer(v);
                    *v = vi_texte_pris(t);
                }
            } else if (op == 3 || op == 4) {   /* 3.163 (ruling 19) : la conversion d'un courriel, rendue dans une portée
                                                    seulement ; rien ne s'exécute entre 3 et 4 que la conversion */
                if (m->nb_rendus && op == 3) m->texte_rendu++;
                else if (m->nb_rendus && m->texte_rendu > 0) m->texte_rendu--;
            } else if (op) m->texte_rendu++;
            else if (m->texte_rendu > 0) m->texte_rendu--;
            break;
        case I_GABARIT: {   /* 3.163 : la clé et ses n valeurs ; le gabarit traduit dans la langue de rendu, ses trous remplis */
            const size_t nb = op;
            Valeur *v = &pile.v[pile.n - nb];   /* les valeurs, dans l'ordre ; la clé juste dessous */
            char *probleme = NULL;
            for (size_t k = 0; k < nb && !probleme; k++)   /* une valeur absente échoue, comme dans « suivi de » */
                if (v[k].type == V_ABSENT) probleme = message_absent(&v[k]);
            if (probleme) {
                for (size_t k = 0; k <= nb; k++) { Valeur x = depiler(&pile); valeur_liberer(&x); }
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            char **textes = grym_allouer((nb ? nb : 1) * sizeof *textes);
            for (size_t k = 0; k < nb; k++) textes[k] = texte_valeur(m, &v[k]);   /* comme COLLER les écrit */
            const Valeur *cle = &v[-1];
            const char *gabarit = cle->type == V_TEXTE && cle->texte ? traduire(m, cle->texte) : "";
            char *r = message_remplir(gabarit, textes, (int)nb);   /* ce qui est inséré n'est jamais relu */
            for (size_t k = 0; k < nb; k++) free(textes[k]);
            free(textes);
            for (size_t k = 0; k <= nb; k++) { Valeur x = depiler(&pile); valeur_liberer(&x); }
            empiler(&pile, vi_texte(r));
            free(r);
            break;
        }
        case I_CATALOGUE:   /* le catalogue des traductions (3.133) : retenu, trié par clé */
            /* une machine n'en reçoit qu'un : seule la console interactive (REPL) la réutilise, et dans un même programme */
            catalogue_charger(m, b->constantes[op].texte);
            break;
        case I_TRADUIRE: {   /* 3.133 : un texte du développeur dans la langue de session ; autre chose passe tel quel */
            Valeur *v = &pile.v[pile.n - 1];
            if (v->type == V_TEXTE && v->texte) {
                const char *x = traduire(m, v->texte);
                if (x != v->texte) {
                    Valeur t = vi_texte(x);
                    valeur_liberer(v);
                    *v = t;
                }
            }
            break;
        }
        case I_SIGLES: {   /* les sigles du programme (§ 2.4), retenus pour les libellés */
            const char *t = b->constantes[op].texte;
            for (const char *p = t; *p; ) {
                const char *f = strchr(p, ' ');
                char *mot = grym_formater("%.*s", (int)(f ? f - p : (long)strlen(p)), p);
                if (*mot) sigle_retenir(mot);
                free(mot);
                p = f ? f + 1 : p + strlen(p);
            }
            break;
        }
        case I_ECRAN_EXIGER: {
            /* Les zones qu'un événement lit (§ 22.6) : toutes les obligatoires vides l'arrêtent d'un coup, chacune avec
             * son message, plutôt qu'une à une à leur lecture. */
            EcranVM *e = m->ecran;
            if (!e || !e->objet) break;
            const char *noms = b->constantes[op].texte;
            size_t *els = grym_allouer((e->n ? e->n : 1) * sizeof *els), nb = 0;
            char **msgs = grym_allouer((e->n ? e->n : 1) * sizeof *msgs);
            /* le libellé de chaque zone, tel qu'elle le montre dans la langue de session (3.148, qui lève la décision de
               3.138) : le message de la machine est dans cette langue, et le cite */
            char **libelles = grym_allouer((e->n ? e->n : 1) * sizeof *libelles);
            for (const char *p = noms; *p && nb < e->n;) {
                const char *f = strchr(p, '\x1e');
                char *nom = grym_formater("%.*s", (int)(f ? f - p : (long)strlen(p)), p);
                const long q = index_champ(e->objet->classe, nom);
                if (q >= 0 && !(e->objet->classe->uniques[q] & 2) && !(e->objet->classe->uniques[q] & 8) && !e->objet->definis[q])
                    for (size_t k = 0; k < e->n; k++)
                        if (e->elements[k].sorte == ELEMENT_ZONE && e->champ[k] == q && !e->elements[k].lecture_seule) {
                            els[nb] = k;
                            libelles[nb] = capitale_affichee(m, e->objet->classe->champs[q]);
                            msgs[nb] = grym_dire(m->langue_rendu, "Remplis « %s » : cette zone est obligatoire.", libelles[nb]);
                            nb++;
                            break;
                        }
                free(nom);
                p = f ? f + 1 : p + strlen(p);
            }
            if (nb) {
                if (m->iface.ecran_erreurs_zones) m->iface.ecran_erreurs_zones(m->iface.contexte, els, (const char *const *)msgs, nb);
                char *resume;
                if (nb == 1) {
                    resume = grym_dupliquer(msgs[0]);
                    if (grym_est_traduit(msgs[0])) grym_traduit_poser(resume);   /* la copie l'est aussi (3.148) */
                }
                else {   /* « « A », « B » et « C » » : les premières jointes par une virgule, la dernière après « et » */
                    Chaine c = {0};
                    for (size_t k = 0; k + 1 < nb; k++) {
                        char *x = message_citer(m->langue_rendu, libelles[k]);
                        if (k) chaine_ajouter(&c, ", ");
                        chaine_ajouter(&c, x);
                        free(x);
                    }
                    char *tete = chaine_rendre(&c), *der = message_citer(m->langue_rendu, libelles[nb - 1]);
                    char *liste = grym_dire(m->langue_rendu, "%s et %s", tete, der);
                    resume = grym_dire(m->langue_rendu, "Remplis les zones obligatoires : %s.", liste);
                    free(tete);
                    free(der);
                    free(liste);
                }
                for (size_t k = 0; k < nb; k++) { free(msgs[k]); free(libelles[k]); }
                free(msgs);
                free(libelles);
                free(els);
                ok = echouer(diag, b, debut, resume);
                break;
            }
            free(msgs);
            free(libelles);
            free(els);
            break;
        }
        case I_ECRAN_FILTRE: {   /* 2.48 : la liste des choix d'une zone, gardée pour l'écran qui s'ouvre */
            Valeur l = depiler(&pile);
            if (l.type != V_LISTE) { valeur_liberer(&l); ok = echouer(diag, b, debut, grym_dupliquer("Filtre de zone invalide.")); break; }
            Valeur *f = grym_allouer((m->nb_filtres + 1) * sizeof *f);
            size_t *fk = grym_allouer((m->nb_filtres + 1) * sizeof *fk);
            for (size_t q = 0; q < m->nb_filtres; q++) { f[q] = m->filtres[q]; fk[q] = m->filtres_k[q]; }
            free(m->filtres);
            free(m->filtres_k);
            m->filtres = f;
            m->filtres_k = fk;
            m->filtres[m->nb_filtres] = l;
            m->filtres_k[m->nb_filtres++] = op;
            break;
        }
        case I_XML_DEBUT: {   /* 2.46 */
            if (m->xml || m->cal) xml_oublier(m);   /* un XML resté ouvert par une erreur rattrapée */
            if (b->constantes[op].texte[0] == '\x1f') {   /* 3.63 : un calendrier, son nom après la marque */
                m->cal = grym_allouer(sizeof *m->cal);
                memset(m->cal, 0, sizeof *m->cal);
                m->cal->nom = grym_dupliquer(b->constantes[op].texte + 1);
                chaine_ajouter(&m->cal->sortie, "BEGIN:VCALENDAR\r\nVERSION:2.0\r\n");
                char *produit = grym_formater("-//GrymoiR//%s//FR", m->cal->nom);
                cal_ligne_ecrire(&m->cal->sortie, "PRODID", produit, 1);
                free(produit);
                cal_ligne_ecrire(&m->cal->sortie, "CALSCALE", "GREGORIAN", 0);
                cal_ligne_ecrire(&m->cal->sortie, "X-WR-CALNAME", m->cal->nom, 1);
                break;
            }
            m->xml = grym_allouer(sizeof *m->xml);
            memset(m->xml, 0, sizeof *m->xml);
            chaine_ajouter(m->xml, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
            xml_ouvrir(m, b->constantes[op].texte);
            break;
        }
        case I_XML_ELEMENT:
            if (m->cal) {   /* « l'événement : » (3.63) */
                if (m->cal->ouvert) { xml_oublier(m); ok = echouer(diag, b, debut, grym_dupliquer("Un événement ne contient pas d'événement.")); break; }
                m->cal->ouvert = 1;
                break;
            }
            if (!m->xml) { ok = echouer(diag, b, debut, grym_dupliquer("Un élément s'écrit dans un XML : « le XML de … »."));
                           break; }
            xml_ouvrir(m, b->constantes[op].texte);
            break;
        case I_XML_ATTRIBUT: {
            Valeur v = depiler(&pile);
            char *probleme = NULL;
            if (m->cal) {   /* une ligne d'un événement (3.63) */
                probleme = cal_poser(m, b->constantes[op].texte, &v);
                valeur_liberer(&v);
                if (probleme) { xml_oublier(m); ok = echouer(diag, b, debut, probleme); }
                break;
            }
            if (!m->xml) probleme = grym_dupliquer("Un attribut s'écrit dans un XML : « le XML de … ».");
            else if (!m->xml_balise)
                probleme = grym_formater("L'attribut « %s » vient avant le contenu et les éléments de « %s ».",
                                         b->constantes[op].texte, m->xml_pile[m->xml_n - 1]);
            else if (v.type != V_ABSENT) {
                char *t = xml_texte(m, &v, &probleme);
                if (t) {
                    chaine_ajouter(m->xml, " ");
                    chaine_ajouter(m->xml, b->constantes[op].texte);
                    chaine_ajouter(m->xml, "=\"");
                    xml_echapper(m->xml, t, 1);
                    chaine_ajouter(m->xml, "\"");
                    free(t);
                }
            }
            valeur_liberer(&v);
            if (probleme) { xml_oublier(m); ok = echouer(diag, b, debut, probleme); }
            break;
        }
        case I_XML_CONTENU: {
            Valeur v = depiler(&pile);
            char *probleme = NULL;
            if (!m->xml) probleme = grym_dupliquer("Un contenu s'écrit dans un XML : « le XML de … ».");
            else if (v.type != V_ABSENT) {
                char *t = xml_texte(m, &v, &probleme);
                if (t) {
                    if (m->xml_balise) { chaine_ajouter(m->xml, ">"); m->xml_balise = 0; }
                    if (!m->xml_enfants[m->xml_n - 1]) m->xml_enfants[m->xml_n - 1] = 1;
                    xml_echapper(m->xml, t, 0);
                    free(t);
                }
            }
            valeur_liberer(&v);
            if (probleme) { xml_oublier(m); ok = echouer(diag, b, debut, probleme); }
            break;
        }
        case I_XML_FERMER:
            if (m->cal) {   /* l'événement se ferme : vérifié, écrit (3.63) */
                char estampille[CAL_MOMENT] = "";
                char *probleme = !m->cal->ouvert ? grym_dupliquer("Événement fermé sans être ouvert.")
                                 : !cal_utc(aujourdhui, maintenant, estampille, NULL) ? grym_dupliquer("L'heure de l'ordinateur ne se convertit pas en temps universel.")
                                 : cal_fermer(m, estampille);
                if (probleme) { xml_oublier(m); ok = echouer(diag, b, debut, probleme); }
                break;
            }
            if (!m->xml || m->xml_n < 2) { ok = echouer(diag, b, debut, grym_dupliquer("Élément XML fermé sans être ouvert.")); break; }
            xml_fermer(m);
            break;
        case I_XML_FIN: {
            if (m->cal) {   /* le fichier « nom.ics » (3.63) */
                if (m->cal->ouvert) { xml_oublier(m); ok = echouer(diag, b, debut, grym_dupliquer("Calendrier mal fermé.")); break; }
                chaine_ajouter(&m->cal->sortie, "END:VCALENDAR\r\n");
                char *nom = grym_formater("%s.ics", m->cal->nom);
                Valeur f = vi_fichier(m->cal->sortie.d, m->cal->sortie.n, nom);
                free(nom);
                cal_oublier(m);
                empiler(&pile, f);
                break;
            }
            if (!m->xml || m->xml_n != 1) { xml_oublier(m); ok = echouer(diag, b, debut, grym_dupliquer("XML mal fermé.")); break; }
            const char *racine = m->xml_pile[0];
            char *nom = grym_formater("%s.xml", strchr(racine, ':') ? strchr(racine, ':') + 1 : racine);
            xml_fermer(m);
            chaine_ajouter(m->xml, "\n");
            char *texte = chaine_rendre(m->xml);
            free(m->xml);
            m->xml = NULL;
            free(m->xml_pile);
            free(m->xml_enfants);
            m->xml_pile = NULL;
            m->xml_enfants = NULL;
            Valeur f = vi_fichier(texte, strlen(texte), nom);
            free(texte);
            free(nom);
            empiler(&pile, f);
            break;
        }
        case I_ENVOI_DEBUT:
            m->envoi_ouvert++;
            break;
        case I_ENVOI: {   /* « l'envoi à … avec : … et de : / du tableau : », « la lecture de … avec : » (2.42, 2.43) */
            const int lecture = (int)(op & 1), corps_t = (int)((op >> 1) & 3);
            if (!lecture) m->irreversibles++;   /* 3.67 : un envoi ne se défait pas ; une lecture ne change rien */
            const size_t nq = (op >> 3) & 63, nb = op >> 9;
            const size_t nc = corps_t == 1 ? 2 * nb : corps_t == 2 ? nb : 0;
            Valeur *qv = grym_allouer((nq ? 2 * nq : 1) * sizeof *qv);
            Valeur *cv = grym_allouer((nc ? nc : 1) * sizeof *cv);
            for (size_t q = nc; q-- > 0;) cv[q] = depiler(&pile);
            for (size_t q = 2 * nq; q-- > 0;) qv[q] = depiler(&pile);
            Valeur u = depiler(&pile);
            if (m->envoi_ouvert > 0) m->envoi_ouvert--;
            char *probleme = NULL;
            Chaine corps = {0}, adresse = {0}, entetes = {0};
            if (u.type != V_TEXTE) probleme = grym_dupliquer("L'adresse d'un envoi est un texte : « https://… ».");
            else if (!adresse_envoyable(u.texte))
                probleme = grym_formater("Un envoi passe par https:// : « %s » enverrait en clair.", u.texte);
            if (!probleme) {
                chaine_ajouter(&adresse, u.texte);
                int premiere = !strchr(u.texte, '?');
                for (size_t q = 0; q < nq && !probleme; q++) {   /* les valeurs de l'adresse, encodées */
                    const Valeur *cle = &qv[2 * q], *v = &qv[2 * q + 1];
                    if (v->type == V_ABSENT) continue;
                    if (v->type != V_TEXTE && v->type != V_NOMBRE && v->type != V_BOOLEEN && v->type != V_DATE) {
                        probleme = grym_dupliquer("Une adresse porte des textes, des nombres, des dates, vrai ou faux.");
                        break;
                    }
                    if (cle->texte[0] == '\x01') {   /* « l'en-tête « … » : … » (2.60) : une ligne d'en-tête, pas l'adresse */
                        char *t = v->type == V_TEXTE ? grym_dupliquer(v->texte) : v->type == V_NOMBRE ? dec_canonique(&v->nombre)
                                : grym_dupliquer(v->type == V_BOOLEEN ? (v->vrai ? "true" : "false") : "");
                        if (strchr(t, '\n') || strchr(t, '\r') || strchr(cle->texte + 1, ':'))
                            probleme = grym_formater("L'en-tête « %s » ne porte ni retour à la ligne ni « : » dans son nom.", cle->texte + 1);
                        chaine_ajouter(&entetes, cle->texte + 1);
                        chaine_ajouter(&entetes, ": ");
                        chaine_ajouter(&entetes, t);
                        chaine_ajouter(&entetes, "\n");
                        free(t);
                        continue;
                    }
                    chaine_ajouter(&adresse, premiere ? "?" : "&");
                    premiere = 0;
                    pourcent_encoder(&adresse, cle->texte);
                    chaine_ajouter(&adresse, "=");
                    char *t;
                    if (v->type == V_BOOLEEN) t = grym_dupliquer(v->vrai ? "true" : "false");
                    else if (v->type == V_NOMBRE) t = dec_canonique(&v->nombre);
                    else if (v->type == V_DATE) {
                        int an, mo, jo;
                        date_civile(v->jours, &an, &mo, &jo);
                        t = grym_formater("%04d-%02d-%02d", an, mo, jo);
                    } else t = grym_dupliquer(v->texte);
                    pourcent_encoder(&adresse, t);
                    free(t);
                }
                if (corps_t == 1) {   /* un objet JSON */
                    chaine_ajouter(&corps, "{");
                    for (size_t q = 0; q < nb && !probleme; q++) {
                        if (q) chaine_ajouter(&corps, ",");
                        json_ecrire_texte(&corps, cv[2 * q].texte);
                        chaine_ajouter(&corps, ":");
                        probleme = valeur_en_json(m, &cv[2 * q + 1], &corps);
                    }
                    chaine_ajouter(&corps, "}");
                } else if (corps_t == 2) {   /* une liste JSON */
                    chaine_ajouter(&corps, "[");
                    for (size_t q = 0; q < nb && !probleme; q++) {
                        if (q) chaine_ajouter(&corps, ",");
                        probleme = valeur_en_json(m, &cv[q], &corps);
                    }
                    chaine_ajouter(&corps, "]");
                }
            }
            for (size_t q = 0; q < 2 * nq; q++) valeur_liberer(&qv[q]);
            for (size_t q = 0; q < nc; q++) valeur_liberer(&cv[q]);
            free(qv);
            free(cv);
            valeur_liberer(&u);
            char *url = chaine_rendre(&adresse), *json = chaine_rendre(&corps), *lignes_entetes = chaine_rendre(&entetes);
            if (!probleme && !m->iface.envoyer)
                probleme = grym_dupliquer("Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée.");
            if (!probleme) probleme = valider_jusqu_ici(m, sortie);   /* l'envoi valide ce qui précède, comme « Ouvrir » */
            long statut = 0;
            char *reponse = NULL;
            if (!probleme && !m->iface.envoyer(m->iface.contexte, lecture, url, lecture ? NULL : (json ? json : ""),
                                               lignes_entetes ? lignes_entetes : "", &statut, &reponse, &probleme) && !probleme)
                probleme = grym_dupliquer("Le service n'a pas répondu.");
            if (!probleme && statut >= 400)
                probleme = grym_formater("Le service a répondu %ld : %.200s", statut, reponse ? reponse : "");
            free(url);
            free(json);
            free(lignes_entetes);
            if (probleme) { free(reponse); ok = echouer(diag, b, debut, probleme); break; }
            empiler(&pile, vi_texte_pris(reponse ? reponse : grym_dupliquer("")));
            break;
        }
        case I_JSON_LISTE: {   /* « Pour chaque rendez-vous du champ « collection » de r », son nombre (2.60) ; un XML (2.84) */
            Valeur r = depiler(&pile);
            const char *chemin = b->constantes[op].texte;
            int xml = 0;
            char *probleme = NULL;
            Json *j = document_lu(&r, chemin, &xml, &probleme);
            valeur_liberer(&r);
            if (!j) { ok = echouer(diag, b, debut, probleme); break; }
            const Json *x = *chemin ? json_suivre(j, chemin, xml) : j;
            if (!x || (x->type != JSON_TABLEAU && !xml)) {
                json_liberer(j);
                ok = echouer(diag, b, debut, grym_formater(xml == 2 ? "Aucun élément « %s » dans ce calendrier." : xml ? "Aucun élément « %s » dans ce XML."
                                                              : "Le champ « %s » n'est pas une liste.", chemin));
                break;
            }
            Valeur e = liste_vide();
            Liste *l = e.liste;
            size_t combien = x->type == JSON_TABLEAU ? x->nb : 1;   /* d'un XML, un élément seul est une liste d'un */
            for (size_t q = 0; q < combien; q++) {   /* tels quels, doublons compris : une liste garde chacun de ses éléments */
                Valeur v = valeur_lue(x->type == JSON_TABLEAU ? x->elements[q] : x, xml);
                if (l->n == l->cap) {
                    l->cap = l->cap ? l->cap * 2 : 4;
                    Valeur *t = grym_allouer(l->cap * sizeof *t);
                    if (l->n) memcpy(t, l->valeurs, l->n * sizeof *t);
                    free(l->valeurs);
                    l->valeurs = t;
                }
                l->valeurs[l->n++] = v;
            }
            json_liberer(j);
            empiler(&pile, e);
            break;
        }
        case I_CHAMP_JSON: {   /* « le champ « a.b » de r » (2.42) ; d'un fichier, d'un XML (2.84) */
            Valeur r = depiler(&pile);
            const char *chemin = b->constantes[op].texte;
            if (r.type == V_ABSENT) { empiler(&pile, r); break; }
            int xml = 0;
            char *probleme = NULL;
            Json *j = document_lu(&r, chemin, &xml, &probleme);
            valeur_liberer(&r);
            if (!j) { ok = echouer(diag, b, debut, probleme); break; }
            Valeur v = valeur_lue(json_suivre(j, chemin, xml), xml);
            json_liberer(j);
            empiler(&pile, v);
            break;
        }
        case I_CODE_QR: {   /* « le code QR suisse de t » (2.27) : le texte, écrit comme Afficher, en image PNG */
            Valeur v = depiler(&pile);
            char *probleme = NULL;
            if (v.type == V_ABSENT) probleme = grym_echec("absence", "Un code QR se fait d'un texte : celui-ci est absent.");
            unsigned char *png = NULL;
            size_t taille = 0;
            if (!probleme) {
                char *t = texte_valeur(m, &v);
                png = qr_png(t, (int)op, &taille, &probleme);
                free(t);
            }
            valeur_liberer(&v);
            if (probleme) { ok = echouer(diag, b, debut, probleme); break; }
            Valeur img = vi_fichier(png, taille, op ? "qr-facture.png" : "code-qr.png");
            free(png);
            empiler(&pile, img);
            break;
        }
        case I_DOCUMENT: {
            if (m->en_echeance && op) { ok = echouer(diag, b, debut, grym_dupliquer("Personne n'est devant l'écran : « Ouvrir » ne se fait pas dans une échéance.")); break; }   /* montrer : 3.52 */
            if (op == 2) {   /* « Ouvrir le justificatif du frais. » (2.26) : le fichier tel qu'il est rangé */
                Valeur v = depiler(&pile);
                char *probleme = NULL;
                if (v.type == V_ABSENT) probleme = grym_echec("fichier", "Rien à ouvrir : ce fichier est absent.");
                else if (v.type == V_TEXTE) {   /* une adresse web, dans le navigateur du système (2.41) */
                    if (strncmp(v.texte, "https://", 8) != 0 && strncmp(v.texte, "http://", 7) != 0)
                        probleme = grym_formater("« Ouvrir » montre une adresse web qui commence par https:// : « %s » n'en est pas une.",
                                                 v.texte);
                    else if (!m->iface.ouvrir_adresse)
                        probleme = grym_dupliquer("Une adresse web s'ouvre depuis l'atelier ou une application fabriquée.");
                    else m->iface.ouvrir_adresse(m->iface.contexte, v.texte);
                }
                else if (v.type != V_FICHIER) probleme = grym_dupliquer("« Ouvrir » montre un fichier ou une adresse web.");
                else if (!m->iface.montrer_document)
                    probleme = grym_dupliquer("Un fichier s'ouvre dans l'atelier ou dans une application fabriquée.");
                else {
                    const unsigned char *o = octets_du_fichier(v.fichier, &probleme);
                    if (o) m->iface.montrer_document(m->iface.contexte, o, v.fichier->taille, v.fichier->nom);
                }
                valeur_liberer(&v);
                if (probleme) ok = echouer(diag, b, debut, probleme);
                break;
            }
            /* « le document de quittance », « Ouvrir le document de quittance. » (2.25) : la page, puis le PDF */
            EcranVM *e = m->ecran;
            char *probleme = NULL;
            if (!e || !e->document) probleme = grym_dupliquer("Document invalide.");
            char *html = probleme ? NULL : document_html(e, langue_code(m->langue_rendu), libelle_affiche(m, "Document"));   /* 1.143 */
            if (!probleme && m->scenario && op == 1) {   /* 3.09 : un document ouvert, noté pour « les documents sortis » ; un
                                                           document fabriqué pour être rangé (« … devient le document »)
                                                           n'est pas sorti ; 3.173 : son titre français, quelle que soit
                                                           sa langue, comme un bouton se clique par son nom français */
                char **nd = grym_allouer((m->nb_documents + 1) * sizeof *nd);
                if (m->nb_documents) memcpy(nd, m->documents, m->nb_documents * sizeof *nd);
                free(m->documents);
                m->documents = nd;
                const char *titre = e->titre_source ? e->titre_source : e->titre;
                m->documents[m->nb_documents++] = grym_dupliquer(titre ? titre : "");
            }
            if (e && e->document) { m->ecran = e->dessous; ecran_detruire(e); }
            unsigned char *pdf = NULL;
            size_t taille = 0;
            if (!probleme && !m->iface.rendre_pdf)
                probleme = grym_dupliquer("Un document se fabrique dans l'atelier ou dans une application fabriquée.");
            if (!probleme) {
                pdf = m->iface.rendre_pdf(m->iface.contexte, html, &taille, &probleme);
                if (!pdf && !probleme) probleme = grym_dupliquer("Le PDF du document n'a pas pu être fabriqué.");
            }
            free(html);
            if (!probleme && op == 1) {
                if (m->iface.montrer_document) m->iface.montrer_document(m->iface.contexte, pdf, taille, "document.pdf");
                else probleme = grym_dupliquer("Un document se montre dans l'atelier ou dans une application fabriquée.");
                free(pdf);
            } else if (!probleme) {
                Valeur v = vi_fichier(pdf, taille, "document.pdf");
                free(pdf);
                empiler(&pile, v);
            }
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_ECRAN_TEXTE: {
            /* « le texte « Reçu de » suivi du nom du patient de la quittance » (§ 22.1, 2.24) : relu à chaque tour */
            Valeur v = depiler(&pile);
            if (m->ecran && op == 0xFFFF) {   /* le titre calculé (2.33) */
                char *t = texte_valeur(m, &v);
                valeur_liberer(&v);
                free(m->ecran->titre);
                m->ecran->titre = t;
                m->ecran->titre_calcule = 1;
                break;
            }
            if (m->ecran && (op & 0x8000) && (size_t)(op & 0x7FFF) < m->ecran->n) {   /* la grille d'un agenda (2.74) */
                char *t = texte_valeur(m, &v);
                valeur_liberer(&v);
                free(m->ecran->grilles[op & 0x7FFF]);
                m->ecran->grilles[op & 0x7FFF] = t;
                break;
            }
            if (!m->ecran || op >= m->ecran->n) {
                valeur_liberer(&v);
                ok = echouer(diag, b, debut, grym_dupliquer("Texte d'écran invalide."));
                break;
            }
            EcranVM *e = m->ecran;
            char *t = texte_valeur(m, &v);
            valeur_liberer(&v);
            if (e->elements[op].capitales == 2 && *t) {
                /* la section paiement (2.28) : des lignes de Swiss QR Code justes, ou rien (2.29) */
                char *probleme = qr_suisse_verifier(t);
                if (probleme) { free(t); ok = echouer(diag, b, debut, probleme); break; }
            }
            free(e->textes[op]);
            e->textes[op] = t;
            e->elements[op].texte = t;
            e->elements[op].source = NULL;   /* 3.133 : un texte calculé n'a pas de nom français fixe ; ses morceaux sont traduits */
            e->calcules[op] = 1;
            break;
        }
        case I_ECRAN_IMAGE: {
            /* « l'image du portrait du compositeur choisi de l'écran » (§ 22.8) : la valeur, relue à chaque tour */
            if (op % 2) { m->absent_permis = 1; break; }   /* élément × 2 + 1 : la source commence ; un objet absent la rend absente */
            m->absent_permis = 0;
            Valeur v = depiler(&pile);
            const size_t k = op / 2;
            char *probleme = NULL;
            if (!m->ecran || k >= m->ecran->n || !m->ecran->elements[k].calculee) probleme = grym_dupliquer("Image d'écran invalide.");
            else if (v.type != V_ABSENT && (v.type != V_FICHIER || !v.fichier || !v.fichier->format))
                probleme = grym_dupliquer("« l'image de » attend une image : « l'image de la photo du compositeur choisi de l'écran ».");
            else {
                EcranVM *e = m->ecran;
                valeur_liberer(&e->images[k]);
                e->images[k] = v;   /* l'écran la garde : ses octets vivent jusqu'au prochain tour */
                v = vi_absent(NULL);
                if (e->images[k].type == V_FICHIER) {   /* 3.58 : un fichier resté en base se lit ici, sinon l'image restait vide */
                    char *illisible = NULL;
                    if (!octets_du_fichier(e->images[k].fichier, &illisible))
                        probleme = illisible ? illisible : grym_dupliquer("L'image ne se lit pas.");
                    else free(illisible);
                }
                e->elements[k].octets = e->images[k].type == V_FICHIER ? e->images[k].fichier->octets : NULL;
                e->elements[k].taille = e->images[k].type == V_FICHIER ? e->images[k].fichier->taille : 0;
                e->elements[k].format = e->images[k].type == V_FICHIER ? e->images[k].fichier->format : NULL;
            }
            valeur_liberer(&v);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_ECRAN_ATTENDRE: {
            /* Attendre valide ce qui précède : chaque événement sera sa propre transaction (charte, art. 7). */
            rendus_fermer(m, 0);   /* 3.158 : chaque événement part dans la langue de session */
            char *probleme = ouvrir_attente(m, sortie, cadres);
            if (!probleme && m->ecran) {   /* 3.67 : ce que l'événement d'avant a écrit est validé ; son geste se clôt */
                clore_le_geste(m, m->ecran);
                if (m->iface.ecran_annulation)   /* -1 : cet écran ne le permet pas */
                    m->iface.ecran_annulation(m->iface.contexte, m->ecran->annulable ? m->ecran->nb_defaire > 0 : -1,
                                              m->ecran->annulable ? m->ecran->nb_refaire > 0 : -1);
            }
            if (!probleme && m->ecran && m->ecran->objet && m->iface.ecran_valeurs) {   /* les zones, telles qu'elles sont */
                EcranVM *e = m->ecran;
                char **v = grym_allouer((e->n ? e->n : 1) * sizeof *v);
                for (size_t k = 0; k < e->n; k++) {
                    v[k] = NULL;
                    if (e->elements[k].sorte != ELEMENT_ZONE || e->champ[k] < 0) continue;
                    const Objet *o = e->objet;
                    const size_t q = (size_t)e->champ[k];
                    if (!o->definis[q] || o->champs[q].type == V_ABSENT) v[k] = grym_dupliquer("");
                    else if (o->champs[q].type == V_OBJET) v[k] = nom_objet(m, o->champs[q].objet);
                    else if (o->champs[q].type == V_LISTE) {   /* des choix multiples : les clés cochées, U+001E entre elles */
                        Chaine c = {0};
                        const Liste *l = o->champs[q].liste;
                        for (size_t r = 0; r < l->n; r++) {
                            char *err = NULL;
                            Objet *x = machine_objet_en_base(m, l->ids[r], l->classes[r], &err);
                            free(err);
                            if (!x) continue;
                            char *nom = nom_objet(m, x);
                            if (c.n) chaine_ajouter(&c, "\x1e");
                            chaine_ajouter(&c, nom);
                            free(nom);
                        }
                        v[k] = chaine_rendre(&c);
                    }
                    else if (o->champs[q].type == V_BOOLEEN) v[k] = grym_dupliquer(o->champs[q].vrai ? "oui" : "non");
                    else if (o->champs[q].type == V_TEXTE)   /* 3.138 : une valeur permise, dans la langue du menu */
                        v[k] = permise_affichee(m, o->classe, q, texte_valeur(m, &o->champs[q]));
                    else v[k] = texte_valeur(m, &o->champs[q]);
                }
                m->iface.ecran_valeurs(m->iface.contexte, (const char *const *)v, e->n);
                for (size_t k = 0; k < e->n; k++) free(v[k]);
                free(v);
                /* les sons des zones (son), leurs octets, pour « ▶ Écouter » (atelier 1.32) : seulement ceux qui ont changé,
                 * un MP3 d'une heure pesant 29 Mo */
                for (size_t k = 0; m->iface.ecran_son && k < e->n; k++) {
                    if (e->elements[k].sorte != ELEMENT_ZONE || e->champ[k] < 0 || !e->types[k] || strcmp(e->types[k], "son")) continue;
                    const Objet *o = e->objet;
                    const size_t q = (size_t)e->champ[k];
                    Fichier *f = o->definis[q] && o->champs[q].type == V_FICHIER ? o->champs[q].fichier : NULL;
                    if ((const void *)f == e->sons[k] && (!f || f->taille == e->tailles_sons[k])) continue;
                    e->sons[k] = f;
                    e->tailles_sons[k] = f ? f->taille : 0;
                    if (f && !f->octets) {   /* resté en base : lu maintenant */
                        char *err = NULL;
                        base_fichier_lire(f, &err);
                        free(err);
                    }
                    if (f && f->octets) m->iface.ecran_son(m->iface.contexte, k, f->octets, f->taille, f->nom);
                    else m->iface.ecran_son(m->iface.contexte, k, NULL, 0, NULL);
                }
            }
            if (!probleme && m->ecran && m->iface.ecran_choix && m->base) {
                /* les menus des zones liées (3 novembre 2026) : un objet ajouté ou retiré par un autre écran s'y voit au
                 * retour ; seuls les menus changés partent */
                EcranVM *e = m->ecran;
                for (size_t k = 0; k < e->n; k++) {
                    if (e->elements[k].sorte != ELEMENT_ZONE || e->elements[k].objets != 1) continue;
                    const ClasseVM *lie = classe_vm(m, e->types[k]);
                    if (!lie || !lie->conserve) continue;
                    const char *cle = champ_cle(lie);
                    long kc = cle ? index_champ(lie, cle) : -1;
                    char **vals = NULL, *err = NULL;
                    size_t nv = 0;
                    if (kc < 0 || !base_valeurs(m->base, lie->nom, lie->proprietaires[kc]->nom, cle, 1000, &vals, &nv, &err)) {
                        free(err);
                        continue;
                    }
                    int pareil = nv == e->nb_choix[k];
                    for (size_t c = 0; pareil && c < nv; c++) pareil = !strcmp(vals[c], e->choix[k][c]);
                    if (pareil) {
                        for (size_t c = 0; c < nv; c++) free(vals[c]);
                        free(vals);
                        continue;
                    }
                    for (size_t c = 0; c < e->nb_choix[k]; c++) free(e->choix[k][c]);
                    free(e->choix[k]);
                    e->choix[k] = vals;
                    e->nb_choix[k] = nv;
                    e->elements[k].choix = (const char *const *)vals;
                    e->elements[k].nb_choix = nv;
                    m->iface.ecran_choix(m->iface.contexte, k, (const char *const *)vals, nv);
                }
            }
            if (!probleme && m->ecran)   /* 2.67 : « … si l'écran est modifié » : le bit 4 dit au bouton si la question se pose */
                for (size_t k = 0; k < m->ecran->n; k++) {
                    m->ecran->etats[k] &= (unsigned char)~ETAT_MODIFIE;
                    if (m->ecran->elements[k].confirmation_si_modifie && m->ecran->modifie) m->ecran->etats[k] |= ETAT_MODIFIE;
                }
            if (!probleme && m->ecran && m->iface.ecran_etats) m->iface.ecran_etats(m->iface.contexte, m->ecran->etats, m->ecran->n);
            if (!probleme && m->signal && m->ecran) {   /* « Signaler » (2.71) : ce que le geste réussi a dit */
                if (m->iface.ecran_signaler) m->iface.ecran_signaler(m->iface.contexte, sortie, m->signal);
                else { chaine_ajouter(sortie, m->signal); chaine_ajouter(sortie, "\n"); }
                free(m->signal);
                m->signal = NULL;
            }
            for (size_t k = 0; !probleme && m->ecran && m->iface.ecran_texte && k < m->ecran->n; k++)   /* 2.24 */
                if (m->ecran->calcules[k]) m->iface.ecran_texte(m->iface.contexte, k, m->ecran->textes[k]);
                else if (m->ecran->elements[k].agenda && m->ecran->grilles[k])   /* la grille d'un agenda (2.74) */
                    m->iface.ecran_texte(m->iface.contexte, k, m->ecran->grilles[k]);
            if (!probleme && m->ecran && m->ecran->titre_calcule && m->iface.ecran_texte)   /* le titre calculé (2.33) */
                m->iface.ecran_texte(m->iface.contexte, (size_t)-1, m->ecran->titre ? m->ecran->titre : "");
            for (size_t k = 0; !probleme && m->ecran && m->iface.ecran_image && k < m->ecran->n; k++)   /* § 22.8 */
                if (m->ecran->elements[k].calculee)
                    m->iface.ecran_image(m->iface.contexte, k, m->ecran->elements[k].octets, m->ecran->elements[k].taille,
                                         m->ecran->elements[k].format);
            Evenement ev = { EVENEMENT_FERMETURE, 0, 0, NULL, NULL, 0, NULL, 0 };
            Issue issue = ISSUE_REPONDU;
            const long minuterie = m->minuterie;   /* l'instruction MINUTERIE juste avant, ou 0 (3.03) */
            m->minuterie = 0;
            if (!probleme && !m->fermer_ecran && m->iface.ecran_minuterie)   /* 0 l'arrête */
                m->iface.ecran_minuterie(m->iface.contexte, minuterie * 1000);
            if (!probleme && !m->fermer_ecran)
                for (;;) {   /* un geste sur un élément inactif, caché ou en lecture seule ne compte pas (§ 22.6) */
                    issue = m->iface.ecran_attendre(m->iface.contexte, sortie, &ev);
                    if (issue != ISSUE_REPONDU || ev.sorte == EVENEMENT_FERMETURE || ev.sorte == EVENEMENT_MINUTERIE || !m->ecran
                        || ev.sorte == EVENEMENT_ANNULER || ev.sorte == EVENEMENT_REFAIRE || ev.element >= m->ecran->n)
                        break;
                    const int refuse = (m->ecran->etats[ev.element] & 3)
                                    || (ev.sorte == EVENEMENT_CHANGEMENT && m->ecran->elements[ev.element].lecture_seule);
                    if (!refuse) break;
                }
            m->fermer_ecran = 0;
            char *reprise = probleme ? NULL : fermer_attente(m);
            if (!probleme) probleme = reprise;
            if (!probleme && issue != ISSUE_REPONDU) {
                probleme = m->geste_erreur ? m->geste_erreur : grym_dupliquer("Interrompu (Ctrl+C).");   /* un geste impossible (3.08) */
                m->geste_erreur = NULL;
                fatal = 1;
            }
            /* la ligne choisie de chaque liste : « le compositeur choisi de l'écran » ; une échéance n'y touche pas (3.03) */
            for (size_t k = 0; !probleme && ev.sorte != EVENEMENT_MINUTERIE && m->ecran && m->ecran->objet && k < m->ecran->n; k++) {
                EcranVM *e = m->ecran;
                if (e->champ[k] < 0) continue;
                /* le poste d'une écoute (2.70) : écrit seulement quand c'est elle qui capte */
                if (e->elements[k].sorte == ELEMENT_ECOUTES && !(ev.sorte == EVENEMENT_CAPTURE && ev.element == k)) continue;
                if (e->elements[k].sorte != ELEMENT_LISTE && e->elements[k].sorte != ELEMENT_ECOUTES) continue;
                long r = ev.choisies && k < ev.nb_choisies ? ev.choisies[k] : -1;
                Valeur v = vi_absent(NULL);
                if (r >= 0 && e->listes[k].type == V_LISTE && (size_t)r < e->listes[k].liste->n) {
                    Objet *o = machine_objet_en_base(m, e->listes[k].liste->ids[r], e->listes[k].liste->classes[r], &probleme);
                    if (o) { valeur_liberer(&v); v = vi_objet(o); }
                }
                ecrire_champ(m, e->objet, (size_t)e->champ[k], v);
            }
            Valeur objet = vi_absent(NULL);
            long code_ev = 0;
            if (!probleme && m->ecran && (ev.sorte == EVENEMENT_ANNULER || ev.sorte == EVENEMENT_REFAIRE)) {
                /* 3.67 : le dernier geste se défait, ou se refait ; aucun événement du programme ne s'exécute, et le tour
                 * suivant relit l'écran sur la base telle qu'elle est */
                char *dit = defaire_ou_refaire(m, m->ecran, ev.sorte == EVENEMENT_REFAIRE);
                if (dit && m->iface.ecran_erreur) m->iface.ecran_erreur(m->iface.contexte, sortie, dit);
                free(dit);
                code_ev = -1;
            } else if (!probleme && m->ecran && ev.sorte == EVENEMENT_CHANGEMENT && ev.element < m->ecran->n
                       && m->ecran->elements[ev.element].sorte == ELEMENT_LANGUE) {
                /* 3.143 : le choix de langue ; la machine fait le geste seule, hors de toute transaction du programme et de
                 * la pile d'annulation, sans événement du programme ; le tour suivant relit l'écran dans la nouvelle langue.
                 * Une langue que l'application ne parle pas (une page d'hier) : rien. */
                const Langue l = ev.texte ? langue_par_nom(ev.texte) : LANGUE_AUCUNE;
                for (int k = 0; k < m->nb_langues; k++)
                    if (m->langues[k] == l) { basculer_langue(m, l); break; }
                code_ev = -1;
            } else
            if (!probleme && ev.sorte == EVENEMENT_CHANGEMENT && ev.element < m->ecran->n
                && m->ecran->elements[ev.element].sorte == ELEMENT_ZONE && m->ecran->champ[ev.element] >= 0 && m->ecran->objet) {
                /* une zone validée : sa valeur, lue selon son type ; refusée, l'écran le dit et rien ne s'exécute */
                EcranVM *e = m->ecran;
                const char *type = e->types[ev.element], *t = ev.texte ? ev.texte : "";
                const ClasseVM *lie = classe_vm(m, type);
                Valeur v;
                char *refus = NULL;
                int lu = 0;
                while (*t == ' ') t++;
                /* une unité tapée avec la valeur (« 12 CHF ») est ôtée : la zone l'affiche déjà (§ 22.6) */
                char *t_sans = e->elements[ev.element].unite ? sans_unite(t, e->elements[ev.element].unite) : NULL;
                if (t_sans) t = t_sans;
                /* 3.138 : une valeur permise choisie dans la langue de session (« bezahlt ») revient en français
                 * (« payée »), avant toute vérification, écriture ou calcul */
                char *t_fr = valeur_recue(m, e->objet->classe, (size_t)e->champ[ev.element], t);
                if (t_fr) t = t_fr;
                if (e->elements[ev.element].multiple && lie && lie->conserve) {
                    /* des choix multiples : chaque clé cochée désigne un objet ; ensemble, la valeur de la zone (§ 22.1) */
                    const char *cle = champ_cle(lie);
                    long *ids = grym_allouer(64 * sizeof *ids);
                    char **cls = grym_allouer(64 * sizeof *cls);
                    size_t n = 0, cap = 64;
                    for (const char *p = t; *p && !probleme && !refus;) {
                        const char *f = strchr(p, '\x1e');
                        if (!f) f = p + strlen(p);
                        char *une = grym_formater("%.*s", (int)(f - p), p);
                        Valeur cherche = vi_texte(une), l;
                        if (*une && cle && chercher_valeur(m, lie->nom, 0, cle, &cherche, &l, &probleme)) {
                            if (l.type == V_LISTE && l.liste->n) {
                                if (n == cap) { cap *= 2; ids = realloc(ids, cap * sizeof *ids); cls = realloc(cls, cap * sizeof *cls); }
                                ids[n] = l.liste->ids[0];
                                cls[n++] = grym_dupliquer(l.liste->classes[0]);
                            } else {
                                char *nom = grym_nom(m, cle);
                                refus = grym_dire(m->langue_rendu, "Aucun %s conservé n'a « %s » pour %s.", lie->nom, une, nom);
                                free(nom);
                            }
                            valeur_liberer(&l);
                        }
                        valeur_liberer(&cherche);
                        free(une);
                        p = *f ? f + 1 : f;
                    }
                    if (refus || probleme) { for (size_t r = 0; r < n; r++) free(cls[r]); free(ids); free(cls); }
                    else { v = vi_liste(ids, cls, n); lu = 1; }
                    if (lu) {   /* pas de contrôle de type : une liste n'est pas une valeur de champ ordinaire */
                        ecrire_champ(m, e->objet, (size_t)e->champ[ev.element], v);
                        e->modifie = 1;   /* 2.67 */
                        code_ev = (long)ev.element + 1;
                        goto zone_lue;
                    }
                }
                else if (!*t && e->elements[ev.element].facultatif) { v = vi_absent(NULL); lu = 1; }
                else if (type_fichier(type)) {
                    /* une zone de fichier ou d'image : le fichier choisi, ses octets et son nom ; une image se vérifie
                     * ensuite, comme pour un champ (« … n'est pas une image ») */
                    if (ev.octets) { v = vi_fichier(ev.octets, ev.taille, t); lu = 1; }
                    else refus = grym_dire(m->langue_rendu, "Choisis un fichier.");
                } else if (lie && lie->conserve) {
                    Valeur cherche = vi_texte(t), l;
                    const char *cle = champ_cle(lie);
                    if (cle && chercher_valeur(m, lie->nom, 0, cle, &cherche, &l, &probleme)) {
                        if (l.type == V_LISTE && l.liste->n) {
                            Objet *x = machine_objet_en_base(m, l.liste->ids[0], l.liste->classes[0], &probleme);
                            if (x) { v = vi_objet(x); lu = 1; }
                        } else {
                            char *nom = grym_nom(m, cle);
                            refus = grym_dire(m->langue_rendu, "Aucun %s conservé n'a « %s » pour %s.", lie->nom, t, nom);
                            free(nom);
                        }
                        valeur_liberer(&l);
                    } else if (!cle) refus = grym_formater("« %s » n'a pas de champ texte unique pour le désigner.", lie->nom);
                    valeur_liberer(&cherche);
                } else {
                    lu = lire_reponse(m->langue_rendu, 1, type, t, &v, &refus);
                }
                if (lu && !refus) {
                    char *mauvais = verifier_type_champ(m, e->objet->classe->champs[e->champ[ev.element]], type, &v,
                                                        e->elements[ev.element].facultatif,
                                                        e->objet->classe->valeurs[e->champ[ev.element]]);
                    if (mauvais) { refus = mauvais; valeur_liberer(&v); lu = 0; }
                }
                if (!probleme && lu && !refus && v.type != V_ABSENT)   /* les bornes de la zone (§ 22.6) */
                    refus = hors_bornes(m->langue_rendu, &e->elements[ev.element], &v);
                if (refus && lu) { valeur_liberer(&v); lu = 0; }
                if (probleme) {}
                else if (!lu) {
                    const char *msg = refus ? refus : "Valeur refusée.";
                    if (m->iface.ecran_erreurs_zones) {   /* la zone en faute porte aussi le message (§ 22.6) */
                        const size_t el1 = ev.element;
                        m->iface.ecran_erreurs_zones(m->iface.contexte, &el1, &msg, 1);
                    }
                    if (m->iface.ecran_erreur) m->iface.ecran_erreur(m->iface.contexte, sortie, msg);
                    free(refus);
                    code_ev = -1;   /* aucun événement ne s'exécute */
                } else {
                    ecrire_champ(m, e->objet, (size_t)e->champ[ev.element], v);
                    e->modifie = 1;   /* une saisie, que rien n'a encore écrite dans la base (2.67) */
                    const size_t ks = (size_t)e->champ[ev.element];
                    const ClasseVM *ce = e->objet->classe;
                    if (m->iface.ecran_transcrire && ce->transcrit_de && e->objet->definis[ks]
                        && e->objet->champs[ks].type == V_FICHIER) {
                        /* en arrière-plan (24 octobre 2026) : l'interface transcrit pendant qu'on continue, et renvoie le
                         * texte dans la zone ; la page n'est plus bloquée le temps de Whisper */
                        char *eo = NULL;
                        const unsigned char *octets = octets_du_fichier(e->objet->champs[ks].fichier, &eo);
                        free(eo);
                        for (size_t q = 0; octets && q < ce->nb_champs; q++) {
                            if (!ce->transcrit_de[q] || strcmp(ce->transcrit_de[q], ce->champs[ks]) != 0) continue;
                            for (size_t el = 0; el < e->n; el++)
                                if (e->champ[el] == (long)q)
                                    m->iface.ecran_transcrire(m->iface.contexte, el, octets, e->objet->champs[ks].fichier->taille);
                        }
                    } else
                        transcrire_si_besoin(m, e->objet, ks);   /* « transcrite du mémo » (§ 15.8) */
                    code_ev = (long)ev.element + 1;
                }
            zone_lue:
                free(t_sans);
                free(t_fr);
            }
            if (!probleme && code_ev == 0 && ev.sorte == EVENEMENT_CLIC && ev.element < m->ecran->n) {
                code_ev = (long)ev.element + 1;
            } else if (!probleme && ev.sorte == EVENEMENT_CLE && ev.element < m->ecran->n
                       && (m->ecran->elements[ev.element].ligne_de_temps & 64) && m->ecran->listes[ev.element].type == V_LISTE
                       && ev.ligne < m->ecran->listes[ev.element].liste->n && ev.texte && m->ecran->objet) {
                /* une image clé tirée (3.151, § 22.31) : l'objet, et deux entiers lus dans « départ|arrivée », des images depuis
                 * son début, rangés dans « l'image clé de départ » et « l'image clé d'arrivée » de l'écran. Le programme décide,
                 * dans « Quand on déplace une image clé d'un plan » */
                const Liste *l = m->ecran->listes[ev.element].liste;
                Objet *o = machine_objet_en_base(m, l->ids[ev.ligne], l->classes[ev.ligne], &probleme);
                char *fin1 = NULL, *fin2 = NULL;
                const long depart = strtol(ev.texte, &fin1, 10);
                const long arrivee = fin1 && *fin1 == '|' && fin1 != ev.texte ? strtol(fin1 + 1, &fin2, 10) : 0;
                const int lu = fin1 && *fin1 == '|' && fin1 != ev.texte && fin2 && fin2 != fin1 + 1 && !*fin2;
                const ClasseVM *ce = m->ecran->objet->classe;
                long kd = -1, ka = -1;
                for (size_t q = 0; q < ce->nb_champs; q++) {
                    if (strcmp(ce->champs[q], "image clé de départ") == 0) kd = (long)q;
                    if (strcmp(ce->champs[q], "image clé d'arrivée") == 0) ka = (long)q;
                }
                if (o && lu && kd >= 0 && ka >= 0) {
                    ecrire_champ(m, m->ecran->objet, (size_t)kd, valeur_nombre(dec_depuis_long(depart)));
                    ecrire_champ(m, m->ecran->objet, (size_t)ka, valeur_nombre(dec_depuis_long(arrivee)));
                    valeur_liberer(&objet);
                    objet = vi_objet(o);
                    code_ev = (long)ev.element + 60001;
                } else if (!probleme) code_ev = -1;
            } else if (!probleme && ev.sorte == EVENEMENT_FONDU && ev.element < m->ecran->n
                       && (m->ecran->elements[ev.element].ligne_de_temps & 8) && m->ecran->listes[ev.element].type == V_LISTE
                       && ev.ligne < m->ecran->listes[ev.element].liste->n && ev.texte && m->ecran->objet) {
                /* une poignée de fondu (3.124, § 22.31) : l'objet, et ce que le geste propose, deux entiers lus dans
                 * « entrée|sortie », rangés dans « le fondu d'entrée d'arrivée » et « le fondu de sortie d'arrivée » de
                 * l'écran. Le programme décide, dans « Quand on fond un plan » ; sans cet événement, rien ne se passe */
                const Liste *l = m->ecran->listes[ev.element].liste;
                Objet *o = machine_objet_en_base(m, l->ids[ev.ligne], l->classes[ev.ligne], &probleme);
                char *fin1 = NULL, *fin2 = NULL;
                const long entree = strtol(ev.texte, &fin1, 10);
                const long sortie = fin1 && *fin1 == '|' && fin1 != ev.texte ? strtol(fin1 + 1, &fin2, 10) : 0;
                const int lu = fin1 && *fin1 == '|' && fin1 != ev.texte && fin2 && fin2 != fin1 + 1 && !*fin2;
                const ClasseVM *ce = m->ecran->objet->classe;
                long ke = -1, ks = -1;
                for (size_t q = 0; q < ce->nb_champs; q++) {
                    if (strcmp(ce->champs[q], "fondu d'entrée d'arrivée") == 0) ke = (long)q;
                    if (strcmp(ce->champs[q], "fondu de sortie d'arrivée") == 0) ks = (long)q;
                }
                if (o && lu && ke >= 0 && ks >= 0) {
                    ecrire_champ(m, m->ecran->objet, (size_t)ke, valeur_nombre(dec_depuis_long(entree)));
                    ecrire_champ(m, m->ecran->objet, (size_t)ks, valeur_nombre(dec_depuis_long(sortie)));
                    valeur_liberer(&objet);
                    objet = vi_objet(o);
                    code_ev = (long)ev.element + 50001;
                } else if (!probleme) code_ev = -1;
            } else if (!probleme && (ev.sorte == EVENEMENT_DEPLACEMENT || ev.sorte == EVENEMENT_RETAILLE) && ev.element < m->ecran->n
                       && m->ecran->elements[ev.element].ligne_de_temps && m->ecran->listes[ev.element].type == V_LISTE
                       && ev.ligne < m->ecran->listes[ev.element].liste->n && ev.texte && m->ecran->objet) {
                /* la ligne de temps (3.69, § 22.31) : l'objet, et ce que le geste propose, deux entiers lus dans
                 * « piste|début » (déplacer) ou « début|durée » (retailler), rangés dans les valeurs d'arrivée de l'écran */
                const int retaille = ev.sorte == EVENEMENT_RETAILLE;
                const Liste *l = m->ecran->listes[ev.element].liste;
                Objet *o = machine_objet_en_base(m, l->ids[ev.ligne], l->classes[ev.ligne], &probleme);
                char *fin1 = NULL, *fin2 = NULL;
                const long premier = strtol(ev.texte, &fin1, 10);
                const long second = fin1 && *fin1 == '|' && fin1 != ev.texte ? strtol(fin1 + 1, &fin2, 10) : 0;
                /* 3.146 : « |Alt » de plus, les touches tenues ; sans elles, « » */
                const int lu = fin1 && *fin1 == '|' && fin1 != ev.texte && fin2 && fin2 != fin1 + 1 && (!*fin2 || *fin2 == '|');
                const char *touches = lu && *fin2 == '|' ? fin2 + 1 : "";
                const ClasseVM *ce = m->ecran->objet->classe;
                long kp = -1, kd = -1, ku = -1, kt = -1;
                for (size_t q = 0; q < ce->nb_champs; q++) {
                    if (strcmp(ce->champs[q], "piste d'arrivée") == 0) kp = (long)q;
                    if (strcmp(ce->champs[q], "début d'arrivée") == 0) kd = (long)q;
                    if (strcmp(ce->champs[q], "durée d'arrivée") == 0) ku = (long)q;
                    if (strcmp(ce->champs[q], "touche d'arrivée") == 0) kt = (long)q;
                }
                if (o && lu && kp >= 0 && kd >= 0 && ku >= 0) {
                    if (kt >= 0) ecrire_champ(m, m->ecran->objet, (size_t)kt, vi_texte(touches));
                    if (retaille) {
                        ecrire_champ(m, m->ecran->objet, (size_t)kd, valeur_nombre(dec_depuis_long(premier)));
                        ecrire_champ(m, m->ecran->objet, (size_t)ku, valeur_nombre(dec_depuis_long(second)));
                    } else {
                        ecrire_champ(m, m->ecran->objet, (size_t)kp, valeur_nombre(dec_depuis_long(premier)));
                        ecrire_champ(m, m->ecran->objet, (size_t)kd, valeur_nombre(dec_depuis_long(second)));
                    }
                    valeur_liberer(&objet);
                    objet = vi_objet(o);
                    code_ev = (long)ev.element + (retaille ? 40001 : 10001);
                } else if (!probleme) code_ev = -1;
            } else if (!probleme && ((ev.sorte == EVENEMENT_DEPLACEMENT && ev.element < m->ecran->n
                                      && m->ecran->elements[ev.element].agenda && m->ecran->listes[ev.element].type == V_LISTE
                                      && ev.ligne < m->ecran->listes[ev.element].liste->n)
                                     || (ev.sorte == EVENEMENT_CRENEAU && ev.element < m->ecran->n
                                         && m->ecran->elements[ev.element].agenda))
                       && ev.texte && m->ecran->objet) {
                const int creneau = ev.sorte == EVENEMENT_CRENEAU;   /* 2.75 : un clic hors des objets, sans objet */
                /* une séance déposée ailleurs dans l'agenda (2.74) : l'objet, et « la date d'arrivée » et « l'heure
                 * d'arrivée » de l'écran, lues dans « JJ.MM.AAAA|HH:MM » */
                const Liste *l = creneau ? NULL : m->ecran->listes[ev.element].liste;
                Objet *o = creneau ? NULL : machine_objet_en_base(m, l->ids[ev.ligne], l->classes[ev.ligne], &probleme);
                const char *barre = strchr(ev.texte, '|');
                if ((o || creneau) && barre) {
                    char *jour = grym_formater("%.*s", (int)(barre - ev.texte), ev.texte);
                    Valeur vd, vh;
                    char *refus = NULL;
                    const int okd = lire_reponse(m->langue_rendu, 0, "date", jour, &vd, &refus);
                    free(refus);
                    refus = NULL;
                    const int okh = okd && lire_reponse(m->langue_rendu, 0, "heure", barre + 1, &vh, &refus);
                    free(refus);
                    free(jour);
                    const ClasseVM *ce = m->ecran->objet->classe;
                    long kd = -1, kh = -1;
                    for (size_t q = 0; q < ce->nb_champs; q++) {
                        if (strcmp(ce->champs[q], "date d'arrivée") == 0) kd = (long)q;
                        if (strcmp(ce->champs[q], "heure d'arrivée") == 0) kh = (long)q;
                    }
                    if (okd && okh && kd >= 0 && kh >= 0) {
                        ecrire_champ(m, m->ecran->objet, (size_t)kd, vd);
                        ecrire_champ(m, m->ecran->objet, (size_t)kh, vh);
                        valeur_liberer(&objet);
                        objet = o ? vi_objet(o) : vi_absent(NULL);
                        code_ev = (long)ev.element + (creneau ? 20001 : 10001);
                    } else {
                        if (okd) valeur_liberer(&vd);
                        if (okh) valeur_liberer(&vh);
                        code_ev = -1;
                    }
                } else if (!probleme) code_ev = -1;
            } else if (!probleme && ev.sorte == EVENEMENT_CHOIX && ev.element < m->ecran->n
                       && m->ecran->listes[ev.element].type == V_LISTE && ev.ligne < m->ecran->listes[ev.element].liste->n) {
                const Liste *l = m->ecran->listes[ev.element].liste;
                Objet *o = machine_objet_en_base(m, l->ids[ev.ligne], l->classes[ev.ligne], &probleme);
                if (o) { valeur_liberer(&objet); objet = vi_objet(o); code_ev = (long)ev.element + 1; }
            } else if (!probleme && ev.sorte == EVENEMENT_CAPTURE && ev.element < m->ecran->n
                       && (m->ecran->elements[ev.element].sorte == ELEMENT_ECOUTE
                           || (m->ecran->elements[ev.element].sorte == ELEMENT_ECOUTES && ev.choisies && ev.element < ev.nb_choisies
                               && ev.choisies[ev.element] >= 0 && m->ecran->listes[ev.element].type == V_LISTE
                               && (size_t)ev.choisies[ev.element] < m->ecran->listes[ev.element].liste->n))
                       && ev.octets && ev.taille) {
                /* une écoute a capté un passage (2.69) : « le son capté », un fichier son, premier paramètre */
                valeur_liberer(&objet);
                objet = vi_fichier(ev.octets, ev.taille, ev.texte ? ev.texte : "passage.wav");
                code_ev = (long)ev.element + 1;
            } else if (!probleme && ev.sorte == EVENEMENT_MINUTERIE) {
                code_ev = minuterie ? 30001 : -1;   /* l'échéance de la minuterie (3.03) ; sans elle, rien */
            } else if (!probleme && code_ev == 0 && ev.sorte != EVENEMENT_FERMETURE) {
                code_ev = -1;   /* un événement qui ne désigne rien (ligne disparue entre-temps) : rien ne s'exécute */
            }
            if (probleme) { valeur_liberer(&objet); ok = echouer(diag, b, debut, probleme); break; }
            m->ecran_evenement = code_ev > 0 && m->ecran ? m->ecran->numero : 0;   /* 2.67 : à qui revient ce qu'il écrira */
            if (code_ev > 0 && ev.sorte != EVENEMENT_MINUTERIE && m->ecran && m->ecran->annulable && m->base && !m->ecran->geste) {
                /* 3.67 : un geste commence ; il comprend tout ce qui s'écrit jusqu'à la prochaine attente de cet écran. Une
                 * minuterie n'est pas un geste : personne ne l'a fait, personne ne le défait */
                m->ecran->geste = base_geste_commencer(m->base);
                m->ecran->geste_irreversibles = m->irreversibles;
                m->ecran->geste_rate = 0;
            }
            char num[24];
            snprintf(num, sizeof num, "%ld", code_ev);
            if (code_ev == -1) snprintf(num, sizeof num, "-1");
            empiler(&pile, objet);
            empiler(&pile, valeur_nombre(dec_depuis_canonique(num)));
            break;
        }
        case I_ECRAN_ERREUR: {
            /* un événement raté : rien de ce qu'il a fait n'est écrit ; l'écran reste ouvert, avec le motif,
             * même si l'événement avait demandé « Fermer l'écran. » avant d'échouer (une règle violée, § 16.14) */
            m->fermer_ecran = 0;
            if (m->ecran) m->ecran->geste_rate = 1;   /* 3.67 */
            free(m->signal);   /* « Signaler » (2.71) : rien de ce que l'événement raté a fait n'est vrai */
            m->signal = NULL;
            Valeur motif = depiler(&pile);
            char *t = texte_valeur(m, &motif);
            /* 3.148 : l'échec que le programme n'a pas rattrapé, montré par l'interface : enveloppé s'il n'est pas traduit */
            char *montre = message_pour_affichage(m->langue_rendu, t, m->echec_traduit);
            if (m->iface.ecran_erreur) m->iface.ecran_erreur(m->iface.contexte, sortie, montre);
            free(montre);
            free(t);
            valeur_liberer(&motif);
            break;
        }
        case I_ECRAN_FERMER:
            if (m->ecran) {   /* l'écran du dessus se ferme ; celui du dessous reprend (§ 22.3) */
                EcranVM *d = m->ecran->dessous;
                rendus_reprendre(m, &m->ecran->rendus);   /* 3.163 : la portée d'avant l'écran */
                m->iface.ecran_fermer(m->iface.contexte, sortie);
                ecran_detruire(m->ecran);
                m->ecran = d;
            }
            break;
        case I_FICHE_ECRAN: {
            if (m->en_echeance) { ok = echouer(diag, b, debut, grym_dupliquer("Personne n'est devant l'écran : « Ouvrir » ne se fait pas dans une échéance.")); break; }   /* 3.52 */
            if (m->scenario) {   /* § 9.7 : les gestes simulés d'un écran viendront */
                ok = echouer(diag, b, debut, grym_dupliquer("Un scénario n'ouvre pas de fiche : cette action en ouvre une. Une fiche se montre, ses gestes ne se simulent pas."));
                break;
            }
            /* « Ouvrir la fiche de c. » : l'écran déduit de l'entité (grammaire, § 22.3) */
            Valeur vo = depiler(&pile);
            char *probleme = NULL;
            if (vo.type == V_ABSENT) probleme = message_absent(&vo);
            else if (vo.type != V_OBJET || !vo.objet->classe->conserve)
                probleme = grym_dupliquer("Seul un objet d'une entité a une fiche.");
            else {
                RendusSuspendus suspendus;   /* 3.163 : la fiche, dans la langue de session ; la portée reprend ensuite */
                rendus_suspendre(m, &suspendus);
                probleme = fiche_ecran(m, vo.objet, sortie, cadres, &fatal, 0);
                rendus_reprendre(m, &suspendus);
            }
            valeur_liberer(&vo);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_CORRESPOND: {   /* « … correspond au code du membre » : le clair contre l'empreinte (§ 16.1) */
            Valeur e = depiler(&pile), x = depiler(&pile);
            const int vrai = e.type == V_TEXTE && x.type == V_TEXTE && empreinte_verifier(x.texte, e.texte);
            valeur_liberer(&e);
            valeur_liberer(&x);
            empiler(&pile, valeur_booleen(vrai));
            break;
        }
        case I_CONTIENT: {   /* « le nom contient « mül » » (§ 4.5) */
            static const char *const VERBES[] = { "contient", "commence par", "finit par" };
            Valeur vp = depiler(&pile), vt = depiler(&pile);
            char *probleme = NULL;
            if (vt.type == V_ABSENT || vp.type == V_ABSENT)
                probleme = message_absent(vt.type == V_ABSENT ? &vt : &vp);
            else if (vt.type != V_TEXTE || vp.type != V_TEXTE)
                probleme = grym_echec(ABSENCE(vt.type != V_TEXTE ? vt.type : vp.type), "« %s » compare deux textes, pas %s.", VERBES[op < 3 ? op : 0],
                                         nom_type(vt.type != V_TEXTE ? vt.type : vp.type));
            int r = probleme ? 0 : texte_contient(vt.texte ? vt.texte : "", vp.texte ? vp.texte : "", "cdf"[op < 3 ? op : 0]);
            valeur_liberer(&vt);
            valeur_liberer(&vp);
            if (probleme) {
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            empiler(&pile, vi_booleen(r));
            break;
        }
        case I_CONVERTIR: {   /* « le nom en majuscules », « le code en nombre » (§ 4.5) */
            static const char *const CIBLES[] = { "majuscules", "minuscules", "nombre entier", "nombre", "date", "année",
                                                  "vrai ou faux", "heure", "toutes lettres", "format technique", "IBAN",
                                                  "date locale", "heure locale", "format universel", "fichier", "MP3", "table", "liste" };
            static const char *const NOMS[] = { "", "", "un nombre entier", "un nombre", "une date", "une année",
                                                "vrai ou faux", "une heure", "", "", "", "", "", "", "", "", "", "" };
            (void)CIBLES;
            (void)NOMS;
            if (op == 16 || op == 17) {   /* « r en table », « r en liste » (3.70) : un JSON lu en valeurs du langage */
                Valeur r = depiler(&pile);
                const TypeValeur voulu = op == 16 ? V_TABLE : V_ENSEMBLE;   /* une liste : un ensemble qui garde ses doublons */
                const char *cible = op == 16 ? "table" : "liste";
                char *probleme = NULL;
                if (r.type == voulu && (op == 16 || r.liste->doublons)) { empiler(&pile, r); break; }   /* déjà lue */
                if (r.type == V_ABSENT)
                    probleme = grym_echec("absence", "Rien à lire « en %s » : la valeur est absente.", cible);
                else if (r.type != V_TEXTE && r.type != V_FICHIER)
                    probleme = grym_formater("« en %s » lit un texte ou un fichier en JSON, pas %s.", cible, nom_type(r.type));
                Valeur v = probleme ? vi_absent(NULL) : json_en_valeur(&r, op == 16, &probleme);
                valeur_liberer(&r);
                if (probleme) { valeur_liberer(&v); ok = echouer(diag, b, debut, probleme); break; }
                empiler(&pile, v);
                break;
            }
            if (op == 11 || op == 12) {
                /* « le champ « start_time » de r en date locale », « … en heure locale » (2.60) : un moment ISO 8601 avec
                 * son fuseau (« 2026-10-28T13:30:00Z », « …+01:00 »), dans le fuseau de l'ordinateur, heure d'été comprise */
                Valeur vt = depiler(&pile);
                if (vt.type == V_ABSENT) { empiler(&pile, vt); break; }
                int an, mo, jo, h, mi, s = 0, oh = 0, om = 0, signe = 0;
                char z = 0;
                const char *p = vt.type == V_TEXTE ? vt.texte : "";
                {   /* 3.62 : les moments d'un calendrier (moment_de_calendrier) */
                    long jours = 0, minutes = 0;
                    char *refus = NULL;
                    const int sorte = moment_de_calendrier(p, &jours, &minutes, &refus);
                    if (sorte) {
                        valeur_liberer(&vt);
                        if (refus) { ok = echouer(diag, b, debut, refus); break; }
                        if (op == 11) empiler(&pile, valeur_date(jours));
                        else if (sorte == 2) empiler(&pile, vi_absent(NULL));   /* un jour entier n'a pas d'heure */
                        else empiler(&pile, valeur_heure(minutes));
                        break;
                    }
                }
                int lus = sscanf(p, "%4d-%2d-%2dT%2d:%2d", &an, &mo, &jo, &h, &mi);
                const char *q = lus == 5 ? strchr(p, 'T') + 6 : NULL;
                if (q && *q == ':') { s = atoi(q + 1); q += 3; while (*q == '.' || (*q >= '0' && *q <= '9')) q++; }
                if (q && (*q == 'Z' || *q == 'z')) z = 'Z';
                else if (q && (*q == '+' || *q == '-') && sscanf(q + 1, "%2d:%2d", &oh, &om) >= 1) { signe = *q == '-' ? -1 : 1; z = '+'; }
                if (lus != 5 || !z || mo < 1 || mo > 12 || jo < 1 || jo > 31 || h > 23 || mi > 59) {
                    char *x = grym_formater("« %s » n'est pas un moment avec son fuseau : « 2026-10-28T13:30:00Z ».",
                                            vt.type == V_TEXTE ? vt.texte : "?");
                    valeur_liberer(&vt);
                    ok = echouer(diag, b, debut, x);
                    break;
                }
                valeur_liberer(&vt);
                const long long utc = (long long)(date_jours(an, mo, jo) - date_jours(1970, 1, 1)) * 86400LL + h * 3600LL + mi * 60LL + s
                                      - signe * (oh * 3600LL + om * 60LL);
                const time_t tt = (time_t)utc;
                const struct tm l = *localtime(&tt);
                if (op == 11) empiler(&pile, valeur_date(date_jours(l.tm_year + 1900, l.tm_mon + 1, l.tm_mday)));
                else empiler(&pile, valeur_heure(l.tm_hour * 60L + l.tm_min));
                break;
            }
            if (op == 15) {
                /* « l'enregistrement en MP3 » (3.43) : un son, allégé par l'interface (MP3 mono, pour la parole) ; sans
                 * compresseur (console, navigateur), le son reste tel quel */
                Valeur vs = depiler(&pile);
                if (vs.type == V_ABSENT) { empiler(&pile, vs); break; }
                if (vs.type != V_FICHIER) {
                    char *mp = grym_echec(NULL, "« en MP3 » s'applique à un son, pas à %s.", nom_type(vs.type));
                    valeur_liberer(&vs);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                if (!m->iface.compresser) { empiler(&pile, vs); break; }
                if (!vs.fichier->octets) { char *e = NULL; base_fichier_lire(vs.fichier, &e); free(e); }
                unsigned char *sortie = NULL;
                size_t ns = 0;
                char *err = NULL;
                if (!vs.fichier->octets
                    || !m->iface.compresser(m->iface.contexte, vs.fichier->octets, vs.fichier->taille, &sortie, &ns, &err)) {
                    char *mp = grym_echec(NULL, "Le son ne se compresse pas : %s", err ? err : "il ne se lit pas.");
                    free(err);
                    valeur_liberer(&vs);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                /* le nom du son, son extension changée */
                const char *nom = vs.fichier->nom ? vs.fichier->nom : "son";
                const char *pt = strrchr(nom, '.');
                char *nouveau = grym_formater("%.*s.mp3", (int)(pt ? pt - nom : (long)strlen(nom)), nom);
                Valeur f = vi_fichier((const char *)sortie, ns, nouveau);
                free(nouveau);
                free(sortie);
                valeur_liberer(&vs);
                empiler(&pile, f);
                break;
            }
            if (op == 14) {
                /* « le carnet en fichier » (2.83) : le texte, en UTF-8, tel quel, à enregistrer (« Enregistrer … dans ») */
                Valeur vt = depiler(&pile);
                if (vt.type != V_TEXTE) {
                    char *mp = vt.type == V_ABSENT ? message_absent(&vt)
                             : grym_echec(ABSENCE(vt.type), "« en fichier » s'applique à un texte, pas à %s.", nom_type(vt.type));
                    valeur_liberer(&vt);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                const char *x = vt.texte ? vt.texte : "";
                Valeur f = vi_fichier(x, strlen(x), "texte.txt");
                valeur_liberer(&vt);
                empiler(&pile, f);
                break;
            }
            if (op == 13) {
                /* « maintenant en format universel », « aujourd'hui … » (2.60) : « 2026-10-25T07:42:00Z », le temps universel
                 * qu'attend un service ; une heure seule est d'aujourd'hui, une date seule à minuit, ici */
                Valeur vt = depiler(&pile);
                if (vt.type != V_HEURE && vt.type != V_DATE) {
                    valeur_liberer(&vt);
                    ok = echouer(diag, b, debut, grym_dupliquer("« en format universel » s'applique à une date ou une heure."));
                    break;
                }
                int an, mo, jo;
                if (vt.type != V_DATE) m->aujourdhui_lus++;   /* une heure seule est d'aujourd'hui (3.58) */
                date_civile(vt.type == V_DATE ? vt.jours : aujourdhui, &an, &mo, &jo);
                struct tm l = {0};
                l.tm_year = an - 1900;
                l.tm_mon = mo - 1;
                l.tm_mday = jo;
                l.tm_hour = vt.type == V_HEURE ? (int)(vt.jours / 60) : 0;
                l.tm_min = vt.type == V_HEURE ? (int)(vt.jours % 60) : 0;
                l.tm_isdst = -1;   /* l'heure d'été, s'il le faut */
                const time_t tt = mktime(&l);
                const struct tm u = *gmtime(&tt);
                valeur_liberer(&vt);   /* la date lue : libérée aussi quand tout va bien (elle fuyait) */
                empiler(&pile, vi_texte_pris(grym_formater("%04d-%02d-%02dT%02d:%02d:00Z", u.tm_year + 1900, u.tm_mon + 1,
                                                           u.tm_mday, u.tm_hour, u.tm_min)));
                break;
            }
            if (op == 10) {
                /* « l'IBAN du cabinet en IBAN » (2.29) : sans espaces, en capitales, et vérifié (ISO 13616) : deux
                 * lettres de pays, deux chiffres de clé, de 15 à 34 lettres et chiffres en tout, la clé mod 97 = 1 */
                Valeur vt = depiler(&pile);
                if (vt.type != V_TEXTE) {
                    char *mp = vt.type == V_ABSENT ? message_absent(&vt)
                             : grym_echec(ABSENCE(vt.type), "« en IBAN » s'applique à un texte, pas à %s.", nom_type(vt.type));
                    valeur_liberer(&vt);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                char x[64];
                size_t n = 0;
                int mauvais = 0;
                for (const unsigned char *p = (const unsigned char *)(vt.texte ? vt.texte : ""); *p && !mauvais; p++) {
                    if (*p == ' ') continue;
                    if (p[0] == 0xC2 && p[1] == 0xA0) { p++; continue; }                         /* espace insécable */
                    if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0xAF) { p += 2; continue; }      /* fine insécable */
                    unsigned char ch = *p >= 'a' && *p <= 'z' ? (unsigned char)(*p - 32) : *p;
                    if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) || n >= 40) mauvais = 1;
                    else x[n++] = (char)ch;
                }
                x[n] = 0;
                char *probleme = NULL;
                if (mauvais || n < 15 || n > 34)
                    probleme = grym_formater("« %s » n'est pas un IBAN : de 15 à 34 lettres et chiffres, espaces permises.", vt.texte);
                else if (!(x[0] >= 'A' && x[0] <= 'Z' && x[1] >= 'A' && x[1] <= 'Z' && x[2] >= '0' && x[2] <= '9' && x[3] >= '0' && x[3] <= '9'))
                    probleme = grym_formater("« %s » n'est pas un IBAN : il commence par les deux lettres du pays et les "
                                             "deux chiffres de sa clé (CH52…).", vt.texte);
                else {
                    unsigned reste = 0;
                    for (size_t q = 0; q < n; q++) {
                        const char ch = x[(q + 4) % n];   /* le pays et la clé passent à la fin */
                        if (ch >= 'A') reste = (reste * 100 + (unsigned)(ch - 'A' + 10)) % 97;
                        else reste = (reste * 10 + (unsigned)(ch - '0')) % 97;
                    }
                    if (reste != 1)
                        probleme = grym_formater("« %s » n'est pas un IBAN : sa clé de contrôle ne correspond pas "
                                                 "(une faute de frappe ?).", vt.texte);
                }
                valeur_liberer(&vt);
                if (probleme) { ok = echouer(diag, b, debut, probleme); break; }
                empiler(&pile, vi_texte(x));
                break;
            }
            if (op == 9) {
                /* « le montant en format technique » (2.27) : l'écriture qu'attend une machine (code QR suisse, XML) ;
                 * un nombre : « 1590.00 », sans séparateur de milliers, le point décimal, les décimales gardées ; une
                 * date : « 2026-10-20 » ; un texte : sans ses espaces (« CH44 3199 … » devient « CH443199… ») */
                Valeur vt = depiler(&pile);
                if (vt.type == V_ABSENT) {
                    char *mp = message_absent(&vt);
                    valeur_liberer(&vt);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                char *t = texte_valeur(m, &vt);
                Chaine c = {0};
                if (vt.type == V_DATE && strlen(t) == 10) {
                    char iso[11];
                    snprintf(iso, sizeof iso, "%.4s-%.2s-%.2s", t + 6, t + 3, t);
                    chaine_ajouter(&c, iso);
                } else {
                    const int nombre = vt.type == V_NOMBRE;
                    for (const char *p = t; *p; p++) {
                        if (*p == ' ' && !nombre) continue;
                        if (nombre && *p == '\'') continue;
                        if (nombre && (unsigned char)p[0] == 0xE2 && (unsigned char)p[1] == 0x88 && (unsigned char)p[2] == 0x92) {
                            chaine_ajouter(&c, "-");   /* le signe moins typographique */
                            p += 2;
                            continue;
                        }
                        if ((unsigned char)p[0] == 0xC2 && (unsigned char)p[1] == 0xA0 && !nombre) { p++; continue; }
                        char u[2] = { nombre && *p == ',' ? '.' : *p, 0 };
                        chaine_ajouter(&c, u);
                    }
                }
                free(t);
                valeur_liberer(&vt);
                char *rendu = chaine_rendre(&c);
                empiler(&pile, vi_texte(rendu ? rendu : ""));
                free(rendu);
                break;
            }
            if (op == 8) {   /* « l'échéance en toutes lettres » : « vendredi 16 octobre 2026 », « 1er » le premier (§ 14.8) */
                Valeur vd = depiler(&pile);
                if (vd.type != V_DATE) {
                    char *mp = vd.type == V_ABSENT ? message_absent(&vd)
                             : grym_echec(ABSENCE(vd.type), "« en toutes lettres » s'applique à une date, pas à %s.", nom_type(vd.type));
                    valeur_liberer(&vd);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                int a, mo, j;
                date_civile(vd.jours, &a, &mo, &j);
                char *t = langue_date_en_lettres(langue_des_lettres(m), jour_semaine(vd.jours), j, mo, a);   /* 3.128, 3.158 */
                valeur_liberer(&vd);
                empiler(&pile, vi_texte(t));
                free(t);
                break;
            }
            Valeur vx = depiler(&pile);
            char *probleme = NULL;
            Valeur r = valeur_nombre(dec_zero());
            if (op > 7) op = 0;
            if (vx.type == V_ABSENT)
                probleme = message_absent(&vx);
            else if (vx.type != V_TEXTE)
                probleme = grym_echec(ABSENCE(vx.type), "« en %s » s'applique à un texte, pas à %s.", CIBLES[op], nom_type(vx.type));
            else if (op <= 1) {
                valeur_liberer(&r);
                char *t = op == 0 ? texte_majuscules(vx.texte ? vx.texte : "") : texte_minuscules(vx.texte ? vx.texte : "");
                r = vi_texte(t);
                free(t);
            } else {
                const char *s = vx.texte ? vx.texte : "";
                const char *p = s;
                while (*p == ' ' || *p == '\t') p++;
                if (!*p) probleme = grym_echec("lecture", "Un texte vide n'est pas %s.", NOMS[op]);
                else {
                    valeur_liberer(&r);
                    if (!lire_reponse(m->langue_rendu, 0, CIBLES[op], s, &r, &probleme)) r = valeur_nombre(dec_zero());
                }
            }
            valeur_liberer(&vx);
            if (probleme) {
                valeur_liberer(&r);
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            empiler(&pile, r);
            break;
        }
        case I_RESTE: {   /* « le reste de 17 par 5 » (§ 3.5) */
            Valeur vb = depiler(&pile), va = depiler(&pile);
            char *probleme = NULL;
            Decimal r = dec_zero();
            if (va.type == V_ABSENT || vb.type == V_ABSENT)
                probleme = message_absent(va.type == V_ABSENT ? &va : &vb);
            else if (va.type != V_NOMBRE || vb.type != V_NOMBRE)
                probleme = grym_echec(ABSENCE(va.type != V_NOMBRE ? va.type : vb.type), "Le reste se calcule entre deux nombres, pas avec %s.",
                                         nom_type(va.type != V_NOMBRE ? va.type : vb.type));
            else {
                dec_liberer(&r);
                StatutDecimal st = dec_reste(&va.nombre, &vb.nombre, &r);
                if (st != DEC_OK) probleme = message_statut(st);
            }
            valeur_liberer(&va);
            valeur_liberer(&vb);
            if (probleme) {
                dec_liberer(&r);
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            empiler(&pile, valeur_nombre(r));
            break;
        }
        case I_ECART: {   /* « le nombre de mois entre d1 et d2 » (§ 14.6) */
            if (op == 6) {   /* jours ouvrables : du lundi au vendredi, d1 exclu, d2 compris ; négatif à rebours */
                Valeur w2 = depiler(&pile), w1 = depiler(&pile);
                if (w1.type != V_DATE || w2.type != V_DATE) {
                    char *mp = w1.type == V_ABSENT || w2.type == V_ABSENT ? message_absent(w1.type == V_ABSENT ? &w1 : &w2)
                             : grym_echec(ABSENCE(w1.type != V_DATE ? w1.type : w2.type), "Un écart se mesure entre deux dates, pas avec %s.",
                                          nom_type(w1.type != V_DATE ? w1.type : w2.type));
                    valeur_liberer(&w1);
                    valeur_liberer(&w2);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                const long d1 = w1.jours < w2.jours ? w1.jours : w2.jours, d2 = w1.jours < w2.jours ? w2.jours : w1.jours;
                long n = 0;
                for (long d = d1 + 1; d <= d2; d++) n += jour_semaine(d) < 5;
                const int rebours = w1.jours > w2.jours;
                valeur_liberer(&w1);   /* les dates lues : libérées aussi quand tout va bien (elles fuyaient) */
                valeur_liberer(&w2);
                empiler(&pile, valeur_nombre(dec_depuis_long(rebours ? -n : n)));
                break;
            }
            Valeur v2 = depiler(&pile), v1 = depiler(&pile);
            char *mp = NULL;
            long r = 0;
            if (v1.type == V_ABSENT || v2.type == V_ABSENT) mp = message_absent(v1.type == V_ABSENT ? &v1 : &v2);
            else if (op >= 4) {   /* minutes, heures entre deux heures (§ 14.7) */
                if (v1.type != V_HEURE || v2.type != V_HEURE)
                    mp = grym_echec(ABSENCE(v1.type != V_HEURE ? v1.type : v2.type), "Des %s se comptent entre deux heures, pas avec %s.", op == 4 ? "minutes" : "heures",
                                       nom_type(v1.type != V_HEURE ? v1.type : v2.type));
                else r = op == 4 ? v2.jours - v1.jours : (v2.jours - v1.jours) / 60;
            }
            else if (v1.type != V_DATE || v2.type != V_DATE)
                mp = grym_echec(ABSENCE(v1.type != V_DATE ? v1.type : v2.type), "Un écart se mesure entre deux dates, pas avec %s.",
                                nom_type(v1.type != V_DATE ? v1.type : v2.type));
            else if (op <= 1) {
                long j = v2.jours - v1.jours;
                r = op == 0 ? j : j / 7;   /* semaines entières, vers zéro */
            } else {
                /* mois entiers : le plus grand n tel que d1 + n mois ne dépasse pas d2 (ou, vers le passé, l'inverse) */
                int a1, m1, j1, a2, m2, j2;
                date_civile(v1.jours, &a1, &m1, &j1);
                date_civile(v2.jours, &a2, &m2, &j2);
                long n = (long)(a2 - a1) * 12 + (m2 - m1), d = 0;
                if (n > 0 && date_ajouter_mois(v1.jours, n, &d) && d > v2.jours) n--;
                else if (n < 0 && date_ajouter_mois(v1.jours, n, &d) && d < v2.jours) n++;
                r = op == 2 ? n : n / 12;
            }
            valeur_liberer(&v1);
            valeur_liberer(&v2);
            if (mp) { ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, valeur_nombre(dec_depuis_long(r)));
            break;
        }
        case I_HASARD: {   /* « un nombre au hasard de 1 à 6 », « un élément au hasard parmi les invités » (§ 3.6) */
            if (op) {
                Valeur e = depiler(&pile);
                char *mp = NULL;
                if (e.type != V_ENSEMBLE) mp = grym_echec(ABSENCE(e.type), "Un élément au hasard se tire d'un ensemble, pas de %s.", nom_type(e.type));
                else if (!e.liste->n) mp = grym_dupliquer("Un élément au hasard ne se tire pas d'un ensemble vide.");
                Valeur r = mp ? vi_absent(NULL) : valeur_copier(&e.liste->valeurs[hasard_jusqua(m, e.liste->n)]);
                valeur_liberer(&e);
                if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
                empiler(&pile, r);
                break;
            }
            Valeur vh = depiler(&pile), vb = depiler(&pile);
            char *mp = NULL;
            long bas = 0, haut = 0;
            if (vb.type == V_ABSENT || vh.type == V_ABSENT) mp = message_absent(vb.type == V_ABSENT ? &vb : &vh);
            else if (vb.type != V_NOMBRE || vh.type != V_NOMBRE || !dec_en_long_borne(&vb.nombre, -1000000000L, 1000000000L, &bas)
                     || !dec_en_long_borne(&vh.nombre, -1000000000L, 1000000000L, &haut))
                mp = grym_dupliquer("Un nombre au hasard se tire entre deux nombres entiers (au plus un milliard).");
            valeur_liberer(&vb);
            valeur_liberer(&vh);
            if (mp) { ok = echouer(diag, b, debut, mp); break; }
            if (bas > haut) { long x = bas; bas = haut; haut = x; }
            long r = bas + (long)hasard_jusqua(m, (uint64_t)(haut - bas) + 1);
            empiler(&pile, valeur_nombre(dec_depuis_long(r)));
            break;
        }
        case I_EXEMPLE: {   /* « Exemple : le carré de 7 vaut 49. » (§ 9.6) */
            Valeur attendu = depiler(&pile), obtenu = depiler(&pile);
            int juste = valeurs_identiques(&obtenu, &attendu);
            if (!juste && obtenu.type == V_ANNEE && attendu.type == V_NOMBRE) {   /* une année et son nombre */
                long n = 0;
                juste = dec_en_long_borne(&attendu.nombre, 1, 9999, &n) && n == obtenu.jours;
            }
            m->exemples++;
            chaine_ajouter(sortie, juste ? "✓ " : "✗ ");
            chaine_ajouter(sortie, b->constantes[op].texte);
            if (!juste) {
                m->exemples_rates++;
                char *x = texte_valeur(m, &obtenu);
                chaine_ajouter(sortie, " ; obtenu : ");
                chaine_ajouter(sortie, obtenu.type == V_TEXTE ? "« " : "");
                chaine_ajouter(sortie, x);
                chaine_ajouter(sortie, obtenu.type == V_TEXTE ? " »" : "");
                free(x);
            }
            chaine_ajouter(sortie, "\n");
            valeur_liberer(&attendu);
            valeur_liberer(&obtenu);
            break;
        }
        case I_EXEMPLE_RATE: {
            Valeur motif = depiler(&pile);
            m->exemples++;
            m->exemples_rates++;
            chaine_ajouter(sortie, "✗ ");
            chaine_ajouter(sortie, b->constantes[op].texte);
            chaine_ajouter(sortie, " ; erreur : ");
            chaine_ajouter(sortie, motif.type == V_TEXTE && motif.texte ? motif.texte : "");
            chaine_ajouter(sortie, "\n");
            valeur_liberer(&motif);
            break;
        }
        case I_ENSEMBLE: {   /* « « rouge », « vert » et « bleu » » (§ 13.9) : les doublons tombent, l'ordre reste */
            Valeur e = ensemble_vide();
            size_t n = op, base_pile = pile.n - n;
            for (size_t k = 0; k < n; k++) {
                Valeur x = pile.v[base_pile + k];
                if (x.type == V_ABSENT) {
                    char *mp = message_absent(&x);
                    for (size_t q = k; q < n; q++) valeur_liberer(&pile.v[base_pile + q]);
                    pile.n = base_pile;
                    valeur_liberer(&e);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                ensemble_gagner(&e, x);
            }
            if (!ok) break;
            pile.n = base_pile;
            empiler(&pile, e);
            break;
        }
        case I_LISTE: {   /* « la liste « tri », « lavage » et « tri » » (§ 13.10) : dans l'ordre, doublons compris */
            Valeur e = liste_vide();
            size_t n = op, base_pile = pile.n - n;
            for (size_t k = 0; k < n; k++) {
                Valeur x = pile.v[base_pile + k];
                if (x.type == V_ABSENT) {
                    char *mp = message_absent(&x);
                    for (size_t q = k; q < n; q++) valeur_liberer(&pile.v[base_pile + q]);
                    pile.n = base_pile;
                    valeur_liberer(&e);
                    ok = echouer(diag, b, debut, mp);
                    break;
                }
                ensemble_gagner(&e, x);
            }
            if (!ok) break;
            pile.n = base_pile;
            empiler(&pile, e);
            break;
        }
        case I_RANG: {   /* « le 3e élément des étapes », « le premier », « le dernier » (§ 13.10) : le rang 1 est le premier */
            if (op >= 3) {   /* une tranche (3.48) : les n premiers, les n derniers, de a à b ; une nouvelle liste */
                Valeur b2 = op == 5 ? depiler(&pile) : valeur_nombre(dec_zero()), a1 = depiler(&pile), e = depiler(&pile);
                static const char *const TRANCHE[] = { "les 3 premiers éléments de", "les 3 derniers éléments de", "les éléments 2 à 4 de" };
                char *mp = NULL;
                long bornes[2] = { 0, 0 };
                if (e.type != V_ENSEMBLE)
                    mp = e.type == V_ABSENT ? message_absent(&e)
                         : grym_echec(ABSENCE(e.type), "« %s » se lit dans une liste ou un ensemble, pas dans %s.", TRANCHE[op - 3], nom_type(e.type));
                for (int q = 0; q < (op == 5 ? 2 : 1) && !mp; q++) {
                    const Valeur *k = q ? &b2 : &a1;
                    Decimal pl = dec_depuis_long(op == 5 ? 1 : 0);
                    if (k->type == V_ABSENT) mp = message_absent(k);
                    else if (k->type != V_NOMBRE || !dec_est_entier(&k->nombre) || dec_comparer(&k->nombre, &pl) < 0) {
                        char *x = k->type == V_NOMBRE ? dec_afficher(&k->nombre) : grym_dupliquer(nom_type(k->type));
                        mp = grym_echec("nombre", op == 5 ? "Un rang est un nombre entier à partir de 1, pas %s."
                                                  : "Un nombre d'éléments est un nombre entier positif ou nul, pas %s.", x);
                        free(x);
                    } else {
                        char *c = dec_canonique(&k->nombre);
                        const char *point = strchr(c, '.');
                        bornes[q] = (point ? (size_t)(point - c) : strlen(c)) > 15 ? RANG_ENORME : strtol(c, NULL, 10);
                        free(c);
                    }
                    dec_liberer(&pl);
                }
                size_t de = 0, jusqu = 0;   /* les éléments de « de » compris à « jusqu » exclu */
                if (!mp) {
                    const size_t lg = e.liste->n;
                    if (op == 5) {
                        if (bornes[0] > bornes[1])
                            mp = grym_echec("rang", "Les éléments %ld à %ld : la première borne dépasse la seconde.", bornes[0], bornes[1]);
                        else if ((size_t)bornes[1] > lg)
                            mp = lg ? grym_echec("rang", "Pas de %ld%s élément : il n'y en a que %lu.", bornes[1], bornes[1] == 1 ? "er" : "e", (unsigned long)lg)
                                    : grym_echec("rang", "Pas de %ld%s élément : la liste est vide.", bornes[1], bornes[1] == 1 ? "er" : "e");
                        else { de = (size_t)bornes[0] - 1; jusqu = (size_t)bornes[1]; }
                    } else {
                        const size_t nb = (size_t)bornes[0] > lg ? lg : (size_t)bornes[0];   /* une liste plus courte se rend entière */
                        de = op == 3 ? 0 : lg - nb;
                        jusqu = op == 3 ? nb : lg;
                    }
                }
                Valeur r = liste_vide();
                for (size_t q = de; q < jusqu && !mp; q++) ensemble_gagner(&r, valeur_copier(&e.liste->valeurs[q]));
                valeur_liberer(&b2);
                valeur_liberer(&a1);
                valeur_liberer(&e);
                if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
                empiler(&pile, r);
                break;
            }
            Valeur k = op ? valeur_nombre(dec_zero()) : depiler(&pile), e = depiler(&pile);
            char *mp = NULL;
            long r = 0;
            if (e.type != V_ENSEMBLE)
                mp = e.type == V_ABSENT ? message_absent(&e)
                     : grym_echec(ABSENCE(e.type), "« le 3e élément de » se lit dans une liste ou un ensemble, pas dans %s.", nom_type(e.type));
            else if (op == 0) {
                Decimal zero = dec_zero();
                if (k.type == V_ABSENT) mp = message_absent(&k);
                else if (k.type != V_NOMBRE || !dec_est_entier(&k.nombre) || dec_comparer(&k.nombre, &zero) <= 0) {
                    char *v = k.type == V_NOMBRE ? dec_afficher(&k.nombre) : grym_dupliquer(nom_type(k.type));
                    mp = grym_echec("nombre", "Un rang est un nombre entier à partir de 1, pas %s.", v);
                    free(v);
                } else {
                    char *c = dec_canonique(&k.nombre), *v = dec_afficher(&k.nombre);
                    const char *point = strchr(c, '.');
                    const size_t chiffres = point ? (size_t)(point - c) : strlen(c);
                    r = chiffres > 15 ? -1 : strtol(c, NULL, 10);
                    if (r < 0 || (size_t)r > e.liste->n) {
                        if (e.liste->n) mp = grym_echec("rang", "Pas de %s%s élément : il n'y en a que %lu.", v, r == 1 ? "er" : "e",
                                                           (unsigned long)e.liste->n);
                        else mp = grym_echec("rang", "Pas de %s%s élément : la liste est vide.", v, r == 1 ? "er" : "e");
                    }
                    free(c);
                    free(v);
                }
                dec_liberer(&zero);
            } else if (e.liste->n == 0)
                mp = grym_echec("rang", "Pas de %s élément : la liste est vide.", op == 1 ? "premier" : "dernier");
            Valeur x = mp ? valeur_nombre(dec_zero()) : valeur_copier(&e.liste->valeurs[op == 1 ? 0 : op == 2 ? e.liste->n - 1 : (size_t)r - 1]);
            valeur_liberer(&k);
            valeur_liberer(&e);
            if (mp) { valeur_liberer(&x); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, x);
            break;
        }
        case I_COMMANDE: {   /* « la sortie de la commande « p » [avec les a] » : sans shell, 30 s au plus (§ 15.10) */
            Valeur l = op ? depiler(&pile) : vi_absent(NULL), pr = depiler(&pile);
            m->irreversibles++;   /* 3.67 */
            char *mp = NULL;
            const char **args = NULL;
            char **a_liberer = NULL;
            size_t nb = 0;
            if (pr.type == V_ABSENT) mp = message_absent(&pr);
            else if (pr.type != V_TEXTE || !pr.texte || !*pr.texte) mp = grym_dupliquer("Le programme d'une commande est un texte, son nom : « rigctl ».");
            else if (op && l.type != V_ENSEMBLE) mp = grym_echec(ABSENCE(l.type), "Les arguments d'une commande sont une liste, pas %s.", nom_type(l.type));
            if (!mp && op) {
                nb = l.liste->n;
                args = grym_allouer((nb ? nb : 1) * sizeof *args);
                a_liberer = grym_allouer((nb ? nb : 1) * sizeof *a_liberer);
                for (size_t q = 0; q < nb && !mp; q++) {
                    const Valeur *x = &l.liste->valeurs[q];
                    a_liberer[q] = NULL;
                    if (x->type == V_TEXTE) args[q] = x->texte ? x->texte : "";
                    else if (x->type == V_NOMBRE) { a_liberer[q] = dec_canonique(&x->nombre); args[q] = a_liberer[q]; }
                    else mp = grym_echec(ABSENCE(x->type), "L'argument %lu d'une commande est un texte ou un nombre, pas %s.", (unsigned long)q + 1, nom_type(x->type));
                }
            }
            Valeur r = vi_absent(NULL);
            if (!mp && !m->iface.commande) mp = grym_dupliquer("Une commande se lance dans la console, l'atelier ou une application fabriquée, pas dans le navigateur.");
            else if (!mp) {
                char *sortie = NULL, *erreurs = NULL, *e = NULL;
                size_t taille = 0;
                int code = 0;
                if (!m->iface.commande(m->iface.contexte, pr.texte, args, nb, &sortie, &taille, &erreurs, &code, &e))
                    mp = e ? e : grym_formater("La commande « %s » n'a pas pu tourner.", pr.texte);
                else if (code != 0) {
                    char *ligne = erreurs ? grym_dupliquer(erreurs) : NULL;
                    if (ligne) { char *nl = strchr(ligne, '\n'); if (nl) *nl = 0; }
                    mp = ligne && *ligne ? grym_formater("La commande « %s » a échoué (code %d) : %s", pr.texte, code, ligne)
                                         : grym_formater("La commande « %s » a échoué (code %d).", pr.texte, code);
                    free(ligne);
                    free(e);
                } else if (!utf8_bien_forme((const unsigned char *)(sortie ? sortie : ""), taille))
                    mp = grym_formater("La sortie de la commande « %s » n'est pas un texte en UTF-8.", pr.texte);
                else {
                    char *t = grym_allouer(taille + 1);
                    if (taille) memcpy(t, sortie, taille);
                    t[taille] = 0;
                    valeur_liberer(&r);   /* vi_absent alloue : à libérer avant de la remplacer */
                    r = vi_texte_pris(t);
                }
                free(sortie);
                free(erreurs);
            }
            for (size_t q = 0; a_liberer && q < nb; q++) free(a_liberer[q]);
            free(a_liberer);
            free(args);
            valeur_liberer(&l);
            valeur_liberer(&pr);
            if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, r);
            break;
        }
        case I_CONNEXION: {   /* « Les utilisateurs se connectent. » (3.17) : personne dans un scénario ; une fois */
            if (m->scenario || m->connecte) break;
            int f = 0;
            char *p = connecter(m, sortie, cadres, &f);
            if (p) { if (f) fatal = 1; ok = echouer(diag, b, debut, p); }
            break;
        }
        case I_POSTES: {   /* « le service à plusieurs postes » (3.18) : l'aiguilleur le dit à ses sessions */
            const char *s = getenv("GRYM_SESSION");
            empiler(&pile, vi_booleen(s && *s));
            break;
        }
        case I_CONNECTE:   /* « l'utilisateur connecté » (3.17) */
            empiler(&pile, m->connecte ? vi_objet(m->connecte) : vi_absent(NULL));
            break;
        case I_NATIF: {   /* « la fonction C « f » » (3.14, § 21.10) : « n␟bibliothèque␟fonction » */
            const char *dn = b->constantes[op].texte;
            const char *s1 = strchr(dn, '\x1f'), *s2 = s1 ? strchr(s1 + 1, '\x1f') : NULL;
            size_t nb = (size_t)strtoul(dn, NULL, 10);
            if (!s1 || !s2 || nb > pile.n) { ok = echouer(diag, b, debut, grym_dupliquer("Appel natif mal formé.")); break; }
            char *bib = grym_allouer((size_t)(s2 - s1));
            memcpy(bib, s1 + 1, (size_t)(s2 - s1 - 1));
            bib[s2 - s1 - 1] = 0;
            Valeur *args = &pile.v[pile.n - nb];
            Valeur r;
            memset(&r, 0, sizeof r);
            r.type = V_ABSENT;
            char *mp = natif_appeler(m, bib, s2 + 1, args, nb, &r);
            free(bib);
            for (size_t q = 0; q < nb; q++) { Valeur x = depiler(&pile); valeur_liberer(&x); }
            if (mp) { ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, r);
            break;
        }
        case I_PRESSE_PAPIERS:   /* « le presse-papiers » (3.75) : le dernier texte copié dans le scénario, ou absent */
            empiler(&pile, m->copie ? vi_texte_pris(grym_dupliquer(m->copie)) : vi_absent(NULL));
            break;
        case I_DOCUMENTS_SORTIS: {   /* « les documents sortis » (3.09) : leurs titres, une liste */
            Valeur r = liste_vide();
            for (size_t k = 0; k < m->nb_documents; k++) ensemble_gagner(&r, vi_texte_pris(grym_dupliquer(m->documents[k])));
            empiler(&pile, r);
            break;
        }
        case I_GESTE: {   /* un geste préparé (3.08) : rangé, joué par l'écran simulé à l'ouverture */
            const char *d = b->constantes[op].texte;
            const int forme = atoi(d);
            if (forme == 15) {   /* « On dépose le fichier « f » dans « d ». » (3.54) : « 15␟ligne␟drapeau␟clé␟fichier » */
                const char *g1 = strchr(d, '\x1f'), *g2 = g1 ? strchr(g1 + 1, '\x1f') : NULL, *g3 = g2 ? strchr(g2 + 1, '\x1f') : NULL;
                const char *g4 = g3 ? strchr(g3 + 1, '\x1f') : NULL;
                if (!g4) { ok = echouer(diag, b, debut, grym_dupliquer("GESTE : dépôt mal formé.")); fatal = 1; break; }
                char *erreur = NULL;
                Fichier *f = lire_fichier(m, g4 + 1, &erreur);   /* le disque n'est que lu : rien n'est écrit nulle part */
                if (!f) { ok = echouer(diag, b, debut, erreur); break; }
                char *reel = chemin_effectif(m, g4 + 1), modifie[21];
                EntreeDossier e;
                instant_iso_utc(grym_etat_fichier(reel, &e) ? e.modifie : 0, modifie);
                free(reel);
                oublier_arrivee(m);
                m->arrivee_cle = grym_formater("%.*s", (int)(g4 - g3 - 1), g3 + 1);
                m->arrivee_nom = grym_dupliquer(f->nom);
                m->arrivee_taille = (long long)f->taille;
                m->arrivee_modifie = grym_dupliquer(modifie);
                m->arrivee_fichier = f;
                m->attente_suivie = g2[1] == 'v';
                break;
            }
            if (forme >= 11 && forme <= 14) {   /* les gestes du temps (3.52) : « forme␟ligne␟drapeau␟clés ou texte » */
                const char *g1 = strchr(d, '\x1f'), *g2 = g1 ? strchr(g1 + 1, '\x1f') : NULL, *g3 = g2 ? strchr(g2 + 1, '\x1f') : NULL;
                const int suivi = g2 && g2[1] == 'v';
                const char *reste = g3 ? g3 + 1 : "";
                char *probleme = NULL;
                if (forme == 13) {   /* « On voit l'échec « … ». » : le plus ancien échec non lu doit contenir ce texte */
                    if (!m->nb_echecs_scenario)
                        probleme = grym_formater("Aucune échéance n'a échoué : « %s » était attendu.", reste);
                    else if (!strstr(m->echecs_scenario[0].motif, reste))
                        probleme = grym_formater("L'échéance « %s » a échoué avec « %s », pas « %s ».", m->echecs_scenario[0].phrase,
                                                 m->echecs_scenario[0].motif, reste);
                    else {
                        retirer_premier_echec(m);
                        if (!suivi && m->nb_echecs_scenario) probleme = echec_non_vu(&m->echecs_scenario[0]);
                    }
                    if (probleme) ok = echouer(diag, b, debut, probleme);
                    break;
                }
                Valeur vh = depiler(&pile), vd = depiler(&pile);
                const int bon = vd.type == V_DATE && vh.type == V_HEURE;
                const Moment vise = { vd.jours, (int)vh.jours };
                const int vd_date = vd.type == V_DATE;
                valeur_liberer(&vh);
                valeur_liberer(&vd);
                if (!bon) {
                    probleme = forme == 14 ? grym_dupliquer(vd_date ? "« On est le … à … » attend une heure : « On est le 15.03.2027 à 6:00. »"
                                                                    : "« On est le … » attend une date : « On est le 15.03.2027. »")
                             : forme == 11 ? grym_dupliquer("« On attend jusqu'au … à … » attend une date et une heure : « On attend jusqu'au 15.03.2027 à 7:05. »")
                                           : grym_dupliquer("« On rallume l'ordinateur le … à … » attend une date et une heure : « On rallume l'ordinateur le 19.03.2027 à 9:00. »");
                    ok = echouer(diag, b, debut, probleme);
                    break;
                }
                time_t t = 0;
                if (!moment_instant(vise, &t)) {
                    ok = echouer(diag, b, debut, grym_dupliquer("Ce moment est hors de ce que l'horloge de l'ordinateur sait compter."));
                    break;
                }
                lire_cles_scenario(m, reste);
                if (forme == 14) {   /* « On est le … à … » : l'horloge du scénario, et la naissance des échéances */
                    regler_horloge(m, t, &aujourdhui, &maintenant);
                    if (m->nb_cles_scenario && m->base) probleme = noter_naissances(m, t);
                    if (probleme) { ok = echouer(diag, b, debut, probleme); fatal = 1; }
                    break;
                }
                if (m->minute_fixe < 0) {
                    ok = echouer(diag, b, debut, grym_formater("« %s » part d'un moment connu : écris d'abord « On est le 15.03.2027 à 6:00. ».",
                                                               forme == 11 ? "On attend" : "On rallume l'ordinateur"));
                    break;
                }
                if (t < m->horloge) {
                    Moment ici;
                    char *c = moment_local(m->horloge, &ici) ? moment_en_clair(ici) : grym_dupliquer("?");
                    char *a2 = moment_en_clair(vise);
                    probleme = grym_formater("Le %s est avant le moment du scénario, le %s : le temps ne recule pas.", a2, c);
                    free(a2);
                    free(c);
                    ok = echouer(diag, b, debut, probleme);
                    break;
                }
                probleme = preparer_attente(m, t, forme == 12);
                if (probleme) { ok = echouer(diag, b, debut, probleme); break; }
                m->fin_horloge = t;
                m->attente_suivie = suivi;
                if (forme == 12) regler_horloge(m, t, &aujourdhui, &maintenant);   /* l'ordinateur se rallume à ce moment */
                break;
            }
            if (forme == 10) {   /* « On est le 15.03.2027. » (3.21) : aujourd'hui, pour la suite du scénario */
                Valeur vj = depiler(&pile);
                if (vj.type != V_DATE) {
                    valeur_liberer(&vj);
                    ok = echouer(diag, b, debut, grym_dupliquer("« On est le … » attend une date : « On est le 15.03.2027. »"));
                    break;
                }
                aujourdhui = m->jour_fixe = vj.jours;
                if (m->minute_fixe >= 0) {   /* sans « à », l'heure redevient celle de l'horloge (3.52) */
                    m->minute_fixe = -1;
                    time_t t = time(NULL);
                    struct tm *l = localtime(&t);
                    maintenant = l ? l->tm_hour * 60L + l->tm_min : 0;
                }
                valeur_liberer(&vj);   /* une date porte un décimal vide : il fuyait (3.21) */
                break;
            }
            const char *s1 = strchr(d, '\x1f'), *s2 = s1 ? strchr(s1 + 1, '\x1f') : NULL, *s3 = s2 ? strchr(s2 + 1, '\x1f') : NULL;
            /* un créneau (7) : la date, l'heure ; un déplacement (8) : l'objet, la date, l'heure (3.12) */
            const int en_temps = forme == 18 || forme == 19 || forme == 20 || forme == 21;   /* la ligne de temps (3.69) : l'objet, puis deux entiers ; 20 : « On fond » (3.124) ; 21 : une image clé (3.151) */
            Valeur vh = forme == 7 || forme == 8 || en_temps ? depiler(&pile) : vi_absent(NULL);
            Valeur vd = forme == 7 || forme == 8 || en_temps ? depiler(&pile) : vi_absent(NULL);
            Valeur val = forme == 1 || forme == 2 || forme == 8 || en_temps ? depiler(&pile) : vi_absent(NULL);
            char *quand = NULL;
            if (en_temps) {
                long premier = 0, second = 0;
                if (vd.type != V_NOMBRE || vh.type != V_NOMBRE || !dec_en_long_borne(&vd.nombre, -2000000000L, 2000000000L, &premier)
                    || !dec_en_long_borne(&vh.nombre, -2000000000L, 2000000000L, &second)) {
                    valeur_liberer(&vh); valeur_liberer(&vd); valeur_liberer(&val);
                    ok = echouer(diag, b, debut, grym_dupliquer(forme == 21
                        ? "Une image clé se compte en images, des nombres entiers : « de l'image clé 12 à l'image clé 40 »."
                        : forme == 20
                        ? "Un fondu se compte en images, des nombres entiers : « de 30 images en entrée et de 0 en sortie »."
                        : "Sur une ligne de temps, une image et une piste sont des nombres entiers : « à l'image 120 de la piste 2 »."));
                    break;
                }
                /* déplacer : l'image puis la piste, rangées « piste|début » ; retailler : « début|durée » ; fondre :
                   « entrée|sortie » (3.124) */
                quand = forme == 18 ? grym_formater("%ld|%ld", second, premier) : grym_formater("%ld|%ld", premier, second);
            }
            if ((forme == 7 || forme == 8) && (vd.type != V_DATE || vh.type != V_HEURE)) {
                valeur_liberer(&vh); valeur_liberer(&vd); valeur_liberer(&val);
                ok = echouer(diag, b, debut, grym_dupliquer("Un créneau d'agenda est une date et une heure : « du 05.11.2026 à 10:30 »."));
                break;
            }
            if (forme == 7 || forme == 8) {
                char *td = texte_valeur(m, &vd), *th = texte_valeur(m, &vh);
                quand = grym_formater("%s|%s", td, th);
                free(td);
                free(th);
            }
            valeur_liberer(&vh);
            valeur_liberer(&vd);
            if (!s3) { valeur_liberer(&val); free(quand); break; }
            if (m->nb_gestes == m->cap_gestes) {
                m->cap_gestes = m->cap_gestes ? 2 * m->cap_gestes : 8;
                Geste *ng = grym_allouer(m->cap_gestes * sizeof *ng);
                if (m->nb_gestes) memcpy(ng, m->gestes, m->nb_gestes * sizeof *ng);
                free(m->gestes);
                m->gestes = ng;
            }
            Geste *g = &m->gestes[m->nb_gestes++];
            g->sorte = forme;
            g->ligne = atoi(s1 + 1);
            g->ecran = grym_formater("%.*s", (int)(s3 - s2 - 1), s2 + 1);
            g->element = s3[1] ? grym_dupliquer(s3 + 1) : NULL;
            g->v = val;
            g->quand = quand;
            break;
        }
        case I_VERIFIER: {   /* « Vérifier que … » (§ 9.7) : fausse, le scénario échoue, avec la ligne et la condition */
            Valeur v = depiler(&pile);
            char *mp = NULL;
            if (v.type == V_ABSENT) mp = message_absent(&v);
            else if (v.type != V_BOOLEEN) mp = grym_echec(ABSENCE(v.type), "« Vérifier que » attend vrai ou faux, pas %s.", nom_type(v.type));
            else if (!v.vrai) mp = grym_formater("Vérification fausse : %s.", b->constantes[op].texte);
            valeur_liberer(&v);
            if (mp) ok = echouer(diag, b, debut, mp);
            break;
        }
        case I_MINUTERIE:   /* l'intervalle de la minuterie, pour l'attente qui suit (3.03) */
            m->minuterie = (long)op;
            break;
        case I_LIGNES: {   /* « les lignes de x » : d'un texte, ou d'un fichier en UTF-8 (§ 15.9) */
            if (op >= 1 && op <= 3) {   /* « les segments de x » (3.39), « les voix de x » (3.40) : un son ; des textes JSON */
                long nombre = 0;
                char *mp = NULL;
                if (op == 3) {   /* « les 3 voix de x » : le nombre de personnes */
                    Valeur k = depiler(&pile);
                    if (k.type != V_NOMBRE || !dec_en_long_borne(&k.nombre, 1, 20, &nombre))
                        mp = grym_echec(ABSENCE(k.type), "Le nombre de voix est un nombre entier de 1 à 20.");
                    valeur_liberer(&k);
                }
                Valeur x = depiler(&pile);
                const char *quoi = op == 1 ? "segments" : "voix";
                if (mp) ;
                else if (x.type == V_ABSENT) mp = message_absent(&x);
                else if (x.type != V_FICHIER)
                    mp = grym_echec(NULL, "« les %s de » se lisent dans un son, pas dans %s.", quoi, nom_type(x.type));
                Valeur r = liste_vide();
                if (!mp && (op == 1 ? m->iface.transcrire_segments != NULL : m->iface.separer_voix != NULL)) {
                    if (!x.fichier->octets) { char *e = NULL; base_fichier_lire(x.fichier, &e); free(e); }
                    char *err = NULL;
                    char *js = !x.fichier->octets ? NULL
                             : op == 1 ? m->iface.transcrire_segments(m->iface.contexte, x.fichier->octets, x.fichier->taille, &err)
                             : m->iface.separer_voix(m->iface.contexte, x.fichier->octets, x.fichier->taille, nombre, &err);
                    if (op != 1 && !js && err)   /* les voix : l'échec se dit, et se rattrape (3.40) */
                        mp = grym_echec(NULL, "Les voix ne se séparent pas : %s", err);
                    free(err);   /* les segments, comme « la transcription de x » : un son que l'interface ne transcrit pas, rien */
                    err = NULL;
                    Json *j = js ? json_lire(js, strlen(js), &err) : NULL;
                    free(err);
                    free(js);
                    if (j && j->type == JSON_TABLEAU)
                        for (size_t q = 0; q < j->nb; q++) {
                            Chaine c = {0};
                            json_ecrire(&c, j->elements[q]);
                            ensemble_gagner(&r, vi_texte_pris(chaine_rendre(&c)));
                        }
                    json_liberer(j);
                }
                valeur_liberer(&x);
                if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
                empiler(&pile, r);
                break;
            }
            Valeur x = depiler(&pile);
            char *mp = NULL;
            const char *s = NULL;
            size_t n = 0;
            if (x.type == V_ABSENT) mp = message_absent(&x);
            else if (x.type == V_TEXTE) { s = x.texte ? x.texte : ""; n = strlen(s); }
            else if (x.type == V_FICHIER) {
                if (!x.fichier->octets) { char *e = NULL; base_fichier_lire(x.fichier, &e); free(e); }
                if (!x.fichier->octets || !utf8_bien_forme(x.fichier->octets, x.fichier->taille))
                    mp = grym_formater("Le fichier « %s » n'est pas un texte en UTF-8.", x.fichier->nom ? x.fichier->nom : "");
                else { s = (const char *)x.fichier->octets; n = x.fichier->taille; }
            } else mp = grym_echec(ABSENCE(x.type), "« les lignes de » se lisent dans un texte ou un fichier, pas dans %s.", nom_type(x.type));
            Valeur r = valeur_nombre(dec_zero());
            if (!mp) {
                valeur_liberer(&r);
                r = liste_vide();
                if (n >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF) { s += 3; n -= 3; }   /* BOM */
                size_t d = 0;
                while (d < n) {
                    size_t f = d;
                    while (f < n && s[f] != '\n') f++;
                    size_t l = f - d;
                    if (l && s[d + l - 1] == '\r') l--;
                    char *ligne = grym_allouer(l + 1);
                    memcpy(ligne, s + d, l);
                    ligne[l] = 0;
                    ensemble_gagner(&r, vi_texte_pris(ligne));
                    d = f + 1;
                }
            }
            valeur_liberer(&x);
            if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, r);
            break;
        }
        case I_JSON: {   /* « le JSON de x » (§ 15.9) */
            Valeur x = depiler(&pile);
            Chaine c = {0};
            char *mp = json_de_valeur(&c, &x, 0);
            valeur_liberer(&x);
            if (mp) { free(chaine_rendre(&c)); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, vi_texte_pris(chaine_rendre(&c)));
            break;
        }
        case I_PERMIS: {   /* une variable d'un type nommé : sa valeur, l'une des permises (§ 16.16) */
            const char *d = b->constantes[op].texte, *sep = strchr(d, '\x1d');
            const Valeur *v = &pile.v[pile.n - 1];
            if (d[0] == '\x1c') {   /* un type simple : « ␜nombre␜total » (3.00) */
                const char *s2 = strchr(d + 1, '\x1c');
                if (!s2) break;
                static const struct { const char *nom; TypeValeur t; const char *un; } T[] = {
                    { "texte", V_TEXTE, "un texte" }, { "nombre", V_NOMBRE, "un nombre" }, { "date", V_DATE, "une date" },
                    { "heure", V_HEURE, "une heure" }, { "vrai ou faux", V_BOOLEEN, "vrai ou faux" } };
                const size_t lt = (size_t)(s2 - d - 1);
                int bon = 1;
                for (size_t q = 0; q < sizeof T / sizeof *T; q++)
                    if (strlen(T[q].nom) == lt && strncmp(T[q].nom, d + 1, lt) == 0) bon = v->type == T[q].t;
                if (bon) break;
                if (v->type == V_ABSENT) { ok = echouer(diag, b, debut, message_absent(v)); break; }
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(v->type), "« %s » est déclaré (%.*s) : il ne reçoit pas %s.", s2 + 1, (int)lt, d + 1,
                                                           nom_type(v->type)));
                break;
            }
            if (!sep) break;
            if (v->type == V_ABSENT) { ok = echouer(diag, b, debut, message_absent(v)); break; }
            if (v->type == V_TEXTE && valeur_permise(sep + 1, v->texte ? v->texte : "")) break;
            char *l = lister_valeurs_dites(m, sep + 1);
            char *x = v->type == V_TEXTE ? message_citer(m->langue_rendu, v->texte ? v->texte : "") : texte_valeur(m, v);
            ok = echouer(diag, b, debut, grym_dire(m->langue_rendu, "%s n'est pas une valeur permise de « %.*s » : %s.", x,
                                                   (int)(sep - d), d, l));
            free(l);
            free(x);
            break;
        }
        case I_TRIER: {   /* « les notes triées [par ordre décroissant] », « triés par nom [décroissant] » (§ 13.12) */
            Valeur champ = op & 6 ? depiler(&pile) : vi_absent(NULL), l = depiler(&pile);   /* op & 4 : la liste des clés (2.97) */
            char *mp = NULL;
            const char *nc = !(op & 4) && champ.type == V_TEXTE && champ.texte ? champ.texte : NULL;
            if (l.type == V_ABSENT) mp = message_absent(&l);
            else if (l.type != V_ENSEMBLE) mp = grym_echec(ABSENCE(l.type), "Seule une liste ou un ensemble se trie, pas %s.", nom_type(l.type));
            const size_t n = mp ? 0 : l.liste->n;
            const Valeur **cles = grym_allouer((n ? n : 1) * sizeof *cles);
            if (!mp && (op & 4) && (champ.type != V_ENSEMBLE || champ.liste->n != n))
                mp = grym_dupliquer("TRIER : les clés ne correspondent pas à la liste.");   /* le compilateur les fait : ne doit pas arriver */
            for (size_t q = 0; q < n && !mp; q++) {
                const Valeur *x = op & 4 ? &champ.liste->valeurs[q] : &l.liste->valeurs[q];
                if (nc) {   /* par un champ : un objet qui l'a */
                    size_t k = 0;
                    if (x->type == V_OBJET) while (k < x->objet->classe->nb_champs && strcmp(x->objet->classe->champs[k], nc) != 0) k++;
                    if (x->type != V_OBJET || k == x->objet->classe->nb_champs)
                        mp = grym_formater("« %s » : l'élément %lu n'a pas ce champ.", nc, (unsigned long)q + 1);
                    else if (!x->objet->definis[k] || x->objet->champs[k].type == V_ABSENT)
                        mp = grym_echec("absence", "Le champ « %s » est absent : vérifie-le d'abord avec « est présent ».", nc);
                    else x = &x->objet->champs[k];
                }
                if (mp) break;
                if (x->type == V_ABSENT) { mp = message_absent(x); break; }
                if (x->type != V_NOMBRE && x->type != V_TEXTE && x->type != V_DATE && x->type != V_HEURE)
                    mp = grym_echec(ABSENCE(x->type), "Tri impossible : %s ne se trie pas.", nom_type(x->type));
                else if (q && x->type != cles[0]->type)
                    mp = grym_echec(ABSENCE_2(cles[0]->type, x->type), "Tri impossible : %s et %s ne se comparent pas.", nom_type(cles[0]->type), nom_type(x->type));
                cles[q] = x;
            }
            Valeur r = valeur_nombre(dec_zero());
            if (!mp) {
                size_t *idx = grym_allouer((n ? n : 1) * sizeof *idx), *tmp = grym_allouer((n ? n : 1) * sizeof *tmp);
                for (size_t q = 0; q < n; q++) idx[q] = q;
                trier_indices(idx, tmp, 0, n, cles, (int)(op & 1));
                valeur_liberer(&r);
                r = liste_vide();
                for (size_t q = 0; q < n; q++) ensemble_gagner(&r, valeur_copier(&l.liste->valeurs[idx[q]]));
                free(idx);
                free(tmp);
            }
            free(cles);
            valeur_liberer(&champ);
            valeur_liberer(&l);
            if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, r);
            break;
        }
        case I_MATH: {   /* la racine carrée, le plus grand, le plus petit, la somme, la moyenne (§ 3.7) */
            const unsigned forme = op & 7;
            const size_t n = op >> 3;
            const size_t base_pile = pile.n - n;
            Valeur *v = &pile.v[base_pile];
            char *mp = NULL;
            Valeur r = valeur_nombre(dec_zero());
            for (size_t q = 0; q < n && !mp; q++) if (v[q].type == V_ABSENT) mp = message_absent(&v[q]);
            if (!mp && forme == 0) {   /* la racine carrée */
                if (v[0].type != V_NOMBRE) mp = grym_echec(ABSENCE(v[0].type), "La racine carrée se calcule d'un nombre : la valeur est %s.", nom_type(v[0].type));
                else {
                    Decimal x;
                    if (dec_racine(&v[0].nombre, &x) != DEC_OK) {
                        char *t = dec_afficher(&v[0].nombre);
                        mp = grym_echec("nombre", "La racine carrée de %s n'existe pas : un nombre négatif n'a pas de racine carrée réelle.", t);
                        free(t);
                    } else { valeur_liberer(&r); r = valeur_nombre(x); }
                }
            } else if (!mp && (forme == 1 || forme == 2)) {   /* le plus grand, le plus petit de a et de b… */
                size_t meilleur = 0;
                for (size_t q = 0; q < n && !mp; q++) {
                    if (v[q].type != V_NOMBRE && v[q].type != V_DATE && v[q].type != V_HEURE)
                        mp = grym_echec(ABSENCE(v[q].type), "Seuls des nombres, des dates ou des heures se comparent par ordre : la valeur est %s.",
                                           nom_type(v[q].type));
                    else if (q && v[q].type != v[0].type)
                        mp = grym_echec(ABSENCE_2(v[0].type, v[q].type), "Comparaison impossible entre %s et %s.", nom_type(v[0].type), nom_type(v[q].type));
                    else if (q) {
                        const int c = v[q].type != V_NOMBRE ? (v[q].jours > v[meilleur].jours) - (v[q].jours < v[meilleur].jours)
                                                           : dec_comparer(&v[q].nombre, &v[meilleur].nombre);
                        if (forme == 1 ? c > 0 : c < 0) meilleur = q;
                    }
                }
                if (!mp) { valeur_liberer(&r); r = valeur_copier(&v[meilleur]); }
            } else if (!mp) {   /* sur une liste ou un ensemble */
                static const char *const QUOI[] = { "", "", "", "La somme", "La moyenne", "Le plus grand élément", "Le plus petit élément" };
                if (v[0].type != V_ENSEMBLE) mp = grym_echec(ABSENCE(v[0].type), "%s se lit dans une liste ou un ensemble, pas dans %s.",
                                                             QUOI[forme], nom_type(v[0].type));
                else {
                    const Liste *l = v[0].liste;
                    if (l->n == 0 && forme != 3) mp = grym_echec("absence", "%s d'une liste vide n'existe pas.", QUOI[forme]);
                    size_t meilleur = 0;
                    Decimal somme = dec_zero();
                    for (size_t q = 0; q < l->n && !mp; q++) {
                        const Valeur *x = &l->valeurs[q];
                        if (forme <= 4) {
                            if (x->type != V_NOMBRE) {
                                char *t = texte_valeur(m, x);
                                mp = grym_echec(ABSENCE(x->type), "%s d'une liste : « %s » est %s, pas un nombre.", QUOI[forme], t, nom_type(x->type));
                                free(t);
                            } else {
                                Decimal s2;
                                if (dec_addition(&somme, &x->nombre, &s2) != DEC_OK) mp = message_statut(DEC_TROP_GRAND);
                                else { dec_liberer(&somme); somme = s2; }
                            }
                        } else if (x->type != V_NOMBRE && x->type != V_DATE && x->type != V_HEURE)
                            mp = grym_echec(ABSENCE(x->type), "Seuls des nombres, des dates ou des heures se comparent par ordre : la valeur est %s.", nom_type(x->type));
                        else if (q && x->type != l->valeurs[0].type)
                            mp = grym_echec(ABSENCE_2(l->valeurs[0].type, x->type), "Comparaison impossible entre %s et %s.",
                                            nom_type(l->valeurs[0].type), nom_type(x->type));
                        else if (q) {
                            const Valeur *y = &l->valeurs[meilleur];
                            const int c = x->type != V_NOMBRE ? (x->jours > y->jours) - (x->jours < y->jours) : dec_comparer(&x->nombre, &y->nombre);
                            if (forme == 5 ? c > 0 : c < 0) meilleur = q;
                        }
                    }
                    if (!mp && forme == 3) { valeur_liberer(&r); r = valeur_nombre(somme); somme = dec_zero(); }
                    else if (!mp && forme == 4) {
                        Decimal nb = dec_depuis_long((long)l->n), moy;
                        const StatutDecimal st = dec_division(&somme, &nb, &moy);
                        dec_liberer(&nb);
                        if (st != DEC_OK) mp = message_statut(st);
                        else { valeur_liberer(&r); r = valeur_nombre(moy); }
                    } else if (!mp) { valeur_liberer(&r); r = valeur_copier(&l->valeurs[meilleur]); }
                    dec_liberer(&somme);
                }
            }
            for (size_t q = 0; q < n; q++) valeur_liberer(&v[q]);
            pile.n = base_pile;
            if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, r);
            break;
        }
        case I_COURRIEL: {   /* « Envoyer un courriel à a, avec l'objet o, depuis m, et le texte t. » (§ 22.27) */
            Valeur t = depiler(&pile), mess = depiler(&pile), o = depiler(&pile), a = depiler(&pile);
            m->irreversibles++;   /* 3.67 */
            char *mp = NULL;
            static const char *const CHAMPS[] = { "adresse de courriel", "serveur de courriel", "compte de courriel", "clé de courriel" };
            const char *v[4] = { NULL, NULL, NULL, NULL };
            const Valeur *tous[3] = { &a, &o, &t };
            for (int q = 0; q < 3 && !mp; q++)
                if (tous[q]->type == V_ABSENT) mp = message_absent(tous[q]);
                else if (tous[q]->type != V_TEXTE)
                    mp = grym_echec(ABSENCE(tous[q]->type), "%s d'un courriel est un texte, pas %s.", q == 0 ? "L'adresse" : q == 1 ? "L'objet" : "Le texte",
                                       nom_type(tous[q]->type));
            if (!mp && mess.type == V_OBJET && !charger(m, mess.objet, &mp)) {   /* un objet retrouvé : ses champs (3.65) */ }
            else if (!mp && mess.type != V_OBJET)
                mp = grym_echec(ABSENCE(mess.type), "La messagerie d'un courriel est un objet, avec ses champs « adresse de courriel », « serveur de "
                                   "courriel », « compte de courriel » et « clé de courriel », pas %s.", nom_type(mess.type));
            size_t rang[4] = { 0, 0, 0, 0 };
            for (int q = 0; q < 4 && !mp; q++) {   /* la forme de la messagerie d'abord, ses valeurs ensuite */
                const struct ClasseVM *cl = mess.objet->classe;
                size_t k = 0;
                while (k < cl->nb_champs && strcmp(cl->champs[k], CHAMPS[q]) != 0) k++;
                if (k == cl->nb_champs) mp = grym_formater("La messagerie n'a pas de champ « %s ».", CHAMPS[q]);
                else if (q == 3 && !type_secret(cl->types[k]))
                    mp = grym_dupliquer("« clé de courriel » est un secret : écris « une clé de courriel (secret) ».");
                rang[q] = k;
            }
            for (int q = 0; q < 4 && !mp; q++) {
                const size_t k = rang[q];
                if (!mess.objet->definis[k] || mess.objet->champs[k].type != V_TEXTE || !mess.objet->champs[k].texte)
                    mp = grym_formater("Le champ « %s » de la messagerie est vide.", CHAMPS[q]);
                else v[q] = mess.objet->champs[k].texte;
            }
            if (!mp) {
                const char *ad = a.texte ? a.texte : "";
                if (!strchr(ad, '@') || strpbrk(ad, " \t\r\n<>"))
                    mp = grym_formater("« %s » n'est pas une adresse de courriel.", ad);
                else if (strpbrk(v[0], " \t\r\n<>") || !strchr(v[0], '@'))
                    mp = grym_formater("L'adresse de courriel de la messagerie, « %s », n'en est pas une.", v[0]);
                else if (o.texte && strpbrk(o.texte, "\r\n")) mp = grym_dupliquer("L'objet d'un courriel tient sur une ligne.");
                else if (!m->iface.courriel)
                    mp = grym_dupliquer("Un courriel s'envoie dans l'atelier ou dans une application fabriquée.");
                else {
                    char *e = NULL;
                    if (!m->iface.courriel(m->iface.contexte, v[1], v[2], v[3], v[0], ad, o.texte ? o.texte : "", t.texte ? t.texte : "", &e))
                        mp = e ? e : grym_dupliquer("Le courriel n'est pas parti.");
                }
            }
            valeur_liberer(&t);
            valeur_liberer(&mess);
            valeur_liberer(&o);
            valeur_liberer(&a);
            if (mp) ok = echouer(diag, b, debut, mp);
            break;
        }
        case I_SORTE_ECHEC:   /* « la sorte de l'échec » (§ 18.2) */
            empiler(&pile, vi_texte(m->sorte_echec ? m->sorte_echec : "autre"));
            break;
        case I_RELANCER: {   /* aucun bloc ne convient : l'échec remonte, sorte et position d'origine comprises (§ 18.2) */
            Valeur s = depiler(&pile), mo = depiler(&pile);
            free(m->sorte_relancee);
            m->sorte_relancee = grym_dupliquer(s.type == V_TEXTE && s.texte ? s.texte : "autre");
            m->sorte_fixee = m->sorte_relancee;
            ok = echouer(diag, b, debut, grym_dupliquer(mo.type == V_TEXTE && mo.texte ? mo.texte : ""));
            if (m->echec_traduit) grym_traduit_poser(diag->message);   /* 3.148 : traduit, il le reste en remontant */
            if (m->echec_ligne) {
                diag->ligne = m->echec_ligne;
                diag->colonne = m->echec_colonne;
                free(diag->fichier);
                diag->fichier = m->echec_fichier ? grym_dupliquer(m->echec_fichier) : NULL;
            }
            valeur_liberer(&s);
            valeur_liberer(&mo);
            break;
        }
        case I_TABLE: {   /* « la table où « a » vaut 1 et « b » vaut 2 », « une table vide » (§ 13.11) */
            Valeur nom = depiler(&pile);
            const size_t n = 2 * (size_t)op, base_pile = pile.n - n;
            Valeur e = table_vide();
            char *mp = NULL;
            for (size_t k = 0; k < n; k += 2) {
                Valeur *x = &pile.v[base_pile + k], *y = &pile.v[base_pile + k + 1];
                if (!mp && (x->type == V_ABSENT || y->type == V_ABSENT)) mp = message_absent(x->type == V_ABSENT ? x : y);
                else if (!mp && table_rang(&e, x) >= 0) {
                    char *c = cle_ecrite(m, x);
                    mp = grym_echec("clé", "%s est déjà une clé des %s.", c, nom.texte ? nom.texte : "");
                    free(c);
                }
                if (mp) { valeur_liberer(x); valeur_liberer(y); }
                else table_ajouter(&e, *x, *y);
            }
            pile.n = base_pile;
            valeur_liberer(&nom);
            if (mp) { valeur_liberer(&e); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, e);
            break;
        }
        case I_TABLE_LIRE: {   /* « la valeur de « CQ » dans les compteurs » (§ 13.11) */
            Valeur nom = depiler(&pile), e = depiler(&pile), x = depiler(&pile);
            char *mp = NULL;
            long k = -1;
            if (x.type == V_ABSENT) mp = message_absent(&x);
            else if (e.type != V_TABLE) mp = grym_echec(ABSENCE(e.type), "« la valeur de » se lit dans une table, pas dans %s.", nom_type(e.type));
            else if ((k = table_rang(&e, &x)) < 0) {
                char *c = cle_ecrite(m, &x);
                mp = grym_echec("clé", "%s n'est pas une clé des %s.", c, nom.texte ? nom.texte : "");
                free(c);
            }
            Valeur r = mp ? valeur_nombre(dec_zero()) : valeur_copier(&e.liste->valeurs[k + 1]);
            valeur_liberer(&nom);
            valeur_liberer(&e);
            valeur_liberer(&x);
            if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, r);
            break;
        }
        case I_TABLE_ECRIRE: {   /* « Dans les t, k vaut v. » (0), « devient » (1), « Les t perdent k. » (2) (§ 13.11) */
            Valeur nom = op == 2 ? vi_absent(NULL) : depiler(&pile);
            Valeur v = op == 2 ? vi_absent(NULL) : depiler(&pile);
            Valeur x = depiler(&pile), e = depiler(&pile);
            char *mp = NULL;
            const char *n = nom.type == V_TEXTE && nom.texte ? nom.texte : "";
            if (e.type != V_TABLE) mp = grym_echec(ABSENCE(e.type), "Seule une table a des clés, pas %s.", nom_type(e.type));
            else if (x.type == V_ABSENT) mp = message_absent(&x);
            else if (op != 2 && v.type == V_ABSENT) mp = message_absent(&v);
            if (!mp) {
                const long k = table_rang(&e, &x);
                char *c = cle_ecrite(m, &x);
                if (op == 0 && k >= 0)
                    mp = grym_echec("clé", "%s est déjà une clé des %s. Pour changer sa valeur, écris : Dans les %s, %s devient …", c, n, n, c);
                else if (op == 1 && k < 0)
                    mp = grym_echec("clé", "%s n'est pas une clé des %s. Pour l'ajouter, écris : Dans les %s, %s vaut …", c, n, n, c);
                else if (op == 0) { table_ajouter(&e, x, v); x = vi_absent(NULL); v = vi_absent(NULL); }
                else if (op == 1) {
                    ensemble_seul(&e);
                    valeur_liberer(&e.liste->valeurs[k + 1]);
                    e.liste->valeurs[k + 1] = v;
                    v = vi_absent(NULL);
                } else if (k >= 0) {
                    ensemble_seul(&e);
                    valeur_liberer(&e.liste->valeurs[k]);
                    valeur_liberer(&e.liste->valeurs[k + 1]);
                    memmove(&e.liste->valeurs[k], &e.liste->valeurs[k + 2], (e.liste->n - (size_t)k - 2) * sizeof *e.liste->valeurs);
                    e.liste->n -= 2;
                }
                free(c);
            }
            valeur_liberer(&nom);
            valeur_liberer(&v);
            valeur_liberer(&x);
            if (mp) { valeur_liberer(&e); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, e);
            break;
        }
        case I_TABLE_LISTE: {   /* « les clés des t » (0), « les valeurs des t » (1) : des listes (§ 13.11) */
            Valeur e = depiler(&pile);
            if (e.type != V_TABLE) {
                char *mp = grym_echec(ABSENCE(e.type), "« les %s des » se lisent dans une table, pas dans %s.", op ? "valeurs" : "clés", nom_type(e.type));
                valeur_liberer(&e);
                ok = echouer(diag, b, debut, mp);
                break;
            }
            Valeur r = liste_vide();
            for (size_t k = op ? 1 : 0; k < e.liste->n; k += 2) ensemble_gagner(&r, valeur_copier(&e.liste->valeurs[k]));
            valeur_liberer(&e);
            empiler(&pile, r);
            break;
        }
        case I_EXTRAIRE: {   /* découper un texte (§ 4.6) ; op : la forme de N_EXTRAIRE */
            static const char *const TOURNURE[] = { "le 3e caractère de", "le caractère de rang k de", "le premier caractère de",
                                                    "le dernier caractère de", "les premiers caractères de",
                                                    "les derniers caractères de", "les caractères de", "après", "avant",
                                                    "la position de", "les morceaux de" };
            const size_t nb = op == 2 || op == 3 ? 1 : op == 6 ? 3 : 2;
            Valeur v[3];
            for (size_t q = nb; q > 0; q--) v[q - 1] = depiler(&pile);
            const size_t it = op == 9 ? 1 : 0;   /* le texte : le premier, sauf pour la position */
            char *mp = NULL;
            Valeur r = valeur_nombre(dec_zero());
            for (size_t q = 0; q < nb && !mp; q++) if (v[q].type == V_ABSENT) mp = message_absent(&v[q]);
            if (!mp && v[it].type != V_TEXTE)
                mp = grym_echec(ABSENCE(v[it].type), "« %s » s'applique à un texte, pas à %s.", TOURNURE[op], nom_type(v[it].type));
            const char *s = !mp && v[it].texte ? v[it].texte : "";
            const size_t lg = mp ? 0 : caracteres_compter(s);
            /* un rang, un nombre de caractères ou une borne : un entier ; plancher 1 (rang) ou 0 (nombre) */
            long e[2] = { 0, 0 };
            const size_t premier_entier = op <= 1 || op == 4 || op == 5 || op == 6 ? 1 : 3, nb_entiers = op == 6 ? 2 : 1;
            for (size_t q = 0; premier_entier < 3 && q < nb_entiers && !mp; q++) {
                Valeur *k = &v[premier_entier + q];
                const long plancher = op == 4 || op == 5 ? 0 : 1;
                Decimal pl = dec_depuis_long(plancher);
                if (k->type != V_NOMBRE || !dec_est_entier(&k->nombre) || dec_comparer(&k->nombre, &pl) < 0) {
                    char *x = k->type == V_NOMBRE ? dec_afficher(&k->nombre) : grym_dupliquer(nom_type(k->type));
                    mp = grym_echec("nombre", plancher ? "Un rang est un nombre entier à partir de 1, pas %s."
                                                : "Un nombre de caractères est un nombre entier positif ou nul, pas %s.", x);
                    free(x);
                } else {
                    char *c = dec_canonique(&k->nombre);
                    const char *point = strchr(c, '.');
                    e[q] = (point ? (size_t)(point - c) : strlen(c)) > 15 ? RANG_ENORME : strtol(c, NULL, 10);
                    free(c);
                }
                dec_liberer(&pl);
            }
            if (!mp) switch (op) {
            case 0: case 1: case 2: case 3: {
                const long k = op == 2 ? 1 : op == 3 ? (long)lg : e[0];
                char *quel = op == 2 ? grym_dupliquer("premier") : op == 3 ? grym_dupliquer("dernier")
                                                                 : grym_formater("%ld%s", k, k == 1 ? "er" : "e");
                if (lg == 0) mp = grym_echec("rang", "Pas de %s caractère : le texte est vide.", quel);
                else if ((size_t)k > lg) mp = grym_echec("rang", "Pas de %s caractère : le texte n'en a que %lu.", quel, (unsigned long)lg);
                else { valeur_liberer(&r); r = vi_texte_pris(caracteres_extraire(s, (size_t)k - 1, (size_t)k)); }
                free(quel);
                break;
            }
            case 4: case 5: {
                const size_t n = (size_t)e[0] > lg ? lg : (size_t)e[0];
                valeur_liberer(&r);
                r = vi_texte_pris(op == 4 ? caracteres_extraire(s, 0, n) : caracteres_extraire(s, lg - n, lg));
                break;
            }
            case 6:
                if (e[0] > e[1]) mp = grym_echec("rang", "Les caractères %ld à %ld : la première borne dépasse la seconde.", e[0], e[1]);
                else if ((size_t)e[1] > lg)
                    mp = lg ? grym_echec("rang", "Pas de %ld%s caractère : le texte n'en a que %lu.", e[1], e[1] == 1 ? "er" : "e", (unsigned long)lg)
                            : grym_echec("rang", "Pas de %ld%s caractère : le texte est vide.", e[1], e[1] == 1 ? "er" : "e");
                else { valeur_liberer(&r); r = vi_texte_pris(caracteres_extraire(s, (size_t)e[0] - 1, (size_t)e[1])); }
                break;
            case 7: case 8: case 9: case 10: {
                const Valeur *x = &v[op == 9 ? 0 : 1];
                const char *quoi = op == 10 ? "« séparés par »" : op == 9 ? "« la position de »" : op == 7 ? "« après »" : "« avant »";
                if (x->type != V_TEXTE) { mp = grym_echec(ABSENCE(x->type), "%s cherche un texte, pas %s.", quoi, nom_type(x->type)); break; }
                const char *m = x->texte ? x->texte : "";
                if (!*m) {
                    mp = op == 10 ? grym_dupliquer("« séparés par » attend un séparateur, pas un texte vide.")
                                  : grym_formater("%s cherche un texte vide : rien à trouver.", quoi);
                    break;
                }
                const char *o = strstr(s, m);
                if (op == 9) {
                    valeur_liberer(&r);
                    r = valeur_nombre(dec_depuis_long(o ? (long)caracteres_compter_n(s, (size_t)(o - s)) + 1 : 0));
                } else if (op == 10) {
                    valeur_liberer(&r);
                    r = liste_vide();
                    const char *p = s;
                    for (;;) {
                        const char *q = strstr(p, m);
                        const size_t l = q ? (size_t)(q - p) : strlen(p);
                        char *morceau = grym_allouer(l + 1);
                        memcpy(morceau, p, l);
                        morceau[l] = 0;
                        ensemble_gagner(&r, vi_texte_pris(morceau));
                        if (!q) break;
                        p = q + strlen(m);
                    }
                } else if (!o) {
                    mp = grym_echec("texte", "« %s » n'est pas dans « %s » : vérifie-le d'abord avec « contient ».", m, s);
                } else {
                    valeur_liberer(&r);
                    if (op == 7) r = vi_texte(o + strlen(m));
                    else {
                        char *d = grym_allouer((size_t)(o - s) + 1);
                        memcpy(d, s, (size_t)(o - s));
                        d[o - s] = 0;
                        r = vi_texte_pris(d);
                    }
                }
                break;
            }
            }
            for (size_t q = 0; q < nb; q++) valeur_liberer(&v[q]);
            if (mp) { valeur_liberer(&r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, r);
            break;
        }
        case I_AJOUTER: {   /* « Les élus gagnent m. », « perdent » */
            Valeur x = depiler(&pile), e = depiler(&pile);
            if (e.type != V_ENSEMBLE || x.type == V_ABSENT) {
                char *mp = x.type == V_ABSENT ? message_absent(&x) : grym_echec(ABSENCE(e.type), "Seul un ensemble gagne ou perd un élément, pas %s.", nom_type(e.type));
                valeur_liberer(&x);
                valeur_liberer(&e);
                ok = echouer(diag, b, debut, mp);
                break;
            }
            /* « Les relevés gagnent x. » se compile LIRE r ; x ; AJOUTER ; ÉCRIRE r. La case tient encore la liste que
             * la pile tient aussi : gagner la copierait en entier à chaque tour, et une boucle de n gains coûtait n²
             * (mesuré le 7 novembre 2026 : 8000 gains, 2,4 s). Quand l'instruction suivante récrit la même case, et
             * que le journal d'annulation n'a pas besoin de son ancienne valeur (déjà écrite à cette époque, § 18),
             * la case lâche la liste d'abord : la liste n'a plus qu'un tenant, et gagne sur place. */
            if (ip + 3 <= b->taille_code && (b->code[ip] == I_ECRIRE || b->code[ip] == I_ECRIRE_LOCAL)) {
                const unsigned k_suiv = (unsigned)b->code[ip + 1] | ((unsigned)b->code[ip + 2] << 8);
                Valeur *tenue = NULL;
                if (b->code[ip] == I_ECRIRE) {
                    Case *c = &m->cases[liaison[k_suiv]];
                    if (c->definie && c->epoque == m->epoque) tenue = &c->valeur;
                } else if (cadre->definis[k_suiv]) tenue = &cadre->locaux[k_suiv];
                if (tenue && tenue->liste == e.liste && tenue->type == e.type) {
                    valeur_liberer(tenue);
                    memset(tenue, 0, sizeof *tenue);
                    tenue->type = V_ABSENT;
                }
            }
            if (op == 0) ensemble_gagner(&e, x);
            else {
                long k = ensemble_rang(&e, &x);
                valeur_liberer(&x);
                if (k >= 0) {
                    ensemble_seul(&e);
                    valeur_liberer(&e.liste->valeurs[k]);
                    memmove(&e.liste->valeurs[k], &e.liste->valeurs[k + 1], (e.liste->n - (size_t)k - 1) * sizeof *e.liste->valeurs);
                    e.liste->n--;
                }
            }
            empiler(&pile, e);
            break;
        }
        case I_PARMI: {   /* « m est parmi les élus » ; une liste (§ 13.10) ; les objets liés, « les genres de o » (3.19) */
            Valeur e = depiler(&pile), x = depiler(&pile);
            char *mp = NULL;
            int r = 0;
            if (x.type == V_ABSENT) mp = message_absent(&x);
            else if (e.type == V_LISTE && e.liste && !e.liste->valeurs) {   /* une recherche : des identifiants */
                if (x.type != V_OBJET) mp = grym_echec(ABSENCE(x.type), "« parmi » cherche un objet dans ces objets, pas %s.", nom_type(x.type));
                else if (x.objet->id)
                    for (size_t k = 0; k < e.liste->n && !r; k++) r = e.liste->ids[k] == x.objet->id;
            } else if (e.type != V_ENSEMBLE && e.type != V_LISTE)
                mp = grym_echec(ABSENCE(e.type), "« parmi » cherche dans un ensemble, pas dans %s.", nom_type(e.type));
            else r = ensemble_rang(&e, &x) >= 0;
            valeur_liberer(&x);
            valeur_liberer(&e);
            if (mp) { ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, vi_booleen(r));
            break;
        }
        case I_TAILLE_ENSEMBLE: {   /* « le nombre de couleurs » ; d'une table : ses clés (§ 13.11) */
            Valeur e = depiler(&pile);
            if (e.type == V_TABLE) {
                Valeur r = valeur_nombre(dec_depuis_long((long)(e.liste->n / 2)));
                valeur_liberer(&e);
                empiler(&pile, r);
                break;
            }
            if (e.type != V_ENSEMBLE) {
                char *mp = grym_echec(ABSENCE(e.type), "« le nombre de » compte un ensemble, pas %s.", nom_type(e.type));
                valeur_liberer(&e);
                ok = echouer(diag, b, debut, mp);
                break;
            }
            Valeur r = valeur_nombre(dec_depuis_long((long)e.liste->n));
            valeur_liberer(&e);
            empiler(&pile, r);
            break;
        }
        case I_REMPLACER: {   /* « t en remplaçant « a » par « b » » : chaque occurrence, de gauche à droite (2.81) */
            Valeur y = depiler(&pile), x = depiler(&pile), t = depiler(&pile);
            char *mp = NULL;
            if (t.type == V_ABSENT) mp = message_absent(&t);
            else if (t.type != V_TEXTE) mp = grym_echec(ABSENCE(t.type), "« en remplaçant » s'applique à un texte, pas à %s.", nom_type(t.type));
            else if (x.type != V_TEXTE) mp = grym_echec(ABSENCE(x.type), "Ce qu'on remplace est un texte, pas %s.", nom_type(x.type));
            else if (!x.texte || !*x.texte) mp = grym_dupliquer("« en remplaçant » cherche un texte vide : rien à remplacer.");
            else if (y.type == V_ABSENT) mp = message_absent(&y);
            else if (y.type != V_TEXTE) mp = grym_echec(ABSENCE(y.type), "Ce qui remplace est un texte, pas %s.", nom_type(y.type));
            Chaine c = {0};
            if (!mp) {
                const char *p = t.texte ? t.texte : "";
                const size_t l = strlen(x.texte);
                const char *q;
                while ((q = strstr(p, x.texte)) != NULL) {
                    char *morceau = grym_allouer((size_t)(q - p) + 1);
                    memcpy(morceau, p, (size_t)(q - p));
                    morceau[q - p] = 0;
                    chaine_ajouter(&c, morceau);
                    free(morceau);
                    chaine_ajouter(&c, y.texte ? y.texte : "");
                    p = q + l;
                }
                chaine_ajouter(&c, p);
            }
            char *r = chaine_rendre(&c);
            valeur_liberer(&y);
            valeur_liberer(&x);
            valeur_liberer(&t);
            if (mp) { free(r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, vi_texte(r ? r : ""));
            free(r);
            break;
        }
        case I_MOTS: {   /* « les mots de t » (2.81) : séparés par les espaces, tabulations, retours à la ligne et espaces
                          * insécables ; la ponctuation reste au mot ; les marques invisibles de la relecture (U+2062 à
                          * U+2064, § 15.8) sont ôtées, un mot douteux est un mot comme un autre */
            Valeur t = depiler(&pile);
            if (t.type != V_TEXTE) {
                char *mp = t.type == V_ABSENT ? message_absent(&t)
                                              : grym_echec(ABSENCE(t.type), "« les mots de » s'applique à un texte, pas à %s.", nom_type(t.type));
                valeur_liberer(&t);
                ok = echouer(diag, b, debut, mp);
                break;
            }
            Valeur e = liste_vide();
            Liste *l = e.liste;
            Chaine mot = {0};
            size_t n_mot = 0;
            const unsigned char *p = (const unsigned char *)(t.texte ? t.texte : "");
            for (;;) {
                int separe = 0, saute = 0;
                size_t lg = 1;
                if (!*p) separe = 1;
                else if (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') separe = 1;
                else if (p[0] == 0xC2 && p[1] == 0xA0) { separe = 1; lg = 2; }                       /* U+00A0 */
                else if (p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0xAF) { separe = 1; lg = 3; }       /* U+202F */
                else if (p[0] == 0xE2 && p[1] == 0x81 && p[2] >= 0xA2 && p[2] <= 0xA4) { saute = 1; lg = 3; }   /* U+2062-2064 */
                if (separe) {
                    if (n_mot) {
                        if (l->n == l->cap) {
                            l->cap = l->cap ? l->cap * 2 : 8;
                            Valeur *nv = grym_allouer(l->cap * sizeof *nv);
                            if (l->n) memcpy(nv, l->valeurs, l->n * sizeof *nv);
                            free(l->valeurs);
                            l->valeurs = nv;
                        }
                        l->valeurs[l->n++] = vi_texte_pris(chaine_rendre(&mot));
                        mot = (Chaine){0};
                        n_mot = 0;
                    }
                    if (!*p) break;
                } else if (!saute) {
                    if (*p >= 0xC0) {   /* un caractère de plusieurs octets, recopié entier */
                        lg = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : 2;
                        for (size_t q = 1; q < lg; q++) if (!p[q]) { lg = q; break; }
                    }
                    char tmp[5] = {0};
                    memcpy(tmp, p, lg);
                    chaine_ajouter(&mot, tmp);
                    n_mot++;
                }
                p += lg;
            }
            free(chaine_rendre(&mot));
            valeur_liberer(&t);
            empiler(&pile, e);
            break;
        }
        case I_PORTS: {   /* « Pour chaque port parmi les ports série : » (2.82) : les ports de l'ordinateur, triés */
            char **noms = NULL;
            size_t nb = serie_ports(&noms);
            Valeur e = ensemble_vide();
            Liste *l = e.liste;
            if (nb) {
                l->cap = nb;
                l->valeurs = grym_allouer(nb * sizeof *l->valeurs);
                for (size_t k = 0; k < nb; k++) l->valeurs[l->n++] = vi_texte_pris(noms[k]);
            }
            free(noms);   /* les noms sont passés aux valeurs */
            empiler(&pile, e);
            break;
        }
        case I_PORT_SERIE: {   /* « la réponse du port CAT du poste à « FA; », à 38400 bauds » (2.82) : une erreur
                                * rattrapable si le port ne s'ouvre pas ; une réponse vide si le poste se tait */
            Valeur v = depiler(&pile), q = depiler(&pile), port = depiler(&pile);
            m->irreversibles++;   /* 3.67 : ce qu'on a dit à un appareil est dit */
            char *mp = NULL;
            long bauds = 0;
            if (port.type == V_ABSENT) mp = grym_dupliquer("Le port est absent : choisis d'abord le port du poste.");
            else if (port.type != V_TEXTE || !port.texte || !*port.texte)
                mp = grym_dupliquer("Le port est un texte : « /dev/cu.SLAB_USBtoUART » sous macOS, « COM3 » sous Windows.");
            else if (q.type != V_TEXTE || !q.texte || !*q.texte) mp = grym_dupliquer("La question au port est un texte non vide : « FA; ».");
            if (!mp && (v.type != V_NOMBRE || !dec_en_long_borne(&v.nombre, 1, 1000000, &bauds) || !serie_vitesse_connue(bauds)))
                mp = grym_dupliquer("La vitesse d'un port série : 1200, 2400, 4800, 9600, 19200, 38400, 57600 ou 115200 bauds.");
            char *reponse = NULL;
            if (!mp) reponse = serie_echanger(port.texte, bauds, q.texte, &mp);
            valeur_liberer(&v);
            valeur_liberer(&q);
            valeur_liberer(&port);
            if (mp) { ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, vi_texte_pris(reponse));
            break;
        }
        case I_RETIRER: {   /* « le numéro AVS sans « . » » : chaque occurrence retirée, de gauche à droite (2.64) */
            Valeur x = depiler(&pile), t = depiler(&pile);
            char *mp = NULL;
            if (t.type == V_ABSENT) mp = grym_echec("absence", "La valeur est absente : vérifie-la d'abord avec « est présent ».");
            else if (t.type != V_TEXTE) mp = grym_echec(ABSENCE(t.type), "« sans » s'applique à un texte, pas à %s.", nom_type(t.type));
            else if (x.type != V_TEXTE) mp = grym_echec(ABSENCE(x.type), "Ce que « sans » retire est un texte, pas %s.", nom_type(x.type));
            else if (!x.texte || !*x.texte) mp = grym_dupliquer("« sans » retire un texte vide : rien à retirer.");
            Chaine c = {0};
            if (!mp) {
                const char *p = t.texte ? t.texte : "";
                const size_t l = strlen(x.texte);
                const char *q;
                while ((q = strstr(p, x.texte)) != NULL) {
                    char *morceau = grym_allouer((size_t)(q - p) + 1);
                    memcpy(morceau, p, (size_t)(q - p));
                    morceau[q - p] = 0;
                    chaine_ajouter(&c, morceau);
                    free(morceau);
                    p = q + l;
                }
                chaine_ajouter(&c, p);
            }
            char *r = chaine_rendre(&c);
            valeur_liberer(&x);
            valeur_liberer(&t);
            if (mp) { free(r); ok = echouer(diag, b, debut, mp); break; }
            empiler(&pile, vi_texte(r ? r : ""));
            free(r);
            break;
        }
        case I_JOINDRE: {   /* « les couleurs jointes par « , » » */
            Valeur s = depiler(&pile), e = depiler(&pile);
            char *mp = NULL;
            if (e.type != V_ENSEMBLE) mp = grym_echec(ABSENCE(e.type), "Seul un ensemble se joint, pas %s.", nom_type(e.type));
            else if (s.type != V_TEXTE) mp = grym_echec(ABSENCE(s.type), "Le séparateur est un texte, pas %s.", nom_type(s.type));
            Chaine c = {0};
            for (size_t k = 0; !mp && k < e.liste->n; k++) {
                if (k) chaine_ajouter(&c, s.texte ? s.texte : "");
                char *t = e.liste->valeurs[k].type == V_OBJET ? nom_objet(m, e.liste->valeurs[k].objet)
                                                                : texte_valeur(m, &e.liste->valeurs[k]);
                chaine_ajouter(&c, t);
                free(t);
            }
            char *t = chaine_rendre(&c);
            valeur_liberer(&s);
            valeur_liberer(&e);
            if (mp) { free(t); ok = echouer(diag, b, debut, mp); break; }
            Valeur r = vi_texte(t);
            free(t);
            empiler(&pile, r);
            break;
        }
        case I_TABLEAU: {   /* « Pour chaque ligne du tableau « f.csv » » : le fichier lu devient un tableau (§ 15.5) */
            Valeur f = depiler(&pile);
            char *probleme = NULL;
            Valeur r = vi_texte("");
            if (f.type != V_FICHIER) probleme = grym_echec(ABSENCE(f.type), "Un tableau se lit dans un fichier, pas dans %s.", nom_type(f.type));
            else {
                free(r.texte);
                r.texte = octets_du_fichier(f.fichier, &probleme) ? lire_csv(f.fichier, &probleme) : NULL;
                r.type = V_LIGNE;
            }
            valeur_liberer(&f);
            if (probleme) { valeur_liberer(&r); ok = echouer(diag, b, debut, probleme); break; }
            empiler(&pile, r);
            break;
        }
        case I_COLONNE: {   /* « la colonne « Nom » de la ligne » (§ 15.5) */
            Valeur titre = depiler(&pile), l = depiler(&pile);
            char *probleme = NULL;
            Valeur r = vi_absent(NULL);
            if (l.type == V_ABSENT) probleme = message_absent(&l);
            else if (l.type != V_LIGNE) probleme = grym_echec(ABSENCE(l.type), "« la colonne » se lit dans une ligne de tableau, pas dans %s.",
                                                                 nom_type(l.type));
            else if (titre.type != V_TEXTE) probleme = grym_echec(ABSENCE(titre.type), "Le titre d'une colonne est un texte, pas %s.",
                                                                     nom_type(titre.type));
            else {
                const char *sep = strchr(l.texte, '\x1e');
                if (!sep || strchr(sep + 1, '\x1e'))
                    probleme = grym_dupliquer("« la colonne » se lit dans une seule ligne : « Pour chaque ligne du tableau … ».");
                else {
                    char *cherche = texte_plier(titre.texte);
                    long k = -1, q = 0;
                    Chaine titres = {0};
                    for (const char *p = l.texte; p < sep && k < 0; q++) {
                        const char *f2 = memchr(p, '\x1f', (size_t)(sep - p));
                        if (!f2) f2 = sep;
                        char *t = grym_formater("%.*s", (int)(f2 - p), p);
                        char *pl = texte_plier(t);
                        if (strcmp(pl, cherche) == 0) k = q;
                        if (q) chaine_ajouter(&titres, ", ");
                        chaine_ajouter(&titres, t);
                        free(pl);
                        free(t);
                        p = f2 + 1;
                    }
                    free(cherche);
                    char *liste = chaine_rendre(&titres);
                    if (k < 0) probleme = grym_formater("Aucune colonne « %s » dans ce tableau : %s.", titre.texte, liste);
                    else {
                        const char *p = sep + 1;
                        for (long z = 0; z < k && p; z++) { p = strchr(p, '\x1f'); if (p) p++; }
                        const char *f2 = p ? strchr(p, '\x1f') : NULL;
                        size_t n = p ? (f2 ? (size_t)(f2 - p) : strlen(p)) : 0;
                        if (n) { valeur_liberer(&r); r = vi_texte(""); free(r.texte); r.texte = grym_formater("%.*s", (int)n, p); }
                        else { valeur_liberer(&r); r = vi_absent(titre.texte); }
                    }
                    free(liste);
                }
            }
            valeur_liberer(&titre);
            valeur_liberer(&l);
            if (probleme) { valeur_liberer(&r); ok = echouer(diag, b, debut, probleme); break; }
            empiler(&pile, r);
            break;
        }
        case I_ARRONDIR: {   /* « l'arrondi de x à 0,05 » (§ 3.4) */
            Valeur vp = depiler(&pile), vx = depiler(&pile);
            char *probleme = NULL;
            Decimal r = dec_zero();
            if (vx.type == V_ABSENT || vp.type == V_ABSENT)
                probleme = message_absent(vx.type == V_ABSENT ? &vx : &vp);
            else if (vx.type != V_NOMBRE)
                probleme = grym_echec(ABSENCE(vx.type), "On n'arrondit qu'un nombre, pas %s.", nom_type(vx.type));
            else if (vp.type != V_NOMBRE)
                probleme = grym_echec(ABSENCE(vp.type), "Le pas d'un arrondi est un nombre, pas %s.", nom_type(vp.type));
            else if (!vp.nombre.n || vp.nombre.negatif) {
                char *x = dec_afficher(&vp.nombre);
                probleme = grym_formater("Un arrondi se fait à un pas positif (0,05, 1, 10…), pas à %s.", x);
                free(x);
            } else {
                dec_liberer(&r);
                ModeArrondi mode = op == 1 ? DEC_VERS_LE_BAS : op == 2 ? DEC_VERS_LE_HAUT : op == 3 ? DEC_PAIR : DEC_PROCHE;
                StatutDecimal st = dec_arrondir(&vx.nombre, &vp.nombre, mode, &r);
                if (st != DEC_OK) probleme = message_statut(st);
            }
            valeur_liberer(&vx);
            valeur_liberer(&vp);
            if (probleme) {
                dec_liberer(&r);
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            empiler(&pile, valeur_nombre(r));
            break;
        }
        case I_ECOUTER: {   /* « Écouter x[, de d à f]. », « Arrêter l'écoute. » (3.41) */
            if (op == 2) { if (m->iface.jouer) m->iface.jouer(m->iface.contexte, NULL, 0, 0, 0); break; }
            double de = 0, a_ = -1;
            char *mp = NULL;
            if (op == 1) {
                Valeur vf = depiler(&pile), vd = depiler(&pile);
                if (vd.type != V_NOMBRE || vf.type != V_NOMBRE)
                    mp = grym_echec(ABSENCE(vd.type != V_NOMBRE ? vd.type : vf.type), "Le début et la fin d'une écoute sont des nombres de secondes.");
                else {
                    de = secondes_en_double(&vd.nombre);
                    a_ = secondes_en_double(&vf.nombre);
                    if (de < 0 || a_ <= de) mp = grym_echec(NULL, "Une écoute va d'une seconde positive à une seconde plus loin.");
                }
                valeur_liberer(&vf);
                valeur_liberer(&vd);
            }
            Valeur x = depiler(&pile);
            if (mp) ;
            else if (x.type == V_ABSENT) mp = message_absent(&x);
            else if (x.type != V_FICHIER) mp = grym_echec(NULL, "« Écouter » joue un son, pas %s.", nom_type(x.type));
            if (!mp && m->iface.jouer) {
                if (!x.fichier->octets) { char *e = NULL; base_fichier_lire(x.fichier, &e); free(e); }
                if (x.fichier->octets) m->iface.jouer(m->iface.contexte, x.fichier->octets, x.fichier->taille, de, a_);
            }
            valeur_liberer(&x);
            if (mp) ok = echouer(diag, b, debut, mp);
            break;
        }
        case I_COPIER: {   /* « Copier t dans le presse-papiers. » (3.73) */
            Valeur v = depiler(&pile);
            char *probleme = NULL;
            if (v.type == V_ABSENT) probleme = grym_echec("absence", "Rien à copier : ce texte est absent.");
            else if (m->en_echeance) probleme = grym_dupliquer("Personne n'est devant l'écran : « Copier » ne se fait pas dans une échéance.");
            else if (!m->iface.copier) probleme = grym_dupliquer("Le presse-papiers se remplit depuis l'atelier ou une application fabriquée.");
            else {
                char *t = texte_valeur(m, &v);
                m->iface.copier(m->iface.contexte, t);
                if (m->scenario) { free(m->copie); m->copie = t; }   /* 3.75 : « le presse-papiers » le relira */
                else free(t);
            }
            valeur_liberer(&v);
            if (probleme) { ok = echouer(diag, b, debut, probleme); break; }
            break;
        }
        case I_AMORCER:
        case I_AMORCER_LANGUES: {   /* « Amorcer la transcription avec t[, en toute langue]. » (2.80, 2.86) : absent retire l'amorce */
            char *langues = NULL;   /* « parmi « fr, tr » » (3.42) : opérande 1, les langues attendues, dépilées d'abord */
            if (code == I_AMORCER_LANGUES && op == 1) {
                Valeur vl = depiler(&pile);
                langues = vl.type == V_ABSENT ? NULL : texte_valeur(m, &vl);
                valeur_liberer(&vl);
            }
            Valeur v = depiler(&pile);
            char *t = v.type == V_ABSENT ? NULL : texte_valeur(m, &v);
            valeur_liberer(&v);
            if (code == I_AMORCER_LANGUES) {   /* l'interface lit U+001D en tête : la langue parlée, reconnue (interface.h) ;
                                                  puis, s'il y en a, les langues attendues, closes par U+001E (3.42) */
                char *l = langues && *langues ? grym_formater("\x1d%s\x1e%s", langues, t ? t : "") : grym_formater("\x1d%s", t ? t : "");
                free(langues);
                free(t);
                t = l;
            }
            if (m->iface.amorcer) m->iface.amorcer(m->iface.contexte, t && *t ? t : NULL);
            free(t);
            break;
        }
        case I_WSJTX: {   /* « les décodages WSJT [du port p] » (2.88) */
            long port = 2237;
            if (op) {
                Valeur p = depiler(&pile);
                const int bon = p.type == V_NOMBRE && dec_en_long_borne(&p.nombre, 1, 65535, &port);
                valeur_liberer(&p);
                if (!bon) { ok = echouer(diag, b, debut, grym_dupliquer("Le port de WSJT-X est un nombre entier de 1 à 65535 (2237, celui de WSJT-X).")); break; }
            }
            char **d = NULL, *mp = NULL;
            const size_t n = wsjtx_decodages(port, &d, &mp);
            if (n == (size_t)-1) { ok = echouer(diag, b, debut, mp); break; }
            Valeur e = liste_vide();
            Liste *l = e.liste;
            for (size_t q = 0; q < n; q++) {
                if (l->n == l->cap) {
                    l->cap = l->cap ? l->cap * 2 : 4;
                    Valeur *t = grym_allouer(l->cap * sizeof *t);
                    if (l->n) memcpy(t, l->valeurs, l->n * sizeof *t);
                    free(l->valeurs);
                    l->valeurs = t;
                }
                l->valeurs[l->n++] = vi_texte_pris(d[q]);
                d[q] = NULL;
            }
            free(d);
            empiler(&pile, e);
            break;
        }
        case I_SIGNER: {   /* « Signer le journal avec t. » (2.87) : absent ou vide, plus de signature */
            Valeur v = depiler(&pile);
            char *t = v.type == V_ABSENT ? NULL : texte_valeur(m, &v);
            valeur_liberer(&v);
            free(m->signature);
            m->signature = t && *t ? t : NULL;
            if (!m->signature) free(t);
            break;
        }
        case I_LANGUE: {   /* « la langue reconnue de t » (2.86) */
            Valeur v = depiler(&pile);
            if (v.type == V_ABSENT) { empiler(&pile, v); break; }
            if (v.type != V_TEXTE) {
                valeur_liberer(&v);
                ok = echouer(diag, b, debut, grym_dupliquer("« la langue reconnue de » attend un texte."));
                break;
            }
            const char *l = langue_reconnue(v.texte);
            valeur_liberer(&v);
            empiler(&pile, l ? vi_texte(l) : vi_absent(NULL));
            break;
        }
        case I_SIGNALER:
        case I_REFUSER: {
            /* « Refuser « … » puis x. » (grammaire, § 18.1) : une erreur voulue, dont le message s'écrit comme
             * « Afficher » l'écrirait ; Essayer la rattrape, la transaction annule. « Signaler » (2.71) : le même
             * message, gardé pour l'écran ; hors d'un écran, il s'affiche tout de suite, comme « Afficher ». */
            size_t n = (size_t)op;
            Valeur *v = grym_allouer((n ? n : 1) * sizeof *v);
            for (size_t k = n; k-- > 0;) v[k] = depiler(&pile);
            char *probleme = NULL;
            Chaine msg = { 0 };
            for (size_t k = 0; k < n && !probleme; k++) {
                if (v[k].type == V_ABSENT) { probleme = message_absent(&v[k]); break; }
                char *t = texte_valeur(m, &v[k]);
                if (k) chaine_ajouter(&msg, " ");
                chaine_ajouter(&msg, t);
                free(t);
            }
            for (size_t k = 0; k < n; k++) valeur_liberer(&v[k]);
            free(v);
            const int voulu = !probleme;
            if (!probleme) {
                char *t = chaine_rendre(&msg);
                probleme = t ? t : grym_dupliquer("");
            } else {
                free(chaine_rendre(&msg));
                if (code == I_SIGNALER) { ok = echouer(diag, b, debut, probleme); break; }
            }
            if (code == I_SIGNALER) {
                if (m->ecran) {   /* deux signaux d'un même geste : l'un sous l'autre */
                    if (m->signal) {
                        char *deux = grym_formater("%s\n%s", m->signal, probleme);
                        free(m->signal);
                        free(probleme);
                        m->signal = deux;
                    } else m->signal = probleme;
                } else {
                    chaine_ajouter(sortie, probleme);
                    chaine_ajouter(sortie, "\n");
                    free(probleme);
                }
                break;
            }
            /* 3.148 : un refus voulu est écrit pour la personne, dans la langue que le programme a choisie : il compte
               comme traduit, l'interface ne l'enveloppe jamais (seule une erreur de programmation l'est) */
            if (voulu) grym_traduit_poser(probleme);
            ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_APPARENCE: {
            /* « Les écrans ont la couleur verte et le logo « … ». » (grammaire, § 22.5) : l'interface l'applique ;
             * sans écrans (console, navigateur), rien. Le logo est relu ici : il a pu changer depuis l'analyse.
             * Avec 0x100 (2.13) : la police, la couleur libre et le fond, dépilés d'abord (le fond au sommet). */
            const int etendue = (op & 0x100) != 0;
            Valeur vsig = (op & 0x200) ? depiler(&pile) : vi_absent(NULL);   /* la signature (2.16), au sommet */
            Valeur vfond = etendue ? depiler(&pile) : vi_absent(NULL);
            Valeur vcoul = etendue ? depiler(&pile) : vi_absent(NULL);
            Valeur vpol = etendue ? depiler(&pile) : vi_absent(NULL);
            Valeur vl = depiler(&pile);
            const int couleur = (int)(op & 0xFF) - 1;
            const char *format_signature = NULL;
            if (vsig.type == V_FICHIER) {   /* une image, ou un SVG reconnu à son texte, comme le logo */
                char *illisible = NULL;
                if (octets_du_fichier(vsig.fichier, &illisible)) {
                    format_signature = vsig.fichier->format;
                    const char *o = (const char *)vsig.fichier->octets;
                    for (size_t q = 0; !format_signature && q + 4 <= vsig.fichier->taille && q < 1024; q++)
                        if (!memcmp(o + q, "<svg", 4)) format_signature = "SVG";
                }
                free(illisible);
            }
            char *probleme = NULL;
            if (vl.type == V_FICHIER && !vl.fichier->format) {   /* 2.33 : une image lue en base, ses octets pas encore lus */
                char *illisible = NULL;
                const unsigned char *o = octets_du_fichier(vl.fichier, &illisible);
                if (o) vl.fichier->format = format_image(o, vl.fichier->taille);
                free(illisible);
            }
            const char *format_logo = vl.type == V_FICHIER ? vl.fichier->format : NULL;
            if (couleur < -1 || couleur > 4) probleme = grym_formater("Couleur inconnue : %d.", couleur);
            if (!probleme && vl.type == V_FICHIER && !format_logo) {
                /* une image SVG (2.13) : du texte qui commence par « <svg », ou une déclaration XML qui en contient */
                char *illisible = NULL;
                if (etendue && octets_du_fichier(vl.fichier, &illisible)) {
                    const char *o = (const char *)vl.fichier->octets;
                    size_t n = vl.fichier->taille, d = 0;
                    if (n >= 3 && (unsigned char)o[0] == 0xEF && (unsigned char)o[1] == 0xBB && (unsigned char)o[2] == 0xBF) d = 3;
                    while (d < n && (o[d] == ' ' || o[d] == '\t' || o[d] == '\r' || o[d] == '\n')) d++;
                    int svg = n - d >= 4 && !memcmp(o + d, "<svg", 4);
                    for (size_t q = d; !svg && q + 4 <= n && q < d + 1024; q++) svg = !memcmp(o + q, "<svg", 4);
                    if (svg) format_logo = "SVG";
                }
                free(illisible);
                if (!format_logo)
                    probleme = grym_formater("« %s » n'est pas une image (PNG, JPEG, GIF, WebP%s).", vl.fichier->nom,
                                             etendue ? " ou SVG" : "");
            }
            TeinteTheme th;
            memset(&th, 0, sizeof th);
            const char *cl = vcoul.type == V_TEXTE ? vcoul.texte : NULL, *fo = vfond.type == V_TEXTE ? vfond.texte : NULL;
            if (!probleme && (cl || fo)) teinte_theme_mode(cl, fo, (op & 0x400) != 0, &th, &probleme);   /* 3.88 */
            if (!probleme && vpol.type == V_FICHIER) {
                char *illisible = NULL;
                if (!octets_du_fichier(vpol.fichier, &illisible)) probleme = illisible;
                else {
                    const unsigned char *o = vpol.fichier->octets;
                    if (vpol.fichier->taille < 4 || !(!memcmp(o, "\x00\x01\x00\x00", 4) || !memcmp(o, "OTTO", 4) || !memcmp(o, "true", 4)))
                        probleme = grym_formater("« %s » n'est pas une police (TrueType ou OpenType : .ttf, .otf).", vpol.fichier->nom);
                }
            }
            if (!probleme && m->iface.ecran_apparence) {
                char *illisible = NULL;
                if (vl.type == V_FICHIER && !octets_du_fichier(vl.fichier, &illisible)) probleme = illisible;
                else if (vl.type == V_FICHIER)
                    m->iface.ecran_apparence(m->iface.contexte, couleur, vl.fichier->octets, vl.fichier->taille, format_logo);
                else
                    m->iface.ecran_apparence(m->iface.contexte, couleur, NULL, 0, NULL);
            }
            if (!probleme && etendue && m->iface.ecran_theme) {
                const char *noms[TEINTE_JETONS_MAX], *clairs[TEINTE_JETONS_MAX], *sombres[TEINTE_JETONS_MAX];
                for (size_t k = 0; k < th.n; k++) {
                    noms[k] = th.noms[k];
                    clairs[k] = th.clair[k];
                    sombres[k] = th.sombre[k][0] ? th.sombre[k] : NULL;
                }
                /* 3.85 : « Les écrans sont sombres. » (0x400) : 2, le sombre imposé ; 1, le clair imposé par un fond */
                m->iface.ecran_theme(m->iface.contexte, noms, clairs, sombres, th.n, (op & 0x400) ? 2 : th.clair_impose,
                                     vpol.type == V_FICHIER ? vpol.fichier->octets : NULL,
                                     vpol.type == V_FICHIER ? vpol.fichier->taille : 0);
            }
            if (!probleme && vsig.type == V_FICHIER && !format_signature)
                probleme = grym_formater("« %s » n'est pas une image (PNG, JPEG, GIF, WebP ou SVG).", vsig.fichier->nom);
            if (!probleme && format_signature && m->iface.ecran_signature)
                m->iface.ecran_signature(m->iface.contexte, vsig.fichier->octets, vsig.fichier->taille, format_signature);
            valeur_liberer(&vsig);
            valeur_liberer(&vl);
            valeur_liberer(&vpol);
            valeur_liberer(&vcoul);
            valeur_liberer(&vfond);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_FERMER_ECRAN:
            m->fermer_ecran = 1;
            break;
        case I_ECRAN_OBJET:
            if (!m->ecran || !m->ecran->objet) {
                ok = echouer(diag, b, debut, grym_dupliquer("Aucun écran n'est ouvert."));
                break;
            }
            empiler(&pile, vi_objet(m->ecran->objet));
            break;
        case I_FICHE: {
            /* « Afficher la fiche de p. » (grammaire, § 20) */
            Valeur vo = depiler(&pile);
            char *probleme = NULL;
            if (vo.type == V_ABSENT) probleme = message_absent(&vo);
            else if (vo.type != V_OBJET)
                probleme = grym_echec(ABSENCE(vo.type), "Une fiche montre un objet : la valeur est %s.", nom_type(vo.type));
            else
                probleme = afficher_fiche(m, vo.objet, sortie);
            valeur_liberer(&vo);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_RESAISIR: {
            /* « Saisir à nouveau p. » : le formulaire de modification (grammaire, § 19) */
            if (m->en_echeance) { ok = echouer(diag, b, debut, grym_dupliquer("Personne n'est devant l'écran : une échéance ne pose pas de question.")); break; }   /* 3.52 */
            Valeur vo = depiler(&pile);
            char *probleme = NULL;
            if (vo.type != V_OBJET || !vo.objet->classe->conserve)
                probleme = grym_dupliquer("Seul un objet d'une entité se saisit.");
            else
                probleme = saisir(m, vo.objet, "", sortie, cadres, &fatal, 1);
            valeur_liberer(&vo);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_GAGNER:
        case I_PERDRE: {
            /* « Les genres de o gagnent baroque. » : objet, valeur → rien (grammaire, § 16.13) */
            const char *champ = b->noms[op];
            Valeur v = depiler(&pile);
            Valeur ob = depiler(&pile);
            char *probleme = NULL;
            long k = ob.type == V_OBJET ? index_champ(ob.objet->classe, champ) : -1;
            if (ob.type == V_ABSENT) probleme = message_absent(&ob);
            else if (ob.type != V_OBJET)
                probleme = grym_echec(ABSENCE(ob.type), "« %s » : la valeur n'est pas un objet, c'est %s.", champ, nom_type(ob.type));
            else if (k < 0 || !(ob.objet->classe->uniques[k] & 8)) {
                char *qui = article_classe(ob.objet->classe);
                qui[0] = (char)(qui[0] - 32);
                probleme = grym_formater("%s n'a pas de champ multiple « %s ».", qui, champ);
                free(qui);
            } else if (!ob.objet->id) {
                const ClasseVM *c = ob.objet->classe;
                char *qui = article_classe(c);
                qui[0] = (char)(qui[0] - 32);
                probleme = grym_formater("%s qui n'est pas conservé%s ne %s rien : ses « %s » vivent dans la base. "
                                         "Conserve-%s d'abord.", qui, c->feminin ? "e" : "",
                                         code == I_GAGNER ? "gagne" : "perd", champ, c->feminin ? "la" : "le");
                free(qui);
            } else if (v.type == V_ABSENT) {
                probleme = message_absent(&v);
            } else if ((probleme = verifier_type_champ(m, champ, ob.objet->classe->types[k], &v, 0, NULL)) == NULL) {
                if (ob.objet->vus && ob.objet->vus_definis[k] && v.type == V_OBJET && v.objet->id) {
                    /* 3.19 : une autre session a écrit pendant la question. L'élément x : était-il vu dans le champ, y
                     * est-il encore ? Gagner un x que l'autre a retiré, perdre un x que l'autre a ajouté, c'est défaire
                     * son travail : conflit. Les autres cas s'écrivent, comme une valeur réécrite à l'identique. */
                    const Liste *vu = ob.objet->vus[k].liste;
                    int etait = 0, est = 0;
                    for (size_t q = 0; vu && q < vu->n && !etait; q++) etait = vu->ids[q] == v.objet->id;
                    long *ids = NULL;
                    size_t n = base_lies(m->base, ob.objet, (size_t)k, &ids);
                    for (size_t q = 0; q < n && !est; q++) est = ids[q] == v.objet->id;
                    free(ids);
                    if (code == I_GAGNER ? (etait && !est) : (!etait && est)) {
                        m->sorte_fixee = "conflit";
                        probleme = grym_formater("« %s » a changé dans la base depuis sa lecture : un autre programme ou une autre "
                                                 "session l'a modifié entre-temps. Relis-le pour voir sa valeur actuelle, puis "
                                                 "recommence.", champ);
                    }
                }
                if (probleme) {
                } else if (base_gagner(m->base, ob.objet, (size_t)k, &v, code == I_PERDRE, &probleme) && journal_actif(m, ob.objet)) {
                    char *x = v.type == V_OBJET ? designation_journal(m, v.objet) : texte_valeur(m, &v);   /* 2.85 */
                    char *signe = grym_formater("%s%s", code == I_PERDRE ? "−" : "+", champ);   /* « +genres » : un ajout */
                    journaliser(m, ob.objet, signe, NULL, x, &probleme);
                    free(signe);
                    free(x);
                }
            }
            valeur_liberer(&v);
            valeur_liberer(&ob);
            if (probleme) ok = echouer(diag, b, debut, probleme);
            break;
        }
        case I_ABSENT:
            empiler(&pile, vi_absent(NULL));
            break;
        case I_FICHIER_EXISTE: {   /* 3.115 */
            Valeur c = depiler(&pile);
            if (c.type != V_TEXTE) {
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(c.type), "Le chemin d'un fichier est un texte, pas %s.", nom_type(c.type)));
                valeur_liberer(&c);
                break;
            }
            const int oui = fichier_existe(m, c.texte);
            valeur_liberer(&c);
            empiler(&pile, valeur_booleen(oui));
            break;
        }
        case I_EST_ABSENT: {
            Valeur v = depiler(&pile);
            int absent = v.type == V_ABSENT;
            valeur_liberer(&v);
            Valeur r = valeur_nombre(dec_zero());
            r.type = V_BOOLEEN;
            r.vrai = absent;
            empiler(&pile, r);
            break;
        }
        case I_DECALER: {
            /* date ± jours, semaines, mois, années ; année ± années (§ 14.2) */
            static const char *const UNITE[] = { "jours", "semaines", "mois", "années", "minutes", "heures" };
            if (op > 5) op = 0;
            if (op >= 4 || pile.v[pile.n - 2].type == V_HEURE) {   /* « h + 15 minutes » : l'heure tourne comme une horloge (§ 14.7) */
                Valeur vn = depiler(&pile), vh = depiler(&pile);
                char *mp = NULL;
                long n = 0;
                if (vh.type == V_ABSENT || vn.type == V_ABSENT) mp = message_absent(vh.type == V_ABSENT ? &vh : &vn);
                else if (vh.type != V_HEURE)
                    mp = grym_echec(ABSENCE(vh.type), "Des %s s'ajoutent à une heure, pas à %s.", UNITE[op], nom_type(vh.type));
                else if (op < 4)
                    mp = grym_formater("Une heure se décale de minutes ou d'heures, pas de %s.", UNITE[op]);
                else if (vn.type != V_NOMBRE || !dec_en_long_borne(&vn.nombre, -1000000000L, 1000000000L, &n))
                    mp = grym_formater("Une heure se décale d'un nombre entier de %s.", UNITE[op]);
                long r = 0;
                if (!mp) {
                    long d = op == 5 ? (n % 24) * 60 : n % 1440;
                    r = ((vh.jours + d) % 1440 + 1440) % 1440;
                }
                valeur_liberer(&vn);
                valeur_liberer(&vh);
                if (mp) { ok = echouer(diag, b, debut, mp); break; }
                empiler(&pile, valeur_heure(r));
                break;
            }
            Valeur vn = depiler(&pile), vd = depiler(&pile);
            char *probleme = NULL;
            Valeur r = valeur_nombre(dec_zero());
            long n = 0;
            if (vd.type == V_ABSENT || vn.type == V_ABSENT)
                probleme = message_absent(vd.type == V_ABSENT ? &vd : &vn);
            else if (vd.type != V_DATE && !(vd.type == V_ANNEE && op == 3))
                probleme = vd.type == V_ANNEE
                    ? grym_formater("Une année se décale d'années, pas de %s.", UNITE[op])
                    : grym_echec(ABSENCE(vd.type), "Des %s s'ajoutent à une date, pas à %s.", UNITE[op], nom_type(vd.type));
            else if (vn.type != V_NOMBRE || !dec_est_entier(&vn.nombre))
                probleme = grym_formater("%s se décale d'un nombre entier de %s.",
                                         vd.type == V_ANNEE ? "Une année" : "Une date", UNITE[op]);
            else if (!dec_en_long_borne(&vn.nombre, -9999999L, 9999999L, &n))
                probleme = grym_dupliquer(vd.type == V_ANNEE ? "Année hors du calendrier : de 1 à 9999."
                                                             : "Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
            else if (vd.type == V_ANNEE) {
                long a = vd.jours + n;
                if (a < 1 || a > 9999) probleme = grym_dupliquer("Année hors du calendrier : de 1 à 9999.");
                else { valeur_liberer(&r); r = valeur_annee(a); }
            } else {
                long j = 0;
                int dedans = op <= 1 ? (j = vd.jours + (op ? 7 * n : n), j >= DATE_MIN && j <= DATE_MAX)
                                     : date_ajouter_mois(vd.jours, op == 3 ? 12 * n : n, &j);
                if (!dedans) probleme = grym_dupliquer("Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
                else { valeur_liberer(&r); r = valeur_date(j); }
            }
            valeur_liberer(&vn);
            valeur_liberer(&vd);
            if (probleme) {
                valeur_liberer(&r);
                ok = echouer(diag, b, debut, probleme);
                break;
            }
            empiler(&pile, r);
            break;
        }
        case I_REGLE_UTILE:   /* une règle dont rien de ce qu'elle a lu n'a changé ne se revérifie pas (docs/vm.md, § 3.3) */
        {
            int utile = base_regle_utile(m->base, b->constantes[op].texte);
            m->regles_verifiees += utile;
            empiler(&pile, valeur_booleen(utile));
            break;
        }
        case I_REGLE_FAITE:
            base_regle_faite(m->base, b->constantes[op].texte);
            break;
        case I_BASE_MODIFIEE:   /* les règles ne se revérifient que si la transaction a écrit (§ 16.14) */
            empiler(&pile, valeur_booleen(base_modifiee(m->base)));
            break;
        case I_HEURE:
            empiler(&pile, valeur_heure((long)op));
            break;
        case I_MAINTENANT:
            empiler(&pile, valeur_heure(maintenant));   /* lue une fois, au début de l'exécution (§ 14.7) */
            break;
        case I_AUJOURDHUI:
            empiler(&pile, valeur_date(aujourdhui));   /* lue une fois, au début de l'exécution (§ 14.3) */
            m->aujourdhui_lus++;   /* 3.58 : une page publiée qui le lit dit « Publié le … » */
            break;
        case I_PREVUE:   /* « la date prévue », « l'heure prévue » (3.50) : l'occurrence jouée (3.52) ; sinon, le moment de
                            l'exécution */
            if (m->en_echeance) empiler(&pile, op ? valeur_heure(m->prevue.minute) : valeur_date(m->prevue.jour));
            else {
                empiler(&pile, op ? valeur_heure(maintenant) : valeur_date(aujourdhui));
                if (!op) m->aujourdhui_lus++;   /* 3.58 */
            }
            break;
        case I_ECHEANCE: {   /* une occurrence d'échéance jouée (3.52, docs/vm.md) */
            char *probleme = NULL;
            if (op == 1) {   /* SUIVANTE : la prochaine occurrence préparée que la base n'a pas faite */
                m->en_echeance = 0;
                int trouvee = 0;
                while (!trouvee && !probleme && m->file_prochaine < m->nb_file) {
                    const OccurrenceScenario *o = &m->file[m->file_prochaine++];
                    if (o->rang < 1 || o->rang > m->nb_cles_scenario) continue;
                    char *faite = NULL, iso[17];
                    moment_iso(o->occurrence, iso);
                    if (!base_echeance_lire(m->base, m->cles_scenario[o->rang - 1], &faite, &probleme)) break;
                    trouvee = !faite || strcmp(faite, iso) < 0;
                    free(faite);
                    if (!trouvee) continue;
                    m->rang_courant = o->rang;
                    m->cle_courante = m->cles_scenario[o->rang - 1];
                    m->prevue = o->occurrence;
                    regler_horloge(m, o->horloge, &aujourdhui, &maintenant);
                }
                if (!probleme) empiler(&pile, valeur_booleen(trouvee));
            } else if (op == 2) {   /* RANG */
                char r[24];
                snprintf(r, sizeof r, "%lu", (unsigned long)m->rang_courant);
                empiler(&pile, valeur_nombre(dec_depuis_canonique(r)));
            } else if (op == 3) {   /* RATÉE : l'essai a tout annulé ; l'échec s'écrit, la marque avec lui */
                Valeur motif = depiler(&pile);
                char *texte_motif = motif.type == V_TEXTE && motif.texte ? grym_dupliquer(motif.texte) : texte_valeur(m, &motif);
                valeur_liberer(&motif);
                m->en_echeance = 0;
                char iso[17];
                moment_iso(m->prevue, iso);
                int ecrit = 0;
                const char *cle = m->arrivee_cle ? m->arrivee_cle : m->cle_courante ? m->cle_courante : "";
                /* une arrivée (3.54) : le fichier noté échoué, son nom à la place de l'occurrence */
                const char *prevue = m->arrivee_cle ? m->arrivee_nom : iso;
                if (m->base && m->arrivee_cle)
                    base_arrivee_echec(m->base, cle, m->arrivee_nom, m->arrivee_taille, m->arrivee_modifie, texte_motif,
                                       m->sorte_echec, m->nb_langues && m->echec_traduit, m->echec_fichier, m->echec_ligne,
                                       &ecrit, &probleme);
                else if (m->base)
                    base_echeance_echec(m->base, cle, iso, texte_motif, m->sorte_echec, m->nb_langues && m->echec_traduit,
                                        m->echec_fichier, m->echec_ligne, NULL, &ecrit, &probleme);
                if (ecrit) {
                    EchecScenario *t = grym_allouer((m->nb_echecs_scenario + 1) * sizeof *t);
                    if (m->nb_echecs_scenario) memcpy(t, m->echecs_scenario, m->nb_echecs_scenario * sizeof *t);
                    free(m->echecs_scenario);
                    m->echecs_scenario = t;
                    EchecScenario *e = &m->echecs_scenario[m->nb_echecs_scenario++];
                    e->phrase = echeance_phrase_de_cle(cle);
                    e->motif = grym_dupliquer(texte_motif);
                    e->texte = echeance_texte_echec(cle, prevue, texte_motif, m->echec_fichier, m->echec_ligne);
                }
                free(texte_motif);
            } else if (op == 6) {   /* DÉPOSÉ (3.54) : l'arrivée jouée ; un échec que rien n'attend arrête le scénario */
                m->en_echeance = 0;
                oublier_arrivee(m);
                if (!m->attente_suivie && m->nb_echecs_scenario) probleme = echec_non_vu(&m->echecs_scenario[0]);
            } else if (op == 4) {   /* FIN : l'horloge au moment vise ; un échec que rien n'attend arrête le scénario */
                m->en_echeance = 0;
                oublier_echeances_scenario(m, 0);
                regler_horloge(m, m->fin_horloge, &aujourdhui, &maintenant);
                if (!m->attente_suivie && m->nb_echecs_scenario) probleme = echec_non_vu(&m->echecs_scenario[0]);
            } else {   /* PRENDRE : la marque « faite », dans la transaction de l'occurrence */
                int prise = 0;
                char iso[17];
                moment_iso(m->prevue, iso);
                if (!m->base) probleme = grym_dupliquer("Une échéance se joue sur une base : aucune n'est ouverte.");
                else if (m->courriel_cle ? base_courriel_noter(m->base, m->courriel_cle, m->courriel_uidvalidite, m->courriel_uid,
                                                               "traité", &prise, &probleme)   /* 3.65 */
                         : m->arrivee_cle ? base_arrivee_noter(m->base, m->arrivee_cle, m->arrivee_nom, m->arrivee_taille,
                                                             m->arrivee_modifie, "traité", &prise, &probleme)   /* 3.54 */
                                        : base_echeance_prendre(m->base, m->cle_courante ? m->cle_courante : "", iso, NULL, &prise,
                                                                &probleme)) {
                    if (prise) { m->en_echeance = 1; m->echeance_prise = 1; }
                    else if (!m->echeance_cle) m->en_echeance = 0;
                    empiler(&pile, valeur_booleen(prise));
                }
            }
            if (probleme) { ok = echouer(diag, b, debut, probleme); fatal = 1; }
            break;
        }
        case I_MESSAGERIE: {   /* la messagerie d'une relève (3.65, docs/vm.md) : ses trois champs, pour l'hôte */
            Valeur mess = depiler(&pile);
            static const char *const CHAMPS[] = { "serveur de courriel", "compte de courriel", "clé de courriel" };
            char *mp = NULL;
            if (mess.type == V_OBJET && !charger(m, mess.objet, &mp)) { /* un objet retrouvé : ses champs, au premier accès */ }
            else if (mess.type != V_OBJET)
                mp = grym_echec(ABSENCE(mess.type), "La messagerie d'une relève est un objet, avec ses champs « serveur de courriel », "
                                "« compte de courriel » et « clé de courriel », pas %s.", nom_type(mess.type));
            for (int q = 0; q < 3 && !mp; q++) {
                const struct ClasseVM *cl = mess.objet->classe;
                size_t k = 0;
                while (k < cl->nb_champs && strcmp(cl->champs[k], CHAMPS[q]) != 0) k++;
                if (k == cl->nb_champs) mp = grym_formater("La messagerie n'a pas de champ « %s ».", CHAMPS[q]);
                else if (q == 2 && !type_secret(cl->types[k]))
                    mp = grym_dupliquer("« clé de courriel » est un secret : écris « une clé de courriel (secret) ».");
                else if (!mess.objet->definis[k] || mess.objet->champs[k].type != V_TEXTE || !mess.objet->champs[k].texte
                         || !*mess.objet->champs[k].texte)
                    mp = grym_formater("Le champ « %s » de la messagerie est vide.", CHAMPS[q]);
            }
            if (!mp) {
                oublier_messagerie(m);
                const struct ClasseVM *cl = mess.objet->classe;
                for (int q = 0; q < 3; q++) {
                    size_t k = 0;
                    while (strcmp(cl->champs[k], CHAMPS[q]) != 0) k++;
                    m->messagerie[q] = grym_dupliquer(mess.objet->champs[k].texte);
                }
                /* le serveur de réception, s'il est donné ; sinon l'hôte du serveur de courriel, sans son port (celui de
                 * l'envoi) : la relève prend le sien, 993 */
                size_t k = 0;
                while (k < cl->nb_champs && strcmp(cl->champs[k], "serveur de réception") != 0) k++;
                if (k < cl->nb_champs && mess.objet->definis[k] && mess.objet->champs[k].type == V_TEXTE
                    && mess.objet->champs[k].texte && *mess.objet->champs[k].texte) {
                    free(m->messagerie[0]);
                    m->messagerie[0] = grym_dupliquer(mess.objet->champs[k].texte);
                } else {
                    char *deux = strrchr(m->messagerie[0], ':');
                    if (deux && deux != m->messagerie[0]) *deux = '\0';
                }
            }
            valeur_liberer(&mess);
            if (mp) { ok = echouer(diag, b, debut, mp); break; }
            break;
        }
        case I_COURRIEL_RECU: {   /* « l'objet du courriel reçu » (3.65, docs/vm.md) */
            if (!m->courriel || !m->en_echeance) {
                ok = echouer(diag, b, debut, grym_dupliquer("« le courriel reçu » ne vaut que dans « Quand un courriel arrive dans … : »."));
                break;
            }
            const MimeCourriel *c = m->courriel;
            Valeur v;
            Moment ici = { 0, 0 };
            const int date = c->a_date && moment_local((time_t)c->instant, &ici);
            switch (op) {
            case COURRIEL_EXPEDITEUR: v = c->expediteur && *c->expediteur ? vi_texte(c->expediteur) : vi_absent(NULL); break;
            case COURRIEL_OBJET: v = vi_texte(c->objet ? c->objet : ""); break;
            case COURRIEL_TEXTE: v = vi_texte(c->texte ? c->texte : ""); break;
            case COURRIEL_DATE: v = date ? valeur_date(ici.jour) : vi_absent(NULL); break;
            case COURRIEL_HEURE: v = date ? valeur_heure(ici.minute) : vi_absent(NULL); break;
            case COURRIEL_IDENTIFIANT: v = c->identifiant && *c->identifiant ? vi_texte(c->identifiant) : vi_absent(NULL); break;
            default: {   /* les pièces jointes : une liste de fichiers, dans l'ordre du message */
                v = liste_vide();
                for (size_t k = 0; k < c->nb_pieces; k++) {
                    Fichier *f = grym_allouer(sizeof *f);
                    f->base = NULL;
                    f->cle = 0;
                    f->taille = c->pieces[k].taille;
                    f->octets = grym_allouer(f->taille ? f->taille : 1);
                    if (f->taille) memcpy(f->octets, c->pieces[k].octets, f->taille);
                    f->nom = grym_dupliquer(c->pieces[k].nom ? c->pieces[k].nom : "pièce");
                    f->format = format_image(f->octets, f->taille);
                    f->references = 1;
                    Valeur x = valeur_nombre(dec_zero());
                    x.type = V_FICHIER;
                    x.fichier = f;
                    ensemble_gagner(&v, x);
                }
            }
            }
            empiler(&pile, v);
            break;
        }
        case I_ARRIVE: {   /* « le fichier arrivé » (3.54, docs/vm.md) : lu au premier usage, une fois par arrivée */
            char *probleme = NULL;
            if (!m->arrivee_cle || !m->en_echeance)
                probleme = grym_dupliquer("« le fichier arrivé » ne vaut que dans « Quand un fichier arrive dans « … » : ».");
            else if (!m->arrivee_fichier) {
                Fichier *f = m->arrivee_chemin ? lire_au_chemin(m->langue_rendu, m->arrivee_chemin, m->arrivee_nom, &probleme) : NULL;
                if (!f && !probleme) probleme = grym_dire(m->langue_rendu, "Fichier « %s » introuvable ou illisible.", m->arrivee_nom);
                if (f && (long long)f->taille != m->arrivee_taille) {
                    /* il a changé depuis que le veilleur l'a vu : ce qui l'identifie ne vaut plus pour ce contenu */
                    probleme = grym_echec("fichier", "Le fichier « %s » a changé depuis qu'il a été vu (%lu octets, pas %lld) : sa "
                                                     "nouvelle version sera reprise comme une autre arrivée.", m->arrivee_nom,
                                          (unsigned long)f->taille, m->arrivee_taille);
                    Valeur v = valeur_nombre(dec_zero());
                    v.type = V_FICHIER;
                    v.fichier = f;
                    valeur_liberer(&v);
                } else m->arrivee_fichier = f;
            }
            if (probleme) { ok = echouer(diag, b, debut, probleme); break; }
            Valeur v = valeur_nombre(dec_zero());
            v.type = V_FICHIER;
            v.fichier = m->arrivee_fichier;
            m->arrivee_fichier->references++;
            empiler(&pile, v);
            break;
        }
        case I_NOUVEAU: {
            const ClasseVM *cl = classe_vm(m, b->noms[op]);
            if (!cl) {
                ok = echouer(diag, b, debut, grym_formater("Classe « %s » inconnue.", b->noms[op]));
                break;
            }
            if (m->depuis_ramassage >= m->seuil) ramasser(m, &pile, cadres, nb_cadres);
            Objet *o = creer_objet(m, cl, m->epoque);   /* objet neuf : rien à journaliser */
            Valeur v = valeur_nombre(dec_zero());
            v.type = V_OBJET;
            v.objet = o;
            empiler(&pile, v);
            break;
        }
        case I_INITIALISER_CHAMP:
        case I_ECRIRE_CHAMP:
        case I_LIRE_CHAMP: {
            /* INITIALISER : objet, valeur → objet ; ÉCRIRE : objet, valeur → rien ; LIRE : objet → valeur */
            Valeur *vo = &pile.v[pile.n - (code == I_LIRE_CHAMP ? 1 : 2)];
            const char *champ = b->noms[op];
            if (vo->type == V_FICHIER) {
                /* taille, format, nom de fichier (§ 15.3) ; un fichier ne se modifie pas */
                const Fichier *f = vo->fichier;
                Valeur r;
                if (code != I_LIRE_CHAMP) {
                    ok = echouer(diag, b, debut, grym_formater("Un fichier ne se modifie pas : « %s ».", champ));
                    break;
                } else if (strcmp(champ, "taille") == 0) {
                    char t[32];
                    snprintf(t, sizeof t, "%lu", (unsigned long)f->taille);
                    r = valeur_nombre(dec_depuis_canonique(t));
                } else if (strcmp(champ, "durée") == 0) {   /* la durée d'un son, en millisecondes, ou absente (3.115) */
                    char *err = NULL;
                    long ms = octets_du_fichier((Fichier *)f, &err) ? duree_wav(f->octets, f->taille) : -1;
                    free(err);
                    if (ms < 0 && f->octets && m->iface.duree_son) ms = m->iface.duree_son(m->iface.contexte, f->octets, f->taille);
                    if (ms >= 0) {
                        char t[32];
                        snprintf(t, sizeof t, "%ld", ms);
                        r = valeur_nombre(dec_depuis_canonique(t));
                    } else r = vi_absent(NULL);
                } else if (strcmp(champ, "transcription") == 0) {   /* la transcription d'un son, sur demande (2.78) */
                    char *err = NULL;
                    char *t = m->iface.transcrire ? m->iface.transcrire(m->iface.contexte, f->octets, f->taille, &err) : NULL;
                    free(err);   /* sans transcripteur (console, navigateur) ou s'il échoue : absent, comme un son muet */
                    if (t && *t) { r = valeur_nombre(dec_zero()); r.type = V_TEXTE; r.texte = t; }
                    else { free(t); r = vi_absent(NULL); }
                } else if (strcmp(champ, "morse") == 0) {   /* le morse d'un son (2.78) : le texte lu, ou absent */
                    char *t = morse_decoder(f->octets, f->taille);
                    if (t) { r = valeur_nombre(dec_zero()); r.type = V_TEXTE; r.texte = t; }
                    else r = vi_absent(NULL);
                } else if (strcmp(champ, "format") == 0 || strcmp(champ, "nom de fichier") == 0) {
                    r = valeur_nombre(dec_zero());
                    r.type = V_TEXTE;
                    char *il = NULL;   /* le format d'une image, ou d'un son (§ 15.7) */
                    const char *fm = strcmp(champ, "format") == 0 ? format_montre(f, &il) : NULL;
                    free(il);
                    r.texte = grym_dupliquer(strcmp(champ, "format") == 0 ? (fm ? fm : "inconnu") : f->nom);
                } else {
                    ok = echouer(diag, b, debut, grym_formater(
                        "Un fichier n'a pas de champ « %s » : taille, format, nom de fichier, durée, morse ou transcription.", champ));
                    break;
                }
                valeur_liberer(vo);
                *vo = r;
                break;
            }
            if (vo->type == V_NOMBRE && code == I_LIRE_CHAMP
                && (strcmp(champ, "valeur absolue") == 0 || strcmp(champ, "partie entière") == 0)) {
                /* « la valeur absolue de x », « la partie entière de x » (§ 3.5) ; un autre champ : le message des objets */
                int absolue = strcmp(champ, "valeur absolue") == 0;
                Decimal r;
                if (absolue) {
                    r = dec_copier(&vo->nombre);
                    r.negatif = 0;
                } else {
                    Decimal un = dec_depuis_canonique("1");
                    dec_arrondir(&vo->nombre, &un, DEC_VERS_ZERO, &r);
                    dec_liberer(&un);
                }
                valeur_liberer(vo);
                *vo = valeur_nombre(r);
                break;
            }
            if (vo->type == V_TEXTE && code == I_LIRE_CHAMP && partie_video(champ)) {
                /* 3.68, § 15.11 : les parties d'une vidéo, dont le texte est le chemin. Lues dans l'en-tête du fichier, à
                 * chaque demande ; absentes si le fichier n'est pas là, ou n'est pas une vidéo. Le nom de fichier se
                 * tire du chemin : il se lit toujours. */
                const char *ecrit = vo->texte ? vo->texte : "";
                Valeur r;
                if (strcmp(champ, "nom de fichier") == 0) {
                    const char *nom = ecrit;
                    for (const char *q = ecrit; *q; q++) if (*q == '/' || *q == '\\') nom = q + 1;
                    r = vi_texte(nom);
                } else {
                    MesuresVideo mv;
                    char *chemin = chemin_effectif(m, ecrit);
                    const int est_video = *ecrit && video_mesurer_fichier(chemin, &mv, NULL);
                    free(chemin);
                    char t[48];
                    t[0] = 0;
                    if (!est_video) {}
                    else if (strcmp(champ, "format") == 0) snprintf(t, sizeof t, "%s", mv.format);
                    else if (strcmp(champ, "taille") == 0) snprintf(t, sizeof t, "%lld", mv.taille);
                    else if (strcmp(champ, "durée") == 0) { if (mv.images > 0) snprintf(t, sizeof t, "%lld", mv.images); }
                    else if (strcmp(champ, "largeur") == 0) { if (mv.largeur > 0) snprintf(t, sizeof t, "%d", mv.largeur); }
                    else if (strcmp(champ, "hauteur") == 0) { if (mv.hauteur > 0) snprintf(t, sizeof t, "%d", mv.hauteur); }
                    else if (mv.cadence_num > 0 && mv.cadence_den == 1) snprintf(t, sizeof t, "%ld", mv.cadence_num);
                    else if (mv.cadence_num > 0) snprintf(t, sizeof t, "%ld/%ld", mv.cadence_num, mv.cadence_den);
                    if (!t[0]) r = vi_absent(NULL);
                    else if (partie_video(champ) == 'n') r = valeur_nombre(dec_depuis_canonique(t));
                    else r = vi_texte(t);
                }
                valeur_liberer(vo);
                *vo = r;
                break;
            }
            if (vo->type == V_TEXTE && code == I_LIRE_CHAMP && strcmp(champ, "longueur") == 0) {
                /* « la longueur du nom » (§ 4.5) ; un autre champ : le message des objets */
                Valeur r = valeur_nombre(dec_depuis_long((long)longueur_utf8(vo->texte ? vo->texte : "")));
                valeur_liberer(vo);
                *vo = r;
                break;
            }
            if (vo->type == V_DATE) {   /* « l'année de d » (§ 14.5) ; « le mois », « le jour », « le jour de la semaine » (§ 14.8) */
                const int an = strcmp(champ, "année") == 0, mo = strcmp(champ, "mois") == 0, jo = strcmp(champ, "jour") == 0,
                          se = strcmp(champ, "jour de la semaine") == 0;
                if (code != I_LIRE_CHAMP || !(an || mo || jo || se)) {
                    ok = echouer(diag, b, debut, code != I_LIRE_CHAMP
                        ? grym_formater("Une date ne se modifie pas : « %s ».", champ)
                        : grym_formater("Une date n'a pas de champ « %s » : « année », « mois », « jour » ou « jour de la semaine ».", champ));
                    break;
                }
                int jour, mois, annee;
                date_civile(vo->jours, &annee, &mois, &jour);
                const long dd = vo->jours;
                valeur_liberer(vo);
                if (an) *vo = valeur_annee(annee);
                else if (mo || jo) *vo = valeur_nombre(dec_depuis_long(mo ? mois : jour));
                else *vo = vi_texte(langue_jour(LANGUE_FRANCAIS, jour_semaine(dd)));
                break;
            }
            if (vo->type == V_ABSENT && m->absent_permis && code == I_LIRE_CHAMP) break;   /* reste absent (§ 22.8) */
            if (vo->type == V_ABSENT) { ok = echouer(diag, b, debut, message_absent(vo)); break; }
            if (vo->type != V_OBJET) {
                ok = echouer(diag, b, debut, grym_echec(ABSENCE(vo->type),
                    "« %s » : la valeur n'est pas un objet, c'est %s.", champ, nom_type(vo->type)));
                break;
            }
            Objet *o = vo->objet;
            {
                char *erreur = NULL;
                if (!charger(m, o, &erreur)) { ok = echouer(diag, b, debut, erreur); break; }
            }
            long k = index_champ(o->classe, champ);
            if (k < 0) {
                char *qui = article_classe(o->classe);
                qui[0] = (char)(qui[0] - 32);
                ok = echouer(diag, b, debut, grym_formater("%s n'a pas de champ « %s ».", qui, champ));
                free(qui);
                break;
            }
            if (code == I_LIRE_CHAMP && m->publication && m->site_politique && statut_publie(m, o->classe, (size_t)k)) {
                /* 3.57 : un champ caché, ou sans sa phrase, ne se lit pas pour une page fixe */
                ok = echouer(diag, b, debut, message_publie(o->classe, (size_t)k, statut_publie(m, o->classe, (size_t)k)));
                fatal = 1;
                break;
            }
            if (o->classe->uniques[k] & 8) {   /* champ multiple : un ensemble, pas une valeur (§ 16.13) */
                ok = echouer(diag, b, debut, grym_formater(
                    "« %s » est un champ multiple : il se lit avec « Pour chaque … de … » ou « le nombre de … de … », "
                    "et change avec « gagnent » ou « perdent ».", champ));
                break;
            }
            if (code != I_LIRE_CHAMP) {
                /* la zone d'un écran devient absente sans faute, même obligatoire : vide est son état de départ, et
                 * l'obligation se vérifie quand on valide (24 octobre 2026 ; l'ouverture échouait tout entière) */
                const int zone_d_ecran = strncmp(o->classe->nom, "écran ", strlen("écran ")) == 0;
                char *probleme = verifier_type_champ(m, champ, o->classe->types[k], &pile.v[pile.n - 1],
                                                     (o->classe->uniques[k] & 2) != 0 || zone_d_ecran, o->classe->valeurs[k]);
                if (probleme) { ok = echouer(diag, b, debut, probleme); break; }
            }
            if (code == I_ECRIRE_CHAMP && o->vus && base_est_supprime(m->base, o->id)) {
                /* 3.19 : l'autre session a supprimé l'objet pendant la question : on n'écrit pas dans la corbeille */
                m->sorte_fixee = "conflit";
                char *qui = article_classe(o->classe);
                qui[0] = (char)(qui[0] - 32);
                ok = echouer(diag, b, debut, grym_formater("%s a été supprimé%s depuis sa lecture : un autre programme ou une autre "
                                                           "session l'a mis%s à la corbeille entre-temps. Rétablis-%s d'abord, ou "
                                                           "laisse-%s.", qui, o->classe->feminin ? "e" : "",
                                                           o->classe->feminin ? "e" : "", o->classe->feminin ? "la" : "le",
                                                           o->classe->feminin ? "la" : "le"));
                free(qui);
                break;
            }
            if (code == I_ECRIRE_CHAMP && o->vus && o->vus_definis[k]) {
                /* 3.16 : une autre session a écrit pendant la question ; ce champ-ci a-t-il changé depuis qu'on l'a vu ? */
                const Valeur *vu = &o->vus[k], *la = o->definis[k] ? &o->champs[k] : NULL;
                if (!la || !vu_pareil(vu, la)) {
                    m->sorte_fixee = "conflit";
                    ok = echouer(diag, b, debut, grym_formater(
                        "« %s » a changé dans la base depuis sa lecture : un autre programme ou une autre session l'a "
                        "modifié entre-temps. Relis-le pour voir sa valeur actuelle, puis recommence.", champ));
                    break;
                }
                valeur_liberer(&o->vus[k]);   /* vérifié une fois : les écritures suivantes sont les nôtres */
                o->vus_definis[k] = 0;
            }
            if (code == I_LIRE_CHAMP) {
                if (!o->definis[k] && (o->classe->uniques[k] & 2)) {   /* facultatif : absent */
                    valeur_liberer(vo);
                    *vo = vi_absent(champ);
                    break;
                }
                if (!o->definis[k] && m->ecran && o == m->ecran->objet) {
                    /* Une zone vide (§ 22.6) : absente pour ce qui décrit l'écran (le « dont » d'une liste, « actif si »,
                     * « visible si »), lu dans le cadre qui l'a ouvert ; dans un événement, une zone obligatoire
                     * vide arrête l'événement, avec un message pour l'utilisateur. */
                    if (nb_cadres == m->ecran->cadre || (ip < b->taille_code && b->code[ip] == I_EST_ABSENT)) {
                        /* … et pour un test de présence, dans un événement aussi : « Si le soin de l'écran est présent » */
                        valeur_liberer(vo);
                        *vo = vi_absent(champ);
                        break;
                    }
                    char *titre = capitale_affichee(m, champ);   /* 3.148 : le libellé de la zone, tel qu'elle le montre */
                    ok = echouer(diag, b, debut, grym_dire(m->langue_rendu, "Remplis « %s » : cette zone est obligatoire.", titre));
                    free(titre);
                    break;
                }
                if (!o->definis[k]) {
                    char *nom = grym_nom(m, champ);
                    ok = echouer(diag, b, debut, grym_dire(m->langue_rendu, "Le champ « %s » n'a pas de valeur.", nom));
                    free(nom);
                    break;
                }
                if (type_secret(o->classe->types[k]) && strncmp(o->classe->nom, "écran ", strlen("écran ")) != 0
                    && !m->envoi_ouvert && !(ip < b->taille_code && b->code[ip] == I_EST_ABSENT)) {
                    /* un secret ne se lit que pour être envoyé (§ 22.17) ; sa présence se teste comme un mot de passe */
                    ok = echouer(diag, b, debut, grym_formater(
                        "« %s » est un secret : il ne se lit que pour être envoyé.", champ));
                    break;
                }
                if (type_mot_de_passe(o->classe->types[k]) && strncmp(o->classe->nom, "écran ", strlen("écran ")) != 0
                    && !(ip < b->taille_code && (b->code[ip] == I_CORRESPOND || b->code[ip] == I_EST_ABSENT))) {
                    /* un mot de passe ne se lit pas, sauf pour être vérifié (§ 16.1), ou pour savoir s'il y en a un
                     * (« est présent », « est absent ») : ce test ne dit rien de lui ; la zone d'un écran, elle, se lit */
                    ok = echouer(diag, b, debut, grym_formater(
                        "« %s » est un mot de passe : il ne se lit pas, il se vérifie (« Si … correspond au %s … »).", champ, champ));
                    break;
                }
                if (o->id) base_noter_lecture(m->base, o->classe);   /* une règle qui s'évalue retient ce qu'elle lit */
                Valeur v = valeur_copier(&o->champs[k]);
                valeur_liberer(vo);
                *vo = v;
            } else {
                Valeur v = depiler(&pile);
                if (v.type == V_TEXTE && type_secret(o->classe->types[k]) && o->id && !module->base_chiffree) {
                    /* un secret se range tel quel, il doit pouvoir repartir : seulement dans une base chiffrée (§ 22.17) */
                    valeur_liberer(&v);
                    ok = echouer(diag, b, debut, grym_formater(
                        "« %s » est un secret : il se range dans une base chiffrée. Écris « La base est chiffrée. » dans le "
                        "programme.", champ));
                    break;
                }
                if (v.type == V_TEXTE && type_mot_de_passe(o->classe->types[k]) && strncmp(o->classe->nom, "écran ", strlen("écran ")) != 0) {
                    /* un mot de passe se range en empreinte, jamais en clair (§ 16.1) ; la zone d'un écran garde le sien */
                    char *e = empreinte_creer(v.texte);
                    valeur_liberer(&v);
                    if (!e) { ok = echouer(diag, b, debut, grym_dupliquer("La source aléatoire du système fait défaut : le mot de passe n'est pas rangé.")); break; }
                    v = vi_texte(e);
                    free(e);
                }
                if (v.type == V_NOMBRE && o->classe->types[k] && strcmp(o->classe->types[k], "année") == 0) {
                    long a = 1;   /* un nombre entier rangé dans un champ (année) devient une année (§ 14.5) */
                    dec_en_long_borne(&v.nombre, 1, 9999, &a);
                    valeur_liberer(&v);
                    v = valeur_annee(a);
                }
                char *avant = code == I_ECRIRE_CHAMP ? avant_journal(m, o, (size_t)k) : NULL;   /* 2.85 */
                ecrire_champ(m, o, (size_t)k, v);
                const long transcrit = transcrire_si_besoin(m, o, (size_t)k);   /* « transcrite du mémo » (§ 15.8) */
                if (code == I_ECRIRE_CHAMP) {
                    Valeur ob = depiler(&pile);
                    valeur_liberer(&ob);
                    /* objet conservé : la base suit aussitôt, dans la transaction (§ 16.3) */
                    char *erreur = NULL;
                    if (o->id && (!base_ecrire_champ(m->base, o, (size_t)k, &erreur)
                                  || (transcrit >= 0 && !base_ecrire_champ(m->base, o, (size_t)transcrit, &erreur)))) {
                        free(avant);
                        ok = echouer(diag, b, debut, erreur);
                        break;
                    }
                    journaliser_champ(m, o, (size_t)k, avant, &erreur);
                    if (erreur) { ok = echouer(diag, b, debut, erreur); break; }
                } else free(avant);
            }
            break;
        }
        case I_LIRE_LOCAL:
            if (!cadre->definis[op]) {
                ok = echouer(diag, b, debut, grym_formater("Case locale %u sans valeur.", op));
                break;
            }
            empiler(&pile, valeur_copier(&cadre->locaux[op]));
            break;
        case I_ECRIRE_LOCAL:
            if (cadre->definis[op]) valeur_liberer(&cadre->locaux[op]);
            cadre->locaux[op] = depiler(&pile);
            cadre->definis[op] = 1;
            break;
        case I_APPELER: {
            const char *nom = b->noms[op];
            unsigned nb_args = b->code[debut + 3];
            int rend = b->code[debut + 4];
            char *pourquoi = NULL;
            Formule *f = choisir_version(m, nom, nb_args ? &pile.v[pile.n - nb_args] : NULL, &pourquoi);
            if (!f) {
                ok = echouer(diag, b, debut, pourquoi);
                break;
            }
            if ((f->bloc->sorte == B_CALCUL && !rend) || f->bloc->nb_parametres != (int)nb_args) {
                ok = echouer(diag, b, debut, grym_formater(
                    "Appel de « %s » incompatible : %s à %d paramètre%s attendu.", nom,
                    f->bloc->sorte == B_CALCUL ? "un calcul" : "une action",
                    f->bloc->nb_parametres, f->bloc->nb_parametres > 1 ? "s" : ""));
                break;
            }
            if (grym_interruption) {
                grym_interruption = 0;
                ok = echouer(diag, b, debut, grym_dupliquer("Interrompu (Ctrl+C)."));
                fatal = 1;
                break;
            }
            if (nb_cadres >= APPELS_MAX) {
                ok = echouer(diag, b, debut, grym_formater(
                    "Trop d'appels imbriqués : plus de %d. Une formule s'appelle-t-elle sans fin ?", APPELS_MAX));
                break;
            }
            if (nb_cadres == cap_cadres) {
                cap_cadres *= 2;
                Cadre *nc = grym_allouer(cap_cadres * sizeof *nc);
                memcpy(nc, cadres, nb_cadres * sizeof *nc);
                free(cadres);
                cadres = nc;
            }
            Cadre *n = &cadres[nb_cadres++];
            n->b = f->bloc;
            n->liaison = f->liaison;
            n->ip = 0;
            n->rend = rend;
            int nl = f->bloc->nb_locaux;
            n->locaux = grym_allouer((nl ? (size_t)nl : 1) * sizeof *n->locaux);
            n->definis = grym_allouer(nl ? (size_t)nl : 1);
            memset(n->definis, 0, nl ? (size_t)nl : 1);
            for (unsigned k = nb_args; k > 0; k--) {       /* le dernier argument est au sommet */
                n->locaux[k - 1] = depiler(&pile);
                n->definis[k - 1] = 1;
            }
            break;
        }
        default:
            ok = echouer(diag, b, debut, grym_dupliquer("Instruction inconnue."));
            break;
        }
        if (ok && classe_a_traduire && nb_cadres == cadres_avant && pile.n && pile.v[pile.n - 1].type == V_TEXTE
            && pile.v[pile.n - 1].texte) {   /* TRADUIRE_VALEUR (3.138), après la lecture faite en ligne */
            const long q = index_champ(classe_a_traduire, b->noms[op]);
            Valeur *v = &pile.v[pile.n - 1];
            char *t = q >= 0 ? permise_affichee(m, classe_a_traduire, (size_t)q, grym_dupliquer(v->texte)) : NULL;
            if (t && strcmp(t, v->texte) != 0) {
                valeur_liberer(v);
                *v = vi_texte(t);
            }
            free(t);
        }
        if (!ok && !m->sorte_fixee) {   /* les instructions au contexte sans ambiguïté fixent la sorte (§ 18.2) */
            if (code == I_ENVOI || code == I_COURRIEL) m->sorte_fixee = "réseau";
            else if (code == I_COMMANDE) m->sorte_fixee = "commande";   /* § 15.10 */
            else if (code == I_NATIF) m->sorte_fixee = "natif";         /* § 21.10 */
            else if (code == I_PORTS || code == I_PORT_SERIE || code == I_WSJTX) m->sorte_fixee = "port";
            else if (code == I_REFUSER) m->sorte_fixee = "refus";
            else if (code == I_LIRE_FICHIER || code == I_ENREGISTRER || code == I_ENREGISTRER_ICI) m->sorte_fixee = "fichier";
        }
        if (!ok && !fatal && m->nb_essais) {
            /* L'essai le plus récent rattrape l'erreur : tout ce qu'il a fait est annulé, puis son bloc
             * « En cas d'échec » s'exécute avec le motif sur la pile (grammaire, § 18). */
            Essai e = m->essais[--m->nb_essais];
            while (nb_cadres - 1 > e.cadre) liberer_cadre(&cadres[--nb_cadres]);
            while (pile.n > e.pile) valeur_liberer(&pile.v[--pile.n]);
            /* 3.163 : un écran ouvert depuis l'essai, et que l'échec laisse sans ÉCRAN_FERMER, a mis de côté les portées
             * ouvertes : celles du plus ancien reviennent, avant que 2.86 ne détruise ces écrans (les autres, plus récents, n'en avaient que celles d'un événement) */
            RendusSuspendus *ancien = NULL;
            for (EcranVM *x = m->ecran; x && x->numero > e.ecrans; x = x->dessous) {
                if (ancien) { free(ancien->pile); ancien->pile = NULL; ancien->nb = 0; }
                ancien = &x->rendus;
            }
            if (ancien) rendus_reprendre(m, ancien);
            while (m->ecran && m->ecran->numero > e.ecran) {   /* 2.86 : un écran ouvert dans l'essai se ferme avec lui */
                EcranVM *dessous = m->ecran->dessous;
                if (!m->ecran->document && m->iface.ecran_fermer) m->iface.ecran_fermer(m->iface.contexte, sortie);
                ecran_detruire(m->ecran);
                m->ecran = dessous;
            }
            annuler_jusqu_a(m, e.journal);
            retirer_ecritures(m, e.a_ecrire);
            char *probleme = NULL;
            if (m->base && !base_revenir(m->base, m->nb_essais + 1, &probleme)) {
                oublier_photo(&e);
                free(diag->message);
                diag->message = probleme;
                break;
            }
            restaurer_photo(&e, &cadres[e.cadre]);
            oublier_photo(&e);
            rendus_fermer(m, e.rendus);   /* 3.158 : la suite dans la langue d'avant l'essai, la session hors de toute portée */
            if (m->nb_rendus) m->texte_rendu = e.texte_rendu;
            /* la sorte (§ 18.2) : fixée par l'instruction, sinon posée avec le motif (grym_echec), jamais lue dans ses
             * mots ; un motif qui n'en porte pas est « autre ». La position, pour un échec qui remonte. */
            free(m->sorte_echec);
            const char *posee = m->sorte_fixee ? m->sorte_fixee : grym_echec_sorte(diag->message);
            m->sorte_echec = grym_dupliquer(posee ? posee : "autre");
            m->sorte_fixee = NULL;
            /* 3.148 : traduit ou non, lu là où la sorte se lit ; il voyage avec l'échec (RELANCER, l'écran, l'échéance) */
            m->echec_traduit = diag->message && grym_est_traduit(diag->message);
            m->echec_ligne = diag->ligne;
            m->echec_colonne = diag->colonne;
            free(m->echec_fichier);
            m->echec_fichier = diag->fichier ? grym_dupliquer(diag->fichier) : NULL;
            Valeur motif = valeur_nombre(dec_zero());
            motif.type = V_TEXTE;
            motif.texte = diag->message;
            diag->message = NULL;
            diag->ligne = diag->colonne = 0;
            free(diag->fichier);
            diag->fichier = NULL;
            empiler(&pile, motif);
            cadres[e.cadre].ip = e.cible;
            m->epoque++;   /* ce que le bloc « En cas d'échec » écrit repasse au journal */
            ok = 1;
            continue;
        }
        if (!ok) break;
    }
    while (m->nb_essais > (imbrique ? nb_essais_dehors : 0)) oublier_photo(&m->essais[--m->nb_essais]);   /* la transaction les emporte */

    vider(&pile);
    for (size_t k = nb_cadres; k > 0; k--) liberer_cadre(&cadres[k - 1]);
    free(cadres);
    free(liaison_principale);
    if (imbrique) {   /* rien d'autre : la transaction, les écrans, les fichiers et le journal sont à l'exécution qui appelle */
        m->seuil = seuil_dehors;
        free(remplaces);
        return ok;
    }
    rendus_fermer(m, 0);   /* 3.158 : rien ne reste en mode allemand après l'exécution, réussie ou non */
    while (m->ecran) {   /* une erreur a interrompu les écrans : ils se ferment, du dessus au dessous */
        EcranVM *d = m->ecran->dessous;
        if (m->iface.ecran_fermer) m->iface.ecran_fermer(m->iface.contexte, sortie);
        ecran_detruire(m->ecran);
        m->ecran = d;
    }
    size_t ecrits = 0;
    m->fichiers_prevus = m->nb_a_ecrire > 0;
    if (ok && m->nb_a_ecrire) {
        /* écritures sur le disque, seulement si l'exécution a réussi (§ 15.2) */
        char *erreur = ecrire_sur_le_disque(m);
        if (erreur) {
            ok = 0;
            diag->message = erreur;
            diag->ligne = diag->colonne = 0;
            free(diag->fichier);
            diag->fichier = NULL;
        } else {
            ecrits = m->nb_a_ecrire;
        }
    }
    if (m->base) {
        /* la base valide en dernier ; si elle échoue, les fichiers écrits sont retirés */
        char *erreur = NULL;
        if (ok && !base_valider(m->base, &erreur)) {
            ok = 0;
            diag->message = erreur;
            diag->ligne = diag->colonne = 0;
            free(diag->fichier);
            diag->fichier = NULL;
            for (size_t k = 0; k < ecrits; k++) grym_supprimer(m->a_ecrire[k].chemin);
        } else if (!ok) {
            base_annuler(m->base);
        }
        ranger_langue(m);   /* 3.143 : validée ou annulée, la transaction est close ; le passage, lui, ne se défait pas */
    }
    vider_ecritures(m);
    if (ok) valider(m);
    else annuler(m);
    ramasser(m, NULL, NULL, 0);
    if (ok) {
        for (size_t k = 0; k < nb_remplaces; k++) {
            bloc_detruire(remplaces[k].bloc);
            free(remplaces[k].liaison);
        }
    } else {
        /* La table des formules revient à son état d'avant. */
        for (size_t k = nb_remplaces; k > 0; k--) {
            Formule *f = &m->formules[remplaces[k - 1].index];
            bloc_detruire(f->bloc);
            free(f->liaison);
            f->bloc = remplaces[k - 1].bloc;
            f->liaison = remplaces[k - 1].liaison;
        }
        if (m->nb_formules > nb_avant) m->index_pour = (size_t)-1;
        while (m->nb_formules > nb_avant) {
            Formule *f = &m->formules[--m->nb_formules];
            free(f->nom);
            bloc_detruire(f->bloc);
            free(f->liaison);
        }
    }
    free(remplaces);
    /* 3.148 : l'échec non rattrapé, tel qu'il sort (une écriture refusée à la validation comprise), pour son affichage */
    if (!ok) m->echec_traduit = diag->message && grym_est_traduit(diag->message);
    return ok;
}

/* ---------------------------------------------------------------- */
/* Une échéance jouée sur la base (3.52, grammaire § 23.6)          */
/* ---------------------------------------------------------------- */

/* 3.64 : l'échéance qui échoue avait déjà validé ce qui précédait un envoi (§ 22.18). Son motif reçoit la marque \x1f en
 * fin : echeance_texte_echec la lit, et dit ce qui est vrai au lieu de « Rien n'a été écrit ». */
static void marquer_echec_partiel(Diagnostic *diag) {
    char *x = grym_formater("%s\x1f", diag->message ? diag->message : "raison inconnue");
    free(diag->message);
    diag->message = x;
}

int machine_executer_echeance(Machine *m, Module *module, const char *cle, const char *occurrence, Chaine *sortie,
                              Diagnostic *diag) {
    Moment occ;
    Echeance e;
    memset(diag, 0, sizeof *diag);
    if (!echeance_lire_cle(cle, &e)) {
        diag->message = grym_formater("« %s » n'est pas une clé d'échéance.", cle);
        return -2;
    }
    if (!moment_lire(occurrence, &occ)) {
        diag->message = grym_formater("Occurrence « %s » : une date et une heure locales, sous la forme « 2027-03-15T07:00 ».", occurrence);
        return -2;
    }
    char iso[17];
    moment_iso(occ, iso);   /* la forme exacte que la base range */
    free(m->echeance_cle);
    m->echeance_cle = grym_dupliquer(cle);
    m->cle_courante = m->echeance_cle;
    m->prevue = occ;
    m->echeance_prise = 0;
    m->echeance_validee = 0;
    m->en_echeance = 1;   /* toute l'exécution est l'occurrence : personne n'est devant l'écran */
    base_annoncer_echeance(m->chemin_base, cle, iso);   /* 3.53 : un poste qui trouve la base prise sait pourquoi */
    const int ok = machine_executer(m, module, sortie, diag);
    const int prise = m->echeance_prise;
    const int validee = m->echeance_validee;
    m->echeance_validee = 0;
    m->en_echeance = 0;
    m->echeance_prise = 0;
    m->cle_courante = NULL;
    free(m->echeance_cle);
    m->echeance_cle = NULL;
    base_retirer_annonce(m->chemin_base);
    if (ok) return prise ? 1 : 0;
    if (!prise || !m->base) return -2;   /* rien n'a commencé (la base occupée, une migration refusée) : à réessayer */
    /* la transaction de l'échéance est annulée ; une seconde écrit l'échec et la marque, si personne ne l'a faite depuis */
    char *erreur = NULL;
    int ecrit = 0;
    const char *sorte = diag->message ? grym_echec_sorte(diag->message) : NULL;
    /* 3.148 : lu comme la sorte, rangé avec elle ; sans « L'application parle … », jamais (la base ne change pas) */
    const int traduit = m->nb_langues && diag->message && grym_est_traduit(diag->message);
    if (validee) marquer_echec_partiel(diag);   /* 3.64 : « Rien n'a été écrit » serait faux */
    if (!base_commencer(m->base, &erreur)
        || !(validee ? base_echeance_echec_apres_validation(m->base, cle, iso, diag->message, sorte ? sorte : "autre",
                                                            traduit, diag->fichier, diag->ligne, &erreur)
                     : base_echeance_echec(m->base, cle, iso, diag->message, sorte ? sorte : "autre", traduit,
                                           diag->fichier, diag->ligne, NULL, &ecrit, &erreur))
        || !base_valider(m->base, &erreur)) {
        base_annuler(m->base);
        char *x = grym_formater("%s L'échec n'a pas pu s'écrire dans la base : %s", diag->message ? diag->message : "",
                                erreur ? erreur : "raison inconnue.");
        free(diag->message);
        diag->message = x;
    }
    free(erreur);
    return -1;
}

int machine_executer_arrivee(Machine *m, Module *module, const char *cle, const char *chemin, const char *nom,
                             long long taille, const char *modifie, Chaine *sortie, Diagnostic *diag) {
    memset(diag, 0, sizeof *diag);
    char *dossier = echeance_dossier_de_cle(cle);
    if (!dossier) {
        diag->message = grym_formater("« %s » n'est pas la clé d'un dossier surveillé.", cle);
        return -2;
    }
    free(dossier);
    free(m->echeance_cle);
    m->echeance_cle = grym_dupliquer(cle);
    m->cle_courante = m->echeance_cle;
    oublier_arrivee(m);
    m->arrivee_cle = grym_dupliquer(cle);
    m->arrivee_chemin = grym_dupliquer(chemin);
    m->arrivee_nom = grym_dupliquer(nom);
    m->arrivee_taille = taille;
    m->arrivee_modifie = grym_dupliquer(modifie);
    m->echeance_prise = 0;
    m->en_echeance = 1;   /* toute l'exécution est l'arrivée : personne n'est devant l'écran */
    m->echeance_validee = 0;
    base_annoncer_echeance(m->chemin_base, cle, nom);   /* un poste qui trouve la base prise sait pourquoi (3.53) */
    const int ok = machine_executer(m, module, sortie, diag);
    const int prise = m->echeance_prise;
    const int validee = m->echeance_validee;
    m->echeance_validee = 0;
    m->en_echeance = 0;
    m->echeance_prise = 0;
    m->cle_courante = NULL;
    free(m->echeance_cle);
    m->echeance_cle = NULL;
    base_retirer_annonce(m->chemin_base);
    if (ok || !prise || !m->base) {
        oublier_arrivee(m);
        return ok ? (prise ? 1 : 0) : -2;   /* rien n'a commencé (la base occupée, une migration refusée) : à réessayer */
    }
    /* la transaction de l'arrivée est annulée ; une seconde note le fichier échoué et écrit l'échec, si personne ne l'a
     * traité depuis : il ne sera pas repris */
    char *erreur = NULL;
    int ecrit = 0;
    const char *sorte = diag->message ? grym_echec_sorte(diag->message) : NULL;
    /* 3.148 : lu comme la sorte, rangé avec elle ; sans « L'application parle … », jamais (la base ne change pas) */
    const int traduit = m->nb_langues && diag->message && grym_est_traduit(diag->message);
    if (validee) marquer_echec_partiel(diag);   /* 3.64 */
    if (!base_commencer(m->base, &erreur)
        || !(validee ? base_arrivee_echec_apres_validation(m->base, cle, nom, taille, modifie, diag->message,
                                                           sorte ? sorte : "autre", traduit, diag->fichier,
                                                           diag->ligne, &erreur)
                     : base_arrivee_echec(m->base, cle, nom, taille, modifie, diag->message, sorte ? sorte : "autre",
                                          traduit, diag->fichier, diag->ligne, &ecrit, &erreur))
        || !base_valider(m->base, &erreur)) {
        base_annuler(m->base);
        char *x = grym_formater("%s L'échec n'a pas pu s'écrire dans la base : %s", diag->message ? diag->message : "",
                                erreur ? erreur : "raison inconnue.");
        free(diag->message);
        diag->message = x;
    }
    free(erreur);
    oublier_arrivee(m);
    return -1;
}

int machine_arrivees_connues(Machine *m, const Module *module, const char *cle, time_t maintenant, size_t n,
                             const char *const *noms, const long long *tailles, const char *const *modifies,
                             unsigned char *connus, char **erreur) {
    *erreur = NULL;
    char *dossier = echeance_dossier_de_cle(cle);
    if (!dossier) { *erreur = grym_formater("« %s » n'est pas la clé d'un dossier surveillé.", cle); return -1; }
    free(dossier);
    const int deja = m->base != NULL;
    if (!m->base) m->base = ouvrir_la_base(m, module, erreur);
    if (!m->base) return -1;
    int r = -1;
    char *faite = NULL;
    if (base_commencer(m->base, erreur) && base_echeance_lire(m->base, cle, &faite, erreur)) {
        if (!faite) {   /* la naissance : ce qui est déjà là est connu, sans être traité */
            Moment ici;
            char iso[17] = "";
            if (moment_local(maintenant, &ici)) moment_iso(ici, iso);
            int ok = base_echeance_noter(m->base, cle, iso, "née", erreur);
            for (size_t k = 0; ok && k < n; k++) {
                int note = 0;
                ok = base_arrivee_noter(m->base, cle, noms[k], tailles[k], modifies[k], "connu", &note, erreur);
                connus[k] = 1;
            }
            r = ok && base_valider(m->base, erreur) ? ECHEANCE_NAISSANCE : -1;
        } else {
            int ok = 1;
            for (size_t k = 0; ok && k < n; k++) {
                int connu = 0;
                ok = base_arrivee_connue(m->base, cle, noms[k], tailles[k], modifies[k], &connu, erreur);
                connus[k] = (unsigned char)connu;
            }
            r = ok ? ECHEANCE_RIEN : -1;
        }
    } else if (base_occupee(m->base)) r = -2;
    free(faite);
    base_annuler(m->base);   /* sans effet après une validation */
    if (!deja) {
        base_fermer(m->base);
        m->base = NULL;
    }
    return r;
}

/* ---- La relève d'une messagerie (3.65, grammaire § 25.3) ---- */

int machine_messagerie(Machine *m, Module *module, char *champs[3], Diagnostic *diag) {
    memset(diag, 0, sizeof *diag);
    for (int k = 0; k < 3; k++) champs[k] = NULL;
    oublier_messagerie(m);
    m->en_echeance = 1;   /* personne n'est devant l'écran */
    Chaine sortie = {0};
    const int ok = machine_executer(m, module, &sortie, diag);
    m->en_echeance = 0;
    free(sortie.d);
    if (!ok) { oublier_messagerie(m); return 0; }
    if (!m->messagerie[0]) {
        diag->message = grym_dupliquer("Le module ne lit aucune messagerie : il n'a pas été compilé pour une relève.");
        return 0;
    }
    for (int k = 0; k < 3; k++) { champs[k] = m->messagerie[k]; m->messagerie[k] = NULL; }
    return 1;
}

int machine_courriels_connus(Machine *m, const Module *module, const char *cle, long long uidvalidite, size_t n,
                             const long long *uids, unsigned char *connus, char **erreur) {
    *erreur = NULL;
    char *mess = echeance_messagerie_de_cle(cle);
    if (!mess) { *erreur = grym_formater("« %s » n'est pas la clé d'une messagerie.", cle); return -1; }
    free(mess);
    const int deja = m->base != NULL;
    if (!m->base) m->base = ouvrir_la_base(m, module, erreur);
    if (!m->base) return -1;
    int r = -1, nee = 0, autre = 0;
    if (base_commencer(m->base, erreur) && base_courriel_nee(m->base, cle, uidvalidite, &nee, &autre, erreur)) {
        if (!nee) {   /* la naissance, ou une boîte refaite (UIDVALIDITY changée) : ce qui est là est connu, sans être traité */
            int note = 0;
            int ok = base_courriel_noter(m->base, cle, uidvalidite, 0, "née", &note, erreur);
            for (size_t k = 0; ok && k < n; k++) {
                ok = base_courriel_noter(m->base, cle, uidvalidite, uids[k], "connu", &note, erreur);
                connus[k] = 1;
            }
            r = ok && base_valider(m->base, erreur) ? (autre ? ECHEANCE_FAUSSEE : ECHEANCE_NAISSANCE) : -1;
        } else {
            int ok = 1;
            for (size_t k = 0; ok && k < n; k++) {
                int connu = 0;
                ok = base_courriel_connu(m->base, cle, uidvalidite, uids[k], &connu, erreur);
                connus[k] = (unsigned char)connu;
            }
            r = ok ? ECHEANCE_RIEN : -1;
        }
    } else if (base_occupee(m->base)) r = -2;
    base_annuler(m->base);   /* sans effet après une validation */
    if (!deja) {
        base_fermer(m->base);
        m->base = NULL;
    }
    return r;
}

/* L'échec d'un courriel, dans une transaction à lui (celle du bloc annulée, ou jamais commencée) ; validee : le bloc avait
 * déjà validé sa marque (3.64). */
static void ecrire_echec_courriel(Machine *m, const char *cle, int validee, Diagnostic *diag) {
    char *erreur = NULL;
    int ecrit = 0;
    const char *sorte = diag->message ? grym_echec_sorte(diag->message) : NULL;
    /* 3.148 : lu comme la sorte, rangé avec elle ; sans « L'application parle … », jamais (la base ne change pas) */
    const int traduit = m->nb_langues && diag->message && grym_est_traduit(diag->message);
    if (validee) marquer_echec_partiel(diag);
    if (!base_commencer(m->base, &erreur)
        || !(validee ? base_courriel_echec_apres_validation(m->base, cle, m->courriel_uidvalidite, m->courriel_uid,
                                                            m->courriel_designation, diag->message, sorte ? sorte : "autre",
                                                            traduit, diag->fichier, diag->ligne, &erreur)
                     : base_courriel_echec(m->base, cle, m->courriel_uidvalidite, m->courriel_uid, m->courriel_designation,
                                           diag->message, sorte ? sorte : "autre", traduit, diag->fichier,
                                           diag->ligne, &ecrit, &erreur))
        || !base_valider(m->base, &erreur)) {
        base_annuler(m->base);
        char *x = grym_formater("%s L'échec n'a pas pu s'écrire dans la base : %s", diag->message ? diag->message : "",
                                erreur ? erreur : "raison inconnue.");
        free(diag->message);
        diag->message = x;
    }
    free(erreur);
}

int machine_executer_courriel(Machine *m, Module *module, const char *cle, long long uidvalidite, long long uid,
                              const char *octets, size_t taille, Chaine *sortie, Diagnostic *diag) {
    memset(diag, 0, sizeof *diag);
    char *mess = echeance_messagerie_de_cle(cle);
    if (!mess) {
        diag->message = grym_formater("« %s » n'est pas la clé d'une messagerie.", cle);
        return -2;
    }
    free(mess);
    oublier_courriel(m);
    m->courriel_cle = grym_dupliquer(cle);
    m->courriel_uidvalidite = uidvalidite;
    m->courriel_uid = uid;
    MimeCourriel *c = grym_allouer(sizeof *c);
    char *illisible = NULL;
    if (mime_lire(octets ? octets : "", taille, c, &illisible)) {
        m->courriel = c;
        m->courriel_designation = mime_designation(c, uid);
    } else {
        free(c);
        m->courriel_designation = mime_designation(NULL, uid);
    }
    if (illisible) {   /* un courriel qui ne se lit pas : noté échoué, sans jouer le bloc, s'il ne l'est pas déjà */
        diag->message = illisible;
        const int deja = m->base != NULL;
        char *erreur = NULL;
        if (!m->base) m->base = ouvrir_la_base(m, module, &erreur);
        int r = -1;
        if (!m->base) {
            char *x = grym_formater("%s L'échec n'a pas pu s'écrire dans la base : %s", diag->message, erreur ? erreur : "?");
            free(diag->message);
            diag->message = x;
            r = -2;
        } else {
            int connu = 0;
            if (base_courriel_connu(m->base, cle, uidvalidite, uid, &connu, &erreur) && connu) r = 0;
            else ecrire_echec_courriel(m, cle, 0, diag);
            if (base_occupee(m->base)) r = -2;
            if (!deja) { base_fermer(m->base); m->base = NULL; }
        }
        free(erreur);
        oublier_courriel(m);
        if (r == 0) { free(diag->message); diag->message = NULL; }
        return r;
    }
    free(m->echeance_cle);
    m->echeance_cle = grym_dupliquer(cle);
    m->cle_courante = m->echeance_cle;
    m->echeance_prise = 0;
    m->en_echeance = 1;   /* toute l'exécution est le courriel : personne n'est devant l'écran */
    m->echeance_validee = 0;
    base_annoncer_echeance(m->chemin_base, cle, m->courriel_designation);
    const int ok = machine_executer(m, module, sortie, diag);
    const int prise = m->echeance_prise;
    const int validee = m->echeance_validee;
    m->echeance_validee = 0;
    m->en_echeance = 0;
    m->echeance_prise = 0;
    m->cle_courante = NULL;
    free(m->echeance_cle);
    m->echeance_cle = NULL;
    base_retirer_annonce(m->chemin_base);
    if (ok || !prise || !m->base) {
        oublier_courriel(m);
        return ok ? (prise ? 1 : 0) : -2;
    }
    ecrire_echec_courriel(m, cle, validee, diag);
    oublier_courriel(m);
    return -1;
}

int machine_echeance_a_faire(Machine *m, const Module *module, const char *cle, time_t maintenant, char occurrence[17],
                             char **erreur) {
    Echeance e;
    *erreur = NULL;
    occurrence[0] = '\0';
    if (!echeance_lire_cle(cle, &e)) { *erreur = grym_formater("« %s » n'est pas une clé d'échéance.", cle); return -1; }
    const int deja = m->base != NULL;
    if (!m->base) m->base = ouvrir_la_base(m, module, erreur);
    if (!m->base) return -1;
    int r = -1;
    char *faite = NULL;
    if (base_commencer(m->base, erreur) && base_echeance_lire(m->base, cle, &faite, erreur)) {
        Moment f, occ;
        const int connue = faite && moment_lire(faite, &f);
        const int quoi = echeance_a_jouer(&e, maintenant, connue ? &f : NULL, &occ);
        moment_iso(occ, occurrence);
        if (quoi == ECHEANCE_NAISSANCE || quoi == ECHEANCE_FAUSSEE)
            r = base_echeance_noter(m->base, cle, occurrence, quoi == ECHEANCE_NAISSANCE ? "née" : "repartie", erreur)
                && base_valider(m->base, erreur) ? quoi : -1;
        else r = quoi;
        if (r == ECHEANCE_RIEN || r < 0) occurrence[0] = '\0';
    } else if (base_occupee(m->base)) r = -2;
    free(faite);
    base_annuler(m->base);   /* sans effet après une validation */
    if (!deja) {   /* la prochaine exécution rouvre la base elle-même, avec sa copie avant mise à jour */
        base_fermer(m->base);
        m->base = NULL;
    }
    return r;
}

int machine_base_occupee(const Machine *m) { return m->base && base_occupee(m->base); }

int machine_echeance_due(Machine *m, const Module *module, const char *cle, time_t maintenant, char occurrence[17],
                         char **erreur) {
    const int r = machine_echeance_a_faire(m, module, cle, maintenant, occurrence, erreur);
    if (r != ECHEANCE_A_JOUER) occurrence[0] = '\0';
    return r == ECHEANCE_A_JOUER ? 1 : r < 0 ? -1 : 0;
}

/* Ce qu'une échéance demande à l'interface (3.53) : le code accessible depuis le bloc depart (ses appels suivis par nom,
 * toutes les versions d'une formule comprises), lu instruction par instruction. */
static const char *besoin_du_bloc(const Machine *m, const Module *module, const Bloc *b, char **sources, size_t nb_sources) {
    for (size_t ip = 0; ip < b->taille_code;) {
        const CodeInstruction code = (CodeInstruction)b->code[ip];
        const unsigned op = instruction_a_operande(code) && ip + 2 < b->taille_code
                          ? (unsigned)b->code[ip + 1] | ((unsigned)b->code[ip + 2] << 8) : 0;
        const char *nom = (code == I_LIRE_CHAMP || code == I_ECRIRE_CHAMP || code == I_INITIALISER_CHAMP
                           || code == I_TRADUIRE_VALEUR) && op < b->nb_noms ? b->noms[op] : NULL;
        if (code == I_ENVOI && !m->iface.envoyer) return "elle envoie sur internet";
        if (code == I_COURRIEL && !m->iface.courriel) return "elle envoie un courriel";
        if (code == I_LIGNES && op == 1 && !m->iface.transcrire_segments) return "elle transcrit un son";
        if (code == I_LIGNES && (op == 2 || op == 3) && !m->iface.separer_voix) return "elle sépare les voix d'un son";
        const int lit = code == I_LIRE_CHAMP || code == I_TRADUIRE_VALEUR;   /* 3.138 : une lecture, elle aussi */
        if (nom && lit && !strcmp(nom, "transcription") && !m->iface.transcrire) return "elle transcrit un son";
        if (nom && !lit && !m->iface.transcrire)
            for (size_t k = 0; k < nb_sources; k++)
                if (!strcmp(nom, sources[k])) return "elle transcrit un son";
        const size_t t = instruction_taille(code);
        ip += t ? t : 1;
    }
    (void)module;
    return NULL;
}

const char *machine_echeance_manque(const Machine *m, const Module *module, size_t depart) {
    if (!module || depart >= module->nb || !module->blocs[depart]) return NULL;
    /* les champs (des sons) que d'autres champs transcrivent : « texte␜mémo » dans le type du champ transcrit (§ 15.8) */
    size_t nb_champs = 0, nb_sources = 0;
    for (size_t c = 0; c < module->nb_classes; c++) nb_champs += module->classes[c].nb_champs;
    char **sources = grym_allouer((nb_champs ? nb_champs : 1) * sizeof *sources);
    for (size_t c = 0; c < module->nb_classes; c++) {
        const ClasseModule *cl = &module->classes[c];
        for (size_t k = 0; cl->types && k < cl->nb_champs; k++) {
            const char *x = cl->types[k] ? strchr(cl->types[k], '\x1c') : NULL;
            if (x) sources[nb_sources++] = (char *)(x + 1);
        }
    }
    unsigned char *vus = grym_allouer(module->nb ? module->nb : 1);
    memset(vus, 0, module->nb ? module->nb : 1);
    size_t *file = grym_allouer((module->nb ? module->nb : 1) * sizeof *file), n = 0;
    file[n++] = depart;
    vus[depart] = 1;
    const char *manque = NULL;
    while (n && !manque) {
        const Bloc *b = module->blocs[file[--n]];
        if (!b) continue;
        manque = besoin_du_bloc(m, module, b, sources, nb_sources);
        for (size_t ip = 0; ip < b->taille_code && !manque;) {   /* les formules appelées : toutes leurs versions */
            const CodeInstruction code = (CodeInstruction)b->code[ip];
            if (code == I_APPELER && ip + 2 < b->taille_code) {
                const unsigned op = (unsigned)b->code[ip + 1] | ((unsigned)b->code[ip + 2] << 8);
                for (size_t k = 0; op < b->nb_noms && k < module->nb; k++)
                    if (!vus[k] && module->blocs[k] && module->blocs[k]->nom && !strcmp(module->blocs[k]->nom, b->noms[op])) {
                        vus[k] = 1;
                        file[n++] = k;
                    }
            }
            const size_t t = instruction_taille(code);
            ip += t ? t : 1;
        }
    }
    free(file);
    free(vus);
    free(sources);
    return manque;
}
