/* Tests de l'arithmétique décimale, du bytecode et de la machine virtuelle, GrymoiR v0.2. */
#include "analyseur.h"
#include "bytecode.h"
#include "compilateur.h"
#include "vm.h"
#include "interface.h"
#include "empreinte.h"
#include "coffre.h"
#include "base.h"
#include "date.h"
#include "echeances.h"
#include "imprimeur.h"
#include "sqlite3.h"
#include "texte.h"
#include "textes.h"
#include "morse.h"
#include "serie.h"
#include "chemins.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dirent.h>
#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#else
#include <sys/stat.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

static int total = 0, echecs = 0;

/* Exécute une source ; renvoie la sortie sans le dernier saut de ligne,
 * ou « ERREUR l:c message ». */
static char *executer_source(Portee *portee, Machine *m, const char *src, int interactif) {
    Programme p;
    Diagnostic d;
    if (!analyser(src, strlen(src), portee, interactif, &p, &d)) {
        char *msg = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        return msg;
    }
    Chaine s = {0};
    Module *b = compiler(&p, &d);
    int ok = b && machine_executer(m, b, &s, &d);
    module_detruire(b);
    programme_liberer(&p);
    char *r = chaine_rendre(&s);
    if (!ok) {
        free(r);
        char *m = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        return m;
    }
    size_t l = strlen(r);
    if (l && r[l - 1] == '\n') r[l - 1] = '\0';
    return r;
}

static void signaler(int l, const char *src, const char *attendu, const char *obtenu);

/* Réponses scriptées (grammaire, § 17) : la question et ce qui attend vont dans la sortie,
 * comme à l'écran, puis la ligne suivante du script est rendue. */
typedef struct { const char *const *lignes; size_t n, i; } Script;

static char *reponses(void *contexte, Chaine *sortie, const char *question) {
    Script *sc = contexte;
    chaine_ajouter(sortie, question);
    chaine_ajouter(sortie, " ");
    if (sc->i == sc->n) return NULL;
    return grym_dupliquer(sc->lignes[sc->i++]);
}

static char *faux_transcrire(void *contexte, const unsigned char *octets, size_t taille, char **erreur);
static char *faux_segments(void *contexte, const unsigned char *octets, size_t taille, char **erreur);   /* 3.39 */
static char *fausses_voix(void *contexte, const unsigned char *octets, size_t taille, long nombre, char **erreur);   /* 3.40 */
static void faux_jouer(void *contexte, const unsigned char *octets, size_t taille, double debut, double fin);   /* 3.41 */
static int faux_compresser(void *contexte, const unsigned char *octets, size_t taille, unsigned char **sortie,
                           size_t *taille_sortie, char **erreur);   /* 3.43 */
static char jeux[256];   /* ce que le faux lecteur a joué, à la suite (3.41) */

static void verifier_saisie(int l, const char *src, const char *const *lignes, size_t n, const char *attendu) {
    total++;
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    Script sc = { lignes, n, 0 };
    machine_lecteur(m, reponses, &sc);
    char *r = executer_source(p, m, src, 0);
    int ok = attendu[0] == '~' ? strstr(r, attendu + 1) != NULL : strcmp(r, attendu) == 0;
    if (!ok) signaler(l, src, attendu, r);
    free(r);
    machine_detruire(m);
    portee_detruire(p);
}

static void signaler(int l, const char *src, const char *attendu, const char *obtenu) {
    echecs++;
    printf("ÉCHEC (test ligne %d)\n  source  : %s\n  attendu : %s\n  obtenu  : %s\n",
           l, src, attendu, obtenu);
}

/* Programme complet (mode fichier). Un attendu qui commence par « ~ » est un fragment. */
static void verifier(int l, const char *src, const char *attendu, int interactif) {
    total++;
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_transcripteur(m, faux_transcrire);   /* § 15.8 : un faux transcripteur, sans Whisper */
    machine_transcripteur_segments(m, faux_segments);   /* 3.39 */
    machine_separateur_voix(m, fausses_voix);           /* 3.40 */
    machine_joueur(m, faux_jouer);                     /* 3.41 */
    machine_compresseur(m, faux_compresser);            /* 3.43 */
    char *r = executer_source(p, m, src, interactif);
    int ok = attendu[0] == '~' ? strstr(r, attendu + 1) != NULL : strcmp(r, attendu) == 0;
    if (!ok) signaler(l, src, attendu, r);
    free(r);
    machine_detruire(m);
    portee_detruire(p);
}

#define CALC(expr, att)  verifier(__LINE__, expr, att, 1)
#define PROG(src, att)   verifier(__LINE__, src, att, 0)

/* Fichier d'essai, créé dans le dossier courant et retiré à la fin. */
static void creer_fichier(const char *nom, const void *octets, size_t n) {
    FILE *f = fopen(nom, "wb");
    if (f) { fwrite(octets, 1, n, f); fclose(f); }
}

/* Format d'une base (charte, art. 13) : PRAGMA user_version, ou −1 si illisible. */
static long format_base(const char *chemin) {
    sqlite3 *db = NULL;
    long v = -1;
    if (sqlite3_open_v2(chemin, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK) {
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(db, "PRAGMA user_version;", -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
            v = (long)sqlite3_column_int64(st, 0);
        sqlite3_finalize(st);
    }
    sqlite3_close(db);
    return v;
}

static void sql_direct(const char *chemin, const char *sql) {
    sqlite3 *db = NULL;
    if (sqlite3_open(chemin, &db) == SQLITE_OK) sqlite3_exec(db, sql, NULL, NULL, NULL);
    sqlite3_close(db);
}

/* Un nombre lu directement dans une base (la première colonne de la première ligne), -1 sinon. */
static long sql_nombre(const char *chemin, const char *sql) {
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    long v = -1;
    if (sqlite3_open_v2(chemin, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK
        && sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
        v = (long)sqlite3_column_int64(st, 0);
    sqlite3_finalize(st);
    sqlite3_close(db);
    return v;
}

/* Réponses scriptées qui, à la question « casser ? », font écrire un autre programme dans la base (une autre
 * connexion) : la ligne de montant 5 passe à -4, ce que la règle interdit. */
typedef struct { Script sc; const char *base; } ScriptCasseur;

static char *reponses_casseur(void *contexte, Chaine *sortie, const char *question) {
    ScriptCasseur *c = contexte;
    if (strcmp(question, "casser ?") == 0)
        sql_direct(c->base, "UPDATE \"e ligne\" SET \"c montant\" = '-4' WHERE \"c montant\" = '5';");
    return reponses(&c->sc, sortie, question);
}

/* Nombre d'index de ce nom dans la base : 1 s'il existe. */
static long index_existe(const char *chemin, const char *nom) {
    sqlite3 *db = NULL;
    long n = -1;
    if (sqlite3_open_v2(chemin, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK) {
        sqlite3_stmt *st = NULL;
        if (sqlite3_prepare_v2(db, "SELECT count(*) FROM sqlite_master WHERE type = 'index' AND name = ?", -1, &st, NULL) == SQLITE_OK) {
            sqlite3_bind_text(st, 1, nom, -1, SQLITE_TRANSIENT);
            if (sqlite3_step(st) == SQLITE_ROW) n = (long)sqlite3_column_int64(st, 0);
        }
        sqlite3_finalize(st);
    }
    sqlite3_close(db);
    return n;
}

/* Lance src sur la base chemin ; rend la sortie (à libérer). */
static char *lancer_sur(const char *chemin, const char *src) {
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_base(m, chemin);
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    return r;
}

/* Une interface « page » pour les tests (docs/vm.md, § 13) : tous les champs d'un coup, puis seuls les
 * champs refusés à nouveau, comme un navigateur qui renvoie la page. Réponses spéciales : « ANNULER »,
 * « VIDER ». Le journal note chaque page, ses champs et ses refus. */
typedef struct {
    const char *const *reponses;
    size_t n, i;
    Chaine journal;
    int effacements;
} Page;

/* Un faux transcripteur (§ 15.8) : il rend « transcription de N octets », pour vérifier que la machine l'appelle au
 * bon moment et range son texte au bon endroit, sans Whisper. */
static char *faux_transcrire(void *contexte, const unsigned char *octets, size_t taille, char **erreur) {
    (void)contexte; (void)octets;
    if (taille == 17) { *erreur = grym_dupliquer("modèle absent."); return NULL; }   /* un échec (24 octobre 2026) */
    if (taille == 18) return grym_dupliquer("");                                      /* un silence */
    return grym_formater("transcription de %lu octets", (unsigned long)taille);
}

/* Un faux transcripteur par segments (3.39) : deux segments, l'un en turc, l'autre en français ; 17 octets, un échec. */
static char *faux_segments(void *contexte, const unsigned char *octets, size_t taille, char **erreur) {
    (void)contexte; (void)octets;
    if (taille == 17) { *erreur = grym_dupliquer("modèle absent."); return NULL; }
    return grym_dupliquer("[{\"début\":0.5,\"fin\":2.25,\"langue\":\"tr\",\"texte\":\"Merhaba, nasılsınız?\","
                          "\"mots\":[{\"mot\":\"Merhaba,\",\"début\":0.5,\"fin\":1.1,\"douteux\":false},"
                          "{\"mot\":\"nasılsınız?\",\"début\":1.2,\"fin\":2.25,\"douteux\":true}]},"
                          "{\"début\":3.75,\"fin\":5,\"langue\":\"fr\",\"texte\":\"Bonjour.\","
                          "\"mots\":[{\"mot\":\"Bonjour.\",\"début\":3.75,\"fin\":5,\"douteux\":false}]}]");
}

/* Un faux séparateur de voix (3.40) : trois passages, deux voix ; le nombre demandé se lit dans le dernier ; 17 octets,
 * un échec. */
static char *fausses_voix(void *contexte, const unsigned char *octets, size_t taille, long nombre, char **erreur) {
    (void)contexte; (void)octets;
    if (taille == 17) { *erreur = grym_dupliquer("les modèles des voix sont introuvables."); return NULL; }
    return grym_formater("[{\"début\":0.5,\"fin\":3.25,\"voix\":1},{\"début\":3.5,\"fin\":8,\"voix\":2},"
                         "{\"début\":8.25,\"fin\":9,\"voix\":%ld}]", nombre ? nombre : 1);
}

/* Un faux lecteur (3.41) : note « taille:début:fin » ou « stop » à la suite de jeux. */
static void faux_jouer(void *contexte, const unsigned char *octets, size_t taille, double debut, double fin) {
    (void)contexte;
    char t[64];
    if (!octets) snprintf(t, sizeof t, "stop;");
    else snprintf(t, sizeof t, "%zu:%.2f:%.2f;", taille, debut, fin);
    strncat(jeux, t, sizeof jeux - strlen(jeux) - 1);
}

/* Un faux compresseur (3.43) : cinq octets à la signature d'un MP3 ; 17 octets en entrée, un échec. */
static int faux_compresser(void *contexte, const unsigned char *octets, size_t taille, unsigned char **sortie,
                           size_t *taille_sortie, char **erreur) {
    (void)contexte; (void)octets;
    if (taille == 17) { *erreur = grym_dupliquer("il ne se décode pas."); return 0; }
    *sortie = malloc(5);
    memcpy(*sortie, "ID3\x04\x00", 5);
    *taille_sortie = 5;
    return 1;
}

static int page_disponible(void *contexte) { (void)contexte; return 1; }

static Issue page_formulaire(void *contexte, Chaine *sortie, Champ *champs, size_t n, size_t *arret,
                             Validation valider, void *vcontexte) {
    Page *p = contexte;
    (void)sortie;
    char *acceptes = calloc(n ? n : 1, 1);
    int refus;
    chaine_ajouter(&p->journal, "page");
    do {
        refus = 0;
        for (size_t k = 0; k < n; k++) {
            if (acceptes[k]) continue;
            chaine_ajouter(&p->journal, " ");
            chaine_ajouter(&p->journal, champs[k].libelle);
            if (champs[k].valeur) { chaine_ajouter(&p->journal, "="); chaine_ajouter(&p->journal, champs[k].valeur); }
            if (champs[k].videable) chaine_ajouter(&p->journal, "(videable)");
            if (p->i >= p->n) { free(acceptes); *arret = k; return ISSUE_FIN; }
            const char *r = p->reponses[p->i++];
            if (strcmp(r, "ANNULER") == 0) { free(acceptes); *arret = k; return ISSUE_ANNULE; }
            champs[k].vider = strcmp(r, "VIDER") == 0;
            champs[k].ligne = grym_dupliquer(champs[k].vider ? "" : r);
            char *message = NULL;
            int v = valider(vcontexte, k, &message);
            if (v < 0) { free(message); free(acceptes); *arret = k; return ISSUE_ARRET; }
            if (v > 0) {
                chaine_ajouter(&p->journal, " !");
                chaine_ajouter(&p->journal, message);
                refus = 1;
            } else {
                acceptes[k] = 1;
            }
            free(message);
        }
    } while (refus);
    free(acceptes);
    return ISSUE_REPONDU;
}

static void page_effacer(void *contexte, Chaine *sortie) { (void)sortie; ((Page *)contexte)->effacements++; }

/* Exécute src avec l'interface page ; rend la sortie suivie du journal (à libérer). */
static char *avec_page(const char *src, const char *const *reponses, size_t n, int *effacements) {
    Page pg = { reponses, n, 0, {0}, 0 };
    Interface i = { &pg, page_disponible, page_formulaire, page_effacer, 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL , NULL, NULL /* duree_son, 3.128 : langue */, NULL /* 3.143 */ };
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_interface(m, &i);
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    char *j = chaine_rendre(&pg.journal);
    char *tout = grym_formater("%s\n%s", r, j);
    free(r);
    free(j);
    if (effacements) *effacements = pg.effacements;
    return tout;
}

static int fichier_existe(const char *nom) {
    FILE *f = fopen(nom, "rb");
    if (f) fclose(f);
    return f != NULL;
}

#define APT_M "Une chose horodatée a : une date.\nUne chose numérotée a : un numéro.\nUne personne a : un nom.\n"


/* ---------------------------------------------------------------- */
/* La base chiffrée (2.37, § 16.18)                                  */
/* ---------------------------------------------------------------- */

static char *lancer_chiffre(const char *chemin, const char *mdp, const char *src) {
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_base(m, chemin);
    machine_mot_de_passe_base(m, mdp);
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    return r;
}

/* Vrai si le fichier contient ce texte en clair. */
static int contient_en_clair(const char *chemin, const char *texte) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return 0;
    static char tout[1 << 20];
    const size_t n = fread(tout, 1, sizeof tout, f), l = strlen(texte);
    fclose(f);
    for (size_t i = 0; i + l <= n; i++) if (memcmp(tout + i, texte, l) == 0) return 1;
    return 0;
}

static void verifier_chiffre(int ligne, const char *chemin, const char *mdp, const char *src, const char *attendu) {
    char *r = lancer_chiffre(chemin, mdp, src);
    total++;
    const int ok = attendu[0] == '~' ? strstr(r, attendu + 1) != NULL : strcmp(r, attendu) == 0;
    if (!ok) { echecs++; signaler(ligne, src, attendu, r); }
    free(r);
}

/* Les copies datées que fait une mise à jour (« _essai_mig avant mise à jour 2026-11-10 1009.grymd », § 16.6), ses clés
 * comprises : balayées à la fin, sans quoi chaque « make test » en laissait de nouvelles à la racine du dépôt
 * (10 novembre 2026 : quarante après cinq passages). */
static void effacer_copies_de_mise_a_jour(void) {
    DIR *d = opendir(".");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL)
        if (strncmp(e->d_name, "_essai", 6) == 0 && strstr(e->d_name, " avant mise à jour ")) remove(e->d_name);
    closedir(d);
}

static void effacer_base(const char *b) {
    const char *suffixes[] = { "", ".clés", ".restaurer", ".restaurer.clés", "-wal", "-shm" };
    for (size_t k = 0; k < sizeof suffixes / sizeof *suffixes; k++) {
        char *c = grym_formater("%s%s", b, suffixes[k]);
        remove(c);
        free(c);
    }
}

static void essais_base_chiffree(void) {
#define NOTE "Une note, conservée, a :\n    un texte (texte).\n"
#define CH "La base est chiffrée.\n" NOTE
    const char *b = "_essai_chiffree.grymd";
    effacer_base(b);
    /* la première fois : les clés naissent, la base est chiffrée, rien de lisible dans le fichier */
    verifier_chiffre(__LINE__, b, "essai-essai",
                     CH "La n vaut une nouvelle note :\n    Le texte vaut « secret-anamnese ».\nConserver la n.\n"
                        "Afficher le nombre de notes conservées.", "1");
    total++;
    if (!fichier_existe("_essai_chiffree.grymd.clés") || contient_en_clair(b, "secret-anamnese") || contient_en_clair(b, "SQLite format 3")) {
        echecs++;
        printf("ÉCHEC (ligne %d) : la base n'est pas chiffrée, ou ses clés manquent\n", __LINE__);
    }
    /* le bon mot de passe l'ouvre ; un autre, ou aucun, non */
    verifier_chiffre(__LINE__, b, "essai-essai", CH "Afficher le texte de la note conservée dont le texte contient « secret ».", "secret-anamnese");
    verifier_chiffre(__LINE__, b, "autre-mot", CH "Afficher le nombre de notes conservées.", "~Mot de passe faux.");
    verifier_chiffre(__LINE__, b, NULL, CH "Afficher le nombre de notes conservées.", "~sans son mot de passe, rien ne s'ouvre");
    /* sans la déclaration, la base chiffrée ne se lit pas */
    verifier_chiffre(__LINE__, b, NULL, NOTE "Afficher le nombre de notes conservées.", "~écris « La base est chiffrée. » en tête du programme");
    /* la sauvegarde : un coffre de format 2, rien de lisible ; « avec le mot de passe » refusé sur une base chiffrée */
    remove("_essai_chiffree_copie.coffre");
    verifier_chiffre(__LINE__, b, "essai-essai", CH "Sauvegarder la base dans « _essai_chiffree_copie.coffre ».\nAfficher « fait ».", "fait");
    total++;
    {
        FILE *f = fopen("_essai_chiffree_copie.coffre", "rb");
        char tete[12] = "";
        if (f) { if (fread(tete, 1, 12, f) != 12) tete[0] = 0; fclose(f); }
        if (memcmp(tete, "GRYMCOFFRE2\n", 12) != 0 || contient_en_clair("_essai_chiffree_copie.coffre", "secret-anamnese")) {
            echecs++;
            printf("ÉCHEC (ligne %d) : le coffre de format 2\n", __LINE__);
        }
    }
    verifier_chiffre(__LINE__, b, "essai-essai", CH "Sauvegarder la base dans « x.coffre » avec le mot de passe « m ».",
                     "~sa sauvegarde l'est d'office, avec ses clés");
    /* le mot de passe change : l'ancien ne sert plus, le nouveau ouvre ; un faux actuel est refusé */
    verifier_chiffre(__LINE__, b, "essai-essai", CH "Changer le mot de passe de la base pour « nouveau-mot », l'ancien étant « faux ».",
                     "~Le mot de passe actuel est faux.");
    verifier_chiffre(__LINE__, b, "essai-essai", CH "Changer le mot de passe de la base pour « nouveau-mot », l'ancien étant « essai-essai ».\n"
                                                 "Afficher « changé ».", "changé");
    verifier_chiffre(__LINE__, b, "essai-essai", CH "Afficher 1.", "~Mot de passe faux.");
    verifier_chiffre(__LINE__, b, "nouveau-mot", CH "Afficher le nombre de notes conservées.", "1");
    /* la restauration du coffre d'avant : rien en clair en attente ; elle s'ouvre avec le mot de passe de sa copie */
    verifier_chiffre(__LINE__, b, "nouveau-mot", CH "La m vaut une nouvelle note :\n    Le texte vaut « deuxième ».\nConserver la m.\n"
                                                 "Restaurer la base depuis « _essai_chiffree_copie.coffre » avec le mot de passe « essai-essai ».\n"
                                                 "Afficher « prête ».", "prête");
    total++;
    if (contient_en_clair("_essai_chiffree.grymd.restaurer", "secret-anamnese")) { echecs++; printf("ÉCHEC (ligne %d) : attente en clair\n", __LINE__); }
    verifier_chiffre(__LINE__, b, "nouveau-mot", CH "Afficher 1.", "~elle s'ouvre avec le mot de passe de sa copie");
    verifier_chiffre(__LINE__, b, "essai-essai", CH "Afficher le nombre de notes conservées.", "1");
    total++;
    if (contient_en_clair(b, "secret-anamnese")) { echecs++; printf("ÉCHEC (ligne %d) : la base restaurée est en clair\n", __LINE__); }
    /* une base en clair, d'avant la déclaration, se chiffre sur place à la première ouverture */
    const char *c = "_essai_clair.grymd";
    effacer_base(c);
    verifier_chiffre(__LINE__, c, NULL, NOTE "La n vaut une nouvelle note :\n    Le texte vaut « secret-anamnese ».\nConserver la n.\nAfficher 1.", "1");
    total++;
    if (!contient_en_clair(c, "secret-anamnese")) { echecs++; printf("ÉCHEC (ligne %d) : la base d'essai devrait être en clair\n", __LINE__); }
    verifier_chiffre(__LINE__, c, "essai-essai", CH "Afficher le nombre de notes conservées.", "1");
    total++;
    if (contient_en_clair(c, "secret-anamnese")) { echecs++; printf("ÉCHEC (ligne %d) : la base n'a pas été chiffrée sur place\n", __LINE__); }
    /* la phrase : une seule fois, au premier niveau ; « Changer » sur une base qui n'est pas chiffrée */
    verifier_chiffre(__LINE__, NULL, NULL, "La base est chiffrée.\nLa base est chiffrée.", "~se déclare une seule fois");
    verifier_chiffre(__LINE__, NULL, NULL, "Si vrai :\n    La base est chiffrée.", "~au premier niveau");
    effacer_base(c);
    verifier_chiffre(__LINE__, c, NULL, NOTE "Changer le mot de passe de la base pour « a », l'ancien étant « b ».", "~n'est pas chiffrée");
    effacer_base(b);
    effacer_base(c);
    remove("_essai_chiffree_copie.coffre");
    {   /* les « avant restauration » laissés par l'essai */
        DIR *d = opendir(".");
        struct dirent *e;
        while (d && (e = readdir(d)))
            if (!strncmp(e->d_name, "_essai_chiffree.grymd avant restauration", 40)) remove(e->d_name);
        if (d) closedir(d);
    }
    /* Un secret (§ 22.17, 2.40) : rangé tel quel dans une base chiffrée, illisible dans le fichier ; sa présence se teste,
       la fiche le cache, le lire est refusé, et il ne se vérifie pas comme un mot de passe */
#define CAB "La base est chiffrée.\nUn cabinet, conservé, a :\n    un nom (texte), unique,\n    une clé (secret), facultative.\n"
    const char *s = "_essai_secret.grymd";
    effacer_base(s);
    verifier_chiffre(__LINE__, s, "essai-essai",
                     CAB "Le c vaut un nouveau cabinet :\n    Le nom vaut « Praxis ».\n    La clé vaut « cle-api-4417 ».\n"
                         "Conserver le c.\nSi la clé du c est présente, afficher « présente ».\nAfficher la fiche du c.",
                     "présente\nCabinet Praxis\n  Nom  Praxis\n  Clé  ••••••");
    total++;
    if (contient_en_clair(s, "cle-api-4417")) {
        echecs++;
        printf("ÉCHEC (ligne %d) : un secret se lit dans le fichier de la base\n", __LINE__);
    }
    verifier_chiffre(__LINE__, s, "essai-essai", CAB "Afficher la clé du cabinet conservé.",
                     "~« clé » est un secret : il ne se lit que pour être envoyé.");
    verifier_chiffre(__LINE__, s, "essai-essai", CAB "Si « cle-api-4417 » correspond à la clé du cabinet conservé, afficher « oui ».",
                     "~« clé » est un secret : il ne se lit que pour être envoyé.");
    /* dans un envoi, le secret se lit (2.42) : la console n'envoie pas, et le dit */
    verifier_chiffre(__LINE__, s, "essai-essai", CAB "La r vaut l'envoi à « https://exemple.ch/api » de :\n"
                                                 "    « clé » : la clé du cabinet conservé,\n    « n » : 3.\n",
                     "~Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée.");
    verifier_chiffre(__LINE__, s, "essai-essai", CAB "La clé du cabinet conservé devient « autre ».\n"
                                                 "Si la clé du cabinet conservé est présente, afficher « gardée ».", "gardée");
    effacer_base(s);
#undef CAB
#undef CH
#undef NOTE
}

static char *lancer_chiffre_dans(const char *dossier, const char *chemin, const char *mdp, const char *src) {
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_dossier(m, dossier);
    machine_base(m, chemin);
    machine_mot_de_passe_base(m, mdp);
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    return r;
}

static unsigned char *lire_fichier_entier(const char *chemin, size_t *n) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    static unsigned char t[1 << 16];
    *n = fread(t, 1, sizeof t, f);
    fclose(f);
    unsigned char *r = malloc(*n ? *n : 1);
    memcpy(r, t, *n);
    return r;
}

#define VRAI(c, quoi) do { total++; if (!(c)) { echecs++; printf("ÉCHEC (ligne %d) : %s\n", __LINE__, quoi); } } while (0)

/* Le secours (étape 3) : la clé de secours du développeur ; sa partie publique dans le projet donne à chaque base une
 * enveloppe de secours ; la partie secrète remet un mot de passe à neuf, sur la base ou depuis un coffre. */
static void essais_secours(void) {
#define CH "La base est chiffrée.\nUne note, conservée, a :\n    un texte (texte).\n"
    char *e = NULL;
    unsigned char pub[32], sec[32], pub2[32], sec2[32];
    size_t nf = 0, nf2 = 0;
    VRAI(!secours_creer("court", pub, &nf, &e) && e && strstr(e, "douze"), "mot de passe de secours trop court refusé");
    free(e); e = NULL;
    unsigned char *fichier = secours_creer("superadmin-essai", pub, &nf, &e);
    unsigned char *fichier2 = secours_creer("un-autre-developpeur", pub2, &nf2, &e);
    VRAI(fichier && fichier2 && nf == 141, "la clé de secours naît (141 octets)");
    unsigned char lue[32];
    VRAI(fichier && secours_publique(fichier, nf, lue) && memcmp(lue, pub, 32) == 0, "sa partie publique se lit sans mot de passe");
    VRAI(fichier && !secours_ouvrir(fichier, nf, "faux-faux-faux", sec, &e), "mot de passe de secours faux refusé");
    free(e); e = NULL;
    VRAI(fichier && secours_ouvrir(fichier, nf, "superadmin-essai", sec, &e), "le bon mot de passe ouvre la clé de secours");
    VRAI(fichier2 && secours_ouvrir(fichier2, nf2, "un-autre-developpeur", sec2, &e), "la seconde clé s'ouvre");
    char h[65];
    secours_hex_ecrire(pub, h);
    VRAI(secours_hex_lire(h, lue) && memcmp(lue, pub, 32) == 0, "la clé publique en hexadécimal, aller et retour");
#ifdef _WIN32
    _mkdir("_essai_secours");
#else
    mkdir("_essai_secours", 0755);
#endif
    const char *b = "_essai_secours/app.grymd";
    effacer_base(b);
    remove("_essai_secours/clé-de-secours.pub");
    /* une base née sans clé publique : pas d'enveloppe de secours */
    char *r = lancer_chiffre_dans("_essai_secours", b, "mot-de-nicolas", CH "La n vaut une nouvelle note :\n    Le texte vaut « a ».\nConserver la n.\nAfficher 1.");
    free(r);
    size_t nc = 0;
    unsigned char *cles = lire_fichier_entier("_essai_secours/app.grymd.clés", &nc);
    VRAI(cles && !cles_ont_secours(cles, nc), "sans clé publique, pas d'enveloppe de secours");
    free(cles);
    VRAI(!base_secourir(b, sec, "neuf-mot-de-passe", &e) && e && strstr(e, "pas d'enveloppe de secours"), "le secours refusé, et dit pourquoi");
    free(e); e = NULL;
    /* la clé publique posée dans le projet : l'enveloppe s'ajoute à l'ouverture suivante */
    FILE *f = fopen("_essai_secours/clé-de-secours.pub", "wb");
    if (f) { fputs(h, f); fputc('\n', f); fclose(f); }
    r = lancer_chiffre_dans("_essai_secours", b, "mot-de-nicolas", CH "Afficher le nombre de notes conservées.");
    VRAI(r && !strcmp(r, "1"), "la base s'ouvre comme avant");
    free(r);
    cles = lire_fichier_entier("_essai_secours/app.grymd.clés", &nc);
    VRAI(cles && cles_ont_secours(cles, nc), "l'enveloppe de secours ajoutée");
    free(cles);
    /* une sauvegarde, faite avec l'enveloppe de secours */
    remove("_essai_secours/copie.coffre");
    r = lancer_chiffre_dans("_essai_secours", b, "mot-de-nicolas", CH "Sauvegarder la base dans « copie.coffre ».\nAfficher « fait ».");
    VRAI(r && !strcmp(r, "fait"), "la sauvegarde");
    free(r);
    /* Nicolas oublie : une autre clé de secours ne sert à rien ; la bonne remet un mot de passe neuf */
    VRAI(!base_secourir(b, sec2, "neuf-mot-de-passe", &e) && e && strstr(e, "n'est pas celle de cette base"), "une autre clé refusée");
    free(e); e = NULL;
    VRAI(base_secourir(b, sec, "neuf-mot-de-passe", &e), "le secours remet un mot de passe");
    r = lancer_chiffre_dans("_essai_secours", b, "mot-de-nicolas", CH "Afficher 1.");
    VRAI(r && strstr(r, "Mot de passe faux."), "l'ancien ne sert plus");
    free(r);
    r = lancer_chiffre_dans("_essai_secours", b, "neuf-mot-de-passe", CH "Afficher le nombre de notes conservées.");
    VRAI(r && !strcmp(r, "1"), "le nouveau ouvre la base, ses données intactes");
    free(r);
    VRAI(fichier_existe("_essai_secours/app.grymd.clés avant secours"), "les anciennes clés gardées");
    /* l'ordinateur perdu, le mot de passe oublié : depuis le coffre, une base neuve */
    remove("_essai_secours/sauvee.grymd");
    remove("_essai_secours/sauvee.grymd.clés");
    VRAI(base_secourir_coffre("_essai_secours/copie.coffre", sec, "mot-retrouve", "_essai_secours/sauvee.grymd", &e), "le secours depuis un coffre");
    VRAI(!base_secourir_coffre("_essai_secours/copie.coffre", sec, "mot-retrouve", "_essai_secours/sauvee.grymd", &e) && e && strstr(e, "jamais écrasé"),
         "jamais par-dessus une base");
    free(e); e = NULL;
    r = lancer_chiffre_dans("_essai_secours", "_essai_secours/sauvee.grymd", "mot-retrouve", CH "Afficher le texte de la note conservée dont le texte est « a ».");
    VRAI(r && !strcmp(r, "a"), "la base sauvée s'ouvre avec le mot de passe retrouvé");
    free(r);
    VRAI(!contient_en_clair("_essai_secours/sauvee.grymd", "SQLite format 3"), "la base sauvée est chiffrée");
    free(fichier);
    free(fichier2);
    effacer_base(b);
    effacer_base("_essai_secours/sauvee.grymd");
    remove("_essai_secours/app.grymd.clés avant secours");
    remove("_essai_secours/copie.coffre");
    remove("_essai_secours/clé-de-secours.pub");
    remove("_essai_secours");
#undef CH
}

/* ---------------------------------------------------------------- */
/* Fichiers utilisés (grammaire, § 21)                              */
/* ---------------------------------------------------------------- */

static void ecrire_source(const char *nom, const char *texte) { creer_fichier(nom, texte, strlen(texte)); }

/* Analyse le fichier `chemin` avec ceux qu'il utilise, le compile, passe le module par le format .grymb
 * (il doit tourner sans les sources), puis l'exécute. Sortie, ou « ERREUR [fichier:]l:c message ». */
static char *lancer_fichier(const char *chemin) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return grym_dupliquer("ERREUR fichier absent");
    static char tampon[65536];
    size_t n = fread(tampon, 1, sizeof tampon - 1, f);
    fclose(f);
    tampon[n] = '\0';
    Portee *portee = portee_creer();
    portee_fichier(portee, chemin);
    Programme p;
    Diagnostic d;
    size_t l = strlen(chemin);
    int compact = l > 6 && strcmp(chemin + l - 6, ".grymc") == 0;
    int ok = compact ? analyser_compact(tampon, n, portee, &p, &d) : analyser(tampon, n, portee, 0, &p, &d);
    portee_detruire(portee);
    if (!ok) {
        char *r = d.fichier ? grym_formater("ERREUR %s:%d:%d %s", d.fichier, d.ligne, d.colonne, d.message)
                            : grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        return r;
    }
    Module *b = compiler(&p, &d);
    programme_liberer(&p);
    size_t taille = 0;
    unsigned char *octets = module_serialiser(b, &taille);
    module_detruire(b);
    char *erreur = NULL;
    b = module_lire(octets, taille, &erreur);
    free(octets);
    if (!b) { char *r = grym_formater("ERREUR relecture : %s", erreur); free(erreur); return r; }
    Machine *m = machine_creer();
    Chaine s = {0};
    ok = machine_executer(m, b, &s, &d);
    module_detruire(b);
    machine_detruire(m);
    char *r = chaine_rendre(&s);
    if (!ok) {
        free(r);
        r = d.fichier ? grym_formater("ERREUR %s:%d:%d %s", d.fichier, d.ligne, d.colonne, d.message)
                      : grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        return r;
    }
    size_t lr = strlen(r);
    if (lr && r[lr - 1] == '\n') r[lr - 1] = '\0';
    return r;
}

static void verifier_fichier(int ligne, const char *chemin, const char *attendu) {
    total++;
    char *r = lancer_fichier(chemin);
    int ok = attendu[0] == '~' ? strstr(r, attendu + 1) != NULL : strcmp(r, attendu) == 0;
    if (!ok) signaler(ligne, chemin, attendu, r);
    free(r);
}
#define FICHIER(chemin, att) verifier_fichier(__LINE__, chemin, att)

static void essais_utiliser(void) {
    static const char *const FICHIERS[] = {
        "_u_donnees.grym", "_u_prog.grym", "_u_tard.grym", "_u_exec.grym", "_u_b.grym", "_u_faux.grym",
        "_u_c.grym", "_u_x.grym", "_u_y.grym", "_u_d.grym", "_u_self.grym", "_u_absent.grym", "_u_ext.grym",
        "_u_deux.grym", "_u_deux.grymc", "_u_e.grym", "_u_dup.grym", "_u_div.grym", "_u_h.grym",
        "_u_haut.grym", "_u_gauche.grym", "_u_droite.grym", "_u_bas.grym", "_u_compact.grymc", "_u_k.grym",
        "tests/_u_commun.grym", "tests/_u_fiches.grym", "_u_sous.grym", "_u_prog.grymc", "_u_texte.grym",
        "_u_gdon.grym", "_u_gprog.grym", "_u_regle.grym", "_u_regle_prog.grym", "_u_regle_prog.grymd"
    };
    ecrire_source("_u_donnees.grym", "Remarque : les données.\nUn compositeur, conservé, a :\n    un nom (texte), unique.\n"
                                     "Le carré d'un nombre vaut nombre × nombre.\n");
    /* l'essentiel : une remarque, puis « Utiliser », puis le programme, qui voit classes et formules */
    ecrire_source("_u_prog.grym", "Remarque : le programme.\nUtiliser « _u_donnees ».\nAfficher le carré de 7.\n"
                                  "Le c vaut un nouveau compositeur :\n    Le nom vaut « Bach ».\nAfficher nom du c.\n");
    FICHIER("_u_prog.grym", "49\nBach");
    /* une règle déclarée dans un fichier utilisé vaut dans le programme qui l'utilise (§ 16.14, § 21) */
    ecrire_source("_u_regle.grym", "Un stock, conservé, a :\n    une quantité (nombre).\n"
                                   "Chaque stock conservé vérifie :\n    la quantité du stock ≥ 0,\n    sinon « Stock négatif. ».\n");
    ecrire_source("_u_regle_prog.grym", "Utiliser « _u_regle ».\nLe s vaut un nouveau stock :\n    La quantité vaut −1.\n"
                                        "Conserver le s.\n");
    FICHIER("_u_regle_prog.grym", "~Stock négatif.");
    /* formater un fichier qui en utilise un autre garde les genres qui y sont déclarés (§ 12, § 21) */
    {
        ecrire_source("_u_gdon.grym", "Une facture, conservée, a :\n    une échéance (date), facultative.\n"
                                      "La remise d'un montant vaut montant ÷ 10.\n");
        const char *src = "Utiliser « _u_gdon ».\n\nLa f vaut une nouvelle facture.\n"
                          "Si l'échéance de la f est absente, afficher la remise de 50.\n";
        ecrire_source("_u_gprog.grym", src);
        Portee *pt = portee_creer();
        portee_fichier(pt, "_u_gprog.grym");
        Programme pg;
        Diagnostic dg;
        total++;
        if (!analyser(src, strlen(src), pt, 0, &pg, &dg)) {
            signaler(__LINE__, src, "(analyse)", dg.message);
            diagnostic_liberer(&dg);
        } else {
            char *canon = imprimer_litteraire(&pg);
            if (strcmp(canon, src) != 0) signaler(__LINE__, src, src, canon);
            free(canon);
            programme_liberer(&pg);
        }
        portee_detruire(pt);
    }
    /* en tête du fichier seulement */
    ecrire_source("_u_tard.grym", "Afficher 1.\nUtiliser « _u_donnees ».\n");
    FICHIER("_u_tard.grym", "ERREUR 2:1 « Utiliser » se place en tête du fichier, avant toute autre phrase.");
    /* un fichier utilisé ne contient que des déclarations */
    ecrire_source("_u_exec.grym", "Le carré d'un n vaut n × n.\nLe x vaut 1.\n");
    ecrire_source("_u_b.grym", "Utiliser « _u_exec ».\n");
    FICHIER("_u_b.grym", "ERREUR 1:10 « _u_exec.grym » contient une phrase qui s'exécute (ligne 2) : "
                         "seul un fichier de déclarations s'utilise.");
    /* une erreur dans un fichier utilisé désigne ce fichier */
    ecrire_source("_u_faux.grym", "Un client a :\n    un nom,\n    un nom.\n");
    ecrire_source("_u_c.grym", "Utiliser « _u_faux ».\n");
    FICHIER("_u_c.grym", "ERREUR _u_faux.grym:3:8 Champ « nom » déjà nommé.");
    /* utilisation circulaire, et fichier qui s'utilise lui-même */
    ecrire_source("_u_x.grym", "Utiliser « _u_y ».\n");
    ecrire_source("_u_y.grym", "Utiliser « _u_x ».\n");
    ecrire_source("_u_d.grym", "Utiliser « _u_x ».\n");
    FICHIER("_u_d.grym", "~Utilisation circulaire : « _u_x.grym » s'utilise lui-même");
    ecrire_source("_u_self.grym", "Utiliser « _u_self ».\n");
    FICHIER("_u_self.grym", "ERREUR 1:10 Un fichier ne s'utilise pas lui-même.");
    /* fichier introuvable, extension écrite, deux formes du même nom */
    ecrire_source("_u_absent.grym", "Utiliser « _u_rien ».\n");
    FICHIER("_u_absent.grym", "ERREUR 1:10 « _u_rien » introuvable : ni « _u_rien.grym » ni « _u_rien.grymc ».");
    ecrire_source("_u_ext.grym", "Utiliser « _u_donnees.grym ».\n");
    FICHIER("_u_ext.grym", "~Écris le fichier sans extension : « Utiliser « _u_donnees ». »");
    ecrire_source("_u_deux.grymc", "# vide\n");
    ecrire_source("_u_texte.grym", "Utiliser « _u_deux ».\n");
    ecrire_source("_u_deux.grym", "Remarque : vide.\n");
    FICHIER("_u_texte.grym", "~« _u_deux » désigne à la fois « _u_deux.grym » et « _u_deux.grymc »");
    /* un conflit nomme le fichier de l'autre déclaration */
    ecrire_source("_u_dup.grym", "Un compositeur a : un nom.\n");
    ecrire_source("_u_e.grym", "Utiliser « _u_donnees ».\nUtiliser « _u_dup ».\n");
    FICHIER("_u_e.grym", "ERREUR _u_dup.grym:1:4 La classe « compositeur » existe déjà : déclarée dans "
                         "« _u_donnees.grym », ligne 2.");
    /* une erreur d'exécution dans une formule d'un fichier utilisé, après passage par le bytecode */
    ecrire_source("_u_div.grym", "Le quotient d'un a et d'un b vaut a ÷ b.\n");
    ecrire_source("_u_h.grym", "Utiliser « _u_div ».\nAfficher le quotient de 1 et de 0.\n");
    FICHIER("_u_h.grym", "ERREUR _u_div.grym:1:37 Division par zéro.");
    /* un losange : deux fichiers utilisent le même, lu une seule fois */
    ecrire_source("_u_bas.grym", "Un point a : un x.\n");
    ecrire_source("_u_gauche.grym", "Utiliser « _u_bas ».\nLe double d'un n vaut n × 2.\n");
    ecrire_source("_u_droite.grym", "Utiliser « _u_bas ».\nLe triple d'un n vaut n × 3.\n");
    ecrire_source("_u_haut.grym", "Utiliser « _u_gauche ».\nUtiliser « _u_droite ».\nLe p vaut un nouveau point :\n"
                                  "    Le x vaut le double du triple de 2.\nAfficher x de p.\n");
    FICHIER("_u_haut.grym", "12");
    /* un fichier utilisé en forme compacte */
    ecrire_source("_u_compact.grymc", "_calcul _le cube(_un n) << n × n × n\n");
    ecrire_source("_u_k.grym", "Utiliser « _u_compact ».\nAfficher le cube de 3.\n");
    FICHIER("_u_k.grym", "27");
    /* le chemin part du dossier du fichier qui utilise */
    ecrire_source("tests/_u_commun.grym", "Le double d'un n vaut n × 2.\n");
    ecrire_source("tests/_u_fiches.grym", "Utiliser « _u_commun ».\nLe triple d'un n vaut n × 3.\n");
    ecrire_source("_u_sous.grym", "Utiliser « tests/_u_fiches ».\nAfficher le double du triple de 5.\n");
    FICHIER("_u_sous.grym", "30");
    /* un programme principal en forme compacte */
    ecrire_source("_u_prog.grymc", "_utiliser « _u_donnees »\n_afficher carré(4)\n");
    FICHIER("_u_prog.grymc", "16");

    {   /* l'impression garde la phrase, jamais les déclarations du fichier utilisé ; aller et retour compacts */
        total += 2;
        Portee *portee = portee_creer();
        portee_fichier(portee, "_u_prog.grym");
        const char *src = "Remarque : le programme.\nUtiliser « _u_donnees ».\nAfficher le carré de 7.\n";
        Programme p;
        Diagnostic d;
        if (analyser(src, strlen(src), portee, 0, &p, &d)) {
            char *l = imprimer_litteraire(&p), *c = imprimer_compact(&p);
            if (strcmp(l, src) != 0) signaler(__LINE__, src, src, l);
            const char *ac = "# le programme.\n_utiliser « _u_donnees »\n_afficher carré(7)\n";
            if (strcmp(c, ac) != 0) signaler(__LINE__, src, ac, c);
            free(l);
            free(c);
            programme_liberer(&p);
        } else {
            signaler(__LINE__, src, "analyse", d.message);
            diagnostic_liberer(&d);
            echecs++;
        }
        portee_detruire(portee);
    }
    {   /* boucle interactive : « Utiliser » depuis le dossier courant ; une seconde fois ne fait rien */
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        char *r1 = executer_source(p, m, "Utiliser « _u_donnees ».\nAfficher le carré de 3.", 1);
        char *r2 = executer_source(p, m, "Utiliser « _u_donnees ».\nAfficher le carré de 4.", 1);
        if (strcmp(r1, "9") != 0 || strcmp(r2, "16") != 0) signaler(__LINE__, "interactif", "9 / 16", r2);
        free(r1);
        free(r2);
        machine_detruire(m);
        portee_detruire(p);
    }
    /* « utiliser » ne commence pas le nom d'une action */
    PROG("Pour utiliser un x :\n    Afficher x.\n", "ERREUR 1:6 « utiliser » commence une construction du langage : il ne peut pas commencer le nom d'une action.");
    for (size_t k = 0; k < sizeof FICHIERS / sizeof *FICHIERS; k++) remove(FICHIERS[k]);
}


/* Essai de migration (docs/atelier.md, A2-c) : le rapport, ou « ERREUR message ». La base ne change pas. */
static char *essai_migration(const char *chemin, const char *src) {
    Portee *p = portee_creer();
    Programme prog;
    Diagnostic d;
    if (!analyser(src, strlen(src), p, 0, &prog, &d)) {
        char *r = grym_formater("ERREUR analyse %s", d.message);
        diagnostic_liberer(&d);
        portee_detruire(p);
        return r;
    }
    Module *b = compiler(&prog, &d);
    programme_liberer(&prog);
    portee_detruire(p);
    Machine *m = machine_creer();
    machine_base(m, chemin);
    Chaine rapport = {0}, sortie = {0};
    machine_essai_migration(m, &rapport);
    int ok = machine_executer(m, b, &sortie, &d);
    module_detruire(b);
    machine_detruire(m);
    free(sortie.d);
    char *r = chaine_rendre(&rapport);
    if (!ok) {
        free(r);
        r = grym_formater("ERREUR %s", d.message);
        diagnostic_liberer(&d);
    }
    return r;
}

static void essais_migration(void) {
    const char *base = "_essai_migration.grymd";
    remove(base);
    const char *v1 = "Un compositeur, conservé, a : un nom (texte), unique.\n";
    const char *v2 = "Un compositeur, conservé, a : un nom (texte), unique, un pays (texte), « Suisse » au départ, "
                     "une naissance (date), facultative.\n";
    const char *v3 = "Un compositeur, conservé, a : un nom (texte), unique, un âge (nombre).\n";
    struct { const char *src, *attendu; int ligne; } cas[] = {
        { v1, "La base n'existe pas encore : le premier lancement la créera, avec 1 table.\n", __LINE__ },
    };
    for (size_t k = 0; k < sizeof cas / sizeof *cas; k++) {
        total++;
        char *r = essai_migration(base, cas[k].src);
        if (strcmp(r, cas[k].attendu) != 0) signaler(cas[k].ligne, cas[k].src, cas[k].attendu, r);
        free(r);
    }
    total++;
    FILE *f = fopen(base, "rb");   /* l'essai n'a pas créé la base */
    if (f) { fclose(f); signaler(__LINE__, v1, "pas de base", "base créée"); }
    char *r = lancer_sur(base, "Un compositeur, conservé, a : un nom (texte), unique.\n"
                                "Pour remplir :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n"
                                "    Conserver c.\n    Le d vaut un nouveau compositeur :\n        Le nom vaut « Liszt ».\n"
                                "    Conserver d.\nRemplir.\n");
    free(r);
    struct { const char *src, *attendu; int ligne; } suite[] = {
        { v1, "La base est à jour : rien ne changera.\n", __LINE__ },
        { v2, "« compositeur » : champ « pays » ajouté ; 2 compositeurs reçoivent « Suisse ».\n"
              "« compositeur » : champ « naissance » ajouté ; 2 compositeurs le reçoivent absent.\n", __LINE__ },
        { v1, "La base est à jour : rien ne changera.\n", __LINE__ },   /* l'essai précédent n'a rien écrit */
        { v3, "ERREUR « âge » est nouveau, et 2 compositeurs sont déjà conservés : donne-lui une valeur de départ, "
              "après son type : « (nombre), … au départ ».", __LINE__ },
        { "Un point a : un x.\n", "Aucune entité conservée : aucune base.\n", __LINE__ },
    };
    for (size_t k = 0; k < sizeof suite / sizeof *suite; k++) {
        total++;
        char *x = essai_migration(base, suite[k].src);
        if (strcmp(x, suite[k].attendu) != 0) signaler(suite[k].ligne, suite[k].src, suite[k].attendu, x);
        free(x);
    }
    /* Renommages (§ 16.7, 2.23) : « anciennement « client » » garde les valeurs, les liaisons et les liens */
    {
        const char *ren = "_essai_renommage.grymd";
        remove(ren);
        char *r0 = lancer_sur(ren,
            "Un genre, conservé, a : un nom (texte), unique.\n"
            "Un client, conservé, a : un nom (texte), unique, une photo (fichier), facultative, des genres (genre).\n"
            "Une séance, conservée, a : un client (client), un prix (nombre).\n"
            "Le g vaut un nouveau genre :\n    Le nom vaut « calme ».\nConserver g.\n"
            "Le c vaut un nouveau client :\n    Le nom vaut « Ana ».\nConserver c.\nLes genres du c gagnent g.\n"
            "Le s vaut une nouvelle séance :\n    Le client vaut c.\n    Le prix vaut 130.\nConserver s.\n");
        free(r0);
        const char *v2 =
            "Un genre, conservé, a : un nom (texte), unique.\n"
            "Un patient, conservé, anciennement « client », a : un nom (texte), unique, "
            "un document (fichier), facultatif, anciennement « photo », des humeurs (genre), anciennement « genres ».\n"
            "Une séance, conservée, a : un patient (patient), anciennement « client », un prix (nombre).\n";
        total++;
        char *x = essai_migration(ren, v2);
        const char *attendu = "« client » devient « patient » : 1 objet gardé.\n"
                              "« patient » : « photo » devient « document », 1 valeur gardée.\n"
                              "« patient » : « genres » devient « humeurs », 1 liaison gardée.\n"
                              "« séance » : « client » devient « patient », 1 valeur gardée.\n";
        if (strcmp(x, attendu) != 0) signaler(__LINE__, v2, attendu, x);
        free(x);
        total++;   /* l'essai n'a rien changé : le même rapport, une seconde fois */
        x = essai_migration(ren, v2);
        if (strcmp(x, attendu) != 0) signaler(__LINE__, v2, attendu, x);
        free(x);
        char *lire = grym_formater("%sPour chaque séance conservée :\n"
                                   "    Afficher le nom du patient de la séance puis le prix de la séance.\n"
                                   "Afficher le nombre d'humeurs du patient conservé.\n"
                                   "Afficher le nombre de patients conservés dont le nom est « Ana ».\n", v2);
        for (int fois = 0; fois < 2; fois++) {   /* la seconde fois, il n'y a plus rien à renommer */
            total++;
            char *y = lancer_sur(ren, lire);
            if (strcmp(y, "Ana 130\n1\n1") != 0) signaler(__LINE__, lire, "Ana 130\n1\n1", y);
            free(y);
        }
        total++;   /* la base est à jour */
        x = essai_migration(ren, v2);
        if (strcmp(x, "La base est à jour : rien ne changera.\n") != 0) signaler(__LINE__, v2, "à jour", x);
        free(x);
        total++;   /* un nouvel objet se conserve sous le nouveau nom, et le lien suit */
        char *nouveau = grym_formater("%sLe p vaut un nouveau patient :\n    Le nom vaut « Bea ».\nConserver p.\n"
                                      "Le s vaut une nouvelle séance :\n    Le patient vaut p.\n    Le prix vaut 70.\n"
                                      "Conserver s.\nAfficher la somme des prix des séances conservées.\n", v2);
        char *y = lancer_sur(ren, nouveau);
        if (strcmp(y, "200") != 0) signaler(__LINE__, nouveau, "200", y);
        free(y);
        free(nouveau);
        free(lire);
        total++;   /* l'ancien nom, oublié, mais sans aucune valeur : il part sans rien emporter (2.36) */
        x = essai_migration(ren, "Un genre, conservé, a : un nom (texte), unique.\n"
            "Un patient, conservé, a : un nom (texte), unique, un dossier (fichier), facultatif, des humeurs (genre).\n"
            "Une séance, conservée, a : un patient (patient), un prix (nombre).\n");
        if (!strstr(x, "champ « document » retiré ; aucune valeur n'est perdue"))
            signaler(__LINE__, "document vide oublié", "retiré ; aucune valeur n'est perdue", x);
        free(x);
        remove(ren);
    }
    remove(base);
}


/* ---------------------------------------------------------------- */
/* Écrans (grammaire, § 22), pilotés par script                      */
/* ---------------------------------------------------------------- */

/* Une interface d'écrans pour les essais : les événements viennent d'un script (« clic Nouveau », « choix 2 »
 * pour la deuxième ligne de la première liste, « fermer »), les formulaires de la page ci-dessus.
 * Le journal note chaque ouverture, chaque liste montrée, chaque erreur et chaque fermeture. */
typedef struct {
    Page page;
    const char *const *evenements;
    size_t n, i;
    const ElementEcran *elements;
    size_t nb_elements;
    /* écrans empilés : ceux du dessous, pour les retrouver à la fermeture (§ 22.3) */
    ElementEcran *pile[8];
    size_t nb_pile[8];
    size_t profondeur;
    long minuterie;   /* le dernier intervalle annoncé (3.03) ; 0 au départ, par l'initialisation qui complète de zéros */
} Scene;

static void scene_ouvrir(void *contexte, Chaine *sortie, const char *titre, const ElementEcran *el, size_t n) {
    Scene *s = contexte;
    (void)sortie;
    /* une copie : l'interface ne garde rien de la machine après l'appel ; les textes restent ceux de la machine,
       vivants tant que l'écran est ouvert */
    if (s->profondeur < 8) {
        s->pile[s->profondeur] = malloc(n * sizeof *el + 1);
        memcpy(s->pile[s->profondeur], el, n * sizeof *el);
        s->nb_pile[s->profondeur] = n;
        s->profondeur++;
    }
    s->elements = el;
    s->nb_elements = n;
    chaine_ajouter(&s->page.journal, "[ouvrir ");
    chaine_ajouter(&s->page.journal, titre);
    for (size_t k = 0; k < n; k++) {
        if (el[k].sorte == ELEMENT_LIBRE) { chaine_ajouter(&s->page.journal, " ; libre {"); continue; }   /* § 22.9 */
        if (el[k].sorte == ELEMENT_ECOUTES) {   /* « ; écoutes poste 3000 ms » (2.70) */
            char *x = grym_formater(" ; écoutes %s %d ms", el[k].texte, el[k].silence);
            chaine_ajouter(&s->page.journal, x);
            free(x);
            continue;
        }
        if (el[k].sorte == ELEMENT_ECOUTE) {   /* « ; écoute Stryker 3000 ms » (2.69) */
            char *x = grym_formater(" ; écoute %s %d ms", el[k].texte, el[k].silence);
            chaine_ajouter(&s->page.journal, x);
            free(x);
            continue;
        }
        if (el[k].sorte >= ELEMENT_COTE_A_COTE && el[k].sorte <= ELEMENT_GROUPE) {   /* les blocs de disposition */
            chaine_ajouter(&s->page.journal, el[k].sorte == ELEMENT_COTE_A_COTE ? " ; côte à côte {"
                                             : el[k].sorte == ELEMENT_L_UN_SOUS_L_AUTRE ? " ; l'un sous l'autre {"
                                             : el[k].sorte == ELEMENT_GROUPE ? " ; groupe " : " ; }");
            if (el[k].sorte == ELEMENT_GROUPE) { chaine_ajouter(&s->page.journal, el[k].texte); chaine_ajouter(&s->page.journal, " {"); }
            continue;
        }
        chaine_ajouter(&s->page.journal, el[k].sorte == ELEMENT_LISTE ? " ; liste " : el[k].sorte == ELEMENT_BOUTON ? " ; bouton "
                                         : el[k].sorte == ELEMENT_ZONE ? " ; zone " : el[k].sorte == ELEMENT_IMAGE ? " ; image " : " ; texte ");
        chaine_ajouter(&s->page.journal, el[k].texte);
        if (el[k].sorte == ELEMENT_IMAGE) {   /* § 22.8 : le format et la taille, lus à l'ouverture */
            char *x = grym_formater(" (%s %lu)", el[k].format ? el[k].format : "?", (unsigned long)el[k].taille);
            chaine_ajouter(&s->page.journal, x);
            free(x);
        }
        if (el[k].sorte == ELEMENT_ZONE) {
            chaine_ajouter(&s->page.journal, " (");
            chaine_ajouter(&s->page.journal, el[k].type);
            if (el[k].facultatif) chaine_ajouter(&s->page.journal, ", facultatif");
            if (el[k].plusieurs_lignes) chaine_ajouter(&s->page.journal, ", lignes");
            if (el[k].lecture_seule) chaine_ajouter(&s->page.journal, ", lecture seule");
            for (size_t c = 0; c < el[k].nb_choix; c++) {
                chaine_ajouter(&s->page.journal, c ? "|" : " : ");
                chaine_ajouter(&s->page.journal, el[k].choix[c]);
            }
            chaine_ajouter(&s->page.journal, ")");
        }
        if (el[k].place) {   /* § 22.9 : « @gauche,haut largeur×hauteur » */
            char *x = grym_formater(" @%d,%d %dx%d", el[k].gauche, el[k].haut, el[k].largeur, el[k].hauteur);
            chaine_ajouter(&s->page.journal, x);
            free(x);
        }
        for (size_t c = 0; c < el[k].nb_colonnes; c++) {
            chaine_ajouter(&s->page.journal, c ? ", " : " (");
            chaine_ajouter(&s->page.journal, el[k].colonnes[c]);
            if (c + 1 == el[k].nb_colonnes) chaine_ajouter(&s->page.journal, ")");
        }
    }
    chaine_ajouter(&s->page.journal, "]\n");
}

static void scene_lignes(void *contexte, size_t element, const char *const *cellules, size_t nb_lignes) {
    Scene *s = contexte;
    size_t nc = s->elements[element].nb_colonnes;
    chaine_ajouter(&s->page.journal, "[lignes");
    for (size_t r = 0; r < nb_lignes; r++) {
        chaine_ajouter(&s->page.journal, r ? " / " : " ");
        for (size_t c = 0; c < nc; c++) {
            if (c) chaine_ajouter(&s->page.journal, "|");
            chaine_ajouter(&s->page.journal, cellules[r * nc + c]);
        }
    }
    chaine_ajouter(&s->page.journal, "]\n");
}

static void scene_valeurs(void *contexte, const char *const *v, size_t n) {
    Scene *s = contexte;
    int zones = 0;
    for (size_t k = 0; k < n; k++) zones |= v[k] != NULL;
    if (!zones) return;   /* un écran sans zone : rien à noter */
    chaine_ajouter(&s->page.journal, "[valeurs");
    for (size_t k = 0; k < n; k++)
        if (v[k]) {
            chaine_ajouter(&s->page.journal, " ");
            chaine_ajouter(&s->page.journal, s->elements[k].texte);
            chaine_ajouter(&s->page.journal, "=");
            chaine_ajouter(&s->page.journal, v[k]);
        }
    chaine_ajouter(&s->page.journal, "]\n");
}

/* L'intervalle annoncé (3.03) : noté au journal quand il change, 0 compris. */
static void scene_minuterie(void *contexte, long ms) {
    Scene *s = contexte;
    if (ms == s->minuterie) return;   /* rien tant qu'aucune minuterie n'a battu : les essais d'écran existants restent */
    s->minuterie = ms;
    char l[48];
    snprintf(l, sizeof l, "[minuterie %ld]\n", ms);
    chaine_ajouter(&s->page.journal, l);
}

static Issue scene_attendre(void *contexte, Chaine *sortie, Evenement *e) {
    Scene *s = contexte;
    static long choisies[16];
    static char texte[128];
    if (sortie->n) {   /* ce que l'événement précédent a affiché */
        chaine_ajouter(&s->page.journal, sortie->d);
        sortie->n = 0;
        sortie->d[0] = '\0';
    }
    e->sorte = EVENEMENT_FERMETURE;
    if (s->i >= s->n) return ISSUE_REPONDU;
    const char *x = s->evenements[s->i++];
    if (strcmp(x, "INTERROMPRE") == 0) return ISSUE_INTERROMPU;
    /* « … @2 » : la deuxième ligne de la première liste est sélectionnée au moment de l'événement */
    for (size_t k = 0; k < 16; k++) choisies[k] = -1;
    e->choisies = choisies;
    e->nb_choisies = s->nb_elements < 16 ? s->nb_elements : 16;
    const char *arobase = strchr(x, '@');
    if (arobase)
        for (size_t k = 0; k < s->nb_elements && k < 16; k++)
            if (s->elements[k].sorte == ELEMENT_LISTE) { choisies[k] = atol(arobase + 1) - 1; break; }
    char evt[128];
    snprintf(evt, sizeof evt, "%.*s", (int)(arobase ? arobase - x - 1 : (long)strlen(x)), x);
    x = evt;
    if (strncmp(x, "change ", 7) == 0) {   /* « change Pays=Pologne » */
        const char *egal = strchr(x, '=');
        for (size_t k = 0; egal && k < s->nb_elements; k++)
            if (s->elements[k].sorte == ELEMENT_ZONE && strncmp(s->elements[k].texte, x + 7, (size_t)(egal - x - 7)) == 0
                && strlen(s->elements[k].texte) == (size_t)(egal - x - 7)) {
                e->sorte = EVENEMENT_CHANGEMENT;
                e->element = k;
                snprintf(texte, sizeof texte, "%s", egal + 1);
                e->texte = texte;
            }
        return ISSUE_REPONDU;
    }
    if (strcmp(x, "minuterie") == 0) {   /* l'échéance d'une minuterie (3.03) */
        e->sorte = EVENEMENT_MINUTERIE;
        return ISSUE_REPONDU;
    }
    if (strncmp(x, "créneau ", strlen("créneau ")) == 0) {   /* « créneau 04.11.2026|10:30 » : un clic hors des objets (2.75) */
        for (size_t k = 0; k < s->nb_elements; k++)
            if (s->elements[k].sorte == ELEMENT_LISTE && s->elements[k].agenda) {
                e->sorte = EVENEMENT_CRENEAU;
                e->element = k;
                snprintf(texte, sizeof texte, "%s", x + strlen("créneau "));
                e->texte = texte;
            }
        return ISSUE_REPONDU;
    }
    if (strncmp(x, "déplace ", strlen("déplace ")) == 0) {   /* « déplace 2 03.11.2026|14:15 » : la ligne 2 de l'agenda (2.74) */
        const char *p = x + strlen("déplace ");
        char *apres = NULL;
        const long r = strtol(p, &apres, 10);
        for (size_t k = 0; k < s->nb_elements; k++)
            if (s->elements[k].sorte == ELEMENT_LISTE && s->elements[k].agenda) {
                e->sorte = EVENEMENT_DEPLACEMENT;
                e->element = k;
                e->ligne = (size_t)(r - 1);
                snprintf(texte, sizeof texte, "%s", apres && *apres ? apres + 1 : "");
                e->texte = texte;
            }
        return ISSUE_REPONDU;
    }
    if (strncmp(x, "capte-ligne ", 12) == 0) {   /* « capte-ligne 2 » : la deuxième écoute des écoutes d'un écran (2.70) */
        static const unsigned char wav2[48] = { 'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                                                16, 0, 0, 0, 1, 0, 1, 0, 0x80, 0x3e, 0, 0, 0, 0x7d, 0, 0, 2, 0, 16, 0,
                                                'd', 'a', 't', 'a', 4, 0, 0, 0, 0, 0, 0, 0 };
        for (size_t k = 0; k < s->nb_elements && k < 16; k++)
            if (s->elements[k].sorte == ELEMENT_ECOUTES) {
                e->sorte = EVENEMENT_CAPTURE;
                e->element = k;
                choisies[k] = atol(x + 12) - 1;
                e->octets = wav2;
                e->taille = sizeof wav2;
                e->texte = "passage.wav";
            }
        return ISSUE_REPONDU;
    }
    if (strncmp(x, "morse ", 6) == 0) {   /* « morse CQ DE HB9 » : un passage de morse fabriqué, sur la première écoute (2.78) */
        static unsigned char *wav_morse = NULL;
        free(wav_morse);
        size_t n = 0;
        wav_morse = morse_fabriquer(x + 6, 20, 700, 0.1, &n);
        for (size_t k = 0; k < s->nb_elements; k++)
            if (s->elements[k].sorte == ELEMENT_ECOUTE) {
                e->sorte = EVENEMENT_CAPTURE;
                e->element = k;
                e->octets = wav_morse;
                e->taille = n;
                e->texte = "passage.wav";
                break;
            }
        return ISSUE_REPONDU;
    }
    if (strncmp(x, "capte ", 6) == 0) {   /* « capte Stryker » : un passage capté, un petit WAV (2.69) */
        static const unsigned char wav[48] = { 'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                                               16, 0, 0, 0, 1, 0, 1, 0, 0x80, 0x3e, 0, 0, 0, 0x7d, 0, 0, 2, 0, 16, 0,
                                               'd', 'a', 't', 'a', 4, 0, 0, 0, 0, 0, 0, 0 };
        for (size_t k = 0; k < s->nb_elements; k++)
            if (s->elements[k].sorte == ELEMENT_ECOUTE && strcmp(s->elements[k].texte, x + 6) == 0) {
                e->sorte = EVENEMENT_CAPTURE;
                e->element = k;
                e->octets = wav;
                e->taille = sizeof wav;
                e->texte = "passage.wav";
            }
        return ISSUE_REPONDU;
    }
    if (strncmp(x, "clic ", 5) == 0) {
        for (size_t k = 0; k < s->nb_elements; k++)
            if (s->elements[k].sorte == ELEMENT_BOUTON && strcmp(s->elements[k].texte, x + 5) == 0) {
                e->sorte = EVENEMENT_CLIC;
                e->element = k;
            }
    } else if (strncmp(x, "choix ", 6) == 0) {
        for (size_t k = 0; k < s->nb_elements; k++)
            if (s->elements[k].sorte == ELEMENT_LISTE) {
                e->sorte = EVENEMENT_CHOIX;
                e->element = k;
                e->ligne = (size_t)atoi(x + 6) - 1;
                break;
            }
    }
    return ISSUE_REPONDU;
}

static void scene_erreur(void *contexte, Chaine *sortie, const char *message) {
    Scene *s = contexte;
    (void)sortie;
    chaine_ajouter(&s->page.journal, "[erreur ");
    chaine_ajouter(&s->page.journal, message);
    chaine_ajouter(&s->page.journal, "]\n");
}

static void scene_signaler(void *contexte, Chaine *sortie, const char *message) {   /* 2.71 */
    Scene *s = contexte;
    (void)sortie;
    chaine_ajouter(&s->page.journal, "[signal ");
    chaine_ajouter(&s->page.journal, message);
    chaine_ajouter(&s->page.journal, "]\n");
}

static void scene_amorcer(void *contexte, const char *texte) {   /* 2.80 */
    Scene *s = contexte;
    chaine_ajouter(&s->page.journal, "[amorce ");
    chaine_ajouter(&s->page.journal, texte ? texte : "retirée");
    chaine_ajouter(&s->page.journal, "]\n");
}

static void scene_copier(void *contexte, const char *texte) {   /* 3.73 */
    Scene *s = contexte;
    chaine_ajouter(&s->page.journal, "[copié ");
    chaine_ajouter(&s->page.journal, texte);
    chaine_ajouter(&s->page.journal, "]\n");
}

static void scene_son(void *contexte, size_t k, const unsigned char *octets, size_t taille, const char *nom) {   /* atelier 1.32 */
    Scene *s = contexte;
    char *x = octets ? grym_formater("[son %lu : %lu octets, %s]\n", (unsigned long)k, (unsigned long)taille, nom ? nom : "?")
                     : grym_formater("[son %lu retiré]\n", (unsigned long)k);
    chaine_ajouter(&s->page.journal, x);
    free(x);
}

static void scene_fermer(void *contexte, Chaine *sortie) {
    Scene *s = contexte;
    if (sortie->n) {
        chaine_ajouter(&s->page.journal, sortie->d);
        sortie->n = 0;
        sortie->d[0] = '\0';
    }
    chaine_ajouter(&s->page.journal, "[fermer]\n");
    if (s->profondeur) {   /* l'écran du dessous reprend */
        free(s->pile[--s->profondeur]);
        s->elements = s->profondeur ? s->pile[s->profondeur - 1] : NULL;
        s->nb_elements = s->profondeur ? s->nb_pile[s->profondeur - 1] : 0;
    }
}

/* Exécute src avec des écrans pilotés par script ; rend le journal suivi de la sortie finale. */
static void scene_apparence(void *contexte, int couleur, const unsigned char *logo, size_t taille, const char *format) {
    Scene *s = contexte;
    (void)logo;
    char *l = grym_formater("[apparence %d%s%s %lu]\n", couleur, format ? " " : "", format ? format : "", (unsigned long)taille);
    chaine_ajouter(&s->page.journal, l);
    free(l);
}

/* Le thème libre (2.13) : chaque jeton, clair puis sombre ; « clair imposé » ; la taille de la police */
static void scene_theme(void *contexte, const char *const *noms, const char *const *clair, const char *const *sombre,
                        size_t n, int clair_impose, const unsigned char *police, size_t taille_police) {
    Scene *s = contexte;
    (void)police;
    chaine_ajouter(&s->page.journal, "[thème");
    for (size_t k = 0; k < n; k++) {
        char *x = grym_formater(" %s=%s%s%s", noms[k], clair[k], sombre[k] ? "/" : "", sombre[k] ? sombre[k] : "");
        chaine_ajouter(&s->page.journal, x);
        free(x);
    }
    char *x = grym_formater("%s police %lu]\n", clair_impose == 2 ? " sombre-imposé" : clair_impose ? " clair-imposé" : "", (unsigned long)taille_police);
    chaine_ajouter(&s->page.journal, x);
    free(x);
}

/* La signature (2.16) : son format et sa taille */
static void scene_signature(void *contexte, const unsigned char *octets, size_t taille, const char *format) {
    Scene *s = contexte;
    (void)octets;
    char *x = grym_formater("[signature %s %lu]\n", format, (unsigned long)taille);
    chaine_ajouter(&s->page.journal, x);
    free(x);
}

/* « actif si », « visible si » (§ 22.6) : journalisés seulement quand un élément est inactif ou caché */
static void scene_etats(void *contexte, const unsigned char *etats, size_t n) {
    Scene *s = contexte;
    int rien = 1;
    for (size_t k = 0; k < n; k++) rien &= !etats[k];
    if (rien) return;
    chaine_ajouter(&s->page.journal, "[états");
    for (size_t k = 0; k < n; k++) {
        if (!etats[k]) continue;
        char *x = grym_formater(" %s%s%s", s->elements && k < s->nb_elements ? s->elements[k].texte : "?",
                                etats[k] & 1 ? " inactif" : "", etats[k] & 2 ? " caché" : "");
        chaine_ajouter(&s->page.journal, x);
        free(x);
    }
    chaine_ajouter(&s->page.journal, "]\n");
}

/* Une image calculée (§ 22.8) : « [image k PNG 69] », ou « [image k absente] ». */
static void scene_image(void *contexte, size_t k, const unsigned char *octets, size_t taille, const char *format) {
    Scene *s = contexte;
    char *x = octets ? grym_formater("[image %lu %s %lu]\n", (unsigned long)k, format ? format : "?", (unsigned long)taille)
                     : grym_formater("[image %lu absente]\n", (unsigned long)k);
    chaine_ajouter(&s->page.journal, x);
    free(x);
}

/* Les courriels (§ 22.27) : une fausse interface note ce qu'elle reçoit, ou refuse comme un serveur le ferait. */
static Chaine courriels;
static int courriel_refuse, courriel_absent, courriel_garde;   /* courriel_garde : la base reste d'un essai au suivant */
static int faux_courriel(void *contexte, const char *serveur, const char *compte, const char *cle, const char *de, const char *a,
                         const char *objet, const char *texte, char **erreur) {
    (void)contexte;
    if (courriel_refuse) { *erreur = grym_dupliquer("Le destinataire est refusé : le serveur a répondu 550 Boîte inconnue"); return 0; }
    char *l = grym_formater("[%s|%s|%s|%s|%s|%s|%s]", serveur, compte, cle, de, a, objet, texte);
    chaine_ajouter(&courriels, l);
    free(l);
    return 1;
}
static char *avec_courriel(const char *src) {
    Interface i;
    memset(&i, 0, sizeof i);
    i.disponible = page_disponible;
    i.formulaire = page_formulaire;
    i.effacer = page_effacer;
    i.courriel = courriel_absent ? NULL : faux_courriel;
    const char *b = "_essai_courriel.grymd";   /* la clé est un secret : une base chiffrée, le temps de l'essai */
    if (!courriel_garde) effacer_base(b);
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_interface(m, &i);
    machine_base(m, b);
    machine_mot_de_passe_base(m, "essai-essai");
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    if (!courriel_garde) effacer_base(b);
    char *c = chaine_rendre(&courriels);
    memset(&courriels, 0, sizeof courriels);
    char *tout = grym_formater("%s%s", c ? c : "", r);
    free(c);
    free(r);
    return tout;
}
#define COURRIEL(src, att) do { \
        total++; \
        char *r_ = avec_courriel(src); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

/* La commande (3.04, § 15.10) : la console la lance pour de vrai ; ces essais emploient echo et sh, hors Windows. */
static int commande_absente;   /* l'interface du navigateur : pas de commande */
static char *avec_commande(const char *src) {
    Interface i;
    memset(&i, 0, sizeof i);
    i.disponible = page_disponible;
    i.formulaire = page_formulaire;
    i.effacer = page_effacer;
    i.commande = commande_absente ? NULL : console_commande;
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_interface(m, &i);
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    return r;
}
#define COMMANDE(src, att) do { \
        total++; \
        char *r_ = avec_commande(src); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

/* Un scénario à gestes (3.08) : le rang-ième scénario, sur l'écran simulé ; puis les gestes restés sans écran. */
static char *avec_scenario(const char *src, int rang) {
    compilateur_mode_scenario(rang);
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_base(m, ":memory:");
    machine_mode_scenario(m, 1);
    char *r = executer_source(p, m, src, 0);
    char *reste = NULL;
    if (strncmp(r, "ERREUR", 6) != 0 && machine_gestes_restants(m, &reste)) {
        char *x = grym_formater("%s[%s]", r, reste);
        free(r);
        free(reste);
        r = x;
    }
    machine_detruire(m);
    portee_detruire(p);
    compilateur_mode_scenario(0);
    return r;
}
#define SCENARIO(src, rang, att) do { \
        total++; \
        char *r_ = avec_scenario(src, rang); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

static int transcrire_vraiment = 0;   /* essai de l'écoute : un transcripteur factice (2.69) */
static char *scene_transcrire(void *contexte, const unsigned char *octets, size_t taille, char **erreur) {
    (void)contexte; (void)octets; (void)erreur;
    return grym_formater("bonjour (%lu octets)", (unsigned long)taille);
}

static unsigned char *(*rendre_pdf_essai)(void *, const char *, size_t *, char **);
static void montrer_document_essai(void *c, const unsigned char *o, size_t t, const char *nom) { (void)c; (void)o; (void)t; (void)nom; }
static char *avec_ecrans(const char *src, const char *const *ev, size_t nev, const char *const *rep, size_t nrep) {
    Scene sc = { { rep, nrep, 0, {0}, 0 }, ev, nev, 0, NULL, 0, {0}, {0}, 0, 0 };
    Interface i = { &sc, page_disponible, page_formulaire, page_effacer, 0, NULL, NULL,
                    scene_ouvrir, scene_lignes, scene_attendre, scene_erreur, scene_fermer, scene_valeurs,
                    scene_apparence, scene_etats, scene_image, NULL, NULL, NULL, NULL, scene_theme, scene_signature,
                    NULL, NULL, NULL, NULL, NULL, 1, scene_signaler, scene_amorcer, NULL, NULL, scene_minuterie, NULL, NULL, NULL, NULL, NULL,
                    NULL, NULL, NULL, NULL, NULL,
                    NULL, NULL /* duree_son, 3.128 : langue */, NULL /* 3.143 */ };
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    if (transcrire_vraiment) i.transcrire = scene_transcrire;
    i.copier = scene_copier;   /* 3.73 */
    if (rendre_pdf_essai) { i.rendre_pdf = rendre_pdf_essai; i.montrer_document = montrer_document_essai; }   /* 3.138 */
    i.ecran_son = scene_son;   /* atelier 1.32 */
    machine_interface(m, &i);
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    while (sc.profondeur) free(sc.pile[--sc.profondeur]);
    char *j = chaine_rendre(&sc.page.journal);
    char *tout = grym_formater("%s%s", j ? j : "", r);
    free(r);
    free(j);
    return tout;
}

#define ECRANS(src, ev, rep, att) do { \
        total++; \
        char *r_ = avec_ecrans(src, ev, sizeof ev / sizeof *ev, rep, sizeof rep / sizeof *rep); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

static void essais_ecoute(void) {   /* 2.69 : l'événement d'une écoute, nommée ou de toutes */
    const char *src =
        "Un passage, conservé, a : un poste (texte), un enregistrement (son).\n"
        "L'écran de veille montre :\n"
        "    une écoute « Stryker », coupée après 3 secondes de silence,\n"
        "    une écoute « George II »,\n"
        "    un bouton « Fermer ».\n"
        "Quand l'écoute « Stryker » capte un son dans l'écran de veille :\n"
        "    Afficher « Stryker : » puis l'écoute.\n"
        "Quand une écoute capte un son dans l'écran de veille :\n"
        "    Le p vaut un nouveau passage.\n"
        "    Le poste du p devient l'écoute.\n"
        "    L'enregistrement du p devient le son capté.\n"
        "    Conserver le p.\n"
        "    Afficher « toutes : » puis le poste du p puis le format de l'enregistrement du p.\n"
        "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de veille.\n";
    const char *ev[] = { "capte Stryker", "capte George II", "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep,
           "[ouvrir Veille ; écoute Stryker 3000 ms ; écoute George II 0 ms ; bouton Fermer]\n"
           "Stryker : Stryker\ntoutes : George II WAV\n[fermer]\n");
    /* le passage capté se transcrit dès qu'il entre dans un champ « transcrite de » */
    const char *src2 =
        "Un passage, conservé, a : un enregistrement (son), une transcription (texte), facultative, transcrite de l'enregistrement.\n"
        "L'écran de veille montre :\n    une écoute « Stryker ».\n"
        "Quand une écoute capte un son dans l'écran de veille :\n"
        "    Le p vaut un nouveau passage.\n"
        "    L'enregistrement du p devient le son capté.\n"
        "    Conserver le p.\n"
        "    Afficher la transcription du p.\n"
        "Ouvrir l'écran de veille.\n";
    const char *src3 =   /* 2.70 : les écoutes des postes conservés ; le poste capté est l'objet de sa ligne */
        "Un poste, conservé, a : un nom (texte), unique, une veille (vrai ou faux).\n"
        "Un passage, conservé, a : un poste (poste), un enregistrement (son).\n"
        "Le a vaut un nouveau poste :\n    Le nom vaut « FT-991A ».\n    La veille vaut vrai.\nConserver a.\n"
        "Le b vaut un nouveau poste :\n    Le nom vaut « Bourdon ».\n    La veille vaut faux.\nConserver b.\n"
        "Le c vaut un nouveau poste :\n    Le nom vaut « Stryker ».\n    La veille vaut vrai.\nConserver c.\n"
        "L'écran de veille montre :\n    les écoutes des postes conservés dont la veille est vraie, par nom, coupées après 2 secondes de silence,\n"
        "    un bouton « Fermer ».\n"
        "Quand un poste capte un son dans l'écran de veille :\n"
        "    Le p vaut un nouveau passage.\n    Le poste du p devient le poste.\n"
        "    L'enregistrement du p devient le son capté.\n    Conserver le p.\n"
        "    Afficher « capté : » puis le nom du poste puis le format de l'enregistrement du p.\n"
        "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de veille.\n";
    const char *ev3[] = { "capte-ligne 2", "capte-ligne 1", "clic Fermer" };
    ECRANS(src3, ev3, rep,
           "[ouvrir Veille ; écoutes poste 2000 ms ; bouton Fermer]\n[lignes FT-991A / Stryker]\n[lignes FT-991A / Stryker]\n"
           "capté : Stryker WAV\n[lignes FT-991A / Stryker]\ncapté : FT-991A WAV\n[lignes FT-991A / Stryker]\n[fermer]\n");
    const char *ev2[] = { "capte Stryker" };
    transcrire_vraiment = 1;
    ECRANS(src2, ev2, rep, "[ouvrir Veille ; écoute Stryker 0 ms]\nbonjour (48 octets)\n[fermer]\n");
    transcrire_vraiment = 0;
}

static void essais_signaler(void) {   /* 2.71 : un message après un geste réussi, oublié si le geste échoue */
    const char *src =
        "Un compte, conservé, a : un nom (texte), unique, un solde (nombre).\n"
        "Le c vaut un nouveau compte :\n    Le nom vaut « Anne ».\n    Le solde vaut 0.\nConserver c.\n"
        "L'écran de caisse montre :\n    un bouton « Payer »,\n    un bouton « Rater »,\n    un bouton « Fermer ».\n"
        "Quand on clique sur « Payer » dans l'écran de caisse :\n"
        "    Pour chaque compte conservé :\n        Le solde du compte devient le solde du compte + 20.\n"
        "    Signaler « Payé : » puis 20 puis « CHF ».\n    Signaler « Deuxième ligne. ».\n"
        "Quand on clique sur « Rater » dans l'écran de caisse :\n"
        "    Signaler « Jamais dit ».\n    Refuser « Raté. ».\n"
        "Quand on clique sur « Fermer » dans l'écran de caisse :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de caisse.\n"
        "Signaler « Hors écran, comme Afficher. ».\n"
        "Pour chaque compte conservé :\n    Afficher le solde du compte.\n";
    const char *ev[] = { "clic Payer", "clic Rater", "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep,
           "[ouvrir Caisse ; bouton Payer ; bouton Rater ; bouton Fermer]\n"
           "[signal Payé : 20 CHF\nDeuxième ligne.]\n"
           "[erreur Raté.]\n"
           "[fermer]\nHors écran, comme Afficher.\n20");
    PROG("Le double d'un nombre :\n    Signaler « x ».\n    Rendre nombre × 2.\nAfficher le double de 2.",
         "~Un calcul ne signale rien");
}

static void essais_mots(void) {   /* 2.81 : les mots d'un texte, et remplacer dans un texte */
    PROG("La phrase vaut « CQ CQ  de Hotel Bravo Neuf, Alpha ».\nAfficher le nombre de mots de la phrase.\n"
         "Pour chaque mot parmi les mots de la phrase :\n    Afficher « [ » suivi de mot suivi de « ] ».",
         "7\n[CQ]\n[CQ]\n[de]\n[Hotel]\n[Bravo]\n[Neuf,]\n[Alpha]");   /* doublons gardés, ponctuation au mot */
    PROG("Afficher le nombre de mots de « ».\nPour chaque m parmi les mots de «   », afficher m.\nAfficher « fin ».", "0\nfin");
    PROG("Pour chaque m parmi les mots de \"a\u00a0b\u202fc\td\", afficher m.", "a\nb\nc\nd");   /* insécables */
    PROG("Le t vaut \"\u2064Hotel \u2062Brovo\u2063\".\nPour chaque m parmi les mots du t, afficher m.", "Hotel\nBrovo");   /* § 15.8 */
    PROG("Afficher « CQ CQ de HB9 » en remplaçant « CQ » par « appel ».", "appel appel de HB9");
    PROG("Afficher « a-b-c » en remplaçant « - » par « » en remplaçant « a » par « x ».", "xbc");   /* enchaîné */
    PROG("Le t vaut « Alpha ».\nLe r vaut « A ».\nAfficher le t en remplaçant « Alpha » par le r suivi de « ! ».", "A!");
    PROG("Afficher « a » en remplaçant « » par « b ».", "~cherche un texte vide");
    PROG("Afficher 3 en remplaçant « 3 » par « b ».", "~s'applique à un texte");
    PROG("Le n vaut 3.\nPour chaque m parmi les mots du n, afficher m.", "~s'applique à un texte");
    PROG("Afficher « a » en remplaçant « a » « b ».", "~« par » attendu");
    PROG("Les couleurs valent « rouge » et « vert ».\nPour chaque c parmi les couleurs, afficher c.", "rouge\nvert");   /* l'ensemble, intact */
}

static void essais_ports(void) {   /* 2.82 : les refus de « la réponse du port … » ; l'échange réel : test_serie */
    PROG("Afficher la réponse de « grymoir-pas-de-port » à « FA; », à 4800 bauds.", "~ne s'ouvre pas : le poste est-il branché");
    PROG("Essayer :\n    Afficher la réponse de « grymoir-pas-de-port » à « FA; », à 4800 bauds.\nEn cas d'échec :\n    Afficher « rattrapé ».",
         "rattrapé");
    PROG("Afficher la réponse de « COM3 » à « FA; », à 4801 bauds.", "~1200, 2400, 4800, 9600, 19200, 38400, 57600 ou 115200 bauds");
    PROG("Afficher la réponse de « COM3 » à « », à 4800 bauds.", "~un texte non vide");
    PROG("Afficher la réponse de 3 à « FA; », à 4800 bauds.", "~Le port est un texte");
    PROG("Le p vaut absent.\nAfficher la réponse du p à « FA; », à 4800 bauds.", "~Le port est absent");
    PROG("La fréquence d'un port :\n    Rendre la réponse du port à « FA; », à 4800 bauds.\nAfficher la fréquence de « COM3 ».",
         "~Un calcul ne parle pas à un port série");
    PROG("Le nombre d'un texte :\n    Le n vaut 0.\n    Pour chaque p parmi les ports série :\n        Le n devient le n + 1.\n    Rendre n.\n"
         "Afficher le nombre de « a ».", "~Un calcul ne parcourt pas les ports série");
    PROG("Le n vaut 0.\nPour chaque p parmi les ports série :\n    Le n devient le n + 1.\nAfficher « fini ».", "fini");
    PROG("Le f vaut « été » en fichier.\nAfficher le f.", "un fichier de 5 octets");   /* 2.83 : UTF-8, tel quel */
    PROG("Afficher 3 en fichier.", "~« en fichier » s'applique à un texte, pas à un nombre");
}

static void essais_amorcer(void) {   /* 2.80 : le vocabulaire du transcripteur, donné par le programme */
    const char *src =
        "L'écran de veille montre :\n    un bouton « Amorcer »,\n    un bouton « Retirer »,\n    un bouton « Fermer ».\n"
        "Quand on clique sur « Amorcer » dans l'écran de veille :\n"
        "    Le code vaut « QTH ».\n    Amorcer la transcription avec \"QSO, \" suivi du code.\n"
        "Quand on clique sur « Retirer » dans l'écran de veille :\n    Amorcer la transcription avec absent.\n"
        "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de veille.\n";
    const char *ev[] = { "clic Amorcer", "clic Retirer", "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep,
           "[ouvrir Veille ; bouton Amorcer ; bouton Retirer ; bouton Fermer]\n"
           "[amorce QSO, QTH]\n"
           "[amorce retirée]\n"
           "[fermer]\n");
    PROG("Amorcer la transcription avec « CQ ».\nAfficher « ok ».", "ok");   /* sans transcripteur : rien */
    PROG("Le mot d'un nombre :\n    Amorcer la transcription avec « x ».\n    Rendre « y ».\nAfficher le mot de 2.",
         "~Un calcul n'amorce rien");
    /* 3.42 : les langues attendues, entre U+001D et U+001E */
    {
        const char *src2 =
            "L'écran de veille montre :\n    un bouton « Amorcer »,\n    un bouton « Fermer ».\n"
            "Quand on clique sur « Amorcer » dans l'écran de veille :\n"
            "    Amorcer la transcription avec « Bulle », en toute langue parmi « fr, tr ».\n"
            "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
            "Ouvrir l'écran de veille.\n";
        const char *ev2[] = { "clic Amorcer", "clic Fermer" };
        const char *rep2[] = { "" };
        ECRANS(src2, ev2, rep2,
               "[ouvrir Veille ; bouton Amorcer ; bouton Fermer]\n"
               "[amorce \x1d" "fr, tr\x1e" "Bulle]\n"
               "[fermer]\n");
    }
    PROG("Amorcer les voix.", "~Amorcer la transcription avec");
}

static void essais_copier(void) {   /* 3.73 : « Copier t dans le presse-papiers. » */
    const char *src =
        "L'écran de note montre :\n    un bouton « Copier »,\n    un bouton « Vide »,\n    un bouton « Fermer ».\n"
        "Quand on clique sur « Copier » dans l'écran de note :\n    Le mot vaut « bonjour ».\n"
        "    Copier \"Note : \" suivi du mot dans le presse-papiers.\n"
        "Quand on clique sur « Vide » dans l'écran de note :\n    Copier absent dans le presse-papiers.\n"
        "Quand on clique sur « Fermer » dans l'écran de note :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de note.\n";
    const char *ev[] = { "clic Copier", "clic Vide", "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep,
           "[ouvrir Note ; bouton Copier ; bouton Vide ; bouton Fermer]\n"
           "[copié Note : bonjour]\n"
           "[erreur Rien à copier : ce texte est absent.]\n"
           "[fermer]\n");
    /* sans presse-papiers (la console) : un échec qui le dit ; une action à soi qui commence par « Copier » reste un appel */
    PROG("Copier « x » dans le presse-papiers.", "~Le presse-papiers se remplit depuis l'atelier");
    PROG("Pour copier la base :\n    Afficher « à soi ».\nCopier la base.", "à soi");
    PROG("Le mot d'un nombre :\n    Copier « x » dans le presse-papiers.\n    Rendre « y ».\nAfficher le mot de 2.", "~Un calcul ne copie rien");
}

static void essais_chemins_maison(void) {   /* 3.78 : « ~/Documents » ; sous Windows, le vrai dossier Documents */
    struct { const char *ecrit, *fin; } cas[] = {
        { "~/Documents/Calepin/x.txt", "/Calepin/x.txt" },
        { "~/Documents", "" },
        { "~/Documentsx/y", "/Documentsx/y" },   /* un autre dossier : pas pris pour Documents */
        { "~/z", "/z" },
    };
    for (size_t k = 0; k < sizeof cas / sizeof *cas; k++) {
        total++;
        char *r = grym_chemin_utilisateur(cas[k].ecrit);
        const size_t lr = strlen(r), lf = strlen(cas[k].fin);
        int bon = lr > lf + 1 && strcmp(r + lr - lf, cas[k].fin) == 0 && r[0] != '~';
#ifdef _WIN32
        if (k < 2) bon = bon && strchr(r, '\\') == NULL;   /* le dossier rendu s'écrit avec « / », comme le reste */
#else
        const char *maison = getenv("HOME");
        if (maison && k < 2) {
            char *att = grym_formater("%s/Documents%s", maison, cas[k].fin);
            bon = bon && strcmp(r, att) == 0;   /* hors de Windows, rien ne change */
            free(att);
        }
#endif
        if (!bon) signaler(__LINE__, cas[k].ecrit, cas[k].fin, r);
        free(r);
    }
}

static void essais_ecran_son(void) {   /* atelier 1.32 : le son d'une zone (son) va à l'interface, et seulement quand il change */
    char chemin[64];
#ifdef _WIN32   /* getpid n'est pas déclaré sous MinGW : la compilation croisée refusait le fichier (3 décembre 2026) */
    snprintf(chemin, sizeof chemin, "/tmp/grym-son-%ld.wav", (long)GetCurrentProcessId());
#else
    snprintf(chemin, sizeof chemin, "/tmp/grym-son-%ld.wav", (long)getpid());
#endif
    FILE *f = fopen(chemin, "wb");
    if (!f) return;
    static const unsigned char wav[48] = { 'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                                           1, 0, 1, 0, 0x80, 0x3e, 0, 0, 0, 0x7d, 0, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a', 4, 0, 0, 0 };
    fwrite(wav, 1, sizeof wav, f);
    fclose(f);
    char *src = grym_formater(
        "L'écran de note montre :\n    un mémo (son), facultatif,\n    un bouton « Charger »,\n    un bouton « Rien »,\n"
        "    un bouton « Vider »,\n    un bouton « Fermer ».\n"
        "Quand on clique sur « Charger » dans l'écran de note :\n    Le mémo de l'écran devient le fichier « %s ».\n"
        "Quand on clique sur « Rien » dans l'écran de note :\n    Afficher « rien ».\n"
        "Quand on clique sur « Vider » dans l'écran de note :\n    Le mémo de l'écran devient absent.\n"
        "Quand on clique sur « Fermer » dans l'écran de note :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de note.\n", chemin);
    const char *ev[] = { "clic Charger", "clic Rien", "clic Vider", "clic Rien", "clic Fermer" };
    const char *rep[] = { "" };
    total++;
    char *r = avec_ecrans(src, ev, sizeof ev / sizeof *ev, rep, sizeof rep / sizeof *rep);
    char *att = grym_formater("[ouvrir Note ; zone Mémo (son, facultatif) ; bouton Charger ; bouton Rien ; bouton Vider ; bouton Fermer]\n"
                              "[valeurs Mémo=]\n[valeurs Mémo=un fichier de 48 octets]\n[son 0 : 48 octets, %s]\n"
                              "[valeurs Mémo=un fichier de 48 octets]\nrien\n"   /* inchangé : rien de redonné */
                              "[valeurs Mémo=]\n[son 0 retiré]\n[valeurs Mémo=]\nrien\n[valeurs Mémo=]\n[fermer]\n",
                              strrchr(chemin, '/') + 1);
    if (strcmp(r, att) != 0) signaler(__LINE__, src, att, r);
    free(att);
    free(r);
    free(src);
    unlink(chemin);
}

static void essais_second_tri(void) {   /* 2.73 : « puis heure décroissant », le plus récent d'abord dans le jour aussi */
    const char *src =
        "Un passage, conservé, a : un jour (date), une heure (heure).\n"
        "Le a vaut un nouveau passage :\n    Le jour vaut 01.11.2026.\n    L'heure vaut 10:00.\nConserver a.\n"
        "Le b vaut un nouveau passage :\n    Le jour vaut 01.11.2026.\n    L'heure vaut 11:00.\nConserver b.\n"
        "Le c vaut un nouveau passage :\n    Le jour vaut 31.10.2026.\n    L'heure vaut 12:00.\nConserver c.\n"
        "L'écran x montre :\n    la liste des passages conservés, par jour décroissant puis heure décroissant,\n    un bouton « Fermer ».\n"
        "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
    const char *ev[] = { "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep, "[ouvrir X ; liste passage (Jour, Heure) ; bouton Fermer]\n"
                         "[lignes 01.11.2026|11:00 / 01.11.2026|10:00 / 31.10.2026|12:00]\n"
                         "[lignes 01.11.2026|11:00 / 01.11.2026|10:00 / 31.10.2026|12:00]\n[fermer]\n");
}

static void essais_agenda(void) {   /* 2.74 : une liste en agenda ; déplacer une séance écrit sa date et son heure */
    const char *src =
        "Une séance, conservée, a : une date (date), une heure (heure), une durée (nombre entier), un nom (texte).\n"
        "La s vaut une nouvelle séance :\n    La date vaut 02.11.2026.\n    L'heure vaut 09:00.\n    La durée vaut 60.\n"
        "    Le nom vaut « Anne ».\nConserver la s.\n"
        "La grille de l'agenda vaut « 02.11.2026|06.11.2026|1 08:00-12:00 13:30-18:00 ».\n"
        "L'écran de l'agenda montre :\n"
        "    la liste des séances conservées, par date puis heure, avec la date, l'heure, la durée et le nom, en agenda selon la grille de l'agenda,\n"
        "    un bouton « Fermer ».\n"
        "Quand on déplace une séance dans l'écran de l'agenda :\n"
        "    La date de la séance devient la date d'arrivée de l'écran.\n"
        "    L'heure de la séance devient l'heure d'arrivée de l'écran.\n"
        "    Afficher « déplacée : » puis la date de la séance puis l'heure de la séance.\n"
        "Quand on choisit une séance dans l'écran de l'agenda :\n    Afficher « choisie : » puis le nom de la séance.\n"
        "Quand on choisit un créneau dans l'écran de l'agenda :\n"
        "    Afficher « créneau : » puis la date d'arrivée de l'écran puis l'heure d'arrivée de l'écran.\n"
        "Quand on clique sur « Fermer » dans l'écran de l'agenda :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de l'agenda.\n";
    const char *ev[] = { "déplace 1 04.11.2026|14:15", "créneau 05.11.2026|10:30", "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep, "[ouvrir Agenda ; liste séance (Date, Heure, Durée, Nom) ; bouton Fermer]\n"
                         "[lignes 02.11.2026|09:00|60|Anne]\n[lignes 04.11.2026|14:15|60|Anne]\n"
                         "déplacée : 04.11.2026 14:15\n[lignes 04.11.2026|14:15|60|Anne]\n"
                         "créneau : 05.11.2026 10:30\n[lignes 04.11.2026|14:15|60|Anne]\n[fermer]\n");
    PROG("Une séance, conservée, a : une date (date), une heure (heure), une durée (nombre entier).\n"
         "L'écran x montre :\n    la liste des séances conservées, en cartes, en agenda selon « ».\nOuvrir l'écran x.\n",
         "~Une liste est en cartes ou en agenda, pas les deux.");
    PROG("Une séance, conservée, a : une date (date), une heure (heure), une durée (nombre entier).\n"
         "L'écran x montre :\n    la liste des séances conservées, en agenda d'abord.\nOuvrir l'écran x.\n",
         "~Forme attendue : « , en agenda selon la grille de l'agenda ».");
}

/* Les échéances (3.50, § 23), étape 1 : le bloc se compile, mais rien ne le joue ; un programme à échéances s'exécute
 * exactement comme avant, avec « grym lancer », « grym scenarios » et « grym exemples ». */
static void essais_echeances(void) {
    const char *src =
        "Une facture, conservée, a : un montant (nombre).\nChaque facture conservée vérifie : le montant de la facture > 0, sinon « non ».\n"
        "Le x vaut 1.\nChaque jour ouvrable à 7:00 :\n    La limite vaut la date prévue − 30.\n    Afficher « jamais » puis la limite.\n"
        "    La f vaut une nouvelle facture :\n        Le montant vaut 0.\n    Conserver la f.\n"
        "Toutes les 15 minutes :\n    Afficher « jamais » puis l'heure prévue.\nLe 1er de chaque mois à 6:00 :\n    Afficher 1 ÷ 0.\n"
        "Afficher x puis le nombre de factures conservées.\n";
    PROG(src, "1 0");
    compilateur_mode_scenario(1);
    PROG("Chaque jour à 7:00 :\n    Afficher « jamais ».\nScénario « a » :\n    Afficher « scénario ».\n", "scénario");
    compilateur_mode_scenario(0);
    compilateur_mode_exemples(1);
    PROG("Le double d'un nombre vaut nombre × 2.\nChaque heure :\n    Afficher « jamais ».\nExemple : le double de 2 vaut 4.\n",
         "✓ ligne 4 : le double de 2 vaut 4");
    compilateur_mode_exemples(0);
    /* le bloc se compile : ses appels se vérifient, comme ceux d'une action */
    PROG("Pour noter un texte :\n    Afficher texte.\nChaque heure :\n    Noter « a ».\nAfficher 2.\n", "2");
    PROG("Le total vaut 3.\nChaque jour à 7:00 :\n    Afficher total.\n",
         "ERREUR 3:14 « total » est une variable du programme : une échéance ne la voit pas. Crée-la dans le bloc, ou lis la base.");
    PROG("Toutes les 10 secondes :\n    Afficher 1.\n",
         "ERREUR 1:15 Une échéance se compte en minutes : « Toutes les 10 secondes » ne vaut que dans un écran ouvert "
         "(« Toutes les 10 secondes dans l'écran de veille : »).");
    /* « Le site montre l'écran … » (3.55, § 24) : rien ne s'exécute, rien n'est compilé ; un écran déclaré, jamais ouvert, ne gêne pas */
    PROG("L'écran des œuvres montre :\n    le texte « a ».\nLe site montre l'écran des œuvres.\nAfficher 1.\n", "1");
    PROG("Le site montre l'écran des œuvres.\nL'écran des œuvres montre :\n    le texte « a ».\nAfficher 1.\n", "1");
    PROG("Le site vaut « s ».\nL'écran des œuvres montre :\n    le texte « a ».\nLe site montre l'écran des œuvres.\nAfficher le site.\n", "s");
    /* art. 13 : une variable nommée « site montre », acceptée avant la 3.55, garde son sens (trouvé au contrôle : la
     * tournure la prenait pour elle) */
    PROG("Le site montre vaut 3.\nLe site montre devient le site montre + 1.\nAfficher le site montre.\n", "4");
    PROG("L'écran des œuvres montre :\n    le texte « a ».\nAfficher 1 ÷ 0.\nLe site montre l'écran des œuvres.\n",
         "ERREUR 3:12 Division par zéro.");
    /* la minuterie d'écran garde son sens et ses refus */
    PROG("L'écran de veille montre :\n    un bouton « Fermer ».\nToutes les 10 heures dans l'écran de veille :\n    Afficher 1.\n",
         "ERREUR 3:15 « secondes » ou « minutes » attendu : « Toutes les 10 secondes dans l'écran … : ».");
    PROG("Toutes les 10 secondes dans l'écran de veille :\n    Afficher 1.\n",
         "ERREUR 1:37 Écran « de veille » inconnu : déclare-le avant, avec « L'écran de veille montre : ».");
}

/* Les échéances, étape 3 (3.52, § 23.6) : une occurrence jouée, une fois, dans un scénario ; « On est le … à … »,
 * « On attend jusqu'au … », « On rallume l'ordinateur le … », « On voit l'échec « … » ». */
#define RAPPEL_E \
    "Un rappel, conservé, a : un texte (texte), une date (date), une heure (heure), un constat (date), un moment (heure).\n" \
    "Chaque jour à 7:00 :\n" \
    "    Le r vaut un nouveau rappel :\n" \
    "        Le texte vaut « matin ».\n" \
    "        La date vaut la date prévue.\n" \
    "        L'heure vaut l'heure prévue.\n" \
    "        Le constat vaut aujourd'hui.\n" \
    "        Le moment vaut maintenant.\n" \
    "    Conserver le r.\n" \
    "Pour montrer :\n" \
    "    Pour chaque rappel conservé :\n" \
    "        Afficher la date du rappel puis l'heure du rappel puis le constat du rappel puis le moment du rappel.\n"
#define ECHEC_E \
    "Un rappel, conservé, a : un texte (texte).\n" \
    "Chaque jour à 7:00 :\n" \
    "    Le r vaut un nouveau rappel :\n" \
    "        Le texte vaut « matin ».\n" \
    "    Conserver le r.\n" \
    "    Afficher 1 ÷ 0.\n"
static void essais_echeances_jouees(void) {
    /* « On est le … à … » fixe aussi l'heure ; sans « à », rien ne change (3.21) */
    SCENARIO("Scénario « s » :\n    On est le 15.03.2027 à 6:00.\n    Afficher aujourd'hui puis maintenant.\n", 1, "15.03.2027 06:00");
    SCENARIO("Scénario « s » :\n    On est le (15.03.2027 + 1 jour) à (06:00 + 90 minutes).\n    Afficher aujourd'hui puis maintenant.\n",
             1, "16.03.2027 07:30");
    SCENARIO("Scénario « s » :\n    On est le 15.03.2027 à « six heures ».\n", 1,
             "ERREUR 2:5 « On est le … à … » attend une heure : « On est le 15.03.2027 à 6:00. »");
    /* une occurrence jouée à son heure, puis pas rejouée ; « la date prévue » et « aujourd'hui » coïncident */
    SCENARIO(RAPPEL_E "Scénario « à son heure » :\n    On est le 15.03.2027 à 6:00.\n"
             "    On attend jusqu'au 15.03.2027 à 6:59.\n    Vérifier que le nombre de rappels conservés = 0.\n"
             "    On attend jusqu'au 15.03.2027 à 7:05.\n    Vérifier que le nombre de rappels conservés = 1.\n"
             "    On attend jusqu'au 15.03.2027 à 9:00.\n    Vérifier que le nombre de rappels conservés = 1.\n"
             "    Afficher aujourd'hui puis maintenant.\n    Montrer.\n", 1,
             "15.03.2027 09:00\n15.03.2027 07:00 15.03.2027 07:00");
    /* l'ordinateur éteint du 04 au 15 : dix occurrences sautées, une seule jouée, la dernière ; « la date prévue » ≠
     * « aujourd'hui » */
    SCENARIO(RAPPEL_E "Scénario « rallumé » :\n    On est le 04.03.2027 à 8:00.\n"
             "    On rallume l'ordinateur le 15.03.2027 à 6:30.\n    Vérifier que le nombre de rappels conservés = 1.\n"
             "    Montrer.\n    Afficher aujourd'hui puis maintenant.\n"
             "    On attend jusqu'au 15.03.2027 à 7:00.\n    Vérifier que le nombre de rappels conservés = 2.\n", 1,
             "14.03.2027 07:00 15.03.2027 06:30\n15.03.2027 06:30");
    /* la naissance : une occurrence passée avant le moment du scénario n'est pas rattrapée */
    SCENARIO(RAPPEL_E "Scénario « naissance » :\n    On est le 15.03.2027 à 7:30.\n"
             "    On attend jusqu'au 15.03.2027 à 8:00.\n    On rallume l'ordinateur le 15.03.2027 à 9:00.\n"
             "    Vérifier que le nombre de rappels conservés = 0.\n    On attend jusqu'au 16.03.2027 à 7:00.\n"
             "    Vérifier que le nombre de rappels conservés = 1.\n    Afficher « né ».\n", 1, "né");
    /* « On attend » part d'un moment connu, et le temps ne recule pas */
    SCENARIO(RAPPEL_E "Scénario « s » :\n    On attend jusqu'au 15.03.2027 à 7:05.\n", 1,
             "ERREUR 14:5 « On attend » part d'un moment connu : écris d'abord « On est le 15.03.2027 à 6:00. ».");
    SCENARIO(RAPPEL_E "Scénario « s » :\n    On est le 15.03.2027.\n    On rallume l'ordinateur le 16.03.2027 à 9:00.\n", 1,
             "ERREUR 15:5 « On rallume l'ordinateur » part d'un moment connu : écris d'abord « On est le 15.03.2027 à 6:00. ».");
    SCENARIO(RAPPEL_E "Scénario « s » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 14.03.2027 à 7:05.\n", 1,
             "ERREUR 15:5 Le 14.03.2027 à 7:05 est avant le moment du scénario, le 15.03.2027 à 6:00 : le temps ne recule pas.");
    SCENARIO(RAPPEL_E "Scénario « s » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 16.03.2027 à « midi ».\n", 1,
             "ERREUR 15:5 « On attend jusqu'au … à … » attend une date et une heure : « On attend jusqu'au 15.03.2027 à 7:05. »");
    /* plusieurs échéances, dans l'ordre du temps ; au même instant, dans l'ordre du programme */
    SCENARIO("Une trace, conservée, a : un mot (texte), un numéro (nombre entier), une heure (heure).\n"
             "Pour tracer un texte :\n    La t vaut une nouvelle trace :\n        Le mot vaut texte.\n"
             "        Le numéro vaut le nombre de traces conservées + 1.\n        L'heure vaut maintenant.\n    Conserver la t.\n"
             "Chaque heure :\n    Tracer « heure ».\nToutes les 30 minutes :\n    Tracer « demi ».\nChaque jour à 7:15 :\n    Tracer « jour ».\n"
             "Scénario « ordre » :\n    On est le 15.03.2027 à 6:50.\n    On attend jusqu'au 15.03.2027 à 8:00.\n"
             "    Pour chaque trace conservée, par numéro :\n        Afficher le numéro de la trace puis le mot de la trace puis l'heure de la trace.\n",
             1, "1 heure 07:00\n2 demi 07:00\n3 jour 07:15\n4 demi 07:30\n5 heure 08:00\n6 demi 08:00");
    /* un échec annule tout ce que le bloc a écrit, laisse sa trace, consomme l'occurrence : rien ne boucle */
    SCENARIO(ECHEC_E "Scénario « échec attendu » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 15.03.2027 à 7:05.\n"
             "    On voit l'échec « Division par zéro ».\n    Vérifier que le nombre de rappels conservés = 0.\n"
             "    On attend jusqu'au 15.03.2027 à 23:00.\n    On rallume l'ordinateur le 20.03.2027 à 9:00.\n"
             "    On voit l'échec « zéro ».\n    Vérifier que le nombre de rappels conservés = 0.\n    Afficher « deux échecs, pas plus ».\n",
             1, "deux échecs, pas plus");
    SCENARIO(ECHEC_E "Scénario « échec imprévu » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 15.03.2027 à 7:05.\n"
             "    Afficher « jamais ».\n", 1,
             "ERREUR 9:5 L'échéance « chaque jour à 7:00 » du 15.03.2027 à 7:00 a échoué : Division par zéro (ligne 6). "
             "Rien n'a été écrit. Un échec attendu s'écrit « On voit l'échec « … ». », juste après.");
    SCENARIO(ECHEC_E "Scénario « échec qui ne vient pas » :\n    On est le 15.03.2027 à 7:30.\n    On attend jusqu'au 15.03.2027 à 8:00.\n"
             "    On voit l'échec « zéro ».\n", 1, "ERREUR 10:5 Aucune échéance n'a échoué : « zéro » était attendu.");
    SCENARIO(ECHEC_E "Scénario « autre échec » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 15.03.2027 à 7:05.\n"
             "    On voit l'échec « Calendly ».\n", 1,
             "ERREUR 10:5 L'échéance « chaque jour à 7:00 » a échoué avec « Division par zéro. », pas « Calendly ».");
    SCENARIO(ECHEC_E "Scénario « trois jours » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 17.03.2027 à 7:05.\n"
             "    On voit l'échec « zéro ».\n    On voit l'échec « zéro ».\n    Afficher « un de trop ».\n", 1,
             "ERREUR 11:5 L'échéance « chaque jour à 7:00 » du 17.03.2027 à 7:00 a échoué : Division par zéro (ligne 6). "
             "Rien n'a été écrit. Un échec attendu s'écrit « On voit l'échec « … ». », juste après.");
    /* les règles se vérifient à la fin du bloc : celle qui est violée annule son échéance seule */
    SCENARIO("Un rappel, conservé, a : un texte (texte).\n"
             "Chaque rappel conservé vérifie : le texte du rappel ≠ « interdit », sinon « Texte interdit. ».\n"
             "Chaque jour à 7:00 :\n    Le r vaut un nouveau rappel :\n        Le texte vaut « interdit ».\n    Conserver le r.\n"
             "Toutes les 30 minutes :\n    Le r vaut un nouveau rappel :\n        Le texte vaut « permis ».\n    Conserver le r.\n"
             "Scénario « règle » :\n    On est le 15.03.2027 à 6:50.\n    On attend jusqu'au 15.03.2027 à 7:10.\n"
             "    On voit l'échec « Texte interdit ».\n    Vérifier que le nombre de rappels conservés = 1.\n    Afficher « la règle a tenu ».\n",
             1, "la règle a tenu");
    /* une action appelée par l'échéance qui ouvre un écran : personne n'est là */
    SCENARIO("L'écran x montre :\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nPour regarder :\n    Ouvrir l'écran x.\nChaque jour à 7:00 :\n    Regarder.\n"
             "Scénario « personne » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 15.03.2027 à 7:05.\n"
             "    On voit l'échec « ne se fait pas dans une échéance ».\n    Afficher « refusé ».\n",
             1, "refusé");
    /* mille occurrences au plus par geste */
    SCENARIO("Un tic, conservé, a : une heure (heure).\nToutes les minutes :\n    Le t vaut un nouveau tic :\n        L'heure vaut l'heure prévue.\n"
             "    Conserver le t.\nScénario « mille » :\n    On est le 15.03.2027 à 0:00.\n    On attend jusqu'au 15.03.2027 à 16:40.\n"
             "    Afficher le nombre de tics conservés.\n", 1, "1000");
    SCENARIO("Toutes les minutes :\n    Afficher 1.\nScénario « trop » :\n    On est le 15.03.2027 à 0:00.\n"
             "    On attend jusqu'au 17.03.2027 à 0:00.\n", 1,
             "ERREUR 5:5 Ce temps ferait jouer 2'880 occurrences : un scénario en joue 1'000 au plus.");
    /* sans échéance, « On attend » avance l'horloge du scénario, et rien d'autre */
    SCENARIO("Scénario « s » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 16.03.2027 à 7:05.\n"
             "    Afficher aujourd'hui puis maintenant.\n", 1, "16.03.2027 07:05");
    /* hors d'un scénario, les gestes sont refusés */
    PROG("On attend jusqu'au 15.03.2027 à 7:05.", "ERREUR 1:1 Un geste (« On clique sur … ») s'écrit dans un scénario (§ 9.7).");
    PROG("On rallume l'ordinateur le 15.03.2027 à 7:05.", "ERREUR 1:1 Un geste (« On clique sur … ») s'écrit dans un scénario (§ 9.7).");
    PROG("On voit l'échec « zéro ».", "ERREUR 1:1 Un geste (« On clique sur … ») s'écrit dans un scénario (§ 9.7).");
    compilateur_mode_scenario(1);
    PROG("Scénario « s » :\n    On attend jusqu'au 15.03.2027.\n", "ERREUR 2:34 « à 7:05 » attendu : l'heure où l'attente s'arrête.");
    PROG("Scénario « s » :\n    On attend le 15.03.2027 à 7:05.\n",
         "ERREUR 2:15 « On attend jusqu'au 15.03.2027 à 7:05. » attendu : le jour et l'heure où l'attente s'arrête.");
    PROG("Scénario « s » :\n    On rallume le 15.03.2027 à 7:05.\n",
         "ERREUR 2:16 « On rallume l'ordinateur le 19.03.2027 à 9:00. » attendu : le jour et l'heure où il se rallume.");
    PROG("Scénario « s » :\n    On voit l'échec.\n", "ERREUR 2:20 « On voit l'échec « … ». » attendu : le texte que l'échec doit contenir.");
    compilateur_mode_scenario(0);
}

/* Un texte lu directement dans une base : les colonnes de chaque ligne, séparées par « | », les lignes par « ; ».
 * À libérer. */
static char *sql_texte(const char *chemin, const char *sql) {
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    Chaine c = {0};
    chaine_ajouter(&c, "");
    if (sqlite3_open_v2(chemin, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK && sqlite3_prepare_v2(db, sql, -1, &st, NULL) == SQLITE_OK) {
        int premiere = 1;
        while (sqlite3_step(st) == SQLITE_ROW) {
            if (!premiere) chaine_ajouter(&c, ";");
            premiere = 0;
            for (int k = 0; k < sqlite3_column_count(st); k++) {
                const unsigned char *t = sqlite3_column_text(st, k);
                if (k) chaine_ajouter(&c, "|");
                chaine_ajouter(&c, t ? (const char *)t : "∅");
            }
        }
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
    return chaine_rendre(&c);
}
#define SQL_TEXTE(chemin, sql, att) do { \
        total++; \
        char *r_ = sql_texte(chemin, sql); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, sql, att, r_); \
        free(r_); \
    } while (0)

/* Une échéance jouée sur une base réelle (machine_executer_echeance, 3.52) : rend « jouée », « déjà faite »,
 * « échouée : motif » ou « pas commencée : motif ». */
static char *jouer_echeance(const char *base, const char *src, const char *cle, const char *occurrence) {
    Programme p;
    Diagnostic d;
    Portee *portee = portee_creer();
    if (!analyser(src, strlen(src), portee, 0, &p, &d)) {
        char *x = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        portee_detruire(portee);
        return x;
    }
    compilateur_mode_echeance(cle);
    Module *mod = compiler(&p, &d);
    compilateur_mode_echeance(NULL);
    programme_liberer(&p);
    portee_detruire(portee);
    if (!mod) {
        char *x = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        return x;
    }
    Machine *m = machine_creer();
    machine_base(m, base);
    Chaine s = {0};
    const int r = machine_executer_echeance(m, mod, cle, occurrence, &s, &d);
    free(chaine_rendre(&s));
    char *x = r == 1 ? grym_dupliquer("jouée") : r == 0 ? grym_dupliquer("déjà faite")
            : grym_formater("%s : %s", r == -1 ? "échouée" : "pas commencée", d.message ? d.message : "");
    if (r < 0) diagnostic_liberer(&d);
    machine_detruire(m);
    module_detruire(mod);
    return x;
}
#define JOUER(base, src, cle, occ, att) do { \
        total++; \
        char *r_ = jouer_echeance(base, src, cle, occ); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

/* Ce qu'il y a à jouer à ce moment (machine_echeance_due, 3.52) : « due 2027-03-16T07:00 » ou « rien ». */
static char *echeance_due(const char *base, const char *src, const char *cle, const char *moment) {
    Programme p;
    Diagnostic d;
    Portee *portee = portee_creer();
    if (!analyser(src, strlen(src), portee, 0, &p, &d)) { diagnostic_liberer(&d); portee_detruire(portee); return grym_dupliquer("analyse"); }
    compilateur_mode_echeance(cle);
    Module *mod = compiler(&p, &d);
    compilateur_mode_echeance(NULL);
    programme_liberer(&p);
    portee_detruire(portee);
    if (!mod) { diagnostic_liberer(&d); return grym_dupliquer("compilation"); }
    Moment mo;
    time_t t = 0;
    if (!moment_lire(moment, &mo) || !moment_instant(mo, &t)) { module_detruire(mod); return grym_dupliquer("moment"); }
    Machine *m = machine_creer();
    machine_base(m, base);
    char occ[17] = "", *erreur = NULL;
    const int r = machine_echeance_due(m, mod, cle, t, occ, &erreur);
    char *x = r == 1 ? grym_formater("due %s", occ) : r == 0 ? grym_dupliquer("rien") : grym_formater("erreur : %s", erreur ? erreur : "");
    free(erreur);
    machine_detruire(m);
    module_detruire(mod);
    return x;
}
#define DUE(base, src, cle, moment, att) do { \
        total++; \
        char *r_ = echeance_due(base, src, cle, moment); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

/* Les échecs montrés à l'ouverture (3.52) : chaque texte, suivi d'un saut de ligne. */
static void noter_echec(void *contexte, const char *texte) {
    chaine_ajouter(contexte, texte);
    chaine_ajouter(contexte, "\n");
}
static char *lancer_et_montrer(const char *chemin, const char *src) {
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    machine_base(m, chemin);
    Chaine vus = {0};
    chaine_ajouter(&vus, "");
    machine_montrer_echecs(m, noter_echec, &vus);
    char *r = executer_source(p, m, src, 0);
    machine_detruire(m);
    portee_detruire(p);
    char *x = grym_formater("[%s]%s", vus.d, r);
    free(vus.d);
    free(r);
    return x;
}
#define MONTRER(chemin, src, att) do { \
        total++; \
        char *r_ = lancer_et_montrer(chemin, src); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

/* Les échéances sur une base réelle (3.52) : la marque « faite » dans la transaction de l'action, l'échec dans une
 * seconde transaction, la naissance, le rattrapage unique, les échecs montrés une fois ; et un programme sans échéance
 * qui ne reçoit aucune table nouvelle. */
static void essais_echeances_base(void) {
    const char *b = "_essai_echeances.grymd";
    remove(b);
    const char *src =
        "Un rappel, conservé, a : un texte (texte), une date (date), une heure (heure).\n"
        "Chaque jour à 7:00 :\n    Le r vaut un nouveau rappel :\n        Le texte vaut « matin ».\n"
        "        La date vaut la date prévue.\n        L'heure vaut l'heure prévue.\n    Conserver le r.\n"
        "Toutes les 15 minutes :\n    Le r vaut un nouveau rappel :\n        Le texte vaut « quart ».\n        La date vaut aujourd'hui.\n"
        "        L'heure vaut maintenant.\n    Conserver le r.\n"
        "    Si le nombre de rappels conservés > 0, afficher 1 ÷ 0.\n"
        "Afficher « jamais ».\n";
    const char *jour = "chaque jour à 07:00", *quart = "toutes les 15 minutes";
    JOUER(b, src, jour, "2027-03-15T07:00", "jouée");
    SQL_TEXTE(b, "SELECT \"c texte\", \"c date\", \"c heure\" FROM \"e rappel\"", "matin|2027-03-15|07:00");
    {   /* 3.143 : une échéance (grym veiller) joue dans la langue de départ, pas dans la langue rangée, et n'en range aucune */
        const char *bl = "_essai_echeance_langue.grymd";
        remove(bl);
        const char *sl = "L'application parle français et allemand.\nUne note, conservée, a : un texte (texte).\n"
                         "Chaque jour à 7:00 :\n    Si la langue de l'application = « allemand », refuser « en allemand ».\n"
                         "    Passer l'application en allemand.\n";
        sql_direct(bl, "CREATE TABLE grym_reglage (cle TEXT PRIMARY KEY, valeur TEXT NOT NULL);"
                       "INSERT INTO grym_reglage VALUES ('langue', 'italien');");
        JOUER(bl, sl, jour, "2027-03-15T07:00", "jouée");
        sql_direct(bl, "UPDATE grym_reglage SET valeur = 'allemand';");
        JOUER(bl, sl, jour, "2027-03-16T07:00", "jouée");
        SQL_TEXTE(bl, "SELECT valeur FROM grym_reglage", "allemand");   /* « Passer » dans l'échéance ne range rien */
        sql_direct(bl, "UPDATE grym_reglage SET valeur = 'français';");
        JOUER(bl, sl, jour, "2027-03-17T07:00", "jouée");
        SQL_TEXTE(bl, "SELECT valeur FROM grym_reglage", "français");
        remove(bl);
    }
    SQL_TEXTE(b, "SELECT cle, faite, issue FROM grym_echeance", "chaque jour à 07:00|2027-03-15T07:00|faite");
    JOUER(b, src, jour, "2027-03-15T07:00", "déjà faite");   /* une seule fois */
    JOUER(b, src, jour, "2027-03-14T07:00", "déjà faite");   /* ni une plus ancienne */
    SQL_TEXTE(b, "SELECT count(*) FROM \"e rappel\"", "1");
    /* l'échec : rien de ce que le bloc a écrit ne reste ; la marque et la trace, par une seconde transaction */
    JOUER(b, src, quart, "2027-03-15T07:15", "échouée : Division par zéro.");
    SQL_TEXTE(b, "SELECT count(*) FROM \"e rappel\"", "1");
    SQL_TEXTE(b, "SELECT cle, faite, issue FROM grym_echeance ORDER BY cle",
              "chaque jour à 07:00|2027-03-15T07:00|faite;toutes les 15 minutes|2027-03-15T07:15|échouée");
    /* 3.148, anti-but : sans « L'application parle … », la table est exactement celle d'avant (aucune colonne « traduit ») */
    SQL_TEXTE(b, "SELECT sql FROM sqlite_master WHERE name = 'grym_echec'",
              "CREATE TABLE grym_echec (id INTEGER PRIMARY KEY AUTOINCREMENT, moment TEXT NOT NULL, cle TEXT, prevue TEXT, "
              "motif TEXT, sorte TEXT, fichier TEXT, ligne INTEGER, montre INTEGER NOT NULL DEFAULT 0)");
    {   /* un refus voulu, sans déclaration : la table reste celle d'avant */
        const char *br = "_essai_echeance_refus.grymd";
        remove(br);
        const char *sr = "Une note, conservée, a : un texte (texte).\nToutes les 15 minutes :\n    Refuser « non ».\n";
        JOUER(br, sr, "toutes les 15 minutes", "2027-03-15T07:15", "échouée : non");
        SQL_TEXTE(br, "SELECT count(*) FROM pragma_table_info('grym_echec') WHERE name = 'traduit'", "0");
        remove(br);
    }
    SQL_TEXTE(b, "SELECT id, cle, prevue, motif, sorte, fichier, ligne, montre, length(moment) FROM grym_echec",
              "1|toutes les 15 minutes|2027-03-15T07:15|Division par zéro.|division|∅|14|0|20");
    JOUER(b, src, quart, "2027-03-15T07:15", "déjà faite");   /* consommée : elle ne se retente pas */
    SQL_TEXTE(b, "SELECT count(*) FROM grym_echec", "1");
    JOUER(b, src, "chaque jour à 08:00", "2027-03-15T08:00", "ERREUR 0:0 « chaque jour à 08:00 » n'est pas une échéance du programme.");
    /* les échecs non vus, montrés une fois à l'ouverture, avant ce que le programme affiche */
    const char *lecteur = "Un rappel, conservé, a : un texte (texte), une date (date), une heure (heure).\n"
                          "Afficher le nombre de rappels conservés.\n";
    MONTRER(b, lecteur, "[L'échéance « toutes les 15 minutes » du 15.03.2027 à 7:15 a échoué : Division par zéro (ligne 14). "
                        "Rien n'a été écrit.\n]1");
    MONTRER(b, lecteur, "[]1");
    SQL_TEXTE(b, "SELECT montre FROM grym_echec", "1");
    /* une exécution qui échoue ne les marque pas vus : ils se montreront encore */
    JOUER(b, src, quart, "2027-03-15T07:30", "échouée : Division par zéro.");
    MONTRER(b, "Un rappel, conservé, a : un texte (texte), une date (date), une heure (heure).\nAfficher 1 ÷ 0.\n",
            "[L'échéance « toutes les 15 minutes » du 15.03.2027 à 7:30 a échoué : Division par zéro (ligne 14). "
            "Rien n'a été écrit.\n]ERREUR 2:12 Division par zéro.");
    MONTRER(b, lecteur, "[L'échéance « toutes les 15 minutes » du 15.03.2027 à 7:30 a échoué : Division par zéro (ligne 14). "
                        "Rien n'a été écrit.\n]1");
    MONTRER(b, lecteur, "[]1");
    remove(b);

    /* la naissance : la dernière occurrence passée notée faite, sans la jouer ; puis le rattrapage d'une seule */
    DUE(b, src, jour, "2027-03-15T07:30", "rien");
    SQL_TEXTE(b, "SELECT cle, faite, issue FROM grym_echeance", "chaque jour à 07:00|2027-03-15T07:00|née");
    SQL_TEXTE(b, "SELECT count(*) FROM sqlite_master WHERE name = 'e rappel'", "0");   /* rien n'a été joué */
    DUE(b, src, jour, "2027-03-15T23:59", "rien");
    DUE(b, src, jour, "2027-03-16T07:00", "due 2027-03-16T07:00");
    DUE(b, src, jour, "2027-03-25T09:00", "due 2027-03-25T07:00");   /* dix matins manqués : le dernier seulement */
    JOUER(b, src, jour, "2027-03-25T07:00", "jouée");
    DUE(b, src, jour, "2027-03-25T09:00", "rien");
    SQL_TEXTE(b, "SELECT \"c date\" FROM \"e rappel\"", "2027-03-25");
    /* l'horloge faussée : une marque plus d'un jour dans l'avenir ne bloque pas tout jusque-là */
    sql_direct(b, "UPDATE grym_echeance SET faite = '2030-01-01T07:00'");
    DUE(b, src, jour, "2027-03-26T09:00", "rien");
    SQL_TEXTE(b, "SELECT faite, issue FROM grym_echeance", "2027-03-26T07:00|repartie");
    DUE(b, src, jour, "2027-03-27T09:00", "due 2027-03-27T07:00");
    remove(b);

    /* un programme sans échéance ne reçoit aucune table nouvelle, même s'il montre les échecs */
    const char *simple = "Un client, conservé, a : un nom (texte).\nLe c vaut un nouveau client :\n    Le nom vaut « Ana ».\nConserver le c.\n";
    free(lancer_sur(b, simple));
    char *avant = sql_texte(b, "SELECT type, name FROM sqlite_master ORDER BY name");
    free(lancer_sur(b, simple));
    MONTRER(b, simple, "[]");
    char *apres = sql_texte(b, "SELECT type, name FROM sqlite_master ORDER BY name");
    total++;
    if (strcmp(avant, apres) != 0 || strstr(apres, "grym_echec") || strstr(apres, "grym_echeance"))
        signaler(__LINE__, simple, avant, apres);
    free(avant);
    free(apres);
    remove(b);

    /* une échéance sans entité : la base naît pour la marque ; son échec se montre quand même */
    const char *nue = "Chaque heure :\n    Afficher 1 ÷ 0.\nAfficher « lancé ».\n";
    JOUER(b, nue, "chaque heure", "2027-03-15T07:00", "échouée : Division par zéro.");
    MONTRER(b, nue, "[L'échéance « chaque heure » du 15.03.2027 à 7:00 a échoué : Division par zéro (ligne 2). Rien n'a été écrit.\n]lancé");
    MONTRER(b, nue, "[]lancé");
    remove(b);
    /* sans base et sans échéance, rien ne naît */
    MONTRER(b, "Afficher 2.\n", "[]2");
    total++;
    FILE *f = fopen(b, "rb");
    if (f) { fclose(f); signaler(__LINE__, "Afficher 2.", "aucune base", "une base est née"); remove(b); }
}

/* Le dossier surveillé (3.54, § 23.8) : une arrivée jouée sur une base réelle (machine_executer_arrivee), comme le
 * veilleur la joue ; la marque « ce fichier est traité » dans la même transaction ; l'échec ; la table née au premier
 * besoin, et jamais pour un programme qui ne surveille aucun dossier. */
static char *jouer_arrivee(const char *base, const char *src, const char *cle, const char *chemin, const char *nom,
                           long long taille, const char *modifie) {
    Programme p;
    Diagnostic d;
    Portee *portee = portee_creer();
    if (!analyser(src, strlen(src), portee, 0, &p, &d)) {
        char *x = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        portee_detruire(portee);
        return x;
    }
    compilateur_mode_echeance(cle);
    Module *mod = compiler(&p, &d);
    compilateur_mode_echeance(NULL);
    programme_liberer(&p);
    portee_detruire(portee);
    if (!mod) {
        char *x = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        return x;
    }
    Machine *m = machine_creer();
    machine_base(m, base);
    Chaine s = {0};
    const int r = machine_executer_arrivee(m, mod, cle, chemin, nom, taille, modifie, &s, &d);
    free(chaine_rendre(&s));
    char *x = r == 1 ? grym_dupliquer("traité") : r == 0 ? grym_dupliquer("déjà traité")
            : grym_formater("%s : %s", r == -1 ? "échoué" : "pas commencé", d.message ? d.message : "");
    if (r < 0) diagnostic_liberer(&d);
    machine_detruire(m);
    module_detruire(mod);
    return x;
}
#define ARRIVER(base, src, cle, chemin, nom, taille, modifie, att) do { \
        total++; \
        char *r_ = jouer_arrivee(base, src, cle, chemin, nom, taille, modifie); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

#define ARRIVEE_E \
    "Une pièce, conservée, a : un nom (texte), une taille (nombre entier), un contenu (fichier), un jour (date).\n" \
    "Quand un fichier arrive dans « à traiter » :\n" \
    "    La p vaut une nouvelle pièce :\n" \
    "        Le nom vaut le nom de fichier du fichier arrivé.\n" \
    "        La taille vaut la taille du fichier arrivé.\n" \
    "        Le contenu vaut le fichier arrivé.\n" \
    "        Le jour vaut aujourd'hui.\n" \
    "    Conserver la p.\n" \
    "    Si la taille du fichier arrivé = 0, afficher 1 ÷ 0.\n"
#define MONTRE_PIECES \
    "    Pour chaque pièce conservée :\n        Afficher le nom de la pièce puis la taille de la pièce puis le contenu de la pièce.\n"

static void essais_dossier_surveille(void) {
    creer_fichier("_essai_arrivee.txt", "salut", 5);
    creer_fichier("_essai_arrivee_vide.txt", "", 0);
    creer_fichier("_essai_arrivee.wav", "RIFF\x24\0\0\0WAVEfmt ", 16);
    /* le geste « On dépose » joue l'arrivée tout de suite, sans toucher au disque ; le même fichier n'est pas repris */
    SCENARIO(ARRIVEE_E "Scénario « dépôt » :\n    On dépose le fichier « _essai_arrivee.txt » dans « à traiter ».\n"
             "    Vérifier que le nombre de pièces conservées = 1.\n" MONTRE_PIECES
             "    On dépose le fichier « _essai_arrivee.txt » dans « à traiter ».\n"
             "    Vérifier que le nombre de pièces conservées = 1.\n", 1, "_essai_arrivee.txt 5 un fichier de 5 octets");
    /* « aujourd'hui » : celui du scénario ; un autre fichier est une autre arrivée */
    SCENARIO(ARRIVEE_E "Scénario « deux » :\n    On est le 15.03.2027 à 6:00.\n"
             "    On dépose le fichier « _essai_arrivee.txt » dans « à traiter ».\n"
             "    On dépose le fichier « _essai_arrivee.wav » dans « à traiter ».\n"
             "    Pour chaque pièce conservée, par nom :\n        Afficher le nom de la pièce puis le jour de la pièce.\n", 1,
             "_essai_arrivee.txt 15.03.2027\n_essai_arrivee.wav 15.03.2027");
    /* l'échec : rien d'écrit, l'échec attendu par « On voit l'échec », le fichier consommé (pas repris) */
    SCENARIO(ARRIVEE_E "Scénario « échec » :\n    On dépose le fichier « _essai_arrivee_vide.txt » dans « à traiter ».\n"
             "    On voit l'échec « Division par zéro ».\n    Vérifier que le nombre de pièces conservées = 0.\n"
             "    On dépose le fichier « _essai_arrivee_vide.txt » dans « à traiter ».\n    Afficher « pas repris ».\n", 1, "pas repris");
    SCENARIO(ARRIVEE_E "Scénario « échec imprévu » :\n    On dépose le fichier « _essai_arrivee_vide.txt » dans « à traiter ».\n"
             "    Afficher « jamais ».\n", 1,
             "ERREUR 11:5 L'arrivée de « _essai_arrivee_vide.txt » dans « à traiter » a échoué : Division par zéro (ligne 9). "
             "Rien n'a été écrit. Un échec attendu s'écrit « On voit l'échec « … ». », juste après.");
    SCENARIO(ARRIVEE_E "Scénario « pas d'échec » :\n    On dépose le fichier « _essai_arrivee.txt » dans « à traiter ».\n"
             "    On voit l'échec « zéro ».\n", 1, "ERREUR 12:5 Aucune échéance n'a échoué : « zéro » était attendu.");
    /* le dossier : celui d'une échéance déclarée ; le fichier : il doit exister */
    SCENARIO(ARRIVEE_E "Scénario « ailleurs » :\n    On dépose le fichier « _essai_arrivee.txt » dans « ailleurs ».\n", 1,
             "ERREUR 11:5 Aucune échéance ne surveille « ailleurs » : « Quand un fichier arrive dans « ailleurs » : ».");
    SCENARIO(ARRIVEE_E "Scénario « barre » :\n    On dépose le fichier « _essai_arrivee.txt » dans « ./à traiter/ ».\n"
             "    Afficher le nombre de pièces conservées.\n", 1, "1");
    SCENARIO(ARRIVEE_E "Scénario « absent » :\n    On dépose le fichier « _essai_absent.txt » dans « à traiter ».\n", 1,
             "ERREUR 11:5 Fichier « _essai_absent.txt » introuvable ou illisible.");
    /* dans un champ (son) : un son passe, un autre fichier est refusé à sa ligne */
    const char *son = "Une visite, conservée, a : un mémo (son).\nQuand un fichier arrive dans « sons » :\n"
                      "    La v vaut une nouvelle visite :\n        Le mémo vaut le fichier arrivé.\n    Conserver la v.\n";
    char *sc = grym_formater("%sScénario « son » :\n    On dépose le fichier « _essai_arrivee.wav » dans « sons ».\n"
                             "    On dépose le fichier « _essai_arrivee.txt » dans « sons ».\n    On voit l'échec « n'est pas un son ».\n"
                             "    Afficher le nombre de visites conservées puis le format du mémo de la visite conservée.\n", son);
    SCENARIO(sc, 1, "1 WAV");
    free(sc);
    /* un programme qui s'exécute n'exécute pas le bloc ; « grym lancer » l'ignore */
    PROG(ARRIVEE_E "Afficher « lancé ».\n", "lancé");
    /* aucun mot réservé (art. 13) : une variable « fichier arrivé », une entité « dossier », une action et un paramètre
     * « fichier » gardent leur sens */
    PROG("Le fichier arrivé vaut 3.\nAfficher le fichier arrivé + 1.\n", "4");
    PROG("Un dossier, conservé, a : un nom (texte).\nLe d vaut un nouveau dossier :\n    Le nom vaut « a ».\nConserver le d.\n"
         "Afficher le nombre de dossiers conservés.\n", "1");
    PROG("Pour classer un fichier :\n    Afficher le nom de fichier du fichier.\nClasser le fichier « _essai_arrivee.txt ».\n",
         "_essai_arrivee.txt");
    PROG("Pour on dépose un texte :\n    Afficher texte.\nOn dépose « a ».\n", "a");

    /* sur une base réelle, comme le veilleur */
    const char *b = "_essai_arrivees.grymd";
    remove(b);
    const char *cle = "quand un fichier arrive dans « à traiter »";
    ARRIVER(b, ARRIVEE_E, cle, "_essai_arrivee.txt", "_essai_arrivee.txt", 5, "2027-03-15T06:00:00Z", "traité");
    SQL_TEXTE(b, "SELECT \"c nom\", \"c taille\" FROM \"e pièce\"", "_essai_arrivee.txt|5");
    SQL_TEXTE(b, "SELECT cle, nom, taille, modifie, issue, length(moment) FROM grym_arrivee",
              "quand un fichier arrive dans « à traiter »|_essai_arrivee.txt|5|2027-03-15T06:00:00Z|traité|20");
    ARRIVER(b, ARRIVEE_E, cle, "_essai_arrivee.txt", "_essai_arrivee.txt", 5, "2027-03-15T06:00:00Z", "déjà traité");
    SQL_TEXTE(b, "SELECT count(*) FROM \"e pièce\"", "1");
    /* le même nom, une autre date de modification : une autre arrivée */
    ARRIVER(b, ARRIVEE_E, cle, "_essai_arrivee.txt", "_essai_arrivee.txt", 5, "2027-03-15T06:10:00Z", "traité");
    SQL_TEXTE(b, "SELECT count(*) FROM \"e pièce\"", "2");
    /* l'échec : rien du bloc ne reste ; le fichier noté échoué, l'échec écrit, par une seconde transaction */
    ARRIVER(b, ARRIVEE_E, cle, "_essai_arrivee_vide.txt", "_essai_arrivee_vide.txt", 0, "2027-03-15T06:20:00Z",
            "échoué : Division par zéro.");
    SQL_TEXTE(b, "SELECT count(*) FROM \"e pièce\"", "2");
    SQL_TEXTE(b, "SELECT nom, issue FROM grym_arrivee WHERE taille = 0", "_essai_arrivee_vide.txt|échoué");
    SQL_TEXTE(b, "SELECT cle, prevue, motif, sorte, ligne, montre FROM grym_echec",
              "quand un fichier arrive dans « à traiter »|_essai_arrivee_vide.txt|Division par zéro.|division|9|0");
    ARRIVER(b, ARRIVEE_E, cle, "_essai_arrivee_vide.txt", "_essai_arrivee_vide.txt", 0, "2027-03-15T06:20:00Z", "déjà traité");
    SQL_TEXTE(b, "SELECT count(*) FROM grym_echec", "1");
    /* un fichier qui a changé depuis qu'il a été vu : l'échec le dit, sa nouvelle version sera une autre arrivée */
    ARRIVER(b, ARRIVEE_E, cle, "_essai_arrivee.txt", "_essai_arrivee.txt", 9, "2027-03-15T06:30:00Z",
            "échoué : Le fichier « _essai_arrivee.txt » a changé depuis qu'il a été vu (5 octets, pas 9) : sa nouvelle version "
            "sera reprise comme une autre arrivée.");
    /* l'échec se montre à l'ouverture, comme celui d'une échéance au temps */
    MONTRER(b, "Une pièce, conservée, a : un nom (texte), une taille (nombre entier), un contenu (fichier), un jour (date).\n"
               "Afficher le nombre de pièces conservées.\n",
            "[L'arrivée de « _essai_arrivee_vide.txt » dans « à traiter » a échoué : Division par zéro (ligne 9). Rien n'a été écrit.\n"
            "L'arrivée de « _essai_arrivee.txt » dans « à traiter » a échoué : Le fichier « _essai_arrivee.txt » a changé depuis "
            "qu'il a été vu (5 octets, pas 9) : sa nouvelle version sera reprise comme une autre arrivée (ligne 4). Rien n'a été écrit.\n]2");
    /* une clé qui n'est pas celle d'un dossier surveillé */
    ARRIVER(b, ARRIVEE_E, "quand un fichier arrive dans « ailleurs »", "_essai_arrivee.txt", "_essai_arrivee.txt", 5,
            "2027-03-15T06:00:00Z", "ERREUR 0:0 « quand un fichier arrive dans « ailleurs » » n'est pas une échéance du programme.");
    remove(b);

    /* la table : née au premier besoin ; un programme sans dossier surveillé (même avec une échéance au temps) n'en reçoit pas */
    const char *temps = "Un rappel, conservé, a : un texte (texte).\nChaque jour à 7:00 :\n    Le r vaut un nouveau rappel :\n"
                        "        Le texte vaut « matin ».\n    Conserver le r.\n";
    JOUER(b, temps, "chaque jour à 07:00", "2027-03-15T07:00", "jouée");
    MONTRER(b, temps, "[]");
    SQL_TEXTE(b, "SELECT count(*) FROM sqlite_master WHERE name LIKE 'grym_arriv%'", "0");
    remove(b);
    remove("_essai_arrivee.txt");
    remove("_essai_arrivee_vide.txt");
    remove("_essai_arrivee.wav");
}

static void essais_minuterie(void) {   /* 3.03 : « Toutes les 10 secondes dans l'écran X : » */
    const char *src =
        "Le compte vaut 0.\nUn poste, conservé, a : un nom (texte).\nLe p vaut un nouveau poste :\n    Le nom vaut « Est ».\nConserver le p.\n"
        "L'écran de veille montre :\n    la liste des postes conservés, avec le nom,\n    un bouton « Fermer ».\n"
        "Toutes les 10 secondes dans l'écran de veille :\n    Le compte devient compte + 1.\n    Afficher « tic » puis compte.\n"
        "Quand on choisit un poste dans l'écran de veille :\n    Afficher « choisi : » puis le nom du poste.\n"
        "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de veille.\nAfficher « fin » puis compte.\n";
    const char *ev[] = { "minuterie", "minuterie", "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep, "[ouvrir Veille ; liste poste (Nom) ; bouton Fermer]\n[lignes Est]\n[minuterie 10000]\n[lignes Est]\n"
                         "tic 1\n[lignes Est]\ntic 2\n[lignes Est]\n[fermer]\nfin 2");
    /* sans minuterie : l'intervalle annoncé est 0, et une échéance égarée ne fait rien */
    const char *src2 = "L'écran de veille montre :\n    un bouton « Fermer ».\n"
                       "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\nOuvrir l'écran de veille.\n";
    const char *ev2[] = { "minuterie", "clic Fermer" };
    ECRANS(src2, ev2, rep, "[ouvrir Veille ; bouton Fermer]\n[fermer]\n");
    PROG("L'écran de veille montre :\n    un bouton « Fermer ».\nToutes les 2 minutes dans l'écran de veille :\n    Afficher 1.\n"
         "Toutes les secondes dans l'écran de veille :\n    Afficher 2.\n",
         "ERREUR 5:1 L'écran de veille a déjà sa minuterie (ligne 3).");
    PROG("L'écran de veille montre :\n    un bouton « Fermer ».\nToutes les 10 heures dans l'écran de veille :\n    Afficher 1.\n",
         "ERREUR 3:15 « secondes » ou « minutes » attendu : « Toutes les 10 secondes dans l'écran … : ».");
    PROG("L'écran de veille montre :\n    un bouton « Fermer ».\nToutes les 0 secondes dans l'écran de veille :\n    Afficher 1.\n",
         "ERREUR 3:12 Un nombre entier de 1 à 86400 : « Toutes les 10 secondes … ».");
}

static void essais_morse(void) {   /* 2.78 : le morse d'un son, et sa transcription sur demande */
    const char *src =
        "L'écran de veille montre :\n    une écoute « Stryker »,\n    un bouton « Fermer ».\n"
        "Quand une écoute capte un son dans l'écran de veille :\n"
        "    Le m vaut le morse du son capté.\n"
        "    Si le m est présent, afficher « morse : » puis le m.\n"
        "    Sinon :\n"
        "        Afficher « pas de morse ».\n"
        "        Le t vaut la transcription du son capté.\n"
        "        Si le t est présent, afficher « parole : » puis le t.\n"
        "Quand on clique sur « Fermer » dans l'écran de veille :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de veille.\n";
    const char *ev[] = { "morse CQ DE HB9ABC K", "capte Stryker", "clic Fermer" };
    const char *rep[] = { "" };
    transcrire_vraiment = 1;
    ECRANS(src, ev, rep, "[ouvrir Veille ; écoute Stryker 0 ms ; bouton Fermer]\n"
                         "morse : CQ DE HB9ABC K\npas de morse\nparole : bonjour (48 octets)\n[fermer]\n");
    transcrire_vraiment = 0;
    /* sans transcripteur (la console) : absent */
    ECRANS(src, ev, rep, "[ouvrir Veille ; écoute Stryker 0 ms ; bouton Fermer]\n"
                         "morse : CQ DE HB9ABC K\npas de morse\n[fermer]\n");
}

static void essais_etats_ecran(void) {   /* § 22.6 */
    const char *src =
        "L'écran de saisie montre :\n"
        "    un nom (texte), facultatif,\n"
        "    une remarque (texte), facultative, sur plusieurs lignes,\n"
        "    un total (nombre), 0 au départ, en lecture seule,\n"
        "    le texte « Nom manquant », visible si le nom de l'écran est absent,\n"
        "    un bouton « Valider », actif si le nom de l'écran est présent,\n"
        "    un bouton « Fermer ».\n"
        "Quand on change le total dans l'écran de saisie :\n    Afficher « total changé ».\n"
        "Quand on clique sur « Valider » dans l'écran de saisie :\n"
        "    Le total de l'écran devient 3.\n    Afficher le nom de l'écran puis le total de l'écran.\n"
        "Quand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de saisie.\n";
    /* « Valider » inactif tant que le nom manque : le clic ne compte pas ; le total en lecture seule ne change pas */
    const char *ev[] = { "clic Valider", "change Total=5", "change Nom=Ada", "clic Valider", "clic Fermer" };
    const char *rep[] = { "" };
    ECRANS(src, ev, rep,
           "[ouvrir Saisie ; zone Nom (texte, facultatif) ; zone Remarque (texte, facultatif, lignes) ; zone Total (nombre, lecture seule) ; "
           "texte Nom manquant ; bouton Valider ; bouton Fermer]\n"
           "[valeurs Nom= Remarque= Total=0]\n"
           "[états Valider inactif]\n"                 /* le clic sur « Valider » et le total en lecture seule : ignorés */
           "[valeurs Nom=Ada Remarque= Total=0]\n"
           "[états Nom manquant caché]\n"
           "[valeurs Nom=Ada Remarque= Total=3]\n"
           "[états Nom manquant caché]\n"
           "Ada 3\n"
           "[valeurs Nom=Ada Remarque= Total=3]\n"
           "[états Nom manquant caché]\n"
           "[fermer]\n");
    /* groupe titré et zone à valeurs permises (§ 22.7) : la valeur hors liste est refusée, l'écran reste ouvert */
    const char *src3 = "L'écran de saisie montre :\n    le groupe « Statut » :\n"
                       "        un état (« actif », « suspendu » ou « retiré »), « actif » au départ,\n    un bouton « OK ».\n"
                       "Quand on change l'état dans l'écran de saisie :\n    Afficher l'état de l'écran.\n"
                       "Quand on clique sur « OK » dans l'écran de saisie :\n    Fermer l'écran.\nOuvrir l'écran de saisie.\n";
    const char *ev3[] = { "change État=suspendu", "change État=perdu", "clic OK" };
    ECRANS(src3, ev3, rep,
           "[ouvrir Saisie ; groupe Statut { ; zone État (texte : actif|suspendu|retiré) ; } ; bouton OK]\n"
           "[valeurs État=actif]\n[valeurs État=suspendu]\nsuspendu\n"
           "[erreur « perdu » n'est pas une valeur permise de « état » : « actif », « suspendu » ou « retiré ».]\n"
           "[valeurs État=suspendu]\n[valeurs État=suspendu]\n[fermer]\n");
    /* image calculée (§ 22.8) : relue et passée à l'interface avant chaque attente ; une valeur qui n'est pas une
     * image arrête le programme */
    const char *src5 = "L'écran x montre :\n    l'image du fichier « exemples/pixel.png »,\n    un bouton « OK ».\n"
                       "Quand on clique sur « OK » dans l'écran x :\n    Afficher 1.\nOuvrir l'écran x.\n";
    const char *ev5[] = { "clic OK", "fermer" };
    ECRANS(src5, ev5, rep, "[ouvrir X ; image  (? 0) ; bouton OK]\n[image 0 PNG 69]\n[image 0 PNG 69]\n1\n[fermer]\n");
    /* position libre (§ 22.9) : la machine passe la place et la taille de chaque élément du bloc */
    const char *src4 = "L'écran de saisie montre :\n    en position libre :\n"
                       "        un nom (texte), à 96 de la gauche et 16 du haut, large de 240,\n"
                       "        un bouton « OK », à 96 de la gauche et 72 du haut, haut de 30,\n    le texte « fin ».\n"
                       "Quand on clique sur « OK » dans l'écran de saisie :\n    Fermer l'écran.\nOuvrir l'écran de saisie.\n";
    const char *ev4[] = { "clic OK" };
    ECRANS(src4, ev4, rep,
           "[ouvrir Saisie ; libre { ; zone Nom (texte) @96,16 240x0 ; bouton OK @96,72 0x30 ; } ; texte fin]\n"
           "[valeurs Nom=]\n[valeurs Nom=]\n[fermer]\n");
    /* une zone obligatoire vide (§ 22.6) : absente pour une condition ; dans un événement, un message pour l'utilisateur,
       l'écran reste ouvert */
    const char *src2 = "L'écran x montre :\n    un nom (texte),\n    le texte « Nom ? », visible si le nom de l'écran est absent,\n"
                       "    un bouton « OK »,\n    un bouton « Fermer ».\n"
                       "Quand on clique sur « OK » dans l'écran x :\n    Afficher le nom de l'écran.\n"
                       "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
    const char *ev2[] = { "clic OK", "change Nom=Ada", "clic OK", "clic Fermer" };
    ECRANS(src2, ev2, rep,
           "[ouvrir X ; zone Nom (texte) ; texte Nom ? ; bouton OK ; bouton Fermer]\n[valeurs Nom=]\n"
           "[erreur Remplis « Nom » : cette zone est obligatoire.]\n[valeurs Nom=]\n"
           "[valeurs Nom=Ada]\n[états Nom ? caché]\n[valeurs Nom=Ada]\n[états Nom ? caché]\nAda\n"
           "[valeurs Nom=Ada]\n[états Nom ? caché]\n[fermer]\n");
}

/* l'image (§ 22.8) : lue à l'ouverture, depuis le dossier du programme ; disparue depuis l'analyse, l'écran ne s'ouvre pas */
static void essai_image(void) {
    const char *rep[] = { "" };
    const char *src = "L'écran x montre :\n    l'image « exemples/pixel.png »,\n    un bouton « OK ».\n"
                      "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
    const char *ev[] = { "clic OK" };
    ECRANS(src, ev, rep, "[ouvrir X ; image exemples/pixel.png (PNG 69) ; bouton OK]\n[fermer]\n");
}

/* une case à cocher obligatoire jamais touchée vaut faux : c'est ce qu'elle montre (§ 22.6) */
static void essai_case_vide(void) {
    const char *rep[] = { "" };
    const char *src = "L'écran x montre :\n    un accord (vrai ou faux),\n    un bouton « OK ».\n"
                      "Quand on clique sur « OK » dans l'écran x :\n    Afficher l'accord de l'écran.\n    Fermer l'écran.\nOuvrir l'écran x.\n";
    const char *ev[] = { "clic OK" };
    ECRANS(src, ev, rep, "[ouvrir X ; zone Accord (vrai ou faux) ; bouton OK]\n[valeurs Accord=non]\n[valeurs Accord=non]\nfaux\n[fermer]\n");
}

static void essais_ecrans(void) {
    const char *compositeurs =
        "Un compositeur, conservé, a : un nom (texte), unique, une naissance (date), facultative, une photo (image), facultative.\n"
        "Pour remplir :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut « Liszt ».\n    Conserver c.\n"
        "    Le d vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n        La naissance vaut 31.03.1685.\n"
        "    Conserver d.\n"
        "Remplir.\n"
        "L'écran des compositeurs montre :\n    le texte « Nos compositeurs »,\n"
        "    la liste des compositeurs conservés, par nom,\n    un bouton « Nouveau »,\n    un bouton « Échouer »,\n"
        "    un bouton « Fermer ».\n"
        "Quand on choisit un compositeur dans l'écran des compositeurs :\n    Afficher « choisi » puis nom du compositeur.\n"
        "Quand on clique sur « Nouveau » dans l'écran des compositeurs :\n    Le c vaut un nouveau compositeur saisi.\n"
        "    Conserver c.\n"
        "Quand on clique sur « Échouer » dans l'écran des compositeurs :\n    Le e vaut un nouveau compositeur :\n"
        "        Le nom vaut « Fantôme ».\n    Conserver e.\n    Afficher 1 ÷ 0.\n"
        "Quand on clique sur « Fermer » dans l'écran des compositeurs :\n    Fermer l'écran.\n"
        "Ouvrir l'écran des compositeurs.\n"
        "Afficher le nombre de compositeurs conservés.\n";
    /* Ouvrir, choisir la première ligne (Bach : tri par nom), ajouter Chopin, un clic qui échoue, fermer.
     * Les colonnes : les champs simples, sans l'image ; un champ absent reste vide ; la liste suit l'ajout ;
     * l'événement raté n'a rien conservé (« Fantôme » n'apparaît pas), et l'écran est resté ouvert. */
    {
        const char *ev[] = { "choix 1", "clic Nouveau", "clic Échouer", "clic Fermer" };
        const char *rep[] = { "Chopin", "", "" };
        ECRANS(compositeurs, ev, rep,
               "[ouvrir Compositeurs ; texte Nos compositeurs ; liste compositeur (Nom, Naissance) ; bouton Nouveau ; "
               "bouton Échouer ; bouton Fermer]\n"
               "[lignes Bach|31.03.1685 / Liszt|]\n"
               "[lignes Bach|31.03.1685 / Liszt|]\n"
               "choisi Bach\n"
               "page Nom Naissance Photo[lignes Bach|31.03.1685 / Chopin| / Liszt|]\n"
               "[erreur Division par zéro.]\n"
               "[lignes Bach|31.03.1685 / Chopin| / Liszt|]\n"
               "[lignes Bach|31.03.1685 / Chopin| / Liszt|]\n"
               "[fermer]\n"
               "3");
    }
    /* La croix de la fenêtre ferme l'écran ; le programme continue */
    {
        const char *ev[] = { "fermer" };
        const char *rep[] = { "" };
        ECRANS(compositeurs, ev, rep,
               "[ouvrir Compositeurs ; texte Nos compositeurs ; liste compositeur (Nom, Naissance) ; bouton Nouveau ; "
               "bouton Échouer ; bouton Fermer]\n[lignes Bach|31.03.1685 / Liszt|]\n[fermer]\n2");
    }
    /* Interrompre pendant l'attente : ce qui a été validé reste, le reste est annulé */
    {
        const char *ev[] = { "clic Nouveau", "INTERROMPRE" };
        const char *rep[] = { "Chopin", "", "" };
        char *r = avec_ecrans(compositeurs, ev, 2, rep, 3);
        total++;
        if (!strstr(r, "Interrompu (Ctrl+C).")) signaler(__LINE__, compositeurs, "…Interrompu…", r);
        free(r);
    }
    /* L'apparence (§ 22.5) : la couleur et le logo passent à l'interface avant le premier écran ; sans logo, NULL */
    {
        const char *src = "Les écrans ont la couleur violette et le logo « exemples/pixel.png ».\n"
                          "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran d'accueil.\n";
        const char *ev[] = { "clic Fermer" };
        const char *rep[] = { "" };
        char *r = avec_ecrans(src, ev, 1, rep, 1);
        total++;
        if (strncmp(r, "[apparence 3 PNG ", 17) != 0 || !strstr(r, "]\n[ouvrir")) signaler(__LINE__, src, "[apparence 3 PNG …]\n[ouvrir …", r);
        free(r);
        const char *src2 = "Les écrans ont la couleur grise.\n"
                           "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                           "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                           "Ouvrir l'écran d'accueil.\n";
        r = avec_ecrans(src2, ev, 1, rep, 1);
        total++;
        if (strncmp(r, "[apparence 4 0]\n[ouvrir", 23) != 0) signaler(__LINE__, src2, "[apparence 4 0]\n[ouvrir …", r);
        free(r);
        /* 2.13 : le logo SVG, puis les jetons dérivés, le clair imposé par le fond, la taille de la police */
        const char *src3 = "Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police "
                           "« vendor/atkinson/AtkinsonHyperlegibleNext-Regular.ttf » et le logo « vendor/lucide/check.svg ».\n"
                           "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                           "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                           "Ouvrir l'écran d'accueil.\n";
        r = avec_ecrans(src3, ev, 1, rep, 1);
        total++;
        if (strncmp(r, "[apparence -1 SVG ", 18) != 0
            || !strstr(r, "[thème fond=#E8E2D6 surface=#F5F2ED surface-alt=#DDD6CB survol=#EFEBE2 separateur=#D1CBC0 "
                          "fond-desactive=#E0DACF danger-doux=#E4D3C8 accent=#46433B accent-survol=#3E3B34 "
                          "accent-enfonce=#35332D sur-accent=#FFFFFF accent-doux=#CEC9BD clair-imposé police ")
            || !strstr(r, "]\n[ouvrir"))
            signaler(__LINE__, src3, "[apparence -1 SVG …]\n[thème fond=#E8E2D6 … clair-imposé police …]\n[ouvrir …", r);
        free(r);
        /* 3.85 : « Les écrans sont sombres. », seule, avec une couleur nommée, avec une couleur libre, dans les deux ordres */
        const char *suite = "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                            "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                            "Ouvrir l'écran d'accueil.\n";
        static const struct { const char *tete, *attendu, *suivi; } SOMBRES[] = {
            { "Les écrans sont sombres.\n", "[apparence -1 0]\n[thème sombre-imposé police 0]\n[ouvrir", NULL },
            { "Les écrans ont la couleur violette.\nLes écrans sont sombres.\n", "[apparence 3 0]\n[thème sombre-imposé police 0]\n[ouvrir", NULL },
            { "Les écrans sont sombres.\nLes écrans ont la couleur violette.\n", "[apparence 3 0]\n[thème sombre-imposé police 0]\n[ouvrir", NULL },
            { "Les écrans ont la couleur « #46433B ».\nLes écrans sont sombres.\n", "[apparence -1 0]\n[thème accent=#46433B/", " sombre-imposé police 0]\n[ouvrir" },
            /* 3.88 : le jaune de Le Clap, refusé sur fond clair, se lit tel quel sur le fond sombre ; le texte des boutons est sombre */
            { "Les écrans ont la couleur « #E5B12E ».\nLes écrans sont sombres.\n", "[apparence -1 0]\n[thème accent=#E5B12E/#E5B12E ", " sur-accent=" },
            { "Les écrans sont sombres.\nLes écrans ont la couleur « #E5B12E ».\n", "[apparence -1 0]\n[thème accent=#E5B12E/#E5B12E ", "/#1B1613 accent-doux" },
        };
        for (size_t q = 0; q < sizeof SOMBRES / sizeof *SOMBRES; q++) {
            char *srcs = grym_formater("%s%s", SOMBRES[q].tete, suite);
            r = avec_ecrans(srcs, ev, 1, rep, 1);
            total++;
            if (strncmp(r, SOMBRES[q].attendu, strlen(SOMBRES[q].attendu)) != 0 || (SOMBRES[q].suivi && !strstr(r, SOMBRES[q].suivi)))
                signaler(__LINE__, srcs, SOMBRES[q].attendu, r);
            free(r);
            free(srcs);
        }
        /* 2.16 : la signature, après le thème */
        const char *src5 = "Les écrans ont la couleur « #46433B », le logo « vendor/lucide/check.svg » et la signature « exemples/pixel.png ».\n"
                           "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                           "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\nOuvrir l'écran d'accueil.\n";
        r = avec_ecrans(src5, ev, 1, rep, 1);
        total++;
        if (!strstr(r, "police 0]\n[signature PNG ") || !strstr(r, "]\n[ouvrir")) signaler(__LINE__, src5, "[thème …]\n[signature PNG …]\n[ouvrir …", r);
        free(r);
        /* sans fond : le mode sombre reçoit la couleur éclaircie */
        const char *src4 = "Les écrans ont la couleur « #46433B ».\nL'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                           "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\nOuvrir l'écran d'accueil.\n";
        r = avec_ecrans(src4, ev, 1, rep, 1);
        total++;
        if (!strstr(r, "[thème accent=#46433B/#878580 accent-survol=#3E3B34/#999793 accent-enfonce=#35332D/#ABAAA6 "
                       "sur-accent=#FFFFFF/#1B1613 accent-doux=#D9D3CB/#24201C police 0]"))
            signaler(__LINE__, src4, "[thème accent=#46433B/#878580 …]", r);
        free(r);
    }
    /* Le titre donné ; un nom en « d' » */
    {
        const char *src = "L'écran d'accueil montre :\n    le texte « Bonjour »,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran d'accueil.\n"
                          "L'écran de fin, « Au revoir », montre :\n    le texte « Adieu »,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran de fin :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran de fin.\n";
        const char *ev[] = { "clic Fermer", "clic OK" };
        const char *rep[] = { "" };
        ECRANS(src, ev, rep, "[ouvrir Accueil ; texte Bonjour ; bouton Fermer]\n[fermer]\n"
                             "[ouvrir Au revoir ; texte Adieu ; bouton OK]\n[fermer]\n");
    }
    /* A3-b : zones de saisie, « de l'écran », ligne choisie, changement, ouverture, fermeture */
    {
        const char *src =
            "Un compositeur, conservé, a : un nom (texte), unique, un pays (texte).\n"
            "Pour remplir un nom et un pays :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut nom.\n"
            "        Le pays vaut pays.\n    Conserver c.\n"
            "Remplir « Bach » et « Allemagne ».\nRemplir « Chopin » et « Pologne ».\nRemplir « Sweelinck » et « Pays-Bas ».\n"
            "Remplir « Schumann » et « Allemagne ».\n"
            "L'écran de recherche montre :\n    un pays (texte), « Suisse » au départ,\n    un âge (nombre), facultatif,\n"
            "    la liste des compositeurs conservés dont le pays est le pays de l'écran, par nom,\n"
            "    un bouton « Supprimer »,\n    un bouton « Fermer ».\n"
            "Quand on ouvre l'écran de recherche :\n    Le pays de l'écran devient « Allemagne ».\n"
            "Quand on change le pays dans l'écran de recherche :\n    Afficher « pays » puis le pays de l'écran.\n"
            "Quand on clique sur « Supprimer » dans l'écran de recherche :\n"
            "    Si le compositeur choisi de l'écran est présent, supprimer le compositeur choisi de l'écran.\n"
            "Quand on clique sur « Fermer » dans l'écran de recherche :\n    Fermer l'écran.\n"
            "Quand on ferme l'écran de recherche :\n    Afficher « fermé » puis l'âge de l'écran.\n"
            "Ouvrir l'écran de recherche.\nAfficher le nombre de compositeurs conservés.\n";
        const char *ev[] = { "clic Supprimer @2", "change Pays=Pologne", "change Âge=abc", "change Âge=12,5",
                             "clic Supprimer", "clic Fermer" };
        const char *rep[] = { "" };
        ECRANS(src, ev, rep,
               "[ouvrir Recherche ; zone Pays (texte) ; zone Âge (nombre, facultatif) ; liste compositeur (Nom, Pays) ; "
               "bouton Supprimer ; bouton Fermer]\n"
               "[lignes Bach|Allemagne / Schumann|Allemagne]\n"
               "[valeurs Pays=Allemagne Âge=]\n"
               "[lignes Bach|Allemagne]\n"
               "[valeurs Pays=Allemagne Âge=]\n"
               "[lignes Chopin|Pologne]\n"
               "[valeurs Pays=Pologne Âge=]\n"
               "pays Pologne\n"
               "[erreur « abc » n'est pas un nombre.]\n"
               "[lignes Chopin|Pologne]\n"
               "[valeurs Pays=Pologne Âge=]\n"
               "[lignes Chopin|Pologne]\n"
               "[valeurs Pays=Pologne Âge=12,5]\n"
               "[lignes Chopin|Pologne]\n"
               "[valeurs Pays=Pologne Âge=12,5]\n"
               "[lignes Chopin|Pologne]\n"
               "[valeurs Pays=Pologne Âge=12,5]\n"
               "fermé 12,5\n[fermer]\n"
               "3");
    }
    PROG("L'écran de recherche montre :\n    un pays (texte),\n    un bouton « OK ».\n"
         "Quand on clique sur « OK » dans l'écran de recherche :\n    Fermer l'écran.\n"
         "Quand on change la ville dans l'écran de recherche :\n    Afficher 1.\n",
         "~L'écran « de recherche » n'a pas de zone « ville »");
    PROG("L'écran de recherche montre :\n    un pays (texte),\n    un bouton « OK ».\n"
         "Quand on clique sur « OK » dans l'écran de recherche :\n    Fermer l'écran.\n"
         "Afficher le pays de l'écran.\n", "~« l'écran » ne se lit que dans un événement");
    PROG("L'écran de recherche montre :\n    une photo (image).\n", "");   /* une zone d'image est acceptée */
    /* les mots de passe (§ 16.1) : SHA-256 et PBKDF2-HMAC-SHA256, contre les valeurs de Python (hashlib) */
    {
        static const char *const textes[] = {"", "abc", "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq",
                                             "Le cœur a ses raisons que la raison ne connaît point, et ce texte dépasse soixante-quatre octets."};
        static const char *const attendus[] = {"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1", "4bad8c467ed1b8023657a316d1874d1021d65566463784da58465725351fba99"};
        for (int i = 0; i < 4; i++) {
            unsigned char o[32];
            char h[65];
            sha256((const unsigned char *)textes[i], strlen(textes[i]), o);
            for (int j = 0; j < 32; j++) snprintf(h + 2 * j, 3, "%02x", o[j]);
            if (strcmp(h, attendus[i]) != 0) { echecs++; printf("ÉCHEC sha256 %d : %s\n", i, h); }
            total++;
        }
        struct { const char *p, *s; unsigned long c; size_t n; const char *attendu; } k[] = {
            {"password", "salt", 1, 32, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b"}, {"password", "salt", 2, 32, "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43"},
            {"password", "salt", 4096, 32, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a"}, {"passwd", "salt", 1, 64, "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783"},
            {"élodie-2026", "sel-aléatoire", 1000, 40, "1a09b665eca2a23b0b145d763360630a21df65925980b3e6307eb3c162685c37303cd523109a1e46"},
            {"un mot de passe vraiment très long, plus long que les soixante-quatre octets du bloc de HMAC", "s", 3, 32,
             "417d07b8994f59f818365e26bb380b3e2b5c2c3df93961946012c79d126eed7c"}};
        for (int i = 0; i < 6; i++) {
            unsigned char o[64];
            char h[129];
            pbkdf2_sha256((const unsigned char *)k[i].p, strlen(k[i].p), (const unsigned char *)k[i].s, strlen(k[i].s), k[i].c, o, k[i].n);
            for (size_t j = 0; j < k[i].n; j++) snprintf(h + 2 * j, 3, "%02x", o[j]);
            if (strcmp(h, k[i].attendu) != 0) { echecs++; printf("ÉCHEC pbkdf2 %d : %s\n", i, h); }
            total++;
        }
        char *e1 = empreinte_creer("s3cret"), *e2 = empreinte_creer("s3cret");
        total += 4;
        if (!e1 || strncmp(e1, "pbkdf2-sha256$600000$", 21) != 0) { echecs++; printf("ÉCHEC empreinte : forme\n"); }
        if (!e1 || !e2 || strcmp(e1, e2) == 0) { echecs++; printf("ÉCHEC empreinte : le sel ne change pas\n"); }
        if (!empreinte_verifier("s3cret", e1) || empreinte_verifier("s3creT", e1)) { echecs++; printf("ÉCHEC empreinte : vérification\n"); }
        if (empreinte_verifier("s3cret", "pbkdf2-sha256$600000$zz$00")) { echecs++; printf("ÉCHEC empreinte : abîmée acceptée\n"); }
        free(e1);
        free(e2);
    }
    PROG("Un membre, conservé, a :\n    un nom (texte), unique,\n    un code (mot de passe).\n"
         "Le m vaut un nouveau membre :\n    Le nom vaut « Anne ».\n    Le code vaut « s3cret ».\nConserver m.\n"
         "Pour chaque membre conservé :\n    Si « s3cret » correspond au code du membre, afficher « bon ».\n"
         "    Si « autre » correspond au code du membre, afficher « mauvais ».\n"
         "Afficher « fin ».\n", "~bon\nfin");   /* le bon passe, le mauvais non */
    PROG("Un membre, conservé, a :\n    un code (mot de passe).\nLe m vaut un nouveau membre :\n    Le code vaut « s3cret ».\n"
         "Afficher le code de m.\n", "~« code » est un mot de passe : il ne se lit pas, il se vérifie");
    /* courriel, téléphone, adresse web (§ 16.1) : des textes rangés en base, cherchés comme tels ; leur forme vérifiée */
    PROG("Un contact, conservé, a :\n    un courriel (courriel), unique,\n    un portable (téléphone), facultatif,\n"
         "    un site (adresse web), facultatif.\n"
         "Le c vaut un nouveau contact :\n    Le courriel vaut « anne@tilleul.ch ».\n    Le portable vaut « +41 26 912 34 56 ».\n"
         "    Le site vaut « https://tilleul.ch ».\nConserver c.\n"
         "Pour chaque contact conservé dont le courriel contient « tilleul » :\n"
         "    Afficher le courriel du contact puis « / » puis le portable du contact.\n", "~anne@tilleul.ch / +41 26 912 34 56");
    PROG("Un contact, conservé, a :\n    un courriel (courriel).\nLe c vaut un nouveau contact :\n"
         "    Le courriel vaut « anne » suivi de « @ ».\nConserver c.\n", "~« anne@ » n'est pas un courriel (nom@domaine.ch).");
    PROG("Un contact, conservé, a :\n    un portable (téléphone).\nLe c vaut un nouveau contact :\n"
         "    Le portable vaut « 12 ».\nConserver c.\n", "~« 12 » n'est pas un numéro de téléphone");
    PROG("Un contact, conservé, a :\n    un site (adresse web).\nLe c vaut un nouveau contact :\n"
         "    Le site vaut « tilleul.ch ».\nConserver c.\n", "~« tilleul.ch » n'est pas une adresse web (https://exemple.ch).");
    /* La fiche montre les champs « plusieurs » (§ 16.13, § 22.3) : un bouton par élément, vers sa fiche ; vide : « aucun » */
    {
        const char *src3 =
            "Un genre, conservé, a : un nom (texte), unique.\n"
            "Une œuvre, conservée, a : un titre (texte), unique, des genres (genre), des solistes (genre).\n"
            "Pour classer un nom :\n    Le g vaut un nouveau genre :\n        Le nom vaut nom.\n    Conserver g.\n"
            "Classer « baroque ».\nClasser « sacré ».\n"
            "L'o vaut une nouvelle œuvre :\n    Le titre vaut « Messe ».\nConserver o.\n"
            "Les genres de o gagnent le genre conservé dont le nom est « baroque ».\n"
            "Les genres de o gagnent le genre conservé dont le nom est « sacré ».\n"
            "Ouvrir la fiche de o.\nAfficher « fin ».\n";
        const char *ev[] = { "clic sacré", "clic Fermer", "clic Fermer" };
        const char *rep[] = { "" };
        char *r = avec_ecrans(src3, ev, 3, rep, 1);
        const char *att = "[ouvrir Messe ; texte Titre : Messe ; texte Genres : ; côte à côte { ; bouton baroque ; bouton sacré ; } ; "
                          "texte Solistes : aucun ; bouton Modifier ; bouton Fermer]\n"
                          "[ouvrir sacré ; texte Nom : sacré ; bouton Modifier ; bouton Fermer]\n[fermer]\n[fermer]\nfin";
        total++;
        if (strcmp(r, att) != 0) signaler(__LINE__, src3, att, r);
        free(r);
    }
    /* A3-c : la fiche déduite (champs, lien vers la fiche du lien, Modifier) et les écrans empilés */
    {
        const char *src2 =
            "Un compositeur, conservé, a : un nom (texte), unique, une naissance (date), facultative.\n"
            "Une œuvre, conservée, a : un titre (texte), unique, un compositeur (compositeur).\n"
            "Pour remplir :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n"
            "        La naissance vaut 31.03.1685.\n    Conserver c.\n"
            "    Le o vaut une nouvelle œuvre :\n        Le titre vaut « Messe ».\n        Le compositeur vaut c.\n"
            "    Conserver o.\n"
            "Remplir.\n"
            "L'écran des détails montre :\n    le texte « Empilé. »,\n    un bouton « Retour ».\n"
            "Quand on clique sur « Retour » dans l'écran des détails :\n    Fermer l'écran.\n"
            "L'écran des œuvres montre :\n    la liste des œuvres conservées, par titre,\n    un bouton « Détails »,\n"
            "    un bouton « Fermer ».\n"
            "Quand on choisit une œuvre dans l'écran des œuvres :\n    Ouvrir la fiche de l'œuvre.\n"
            "Quand on clique sur « Détails » dans l'écran des œuvres :\n    Ouvrir l'écran des détails.\n"
            "    Afficher « revenu ».\n"
            "Quand on clique sur « Fermer » dans l'écran des œuvres :\n    Fermer l'écran.\n"
            "Ouvrir l'écran des œuvres.\nAfficher le titre de l'œuvre conservée dont le titre ≠ « x ».\n";
        /* la fiche de la Messe ; son lien vers la fiche de Bach, par-dessus ; Fermer ; Modifier (« Requiem ») ;
           Fermer ; l'écran des détails, empilé ; Retour ; Fermer */
        const char *ev[] = { "choix 1", "clic Compositeur : Bach", "clic Fermer", "clic Modifier", "clic Fermer",
                             "clic Détails", "clic Retour", "clic Fermer" };
        const char *rep[] = { "Requiem", "" };
        ECRANS(src2, ev, rep,
               "[ouvrir Œuvres ; liste œuvre (Titre, Compositeur) ; bouton Détails ; bouton Fermer]\n"
               "[lignes Messe|Bach]\n"
               "[ouvrir Messe ; texte Titre : Messe ; bouton Compositeur : Bach ; bouton Modifier ; bouton Fermer]\n"
               "[ouvrir Bach ; texte Nom : Bach ; texte Naissance : 31.03.1685 ; texte Œuvres ; liste œuvre (Titre) ; "
               "bouton Nouvelle œuvre ; bouton Modifier ; bouton Fermer]\n"
               "[lignes Messe]\n"
               "[fermer]\n"
               "page Titre=Messe Compositeur=Bach[fermer]\n"
               "[ouvrir Requiem ; texte Titre : Requiem ; bouton Compositeur : Bach ; bouton Modifier ; bouton Fermer]\n"
               "[fermer]\n"
               "[lignes Requiem|Bach]\n"
               "[ouvrir Détails ; texte Empilé. ; bouton Retour]\n"
               "[fermer]\n"
               "[lignes Requiem|Bach]\n"
               "revenu\n"
               "[lignes Requiem|Bach]\n"
               "[fermer]\n"
               "Requiem");
    }
    /* § 22.6 : un événement qui teste lui-même la présence d'une zone obligatoire s'en charge : elle n'est pas exigée
       d'emblée ; la lire vide sans test l'arrête toujours (« OK » sans ville) */
    {
        const char *src =
            "L'écran de saisie montre :\n    un nom (texte),\n    une ville (texte),\n    un bouton « OK ».\n"
            "Quand on change le nom dans l'écran de saisie :\n"
            "    Si le nom de l'écran est présent et la ville de l'écran est présente, afficher le nom de l'écran puis la ville de l'écran.\n"
            "    Afficher « nom changé ».\n"
            "Quand on clique sur « OK » dans l'écran de saisie :\n    Afficher la ville de l'écran.\n    Fermer l'écran.\n"
            "Ouvrir l'écran de saisie.\n";
        const char *ev[] = { "change Nom=Anne", "clic OK", "change Ville=Bulle", "change Nom=Bea", "clic OK" };
        const char *rep[] = { "" };
        ECRANS(src, ev, rep,
               "[ouvrir Saisie ; zone Nom (texte) ; zone Ville (texte) ; bouton OK]\n[valeurs Nom= Ville=]\n"
               "[valeurs Nom=Anne Ville=]\nnom changé\n"
               "[erreur Remplis « Ville » : cette zone est obligatoire.]\n[valeurs Nom=Anne Ville=]\n"
               "[valeurs Nom=Anne Ville=Bulle]\n[valeurs Nom=Bea Ville=Bulle]\nBea Bulle\nnom changé\n"
               "[valeurs Nom=Bea Ville=Bulle]\nBulle\n[fermer]\n");
    }
    /* § 22.3 : les tableaux d'une fiche, un par lien qui désigne l'objet ; tri par date, la plus récente en tête ;
       total des colonnes (nombre) ; une ligne vers sa fiche, et retour ; la ligne « Total » ne mène nulle part ;
       « Nouvelle séance », le client déjà rempli ; « hors des fiches » ; deux liens : deux tableaux nommés */
    {
        const char *src =
            "Un soin, conservé, a : un nom (texte), unique.\n"
            "Un client, conservé, a : un nom (texte), unique.\n"
            "Une séance, conservée, a : un client (client), un soin (soin), une date (date), un prix (nombre), "
            "un état (« payée » en vert ou « due » en rouge).\n"
            "Une note, conservée, hors des fiches, a : un client (client), un texte (texte).\n"
            "Un parrainage, conservé, a : un parrain (client), un filleul (client), une année (nombre entier).\n"
            "Pour remplir :\n"
            "    Le s vaut un nouveau soin :\n        Le nom vaut « EPI ».\n    Conserver s.\n"
            "    Le c vaut un nouveau client :\n        Le nom vaut « Anne ».\n    Conserver c.\n"
            "    La a vaut une nouvelle séance :\n        Le client vaut c.\n        Le soin vaut s.\n"
            "        La date vaut 01.09.2026.\n        Le prix vaut 130.\n        L'état vaut « payée ».\n    Conserver a.\n"
            "    La b vaut une nouvelle séance :\n        Le client vaut c.\n        Le soin vaut s.\n"
            "        La date vaut 15.09.2026.\n        Le prix vaut 70.\n        L'état vaut « due ».\n    Conserver b.\n"
            "    La n vaut une nouvelle note :\n        Le client vaut c.\n        Le texte vaut « confidentiel ».\n"
            "    Conserver n.\n"
            "Remplir.\n"
            "Le c vaut le client conservé dont le nom est « Anne ».\n"
            "Ouvrir la fiche de c.\n"
            "Afficher le nombre de séances conservées.\n";
        const char *ev[] = { "choix 1", "clic Fermer", "choix 3", "clic Nouvelle séance", "clic Fermer" };
        const char *rep[] = { "EPI", "20.09.2026", "70", "payée", "" };
        ECRANS(src, ev, rep,
               "[ouvrir Anne ; texte Nom : Anne ; texte Séances ; liste séance (Soin, Date, Prix, État) ; "
               "bouton Nouvelle séance ; texte Parrainages (parrain) ; liste parrainage (Filleul, Année) ; "
               "bouton Nouveau parrainage (parrain) ; texte Parrainages (filleul) ; liste parrainage (Parrain, Année) ; "
               "bouton Nouveau parrainage (filleul) ; bouton Modifier ; bouton Fermer]\n"
               "[lignes EPI|15.09.2026|70|\x1drdue / EPI|01.09.2026|130|\x1dvpayée / \x1cTotal||200|]\n"
               "[lignes]\n[lignes]\n"
               "[ouvrir une séance ; bouton Client : Anne ; bouton Soin : EPI ; texte Date : 15.09.2026 ; "
               "texte Prix : 70 ; texte État : due ; bouton Modifier ; bouton Fermer]\n"
               "[fermer]\n"
               "[lignes EPI|15.09.2026|70|\x1drdue / EPI|01.09.2026|130|\x1dvpayée / \x1cTotal||200|]\n"
               "[lignes]\n[lignes]\n"
               "page Soin Date Prix État (« payée » ou « due »)"
               "[lignes EPI|20.09.2026|70|\x1dvpayée / EPI|15.09.2026|70|\x1drdue / EPI|01.09.2026|130|\x1dvpayée / "
               "\x1cTotal||270|]\n"
               "[lignes]\n[lignes]\n"
               "[fermer]\n"
               "3");
    }
    PROG("Un soin a : un tarif de suivi.\nLe s vaut un nouveau soin :\n    Le tarif de suivi vaut 70.\n"
         "Afficher « suivi » suivi de « : » puis le tarif de suivi du s.\n", "suivi: 70");
    /* 2.15 : une tuile ; sa description et son image ne vont que sur une tuile ; l'image existe */
    PROG("L'écran x montre :\n    un bouton « B », avec la description « d ».\nOuvrir l'écran x.\n", "~Une description ou une image va sur une tuile");
    PROG("L'écran x montre :\n    un bouton « B », en tuile, avec l'image « absente.png ».\nOuvrir l'écran x.\n", "~Fichier « absente.png » introuvable");
    PROG("L'écran x montre :\n    un bouton « B », en tuile, en tuile.\nOuvrir l'écran x.\n", "~« en tuile » est déjà dit.");
    /* 2.18 : un groupe en couleur inversée ; l'accord */
    PROG("L'écran x montre :\n    le groupe « G », en couleur inversé :\n        le texte « t ».\nOuvrir l'écran x.\n", "~Accord : « inversée » (la couleur).");
    /* 2.17 : à côté du titre ; pas une tuile */
    PROG("L'écran x montre :\n    un bouton « B », en tuile, à côté du titre.\nOuvrir l'écran x.\n", "~Une tuile ne se met pas à côté du titre.");
    /* 2.14 : un bouton principal ; seul un bouton l'est */
    PROG("L'écran x montre :\n    le texte « t », principal.\nOuvrir l'écran x.\n", "~Seul un bouton est principal");
    PROG("L'écran x montre :\n    un bouton « B », principale.\nOuvrir l'écran x.\n", "~Accord : « principal » (le bouton).");
    /* 2.72 : un bouton destructif, jamais principal */
    PROG("L'écran x montre :\n    un bouton « B », destructive.\nOuvrir l'écran x.\n", "~Accord : « destructif » (le bouton).");
    PROG("L'écran x montre :\n    un bouton « B », principal, destructif.\nOuvrir l'écran x.\n", "~Un bouton principal n'est pas destructif");
    PROG("L'écran x montre :\n    un bouton « B », destructif, destructif.\nOuvrir l'écran x.\n", "~« destructif » est déjà dit.");
    PROG("Un point, hors des fiches, a : un x.\n",
         "ERREUR 1:11 Seule une entité se tient hors des fiches : « Une note, conservée, hors des fiches, a : ».");
    PROG("Une personne, conservée, a : un nom (texte).\nUne cliente, conservée, hors des fiches, est une personne.\n"
         "Une cliente a : un code (texte).\n", "");
    PROG("Un point a : un x.\nLe p vaut un nouveau point.\nOuvrir la fiche de p.\n",
         "ERREUR 0:0 Ce programme ouvre des écrans ou des documents : lance-le dans une fenêtre, avec grym-atelier.");
    /* A3-d : colonnes choisies (le champ d'un lien compris), blocs de disposition, titre donné */
    {
        const char *src =
            "Un compositeur, conservé, a : un nom (texte), unique, une date de naissance (date), facultative.\n"
            "Une œuvre, conservée, a : un titre (texte), unique, un compositeur (compositeur), une année (nombre entier), facultative.\n"
            "Pour remplir :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n"
            "        La date de naissance vaut 31.03.1685.\n    Conserver c.\n"
            "    Le o vaut une nouvelle œuvre :\n        Le titre vaut « Messe ».\n        Le compositeur vaut c.\n"
            "        L'année vaut 1749.\n    Conserver o.\n"
            "Remplir.\n"
            "L'écran des œuvres, « Catalogue », montre :\n    côte à côte :\n"
            "        la liste des compositeurs conservés, par nom,\n        l'un sous l'autre :\n"
            "            la liste des œuvres conservées, par titre, avec le titre, la date de naissance du compositeur et l'année,\n"
            "            le texte « Double-clic : la fiche »,\n    un bouton « Fermer ».\n"
            "Quand on choisit une œuvre dans l'écran des œuvres :\n    Afficher titre de l'œuvre.\n"
            "Quand on clique sur « Fermer » dans l'écran des œuvres :\n    Fermer l'écran.\n"
            "Ouvrir l'écran des œuvres.\n";
        const char *ev[] = { "choix 9", "clic Fermer" };   /* une ligne qui n'existe pas : rien, l'écran reste ouvert */
        const char *rep[] = { "" };
        ECRANS(src, ev, rep,
               "[ouvrir Catalogue ; côte à côte { ; liste compositeur (Nom, Date de naissance) ; l'un sous l'autre { ; "
               "liste œuvre (Titre, Date de naissance du compositeur, Année) ; texte Double-clic : la fiche ; } ; } ; "
               "bouton Fermer]\n"
               "[lignes Bach|31.03.1685]\n[lignes Messe|31.03.1685|1749]\n"
               "[lignes Bach|31.03.1685]\n[lignes Messe|31.03.1685|1749]\n"
               "[lignes Bach|31.03.1685]\n[lignes Messe|31.03.1685|1749]\n[fermer]\n");
    }
    PROG("Une œuvre, conservée, a : un titre (texte), unique.\n"
         "L'écran des œuvres montre :\n    la liste des œuvres conservées, avec le prix,\n    un bouton « OK ».\n",
         "~Colonne « le prix » : un champ de « œuvre »");
    /* Les erreurs d'analyse */
    PROG("L'écran d'accueil montre :\n    un bouton « OK ».\nAfficher 1.\n",
         "ERREUR 2:5 Le bouton « OK » de l'écran « d'accueil » n'a pas de « Quand on clique sur « OK » dans l'écran d'accueil : ».");
    PROG("L'écran d'accueil montre :\n    un bouton « OK ».\n"
         "Quand on clique sur « Ok » dans l'écran d'accueil :\n    Afficher 1.\n",
         "ERREUR 3:21 L'écran « d'accueil » n'a pas de bouton « Ok » : « OK ».");
    PROG("Ouvrir l'écran d'accueil.\n", "~Écran « d'accueil » inconnu");
    PROG("Fermer l'écran.\n", "ERREUR 1:1 « Fermer l'écran. » ne s'emploie que dans un événement « Quand on … ».");
    PROG("L'écran d'accueil montre :\n    le texte « a »,\n    une image.\n", "~Type attendu entre parenthèses");
    PROG("L'écran d'accueil montre :\n    le texte « a »,\n    la photo.\n", "~Élément d'écran attendu");
    PROG("L'écran d'accueil montre :\n    un bouton « OK »,\n    un bouton « OK ».\n", "~Le bouton « OK » existe déjà");
    PROG("L'écran d'accueil montre :\n    le texte « a ».\nL'écran d'accueil montre :\n    le texte « b ».\n", "~existe déjà");
    PROG("L'écran d'accueil montre :\n    le texte « a ».\nEssayer :\n    Ouvrir l'écran d'accueil.\n"
         "En cas d'échec :\n    Afficher 1.\n", "~ne s'ouvre pas dans « Essayer »");
    PROG("Pour ouvrir un x :\n    Afficher x.\n", "~« ouvrir » commence une construction du langage");
    /* en console : refusé avant toute exécution, rien n'est affiché */
    PROG("Afficher 1.\nL'écran d'accueil montre :\n    le texte « a ».\nOuvrir l'écran d'accueil.\n",
         "ERREUR 0:0 Ce programme ouvre des écrans ou des documents : lance-le dans une fenêtre, avec grym-atelier.");
}

/* Un datagramme de WSJT-X (2.88), écrit comme son QDataStream : Status (fréquence, mode) ou Decode. */
typedef struct { unsigned char d[512]; size_t n; } Datagramme;
static void dg_entier(Datagramme *g, unsigned long long v, int octets) {
    for (int k = octets - 1; k >= 0; k--) g->d[g->n++] = (unsigned char)(v >> (8 * k));
}
static void dg_texte(Datagramme *g, const char *t) {
    dg_entier(g, strlen(t), 4);
    memcpy(g->d + g->n, t, strlen(t));
    g->n += strlen(t);
}
static Datagramme dg_status(unsigned long long hz, const char *mode) {
    Datagramme g = {{0}, 0};
    dg_entier(&g, 0xadbccbdaULL, 4); dg_entier(&g, 2, 4); dg_entier(&g, 1, 4); dg_texte(&g, "WSJT-X");
    dg_entier(&g, hz, 8); dg_texte(&g, mode);
    return g;
}
static Datagramme dg_decode(int nouveau, unsigned ms, int snr, double dt, unsigned df, const char *mode, const char *msg) {
    Datagramme g = {{0}, 0};
    dg_entier(&g, 0xadbccbdaULL, 4); dg_entier(&g, 2, 4); dg_entier(&g, 2, 4); dg_texte(&g, "WSJT-X");
    dg_entier(&g, (unsigned)nouveau, 1); dg_entier(&g, ms, 4); dg_entier(&g, (unsigned)snr, 4);
    unsigned long long b;
    memcpy(&b, &dt, 8);
    dg_entier(&g, b, 8); dg_entier(&g, df, 4); dg_texte(&g, mode); dg_texte(&g, msg); dg_entier(&g, 0, 1); dg_entier(&g, 0, 1);
    return g;
}


/* ---------------------------------------------------------------- */
/* grym textes : la liste est exactement ce que la machine cherche (3.133)  */
/* ---------------------------------------------------------------- */

/* Les clés vues par la machine : chaque texte traduit en « § clé » ; on note, dans l'écran ouvert comme dans la sortie, les
 * textes qui commencent par « § ». */
static Chaine vues;

static void vue_noter(const char *t) {
    if (!t || strncmp(t, "§ ", 3) != 0) return;
    chaine_ajouter(&vues, t + 3);
    chaine_ajouter(&vues, "\n");
}

/* Un texte de fiche (3.138) : « § Genre : § femme » est un libellé, puis une valeur ; « § Patients : » un libellé seul. */
static void vue_noter_fiche(const char *t) {
    if (!t) return;
    const char *d = strstr(t, " : ");
    const size_t l = strlen(t);
    if (!d && l >= 2 && strcmp(t + l - 2, " :") == 0) d = t + l - 2;
    if (!d) { vue_noter(t); return; }
    char *gauche = grym_formater("%.*s", (int)(d - t), t);
    vue_noter(gauche);
    free(gauche);
    if (d[2]) vue_noter_fiche(d + 3);
}

static size_t vue_colonnes[64];   /* le nombre de colonnes de chaque élément de l'écran ouvert */

static void vue_ecran_ouvrir(void *contexte, Chaine *sortie, const char *titre, const ElementEcran *el, size_t n) {
    (void)contexte; (void)sortie;
    vue_noter(titre);
    for (size_t k = 0; k < n; k++) {
        if (k < 64) vue_colonnes[k] = el[k].nb_colonnes;
        if (el[k].sorte == ELEMENT_BOUTON || el[k].sorte == ELEMENT_TEXTE || el[k].sorte == ELEMENT_GROUPE
            || el[k].sorte == ELEMENT_ONGLET || el[k].sorte == ELEMENT_MENU || el[k].sorte == ELEMENT_ZONE) vue_noter_fiche(el[k].texte);
        for (size_t c = 0; c < el[k].nb_colonnes; c++) vue_noter(el[k].colonnes[c]);   /* 3.138 : les titres des colonnes */
        for (size_t c = 0; c < el[k].nb_choix; c++) vue_noter(el[k].choix[c]);         /* 3.138 : un menu de valeurs permises */
        vue_noter(el[k].indication);
        vue_noter(el[k].unite);
        vue_noter(el[k].confirmation);
        vue_noter(el[k].confirmation_mot);
    }
}

static void vue_ecran_rien(void *contexte, Chaine *sortie) { (void)contexte; (void)sortie; }
static void vue_ecran_lignes(void *contexte, size_t element, const char *const *cellules, size_t nb) {
    (void)contexte; (void)element; (void)cellules; (void)nb;
    /* 3.138 : une valeur permise dans une cellule */
    for (size_t k = 0; element < 64 && k < nb * vue_colonnes[element]; k++) vue_noter(cellules[k]);
}
/* « Afficher la fiche de p » (3.138) : le titre « § Patient Ana » (le nom de l'entité, puis la clé d'un mot), les libellés
 * et les valeurs */
static void vue_fiche(void *contexte, Chaine *sortie, const char *titre, const LigneFiche *lignes, size_t n) {
    (void)contexte; (void)sortie;
    char *t = grym_dupliquer(titre);
    char *espace = strrchr(t, ' ');
    if (espace) *espace = '\0';
    vue_noter(t);
    free(t);
    for (size_t k = 0; k < n; k++) {
        vue_noter(lignes[k].libelle);
        vue_noter(lignes[k].texte);
    }
}
static void vue_ecran_valeurs(void *contexte, const char *const *v, size_t n) { (void)contexte; (void)v; (void)n; }
static void vue_ecran_erreur(void *contexte, Chaine *sortie, const char *message) { (void)contexte; (void)sortie; (void)message; }

/* le texte calculé d'un écran : « § Total : » collé à la valeur 5, que la machine ne traduit pas */
static void vue_ecran_texte(void *contexte, size_t element, const char *texte) {
    (void)contexte; (void)element;
    char *t = grym_dupliquer(texte);
    const size_t l = strlen(t);
    if (l && t[l - 1] == '5') t[l - 1] = '\0';
    vue_noter(t);
    free(t);
}

static Issue vue_ecran_attendre(void *contexte, Chaine *sortie, Evenement *e) {
    (void)contexte; (void)sortie;
    e->sorte = EVENEMENT_FERMETURE;
    return ISSUE_REPONDU;
}

static int comparer_cles(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }

/* Les lignes d'un texte, triées, sans doublon, une par ligne. */
static char *lignes_triees(const char *t) {
    size_t n = 0;
    char *copie = grym_dupliquer(t);
    char **l = malloc((strlen(t) + 1) * sizeof *l);
    for (char *p = copie; *p;) {
        char *f = strchr(p, '\n');
        if (f) *f = '\0';
        l[n++] = p;
        p = f ? f + 1 : p + strlen(p);
    }
    qsort(l, n, sizeof *l, comparer_cles);
    Chaine c = {0};
    for (size_t k = 0; k < n; k++)
        if (k == 0 || strcmp(l[k], l[k - 1]) != 0) { chaine_ajouter(&c, l[k]); chaine_ajouter(&c, "\n"); }
    free(l);
    free(copie);
    return c.d ? chaine_rendre(&c) : grym_dupliquer("");
}

/* Le programme, deux fois : la première pour que textes_extraire dise ses clés ; la seconde avec « En allemand, « clé » se dit
 * « § clé » » pour chacune, et l'application en allemand : tout ce que la machine traduit commence alors par « § ». Les deux
 * ensembles de clés doivent être les mêmes : textes_extraire ne sait pas plus, ne sait pas moins que la machine. */
static void essai_textes_visibles(void) {
    static const char *const corps =
        "Un patient, conservé, a : un nom (texte), unique, un numéro RCC (texte), facultatif, un genre (« femme » ou « homme »).\n"
        "Une séance, conservée, a : un motif (texte), unique, un patient (patient).\n"
        "Afficher « Bonjour ».\nAfficher « Bon » suivi de « soir ».\nLe t vaut « Valeur ».\nAfficher t.\n"
        "Afficher la traduction de « Salut ».\n"   /* 3.163 : un gabarit, sans trou (la sortie « § Salut » dit sa clé) */
        "Signaler « Attention ».\nEssayer :\n    Refuser « Non ».\nEn cas d'échec :\n    Afficher le motif de l'échec.\n"
        "L'écran des factures montre :\n    un bouton « Fermer ».\n"
        "Quand on clique sur « Fermer » dans l'écran des factures :\n    Fermer l'écran.\n"
        "L'écran x, « Saisie », montre :\n    un nom (texte), facultatif, avec l'indication « 4 chiffres »,\n"
        "    un montant (nombre), facultatif, avec l'unité « francs »,\n    le texte « Information »,\n"
        "    le texte « Total : » suivi de 5,\n"
        "    un bouton « Effacer », à confirmer par « Tout effacer ? » en tapant « effacer »,\n"
        "    le groupe « Adresse » :\n        un lieu (texte), facultatif,\n"
        "    les onglets :\n        l'onglet « Notes » :\n            un mémo (texte), facultatif,\n"
        "    le menu « Membres » :\n        un bouton « Lire »,\n    un bouton « Quitter ».\n"
        "Quand on clique sur « Quitter » dans l'écran x :\n    Fermer l'écran.\n"
        "Quand on clique sur « Lire » dans l'écran x :\n    Fermer l'écran.\n"
        "Quand on clique sur « Effacer » dans l'écran x :\n    Fermer l'écran.\n"
        "L'écran des patients, « Liste », montre :\n    la liste des patients conservés, par nom,\n    un bouton « Fin ».\n"
        "Quand on clique sur « Fin » dans l'écran des patients :\n    Fermer l'écran.\n"
        "Le p vaut un nouveau patient :\n    Le nom vaut « Ana ».\n    Le genre vaut « femme ».\nConserver p.\n"
        "Le q vaut un nouveau patient :\n    Le nom vaut « Bob ».\n    Le genre vaut « homme ».\nConserver q.\n"
        "Le s vaut une nouvelle séance :\n    Le patient vaut p.\n    Le motif vaut « Massage ».\nConserver s.\n"
        "Ouvrir l'écran des factures.\nOuvrir l'écran x.\nOuvrir l'écran des patients.\nOuvrir la fiche de p.\n"
        "Ouvrir la fiche de s.\nAfficher la fiche de p.\nAfficher la fiche de s.\n";
    const char *entete = "L'application parle français et allemand.\nPasser l'application en allemand.\n";
    char *src1 = grym_formater("%s%s", entete, corps);
    /* les candidats : TOUS les textes entre guillemets du programme (visibles ou non : « Bon », « soir », « Valeur », le texte
       d'un « Quand on clique »), et le titre déduit « Factures » ; la machine en traduit certains, textes_extraire doit
       désigner exactement ceux-là */
    Chaine candidats = {0};
    chaine_ajouter(&candidats, "Factures\n");
    /* 3.138 : les libellés déduits (zones, champs), les noms d'entité (titre d'une fiche affichée), les phrases de la fiche ;
       les valeurs permises sont entre guillemets */
    chaine_ajouter(&candidats, "Nom\nMontant\nLieu\nMémo\nNuméro RCC\nGenre\nPatient\nMotif\nSéance\nSéances\n"
                               "Nouvelle séance\nPatients\nNouveau patient\n");
    for (const char *q = corps; (q = strstr(q, "«")) != NULL;) {
        q += strlen("«");
        while (*q == ' ') q++;
        const char *f = strstr(q, "»");
        if (!f) break;
        size_t l = (size_t)(f - q);
        while (l && q[l - 1] == ' ') l--;
        char *c = grym_formater("%.*s\n", (int)l, q);
        chaine_ajouter(&candidats, c);
        free(c);
        q = f + strlen("»");
    }
    char *uniques = lignes_triees(candidats.d);
    free(candidats.d);
    Chaine traductions = {0};
    chaine_ajouter(&traductions, entete);
    for (const char *q = uniques; *q;) {
        const char *f = strchr(q, '\n');
        char *l = grym_formater("En allemand, « %.*s » se dit « § %.*s ».\n", (int)(f - q), q, (int)(f - q), q);
        chaine_ajouter(&traductions, l);
        free(l);
        q = f + 1;
    }
    free(uniques);
    char *src2 = grym_formater("%s%s", traductions.d, corps);
    memset(&vues, 0, sizeof vues);
    Interface i;
    memset(&i, 0, sizeof i);
    i.disponible = page_disponible;
    i.formulaire = page_formulaire;
    i.effacer = page_effacer;
    i.ecran_ouvrir = vue_ecran_ouvrir;
    i.ecran_attendre = vue_ecran_attendre;
    i.ecran_fermer = vue_ecran_rien;
    i.ecran_texte = vue_ecran_texte;
    i.ecran_lignes = vue_ecran_lignes;
    i.ecran_valeurs = vue_ecran_valeurs;
    i.ecran_erreur = vue_ecran_erreur;
    i.afficher_fiche = vue_fiche;
    Portee *p2 = portee_creer();
    Machine *m = machine_creer();
    machine_interface(m, &i);
    char *sortie = executer_source(p2, m, src2, 0);
    machine_detruire(m);
    portee_detruire(p2);
    for (char *q = sortie; *q;) {   /* la sortie, ligne à ligne : « § clé » */
        char *f = strchr(q, '\n');
        if (f) *f = '\0';
        vue_noter(q);
        q = f ? f + 1 : q + strlen(q);
    }
    /* ce que textes_extraire dit du même programme */
    Portee *po = portee_creer();
    Programme p;
    Diagnostic d;
    total++;
    if (!analyser(src1, strlen(src1), po, 0, &p, &d)) {
        char *r = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        signaler(__LINE__, src1, "analyse", r);
        free(r);
        diagnostic_liberer(&d);
        portee_detruire(po);
        free(src1); free(src2); free(traductions.d); free(sortie); free(vues.d);
        return;
    }
    TexteVisible *t;
    size_t nt;
    textes_extraire(&p, "essai.grym", &t, &nt);
    programme_liberer(&p);
    portee_detruire(po);
    Chaine cles = {0};
    for (size_t k = 0; k < nt; k++) {
        chaine_ajouter(&cles, t[k].francais);
        chaine_ajouter(&cles, "\n");
    }
    textes_liberer(t, nt);
    char *attendu = lignes_triees(cles.d ? cles.d : ""), *vu = lignes_triees(vues.d ? vues.d : "");
    if (strcmp(attendu, vu) != 0) {
        char *msg = grym_formater("clés listées :\n%s\nclés vues par la machine :\n%s", attendu, vu);
        signaler(__LINE__, src1, "textes_extraire = ce que la machine traduit", msg);
        free(msg);
    }
    total++;
    if (strstr(attendu, "Quitter") == NULL || strstr(attendu, "Information") == NULL || strstr(attendu, "Factures") == NULL
        || strstr(attendu, "Bon\n") != NULL || strstr(attendu, "Valeur") != NULL || strstr(attendu, "Total :") == NULL
        || strstr(attendu, "Numéro RCC\n") == NULL || strstr(attendu, "Mémo\n") == NULL || strstr(attendu, "Nouvelle séance\n") == NULL
        || strstr(attendu, "Séances\n") == NULL || strstr(attendu, "homme\n") == NULL || strstr(attendu, "Séance\n") == NULL
        || strstr(attendu, "Patients\n") != NULL || strstr(attendu, "Ana\n") != NULL || strstr(attendu, "Salut\n") == NULL)
        signaler(__LINE__, src1, "les clés attendues", attendu);
    free(attendu);
    free(vu);
    free(sortie);
    free(src1);
    free(src2);
    free(traductions.d);
    free(cles.d);
    free(vues.d);
}

/* 3.138 (revue de l'étape 3, M4) : une coupe ou un aperçu se lie à sa zone par le libellé français, jamais par sa
 * traduction : deux zones traduites par le même mot gardent chacune son lien. */
static long lien_tete[2];   /* la tête du bouton qui choisit des fichiers, puis celle de l'aperçu ; −2 : non vus */
static void lien_ecran_ouvrir(void *contexte, Chaine *sortie, const char *titre, const ElementEcran *el, size_t n) {
    (void)contexte; (void)sortie; (void)titre;
    for (size_t k = 0; k < n; k++) {
        if (el[k].sorte == ELEMENT_BOUTON && el[k].choisit) lien_tete[0] = el[k].tete;
        if (el[k].apercu) lien_tete[1] = el[k].tete;
    }
}

static void essai_liens_de_zones_en_francais(void) {
    static const char *const entetes[2] = {
        "",   /* le français : la référence */
        "L'application parle français et allemand.\nEn allemand, « Tas » se dit « Ablage ».\n"
        "En allemand, « Dépôt » se dit « Ablage ».\nEn allemand, « Repère » se dit « Kopf ».\n"
        "En allemand, « Tête » se dit « Kopf ».\nPasser l'application en allemand.\n",
    };
    const char *corps =
        "Un plan, conservé, a :\n    un nom (texte),\n    une piste (nombre entier),\n    un début (nombre entier),\n"
        "    une durée (nombre entier),\n    un chemin (texte),\n    une entrée (nombre entier).\n"
        "L'écran x montre :\n    un dépôt (texte), facultatif, sur plusieurs lignes,\n"
        "    un tas (texte), facultatif, sur plusieurs lignes,\n"
        "    un bouton « Importer », qui choisit des fichiers pour le dépôt,\n"
        "    la liste des plans conservés, avec la piste, le début, la durée et le nom, en ligne de temps,\n"
        "    l'aperçu de la ligne de temps, avec le chemin et l'entrée, à la tête,\n"
        "    une tête (nombre entier),\n    un repère (nombre entier),\n    un bouton « Fermer ».\n"
        "Quand on clique sur « Importer » dans l'écran x :\n    Afficher le dépôt de l'écran.\n"
        "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\n"
        "Ouvrir l'écran x.\n";
    for (int l = 0; l < 2; l++) {
        Interface i;
        memset(&i, 0, sizeof i);
        i.disponible = page_disponible;
        i.formulaire = page_formulaire;
        i.effacer = page_effacer;
        i.ecran_ouvrir = lien_ecran_ouvrir;
        i.ecran_attendre = vue_ecran_attendre;
        i.ecran_fermer = vue_ecran_rien;
        i.ecran_lignes = vue_ecran_lignes;
        i.ecran_valeurs = vue_ecran_valeurs;
        i.ecran_erreur = vue_ecran_erreur;
        lien_tete[0] = lien_tete[1] = -2;
        char *src = grym_formater("%s%s", entetes[l], corps);
        Portee *po = portee_creer();
        Machine *m = machine_creer();
        machine_interface(m, &i);
        char *sortie = executer_source(po, m, src, 0);
        machine_detruire(m);
        portee_detruire(po);
        char *vu = grym_formater("%s|%ld|%ld", sortie, lien_tete[0], lien_tete[1]);
        total++;
        if (strcmp(vu, "|0|5") != 0) signaler(__LINE__, src, "|0|5 (le dépôt, élément 0 ; la tête, élément 5)", vu);
        free(vu);
        free(sortie);
        free(src);
    }
}

/* Le titre d'un document (3.138) : la page donnée à l'interface ; on n'en garde que le <title>. */
static char *page_document;
static unsigned char *capter_document(void *contexte, const char *html, size_t *taille, char **erreur) {
    (void)contexte; (void)erreur;
    const char *t = strstr(html, "<title>"), *f = t ? strstr(t, "</title>") : NULL;
    free(page_document);
    page_document = t && f ? grym_formater("%.*s", (int)(f - t - 7), t + 7) : grym_dupliquer("?");
    *taille = 1;
    unsigned char *pdf = malloc(1);
    pdf[0] = '%';
    return pdf;
}
static char *titre_de_document(const char *src) {
    const char *ev[] = { "" };
    const char *rep[] = { "" };
    rendre_pdf_essai = capter_document;
    char *r = avec_ecrans(src, ev, 0, rep, 0);
    rendre_pdf_essai = NULL;
    char *tout = grym_formater("%s|%s", page_document ? page_document : "", r);
    free(page_document);
    page_document = NULL;
    free(r);
    return tout;
}

/* Conception 7, étape 3 (grammaire 3.138, vm 2.78) : les libellés que GrymoiR déduit des noms et les mots qu'il écrit
 * lui-même, dans la langue de session ; sans « L'application parle … », rien ne change d'un octet. */
#define CABINET_CORPS \
    "Un patient, conservé, a : un nom (texte), unique, un numéro RCC (texte).\n" \
    "Une séance, conservée, a : un patient (patient), un motif (texte), un prix (nombre).\n" \
    "Un cabinet, conservé, a : un nom (texte), unique, des patients (patient).\n" \
    "Le p vaut un nouveau patient :\n    Le nom vaut « Ana ».\n    Le numéro RCC vaut « Z123 ».\nConserver p.\n" \
    "Le s vaut une nouvelle séance :\n    Le patient vaut p.\n    Le motif vaut « Massage ».\n    Le prix vaut 120.\nConserver s.\n" \
    "Le c vaut un nouveau cabinet :\n    Le nom vaut « Bulle ».\nConserver c.\n" \
    "L'écran des patients montre :\n    la liste des patients conservés, par nom,\n    un bouton « Nouveau patient »,\n" \
    "    un bouton « Supprimer »,\n    un bouton « Fermer ».\n" \
    "L'écran de recherche montre :\n    un numéro RCC (texte), facultatif,\n    un bouton « Fermer ».\n" \
    "Quand on choisit un patient dans l'écran des patients :\n    Ouvrir la fiche du patient.\n" \
    "Quand on clique sur « Supprimer » dans l'écran des patients :\n    Afficher « supprimer ».\n" \
    "Quand on clique sur « Nouveau patient » dans l'écran des patients :\n    Afficher « nouveau ».\n" \
    "Quand on clique sur « Fermer » dans l'écran des patients :\n    Fermer l'écran.\n" \
    "Quand on clique sur « Fermer » dans l'écran de recherche :\n    Fermer l'écran.\n" \
    "Ouvrir l'écran des patients.\nOuvrir la fiche de c.\nOuvrir l'écran de recherche.\nAfficher la fiche de p.\n"
#define CABINET_ALLEMAND \
    "L'application parle français et allemand.\n" \
    "En allemand, « Nom » se dit « Name ».\nEn allemand, « Numéro RCC » se dit « ZSR-Nummer ».\n" \
    "En allemand, « Patients » se dit « Patienten ».\nEn allemand, « Nouveau patient » se dit « Neuer Patient ».\n" \
    "En allemand, « Séances » se dit « Sitzungen ».\nEn allemand, « Nouvelle séance » se dit « Neue Sitzung ».\n" \
    "En allemand, « Patient » se dit « Patient (de) ».\n"

/* relevée avant le codage de l'étape 3, écrite en dur */
#define CABINET_FRANCAIS_ATTENDU \
    "[ouvrir Patients ; liste patient (Nom, Numéro RCC) ; bouton Nouveau patient ; bouton Supprimer ; bouton Fermer]\n" \
    "[lignes Ana|Z123]\n[lignes Ana|Z123]\nsupprimer\n" \
    "[ouvrir Ana ; texte Nom : Ana ; texte Numéro RCC : Z123 ; texte Séances ; liste séance (Motif, Prix) ; " \
    "bouton Nouvelle séance ; bouton Modifier ; bouton Fermer]\n" \
    "[lignes Massage|120 / \x1cTotal|120]\n[fermer]\n[lignes Ana|Z123]\n[lignes Ana|Z123]\n[fermer]\n" \
    "[ouvrir Bulle ; texte Nom : Bulle ; texte Patients : aucun ; bouton Modifier ; bouton Fermer]\n[fermer]\n" \
    "[ouvrir Recherche ; zone Numéro RCC (texte, facultatif) ; bouton Fermer]\n" \
    "[valeurs Numéro RCC=]\n[valeurs Numéro RCC=]\n[fermer]\n" \
    "Patient Ana\n  Nom         Ana\n  Numéro RCC  Z123"

static void essais_libelles_deduits(void) {
    {   /* sans déclaration : la sortie relevée avant le codage de l'étape 3 */
        const char *ev[] = { "clic Supprimer", "choix 1", "clic Fermer", "clic Fermer", "clic Fermer", "clic Fermer" };
        const char *rep[] = { "" };
        ECRANS(CABINET_CORPS, ev, rep, CABINET_FRANCAIS_ATTENDU);
        /* une application qui parle allemand, la session restée en français : la même sortie */
        ECRANS(CABINET_ALLEMAND CABINET_CORPS, ev, rep, CABINET_FRANCAIS_ATTENDU);
    }
    {   /* en allemand : colonnes, zone, fiche, pluriel, « Nouvelle … », « Total », « … : aucun », boutons livrés */
        const char *ev[] = { "clic Löschen", "choix 1", "clic Schliessen", "clic Schliessen", "clic Schliessen", "clic Schliessen" };
        const char *rep[] = { "" };
        ECRANS(CABINET_ALLEMAND "Passer l'application en allemand.\n" CABINET_CORPS, ev, rep,
               "[ouvrir Patienten ; liste patient (Name, ZSR-Nummer) ; bouton Neuer Patient ; bouton Löschen ; bouton Schliessen]\n"
               "[lignes Ana|Z123]\n[lignes Ana|Z123]\nsupprimer\n"
               "[ouvrir Ana ; texte Name : Ana ; texte ZSR-Nummer : Z123 ; texte Sitzungen ; liste séance (Motif, Prix) ; "
               "bouton Neue Sitzung ; bouton Bearbeiten ; bouton Schliessen]\n"
               "[lignes Massage|120 / \x1cSumme|120]\n[fermer]\n[lignes Ana|Z123]\n[lignes Ana|Z123]\n[fermer]\n"
               "[ouvrir Bulle ; texte Name : Bulle ; texte Patienten: keine ; bouton Bearbeiten ; bouton Schliessen]\n[fermer]\n"
               "[ouvrir Recherche ; zone ZSR-Nummer (texte, facultatif) ; bouton Schliessen]\n"
               "[valeurs ZSR-Nummer=]\n[valeurs ZSR-Nummer=]\n[fermer]\n"
               "Patient (de) Ana\n  Name        Ana\n  ZSR-Nummer  Z123");
        /* le développeur remplace un mot livré : son catalogue l'emporte sur la table de GrymoiR */
        ECRANS(CABINET_ALLEMAND "En allemand, « Total » se dit « Gesamt ».\nPasser l'application en allemand.\n" CABINET_CORPS,
               ev, rep,
               "[ouvrir Patienten ; liste patient (Name, ZSR-Nummer) ; bouton Neuer Patient ; bouton Löschen ; bouton Schliessen]\n"
               "[lignes Ana|Z123]\n[lignes Ana|Z123]\nsupprimer\n"
               "[ouvrir Ana ; texte Name : Ana ; texte ZSR-Nummer : Z123 ; texte Sitzungen ; liste séance (Motif, Prix) ; "
               "bouton Neue Sitzung ; bouton Bearbeiten ; bouton Schliessen]\n"
               "[lignes Massage|120 / \x1cGesamt|120]\n[fermer]\n[lignes Ana|Z123]\n[lignes Ana|Z123]\n[fermer]\n"
               "[ouvrir Bulle ; texte Name : Bulle ; texte Patienten: keine ; bouton Bearbeiten ; bouton Schliessen]\n[fermer]\n"
               "[ouvrir Recherche ; zone ZSR-Nummer (texte, facultatif) ; bouton Schliessen]\n"
               "[valeurs ZSR-Nummer=]\n[valeurs ZSR-Nummer=]\n[fermer]\n"
               "Patient (de) Ana\n  Name        Ana\n  ZSR-Nummer  Z123");
    }
    {   /* la colonne « Nombre » d'un graphique compté : un mot livré (Anzahl) ; en français, la même qu'avant */
        const char *corps = "Un état, conservé, a : un nom (texte), unique.\nUne tâche, conservée, a : un titre (texte), un état (état).\n"
                            "L'écran x montre :\n    le graphique des tâches conservées, par état,\n    un bouton « OK ».\n"
                            "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        const char *ev[] = { "clic OK" };
        const char *rep[] = { "" };
        char *de = grym_formater("L'application parle français et allemand.\nPasser l'application en allemand.\n%s", corps);
        char *r = avec_ecrans(de, ev, 1, rep, 1);
        total++;
        if (!strstr(r, "Anzahl)") || strstr(r, "Nombre)")) signaler(__LINE__, de, "… Anzahl) …", r);
        free(r);
        free(de);
        r = avec_ecrans(corps, ev, 1, rep, 1);
        total++;
        if (!strstr(r, "Nombre)")) signaler(__LINE__, corps, "… Nombre) …", r);
        free(r);
    }
    {   /* le titre d'un document en allemand : le titre déduit (« Document de reçu ») passe par le catalogue ; le repli
           « Document » de document_html ne se voit pas d'un programme, ecran_lire donne toujours un titre */
        const char *corps = "Le document de reçu montre :\n    le texte « Merci ».\nOuvrir le document de reçu.\nAfficher « fin ».\n";
        char *de = grym_formater("L'application parle français et allemand.\nEn allemand, « Document de reçu » se dit « Quittung ».\n"
                                 "Passer l'application en allemand.\n%s", corps);
        char *r = titre_de_document(de);
        total++;
        if (strcmp(r, "Quittung|fin") != 0) signaler(__LINE__, de, "Quittung|fin", r);
        free(r);
        free(de);
        r = titre_de_document(corps);
        total++;
        if (strcmp(r, "Document de reçu|fin") != 0) signaler(__LINE__, corps, "Document de reçu|fin", r);
        free(r);
    }
}

/* Conception 7, étape 3, tâche 2 (grammaire 3.138, § 26.2 ; vm 2.78) : une valeur permise s'affiche traduite (liste,
 * étiquette, menu, fiche, « Afficher » d'une valeur nue) et revient en français ; la base, « Si », « dont », « suivi de »
 * et l'ordre d'une liste triée ne voient que le français. */
#define FACTURES_DECL \
    "Une facture, conservée, a : un numéro (nombre entier), unique, un paiement (« à payer » ou « payée »), « à payer » au départ.\n"
#define FACTURES_CORPS \
    "Le f vaut une nouvelle facture :\n    Le numéro vaut 1.\n    Le paiement vaut « à payer ».\nConserver f.\n" \
    "Le g vaut une nouvelle facture :\n    Le numéro vaut 2.\n    Le paiement vaut « payée ».\nConserver g.\n" \
    "L'écran des factures montre :\n    la liste des factures conservées, par paiement,\n" \
    "    un paiement (« à payer » ou « payée »), « à payer » au départ,\n    un bouton « Fermer ».\n" \
    "Quand on change le paiement dans l'écran des factures :\n    Le paiement de f devient le paiement de l'écran.\n" \
    "    Afficher le paiement de f suivi de « ».\n    Afficher le paiement de f.\n" \
    "    Si le paiement de f = « payée » :\n        Afficher « égal ».\n" \
    "Quand on clique sur « Fermer » dans l'écran des factures :\n    Fermer l'écran.\n" \
    "Afficher le nombre de factures conservées dont le paiement est « à payer ».\n" \
    "Ouvrir l'écran des factures.\nAfficher la fiche de g.\n" \
    "Afficher le nombre de factures conservées dont le paiement est « à payer ».\n"
#define FACTURES_ALLEMAND \
    "L'application parle français et allemand.\n" \
    "En allemand, « à payer » se dit « zu bezahlen ».\nEn allemand, « payée » se dit « bezahlt ».\n"

static void essais_valeurs_permises_traduites(void) {
    const char *rep[] = { "" };
    {   /* sans déclaration, puis déclarée mais restée en français : la sortie relevée avant le codage */
        const char *ev[] = { "change Paiement=payée", "clic Fermer" };
        const char *fr =
            "[ouvrir Factures ; liste facture (Numéro, Paiement) ; zone Paiement (texte : à payer|payée) ; bouton Fermer]\n"
            "[lignes 1|à payer / 2|payée]\n[valeurs Paiement=à payer]\n1\n"
            "[lignes 1|payée / 2|payée]\n[valeurs Paiement=payée]\npayée\npayée\négal\n"
            "[lignes 1|payée / 2|payée]\n[valeurs Paiement=payée]\n[fermer]\n"
            "Facture\n  Numéro    2\n  Paiement  payée\n0";
        ECRANS(FACTURES_DECL FACTURES_CORPS, ev, rep, fr);
        ECRANS(FACTURES_ALLEMAND FACTURES_DECL FACTURES_CORPS, ev, rep, fr);
    }
    {   /* en allemand : la liste, le menu, la zone, la fiche et la valeur nue traduits ; « bezahlt » choisi enregistre
           « payée » (suivi de « », Si) ; la liste triée par paiement garde l'ordre du français ; « dont » trouve la même */
        const char *ev[] = { "change Paiement=bezahlt", "clic Schliessen" };
        ECRANS(FACTURES_ALLEMAND "Passer l'application en allemand.\n" FACTURES_DECL FACTURES_CORPS, ev, rep,
               "[ouvrir Factures ; liste facture (Numéro, Paiement) ; zone Paiement (texte : zu bezahlen|bezahlt) ; bouton Schliessen]\n"
               "[lignes 1|zu bezahlen / 2|bezahlt]\n[valeurs Paiement=zu bezahlen]\n1\n"
               "[lignes 1|bezahlt / 2|bezahlt]\n[valeurs Paiement=bezahlt]\npayée\nbezahlt\négal\n"
               "[lignes 1|bezahlt / 2|bezahlt]\n[valeurs Paiement=bezahlt]\n[fermer]\n"
               "Facture\n  Numéro    2\n  Paiement  bezahlt\n0");
        /* le français tapé dans l'écran allemand revient tel quel */
        const char *ev2[] = { "change Paiement=payée", "clic Schliessen" };
        char *r = avec_ecrans(FACTURES_ALLEMAND "Passer l'application en allemand.\n" FACTURES_DECL FACTURES_CORPS, ev2, 2, rep, 1);
        total++;
        if (!strstr(r, "[valeurs Paiement=bezahlt]\npayée\nbezahlt\négal\n[lignes 1|bezahlt / 2|bezahlt]")) signaler(__LINE__, "français tapé", "… payée bezahlt égal …", r);
        free(r);
    }
    {   /* l'étiquette colorée : la couleur suit le français, le texte la traduction */
        const char *src = FACTURES_ALLEMAND "Passer l'application en allemand.\n"
            "Une note, conservée, a : un numéro (nombre entier), unique, un paiement (« à payer » en orange ou « payée » en vert).\n"
            "Le n vaut une nouvelle note :\n    Le numéro vaut 1.\n    Le paiement vaut « payée ».\nConserver n.\n"
            "L'écran des notes montre :\n    la liste des notes conservées, par numéro,\n    un bouton « Fermer ».\n"
            "Quand on clique sur « Fermer » dans l'écran des notes :\n    Fermer l'écran.\nOuvrir l'écran des notes.\n";
        const char *ev[] = { "clic Schliessen" };
        ECRANS(src, ev, rep, "[ouvrir Notes ; liste note (Numéro, Paiement) ; bouton Schliessen]\n"
                             "[lignes 1|\x1dvbezahlt]\n[lignes 1|\x1dvbezahlt]\n[fermer]\n");
    }
    {   /* une valeur sans traduction s'affiche en français et revient en français (point 3) */
        const char *src = FACTURES_ALLEMAND "Passer l'application en allemand.\n"
            "L'écran x montre :\n    un état (« à payer », « payée » ou « fini »), « à payer » au départ,\n    un bouton « OK ».\n"
            "Quand on change l'état dans l'écran x :\n    Afficher l'état de l'écran suivi de « ».\n    Afficher l'état de l'écran.\n"
            "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        const char *ev[] = { "change État=fini", "change État=bezahlt", "clic OK" };
        ECRANS(src, ev, rep, "[ouvrir X ; zone État (texte : zu bezahlen|bezahlt|fini) ; bouton OK]\n"
                             "[valeurs État=zu bezahlen]\n[valeurs État=fini]\nfini\nfini\n"
                             "[valeurs État=bezahlt]\npayée\nbezahlt\n[valeurs État=bezahlt]\n[fermer]\n");
    }
    /* seul le champ montré seul se traduit : une valeur rangée dans un nom, ou un autre champ de même texte, restent */
    PROG(FACTURES_ALLEMAND "Passer l'application en allemand.\n"
         "Une note, conservée, a : un paiement (« à payer » ou « payée »), un mot (texte).\n"
         "Le n vaut une nouvelle note :\n    Le paiement vaut « payée ».\n    Le mot vaut « payée ».\n"
         "Le t vaut le paiement de n.\nAfficher le paiement de n.\nAfficher t.\nAfficher le mot de n.\n"
         "Afficher le paiement de n puis le mot de n.\n",
         "bezahlt\npayée\npayée\nbezahlt payée");
    /* « Refuser » et « Signaler » d'un champ : le motif garde le français, il se compare et se range (revue, point 1) */
    PROG(FACTURES_ALLEMAND "Passer l'application en allemand.\n"
         "Une note, conservée, a : un numéro (nombre entier), unique, un paiement (« à payer » ou « payée »), un message (texte).\n"
         "Le n vaut une nouvelle note :\n    Le numéro vaut 1.\n    Le paiement vaut « payée ».\n    Le message vaut « - ».\n"
         "Conserver n.\n"
         "Essayer :\n    Refuser le paiement de n.\nEn cas d'échec :\n"
         "    Si le motif de l'échec = « payée » :\n        Afficher « motif français ».\n"
         "    Le message de n devient le motif de l'échec.\n"
         "Pour chaque note conservée, par numéro :\n    Afficher le message de la note suivi de « ».\n",
         "motif français\npayée");
    PROG(FACTURES_ALLEMAND "Passer l'application en allemand.\n"
         "Une note, conservée, a : un paiement (« à payer » ou « payée »).\n"
         "Le n vaut une nouvelle note :\n    Le paiement vaut « payée ».\nSignaler le paiement de n.\n", "payée");
    /* un champ homonyme d'une autre entité : texte libre, ou d'autres valeurs permises, ne se traduit pas (point 2) */
    PROG("L'application parle français et allemand.\n"
         "En allemand, « fini » se dit « erledigt ».\nEn allemand, « payée » se dit « bezahlt ».\n"
         "Passer l'application en allemand.\n"
         "Une tâche, conservée, a : un état (« ouvert » ou « fini »).\n"
         "Un dossier, conservé, a : un état (texte).\n"
         "Une facture, conservée, a : un paiement (« à payer » ou « payée »).\n"
         "Une note, conservée, a : un paiement (« payée » ou « fini »).\n"
         "Un reçu, conservé, a : un paiement (« comptant » ou « carte »).\n"
         "Le t vaut une nouvelle tâche :\n    L'état vaut « fini ».\n"
         "Le d vaut un nouveau dossier :\n    L'état vaut « fini ».\n"
         "Le n vaut une nouvelle note :\n    Le paiement vaut « fini ».\n"
         "Le r vaut un nouveau reçu :\n    Le paiement vaut « carte ».\n"
         "Afficher l'état de t.\nAfficher l'état de d.\nAfficher le paiement de n.\nAfficher le paiement de r.\n",
         "erledigt\nfini\nerledigt\ncarte");
    PROG("L'application parle français et allemand.\n"
         "En allemand, « payée » se dit « bezahlt ».\nPasser l'application en allemand.\n"
         "Une facture, conservée, a : un paiement (« à payer » ou « payée »).\n"
         "Une note, conservée, a : un paiement (texte).\n"
         "Le n vaut une nouvelle note :\n    Le paiement vaut « payée ».\nAfficher le paiement de n.\n", "payée");
    /* sans déclaration, le bytecode ne change pas : pas de TRADUIRE après le champ */
    PROG("Une note, conservée, a : un paiement (« à payer » ou « payée »).\n"
         "Le n vaut une nouvelle note :\n    Le paiement vaut « payée ».\nAfficher le paiement de n.\n", "payée");
    /* un scénario choisit une valeur permise par son nom français, quelle que soit la langue affichée */
    SCENARIO(FACTURES_ALLEMAND
             "L'écran x montre :\n    un état (« à payer » ou « payée »), « à payer » au départ,\n    un bouton « OK ».\n"
             "Quand on change l'état dans l'écran x :\n    Afficher l'état de l'écran suivi de « ».\n"
             "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\n"
             "Scénario « choisir » :\n    Passer l'application en allemand.\n"
             "    On choisit « payée » dans l'état de l'écran x.\n    On clique sur « OK » dans l'écran x.\n"
             "    Ouvrir l'écran x.\n    Afficher « fait ».\n", 1, "payée\nfait");
    /* 3.143 : le geste du choix de langue ; ouvert en français, l'écran passe en allemand sur-le-champ : un texte du
       programme s'y affiche traduit, le clic vise toujours le bouton par son nom français, la valeur permise aussi */
    SCENARIO("L'application parle français et allemand.\nEn allemand, « Enregistrer » se dit « Speichern ».\n"
             "En allemand, « fait » se dit « erledigt ».\nEn allemand, « payée » se dit « bezahlt ».\n"
             "L'écran x montre :\n    un choix de langue,\n    un état (« à payer » ou « payée »), « à payer » au départ,\n"
             "    un bouton « Enregistrer ».\n"
             "Quand on clique sur « Enregistrer » dans l'écran x :\n    Afficher « fait ».\n    Afficher la langue de l'application.\n"
             "    Afficher l'état de l'écran.\n    Fermer l'écran.\n"
             "Scénario « s » :\n    On choisit l'allemand dans le choix de langue de l'écran x.\n"
             "    On choisit « payée » dans l'état de l'écran x.\n"
             "    On clique sur « Enregistrer » dans l'écran x.\n    Ouvrir l'écran x.\n", 1, "erledigt\nallemand\nbezahlt");
    SCENARIO("L'application parle français et allemand.\n"
             "L'écran x montre :\n    un choix de langue, actif si faux,\n    le texte « t ».\n"
             "Scénario « s » :\n    On choisit l'allemand dans le choix de langue de l'écran x.\n    Ouvrir l'écran x.\n", 1,
             "ERREUR 7:5 Geste de la ligne 6 : Le choix de langue est inactif dans l'écran x : le geste ne peut pas se faire.");
    /* deux valeurs d'un champ de même traduction, ou une traduction égale au français d'une autre valeur : refusé */
    PROG("L'application parle français et allemand.\n"
         "En allemand, « espèces » se dit « bar ».\nEn allemand, « comptant » se dit « bar ».\n"
         "Un paiement, conservé, a : un moyen (« espèces », « comptant » ou « carte »).\nAfficher 1.\n",
         "ERREUR 4:28 « bar » traduit deux valeurs permises de « moyen » en allemand : « espèces » et « comptant ».");
    PROG("L'application parle français et allemand.\n"
         "En allemand, « fini » se dit « payée ».\n"
         "Une facture, conservée, a : un état (« payée » ou « fini »).\nAfficher 1.\n",
         "ERREUR 3:29 « payée » traduit deux valeurs permises de « état » en allemand : « payée » et « fini ».");
    /* les mêmes valeurs traduites sans heurt : acceptées */
    PROG("L'application parle français et allemand.\n"
         "En allemand, « espèces » se dit « bar ».\nEn allemand, « comptant » se dit « sofort ».\n"
         "Un paiement, conservé, a : un moyen (« espèces », « comptant » ou « carte »).\nAfficher 1.\n", "1");
}

/* Conception 7, étape 5 (grammaire 3.148, vm 2.88) : les messages de la machine dans la langue de session. Une erreur de
 * programmation reste en français : l'interface l'enveloppe à l'affichage (machine_motif_affiche), jamais le motif. */
static char *motif_affiche_de(const char *src) {
    Portee *p = portee_creer();
    Machine *m = machine_creer();
    Programme pr;
    Diagnostic d;
    char *r = NULL;
    if (!analyser(src, strlen(src), p, 0, &pr, &d)) {
        r = grym_formater("ANALYSE %s", d.message);
        diagnostic_liberer(&d);
    } else {
        Chaine s = {0};
        Module *b = compiler(&pr, &d);
        if (b && !machine_executer(m, b, &s, &d)) {
            r = machine_motif_affiche(m, d.message);
            diagnostic_liberer(&d);
        } else r = grym_dupliquer("RÉUSSI");
        free(s.d);
        module_detruire(b);
        programme_liberer(&pr);
    }
    machine_detruire(m);
    portee_detruire(p);
    return r;
}
#define MOTIF_AFFICHE(src, att) do { \
        total++; \
        char *r_ = motif_affiche_de(src); \
        if (strcmp(r_, att) != 0) signaler(__LINE__, src, att, r_); \
        free(r_); \
    } while (0)

#define ALLEMAND "L'application parle français et allemand.\nPasser l'application en allemand.\n"
static void essais_messages_de_la_machine(void) {
    /* point 1 : la même saisie ratée se rattrape par la même sorte, en français et en allemand ; le motif est traduit */
    const char *lecture = "Essayer :\n    Afficher « abc » en nombre.\n"
                          "En cas d'échec de lecture, afficher la sorte de l'échec puis le motif de l'échec.\n";
    PROG(lecture, "lecture « abc » n'est pas un nombre.");
    char *de = grym_formater(ALLEMAND "%s", lecture);
    PROG(de, "lecture „abc“ ist keine Zahl.");
    free(de);
    PROG(ALLEMAND "Essayer :\n    Afficher « 2,5 » en nombre entier.\nEn cas d'échec de lecture, afficher le motif de l'échec.",
         "„2,5“ ist keine ganze Zahl.");
    PROG(ALLEMAND "Essayer :\n    Afficher « 1.2.3 » en date.\nEn cas d'échec de lecture, afficher le motif de l'échec.",
         "„1.2.3“ ist kein Datum: Schreiben Sie Tag.Monat.Jahr (21.09.2026).");
    /* une erreur de programmation : le motif reste le français nu, sans enveloppe (le programme le recopie tel quel) */
    PROG(ALLEMAND "Essayer :\n    Afficher 1 ÷ 0.\nEn cas d'échec, afficher la sorte de l'échec puis le motif de l'échec.",
         "division Division par zéro.");
    PROG(ALLEMAND "Afficher 1 ÷ 0.", "ERREUR 3:12 Division par zéro.");
    /* l'affichage d'un échec non rattrapé : enveloppé hors du français s'il n'est pas traduit */
    MOTIF_AFFICHE(ALLEMAND "Afficher 1 ÷ 0.", "Fehler im Programm (Meldung für den Entwickler): Division par zéro.");
    MOTIF_AFFICHE("L'application parle français et italien.\nPasser l'application en italien.\nAfficher 1 ÷ 0.",
                  "Errore nel programma (messaggio per lo sviluppatore): Division par zéro.");
    MOTIF_AFFICHE("Afficher 1 ÷ 0.", "Division par zéro.");
    MOTIF_AFFICHE("L'application parle français et allemand.\nAfficher 1 ÷ 0.", "Division par zéro.");
    MOTIF_AFFICHE(ALLEMAND "Afficher « abc » en nombre.", "„abc“ ist keine Zahl.");
    /* un échec traduit qu'aucun bloc ne rattrape (une autre sorte) remonte traduit, comme sa sorte */
    MOTIF_AFFICHE(ALLEMAND "Essayer :\n    Afficher « abc » en nombre.\nEn cas d'échec de division, afficher « non ».",
                  "„abc“ ist keine Zahl.");
    /* un refus voulu est écrit pour la personne : jamais enveloppé */
    MOTIF_AFFICHE(ALLEMAND "Refuser « Nein. ».", "Nein.");
    /* un échec rattrapé plus tôt (non traduit) ne change rien à celui qui arrête le programme */
    MOTIF_AFFICHE(ALLEMAND "Essayer :\n    Afficher 1 ÷ 0.\nEn cas d'échec :\n    Afficher « rattrapé ».\nAfficher « abc » en nombre.",
                  "„abc“ ist keine Zahl.");
    /* l'enregistrement : le libellé du champ traduit (grym_nom), la valeur en double telle qu'écrite (point 4) */
    const char *licences = "Un client, conservé, a : un nom (texte), une licence (texte), unique.\n"
                           "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A-1 ».\nConserver a.\n"
                           "Le b vaut un nouveau client :\n    Le nom vaut « Bo ».\n    La licence vaut « A-1 ».\n"
                           "Essayer :\n    Conserver b.\nEn cas d'échec d'unicité, afficher le motif de l'échec.\n";
    PROG(licences, "« licence » est unique : un autre client conservé a déjà « A-1 ».");
    de = grym_formater(ALLEMAND "En allemand, « Licence » se dit « Lizenz ».\n%s", licences);
    PROG(de, "„Lizenz“ ist eindeutig: Ein anderer Eintrag hat bereits „A-1“.");
    free(de);
    de = grym_formater(ALLEMAND "%s", licences);   /* sans traduction : le libellé tel qu'il s'affiche */
    PROG(de, "„Licence“ ist eindeutig: Ein anderer Eintrag hat bereits „A-1“.");
    free(de);
    PROG(ALLEMAND "Un client, conservé, a : un nom (texte), un parrain (client), facultatif.\n"
         "Le b vaut un nouveau client :\n    Le nom vaut « Bo ».\n"
         "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    Le parrain vaut b.\nConserver a.",
         "ERREUR 9:1 Das Feld „Parrain“ verweist auf einen Eintrag, der nicht gespeichert ist: Speichern Sie ihn zuerst.");
    PROG(ALLEMAND "Un client, conservé, a : un nom (texte).\n"
         "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\nConserver a.\nConserver a.",
         "ERREUR 7:1 Dieser Eintrag ist bereits gespeichert und wird nicht zweimal gespeichert.");
    /* une saisie à la console : la relance dans la langue de session, la même sorte */
    {
        static const char *const L[] = { "x", "2,5", "7" };
        verifier_saisie(__LINE__, ALLEMAND "L'âge vaut la réponse en nombre entier à « Âge ? ».\nAfficher âge.", L, 3,
                        "~„x“ ist keine Zahl. Nur „.“ eingeben, um abzubrechen.\nÂge ? „2,5“ ist keine ganze Zahl.\nÂge ? 7");
    }
    /* une valeur permise refusée : la liste dans la langue de session, chaque valeur telle qu'elle s'affiche */
    PROG(ALLEMAND "En allemand, « payée » se dit « bezahlt ».\nEn allemand, « Paiement » se dit « Zahlung ».\n"
         "Une facture, conservée, a : un paiement (« à payer » ou « payée »).\n"
         "Le f vaut une nouvelle facture :\n    Le paiement vaut « à payer ».\n"
         "Le x vaut « gratu » suivi de « ite ».\nEssayer :\n    Le paiement de f devient x.\nEn cas d'échec, afficher le motif de l'échec.\n",
         "„gratuite“ ist kein erlaubter Wert für „Zahlung“: „à payer“ oder „bezahlt“.");
    /* oui ou non dans la langue de session (décision de la revue) : ja/nein, sì/si/no, yes/no, sans égard à la casse ;
       oui, non, vrai, faux valent toujours ; en français, rien ne change */
    {
        static const char *const de[] = { "vielleicht", "JA", "Nein" };
        verifier_saisie(__LINE__, ALLEMAND "Le x vaut la réponse en vrai ou faux à « ? ».\nLe y vaut la réponse en vrai ou "
                        "faux à « ? ».\nAfficher x.\nAfficher y suivi de « ».", de, 3,   /* une valeur nue s'affiche « wahr » (§ 26) */
                        "? Antworten Sie mit Ja oder Nein. Nur „.“ eingeben, um abzubrechen.\n? ? wahr\nfaux");
        static const char *const it[] = { "Sì", "no" };
        verifier_saisie(__LINE__, "L'application parle français et italien.\nPasser l'application en italien.\n"
                        "Le x vaut la réponse en vrai ou faux à « ? ».\nLe y vaut la réponse en vrai ou faux à « ? ».\n"
                        "Afficher x suivi de « » suivi de y.", it, 2, "? ? vraifaux");
        static const char *const si[] = { "si", "oui" };
        verifier_saisie(__LINE__, "L'application parle français et italien.\nPasser l'application en italien.\n"
                        "Le x vaut la réponse en vrai ou faux à « ? ».\nLe y vaut la réponse en vrai ou faux à « ? ».\n"
                        "Afficher x suivi de « » suivi de y.", si, 2, "? ? vraivrai");
        static const char *const en[] = { "Yes", "NO" };
        verifier_saisie(__LINE__, "L'application parle français et anglais.\nPasser l'application en anglais.\n"
                        "Le x vaut la réponse en vrai ou faux à « ? ».\nLe y vaut la réponse en vrai ou faux à « ? ».\n"
                        "Afficher x suivi de « » suivi de y.", en, 2, "? ? vraifaux");
        /* une zone d'écran oui ou non, écrite (un geste d'essai, comme une saisie tapée) */
        SCENARIO("L'application parle français et allemand.\n"
                 "L'écran x montre :\n    un actif (vrai ou faux),\n    un bouton « OK ».\n"
                 "Quand on clique sur « OK » dans l'écran x :\n    Afficher l'actif de l'écran suivi de « ».\n    Fermer l'écran.\n"
                 "Scénario « s » :\n    Passer l'application en allemand.\n    On écrit « Ja » dans l'actif de l'écran x.\n    On clique sur « OK » dans l'écran x.\n"
                 "    Ouvrir l'écran x.\n", 1, "vrai");
        SCENARIO("L'application parle français et anglais.\n"
                 "L'écran x montre :\n    un actif (vrai ou faux),\n    un bouton « OK ».\n"
                 "Quand on clique sur « OK » dans l'écran x :\n    Afficher l'actif de l'écran suivi de « ».\n    Fermer l'écran.\n"
                 "Scénario « s » :\n    Passer l'application en anglais.\n    On écrit « no » dans l'actif de l'écran x.\n    On clique sur « OK » dans l'écran x.\n"
                 "    Ouvrir l'écran x.\n", 1, "faux");
        static const char *const form[] = { "ja" };   /* le formulaire déduit d'une entité : une saisie tapée */
        verifier_saisie(__LINE__, ALLEMAND "Un réglage, conservé, a : un actif (vrai ou faux).\n"
                        "Le r vaut un nouveau réglage saisi.\nAfficher l'actif du r suivi de « ».", form, 1, "~vrai");
        static const char *const gros[] = { "SÌ", "NO" };   /* la capitale accentuée de « sì » */
        verifier_saisie(__LINE__, "L'application parle français et italien.\nPasser l'application en italien.\n"
                        "Le x vaut la réponse en vrai ou faux à « ? ».\nLe y vaut la réponse en vrai ou faux à « ? ».\n"
                        "Afficher x suivi de « » suivi de y.", gros, 2, "? ? vraifaux");
        /* revue finale : une valeur que le programme calcule ne dépend jamais de la langue de session ; seule une saisie
           tapée par une personne accepte ses mots. « en vrai ou faux » : ja, no, yes échouent dans toute langue */
        const char *conv = "Essayer :\n    Afficher « ja » en vrai ou faux.\nEn cas d'échec de lecture, afficher le motif de l'échec.\n"
                           "Afficher « oui » en vrai ou faux suivi de « ».\n";
        PROG(conv, "Réponds par oui ou non.\nvrai");
        char *dec = grym_formater(ALLEMAND "%s", conv);
        PROG(dec, "Réponds par oui ou non.\nvrai");
        free(dec);
        PROG("L'application parle allemand et français.\nAfficher « ja » en vrai ou faux.",
             "ERREUR 2:17 Réponds par oui ou non.");
        PROG("L'application parle français et italien.\nPasser l'application en italien.\n"
             "Essayer :\n    Afficher « no » en vrai ou faux.\nEn cas d'échec de lecture, afficher « refusé ».", "refusé");
        PROG("L'application parle français et anglais.\nPasser l'application en anglais.\n"
             "Essayer :\n    Afficher « yes » en vrai ou faux.\nEn cas d'échec de lecture, afficher « refusé ».", "refusé");
        MOTIF_AFFICHE(ALLEMAND "Afficher « ja » en vrai ou faux.",
                      "Fehler im Programm (Meldung für den Entwickler): Réponds par oui ou non.");
        static const char *const fr[] = { "ja", "oui" };   /* en français, « ja » reste refusé */
        verifier_saisie(__LINE__, "Le x vaut la réponse en vrai ou faux à « ? ».\nAfficher x.", fr, 2,
                        "? Réponds par oui ou non. Tape « . » seul pour annuler.\n? vrai");
        static const char *const de_fr[] = { "yes", "ja" };   /* l'anglais ne vaut pas en allemand */
        verifier_saisie(__LINE__, ALLEMAND "Le x vaut la réponse en vrai ou faux à « ? ».\nAfficher x suivi de « ».", de_fr, 2,
                        "? Antworten Sie mit Ja oder Nein. Nur „.“ eingeben, um abzubrechen.\n? vrai");
    }
    /* les relances du formulaire de la console (décision de la revue) : la forme d'un texte, un lien introuvable */
    {
        static const char *const l[] = { "Ana", "ana", "ana@tilleul.ch" };
        verifier_saisie(__LINE__, ALLEMAND "Un contact, conservé, a :\n    un nom (texte),\n    un courriel (courriel).\n"
                        "Le c vaut un nouveau contact saisi.\nAfficher le courriel du c.", l, 3,
                        "~„ana“ ist keine E-Mail-Adresse (name@domain.ch). Nur „.“ eingeben, um abzubrechen.");
        static const char *const t[] = { "Ana", "12" , "079 123 45 67" };
        verifier_saisie(__LINE__, ALLEMAND "Un contact, conservé, a :\n    un nom (texte),\n    un portable (téléphone).\n"
                        "Le c vaut un nouveau contact saisi.\nAfficher le portable du c.", t, 3,
                        "~„12“ ist keine Telefonnummer (+41 26 912 34 56).");
        static const char *const w[] = { "Ana", "tilleul.ch", "https://tilleul.ch" };
        verifier_saisie(__LINE__, ALLEMAND "Un contact, conservé, a :\n    un nom (texte),\n    un site (adresse web).\n"
                        "Le c vaut un nouveau contact saisi.\nAfficher le site du c.", w, 3,
                        "~„tilleul.ch“ ist keine Webadresse (https://beispiel.ch).");
        static const char *const lien[] = { "Zoé", "Ana" };
        verifier_saisie(__LINE__, ALLEMAND "Un client, conservé, a : un nom (texte), unique.\n"
                        "Une séance, conservée, a : un client (client).\n"
                        "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\nConserver a.\n"
                        "Le s vaut une nouvelle séance saisie.\nAfficher le nom du client de s.", lien, 2,
                        "~Kein gespeicherter Eintrag hat „Zoé“ im Feld „Nom“.");
    }
    {   /* un échec d'échéance : « traduit » se range avec lui, comme la sorte ; montré à l'ouverture, enveloppé s'il ne
           l'est pas (la langue de départ de l'application qui s'ouvre) */
        const char *bl = "_essai_echeance_traduit.grymd";
        remove(bl);
        const char *src = "L'application parle allemand et français.\nUne note, conservée, a : un texte (texte).\n"
                          "Toutes les 15 minutes :\n    Si l'heure prévue = 7:30, afficher « abc » en nombre.\n"
                          "    Afficher 1 ÷ 0.\n";
        JOUER(bl, src, "toutes les 15 minutes", "2027-03-15T07:15", "échouée : Division par zéro.");
        JOUER(bl, src, "toutes les 15 minutes", "2027-03-15T07:30", "échouée : „abc“ ist keine Zahl.");
        SQL_TEXTE(bl, "SELECT motif, sorte, traduit FROM grym_echec ORDER BY id",
                  "Division par zéro.|division|0;„abc“ ist keine Zahl.|lecture|1");
        MONTRER(bl, "L'application parle allemand et français.\nUne note, conservée, a : un texte (texte).\nAfficher 1.\n",
                "[L'échéance « toutes les 15 minutes » du 15.03.2027 à 7:15 a échoué : Fehler im Programm (Meldung für den "
                "Entwickler): Division par zéro (ligne 5). Rien n'a été écrit.\n"
                "L'échéance « toutes les 15 minutes » du 15.03.2027 à 7:30 a échoué : „abc“ ist keine Zahl (ligne 4). "
                "Rien n'a été écrit.\n]1");
        /* une table d'avant la colonne : elle la reçoit, les anciens échecs comptent non traduits */
        sql_direct(bl, "DROP TABLE grym_echec;"
                       "CREATE TABLE grym_echec (id INTEGER PRIMARY KEY AUTOINCREMENT, moment TEXT NOT NULL, cle TEXT, "
                       "prevue TEXT, motif TEXT, sorte TEXT, fichier TEXT, ligne INTEGER, montre INTEGER NOT NULL DEFAULT 0);"
                       "INSERT INTO grym_echec (moment, cle, prevue, motif, sorte, ligne) VALUES "
                       "('2027-03-15T06:00:00Z', 'toutes les 15 minutes', '2027-03-15T06:45', 'Division par zéro.', 'division', 5);");
        MONTRER(bl, "L'application parle allemand et français.\nUne note, conservée, a : un texte (texte).\nAfficher 1.\n",
                "[L'échéance « toutes les 15 minutes » du 15.03.2027 à 6:45 a échoué : Fehler im Programm (Meldung für den "
                "Entwickler): Division par zéro (ligne 5). Rien n'a été écrit.\n]1");
        /* un échec non traduit ne touche pas la table ; le premier échec traduit lui donne la colonne */
        JOUER(bl, src, "toutes les 15 minutes", "2027-03-15T07:45", "échouée : Division par zéro.");
        SQL_TEXTE(bl, "SELECT count(*) FROM pragma_table_info('grym_echec') WHERE name = 'traduit'", "0");
        JOUER(bl, src, "toutes les 15 minutes", "2027-03-16T07:30", "échouée : „abc“ ist keine Zahl.");
        SQL_TEXTE(bl, "SELECT motif, traduit FROM grym_echec ORDER BY id",
                  "Division par zéro.|0;Division par zéro.|0;„abc“ ist keine Zahl.|1");
        remove(bl);
    }
}
#undef ALLEMAND

/* Grammaire 3.158, vm 2.98 (conception 7, étape 7) : la langue d'un document, d'un courriel, d'un export. LANGUE_RENDU …
 * LANGUE_FIN : tout ce qui traduit y lit la langue de rendu, le style des nombres y suit la langue (« 1'234.50 » en
 * allemand) ; à la sortie, à un échec rattrapé, au début d'un événement, la langue de session revient. */
static char *pages_rendues;
static unsigned char *capter_page(void *contexte, const char *html, size_t *taille, char **erreur) {
    (void)contexte; (void)erreur;
    char *x = grym_formater("%s%s%s", pages_rendues ? pages_rendues : "", pages_rendues ? "\n---\n" : "", html);
    free(pages_rendues);
    pages_rendues = x;
    *taille = 1;
    unsigned char *pdf = malloc(1);
    pdf[0] = '%';
    return pdf;
}
/* Les pages rendues (« --- » entre elles), puis « ||| » et ce que l'exécution a écrit. */
static char *avec_pages(const char *src, const char *const *ev, size_t nev) {
    const char *rep[] = { "" };
    rendre_pdf_essai = capter_page;
    char *r = avec_ecrans(src, ev, nev, rep, 0);
    rendre_pdf_essai = NULL;
    char *tout = grym_formater("%s|||%s", pages_rendues ? pages_rendues : "", r);
    free(pages_rendues);
    pages_rendues = NULL;
    free(r);
    return tout;
}
/* fragment doit être (oui) ou ne pas être (non) dans la partie de r : 0 les pages, 1 la sortie ; la page n (0, 1…) seule
 * si n ≥ 0. */
static void portee_voir(int l, const char *src, const char *r, int partie, int n, const char *fragment, int oui) {
    total++;
    const char *sep = strstr(r, "|||");
    char *x = partie ? grym_dupliquer(sep ? sep + 3 : "") : grym_formater("%.*s", (int)(sep ? sep - r : (long)strlen(r)), r);
    const char *debut = x, *fin = NULL;
    for (int k = 0; partie == 0 && n >= 0 && k < n && debut; k++) { debut = strstr(debut, "\n---\n"); if (debut) debut += 5; }
    if (!debut) debut = "";
    fin = partie == 0 && n >= 0 ? strstr(debut, "\n---\n") : NULL;
    char *zone = grym_formater("%.*s", (int)(fin ? fin - debut : (long)strlen(debut)), debut);
    if ((strstr(zone, fragment) != NULL) != oui) {
        char *att = grym_formater("%s« %s » dans %s", oui ? "" : "pas de ", fragment, partie ? "la sortie" : "la page");
        signaler(l, src, att, r);
        free(att);
    }
    free(zone);
    free(x);
}
#define PAGE_VOIT(src, r, n, f)     portee_voir(__LINE__, src, r, 0, n, f, 1)
#define PAGE_NE_VOIT_PAS(src, r, n, f) portee_voir(__LINE__, src, r, 0, n, f, 0)
#define SORTIE_VOIT(src, r, f)      portee_voir(__LINE__, src, r, 1, -1, f, 1)
#define SORTIE_NE_VOIT_PAS(src, r, f) portee_voir(__LINE__, src, r, 1, -1, f, 0)

#define PORTEE_DOC \
    "L'application parle français et allemand.\nEn allemand, « Merci » se dit « Danke ».\n" \
    "Le document de reçu montre :\n    le texte « Merci »,\n    le texte « Montant : » suivi de 1234,50,\n" \
    "    le texte « Le » suivi de (16.10.2026 en toutes lettres).\n"
static void essais_portee_langue(void) {
    const char *aucun[] = { "" };
    {   /* un document allemand, puis le même sans portée : la langue de session, le style d'avant ; « suivi de » après */
        const char *src = PORTEE_DOC "Ouvrir le document de reçu, en allemand.\nOuvrir le document de reçu.\n"
                          "Afficher « x » suivi de 1234,50 suivi de (16.10.2026 en toutes lettres).\n";
        char *r = avec_pages(src, aucun, 0);
        PAGE_VOIT(src, r, 0, "Danke");
        PAGE_VOIT(src, r, 0, "1'234.50");
        PAGE_NE_VOIT_PAS(src, r, 0, "1'234,50");
        PAGE_VOIT(src, r, 0, "Freitag, 16. Oktober 2026");
        PAGE_VOIT(src, r, 1, "Merci");
        PAGE_VOIT(src, r, 1, "1'234,50");
        PAGE_NE_VOIT_PAS(src, r, 1, "1'234.50");
        PAGE_VOIT(src, r, 1, "vendredi 16 octobre 2026");
        SORTIE_VOIT(src, r, "x1'234,50vendredi 16 octobre 2026");
        PAGE_VOIT(src, r, 0, "<html lang=\"de\">");   /* 1.143 : la page dit sa langue de rendu, que le PDF lit */
        PAGE_VOIT(src, r, 1, "<html lang=\"fr\">");
        free(r);
    }
    {   /* la valeur « le document de reçu, dans la langue de x » ; x un code ; puis « , en français » en session allemande */
        const char *src = PORTEE_DOC "Le x vaut « DE ».\nLe d vaut le document de reçu, dans la langue de x.\n"
                          "Passer l'application en allemand.\nLe e vaut le document de reçu, en français.\nLe f vaut le document de reçu.\n"
                          "Le k vaut « K » suivi de (16.10.2026 en toutes lettres).\nAfficher k.\n"
                          "Afficher « A » suivi de (16.10.2026 en toutes lettres).\n";
        char *r = avec_pages(src, aucun, 0);
        PAGE_VOIT(src, r, 0, "1'234.50");
        PAGE_VOIT(src, r, 0, "Danke");
        PAGE_VOIT(src, r, 1, "1'234,50");
        PAGE_VOIT(src, r, 1, "Merci");
        PAGE_VOIT(src, r, 1, "vendredi 16 octobre 2026");
        /* règle de sûreté : la session allemande, sans portée, traduit mais garde le style des nombres */
        PAGE_VOIT(src, r, 2, "Danke");
        PAGE_VOIT(src, r, 2, "1'234,50");
        PAGE_VOIT(src, r, 2, "Freitag, 16. Oktober 2026");
        /* ruling 27 précisé : une clé bâtie hors portée reste en français ; Afficher, comme le document, suit la session */
        SORTIE_VOIT(src, r, "Kvendredi 16 octobre 2026");
        SORTIE_NE_VOIT_PAS(src, r, "KFreitag");
        SORTIE_VOIT(src, r, "AFreitag, 16. Oktober 2026");
        PAGE_VOIT(src, r, 0, "<html lang=\"de\">");   /* 1.143 : « dans la langue de x » */
        PAGE_VOIT(src, r, 1, "<html lang=\"fr\">");   /* « , en français » dans une session allemande */
        PAGE_VOIT(src, r, 2, "<html lang=\"de\">");   /* sans portée : la langue de session, que la page traduite suit */
        free(r);
    }
    {   /* ruling 27, dans le texte d'un document sans portée en session allemande : seul un morceau du premier niveau prend
         * la langue ; un « suivi de » entre parenthèses (un morceau au style français, une clé) reste en français */
        const char *src = "L'application parle français et allemand.\n"
                          "Le document de reçu montre :\n    le texte (« A » suivi de (16.10.2026 en toutes lettres)) suivi de « / » "
                          "suivi de (17.10.2026 en toutes lettres).\n"
                          "Passer l'application en allemand.\nOuvrir le document de reçu.\n";
        char *r = avec_pages(src, aucun, 0);
        PAGE_VOIT(src, r, 0, "Avendredi 16 octobre 2026/Samstag, 17. Oktober 2026");
        free(r);
    }
    {   /* registre, fix 2 : dans le texte d'un document allemand, une clé bâtie dans un morceau garde le style français ; une
           portée imbriquée (un document français dans le texte du document allemand) rend la sienne, puis l'allemand reprend */
        const char *src = "L'application parle français et allemand.\nLes tarifs valent la table où « T1,5 » vaut 3.\n"
                          "Le document de b montre :\n"
                          "    le texte « B » suivi de 1234,50 suivi de « / » suivi de (16.10.2026 en toutes lettres).\n"
                          "Le document de a montre :\n"
                          "    le texte « Clé : » suivi de (la valeur de (« T » suivi de 1,5) dans les tarifs),\n"
                          "    le texte « A » suivi de 1234,50,\n"
                          "    le texte « avec » suivi de (le document de b, en français),\n"
                          "    le texte « après » suivi de 1234,50 suivi de « / » suivi de (16.10.2026 en toutes lettres).\n"
                          "Ouvrir le document de a, en allemand.\n";
        char *r = avec_pages(src, aucun, 0);
        PAGE_VOIT(src, r, 0, "B1'234,50/vendredi 16 octobre 2026");
        PAGE_VOIT(src, r, 1, "Clé :3");
        PAGE_VOIT(src, r, 1, "A1'234.50");
        PAGE_VOIT(src, r, 1, "après1'234.50/Freitag, 16. Oktober 2026");
        SORTIE_NE_VOIT_PAS(src, r, "ERREUR");
        free(r);
    }
    {   /* point 1 : un échec au milieu d'un document allemand ; la suite, et l'écran ouvert ensuite, dans la session */
        const char *src = "L'application parle français et allemand.\nEn allemand, « Fermer » se dit « Schliessen ».\n"
                          "Le document de reçu montre :\n    le texte « a » suivi de (1 ÷ 0).\n"
                          "L'écran x montre :\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\n"
                          "Essayer :\n    Le d vaut le document de reçu, en allemand.\nEn cas d'échec :\n"
                          "    Afficher le motif de l'échec.\n    Afficher vrai.\n    Afficher 16.10.2026 en toutes lettres.\n"
                          "Ouvrir l'écran x.\n";
        const char *ev[] = { "clic Fermer" };
        char *r = avec_pages(src, ev, 1);
        SORTIE_VOIT(src, r, "Division par zéro.\nvrai\nvendredi 16 octobre 2026\n");
        SORTIE_VOIT(src, r, "bouton Fermer]");
        SORTIE_NE_VOIT_PAS(src, r, "Schliessen");
        free(r);
    }
    {   /* point 2 : un document allemand ouvert depuis un écran français ; l'écran reste français, l'événement suivant aussi */
        const char *src = "L'application parle français et allemand.\nEn allemand, « Fermer » se dit « Schliessen ».\n"
                          "En allemand, « Merci » se dit « Danke ».\n"
                          "Le document de reçu montre :\n    le texte « Merci ».\n"
                          "L'écran x montre :\n    le texte « Merci »,\n    un bouton « Quittance »,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Quittance » dans l'écran x :\n    Ouvrir le document de reçu, en allemand.\n"
                          "    Afficher vrai.\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Afficher faux.\n    Fermer l'écran.\n"
                          "Ouvrir l'écran x.\n";
        const char *ev[] = { "clic Quittance", "clic Fermer" };
        char *r = avec_pages(src, ev, 2);
        PAGE_VOIT(src, r, 0, "Danke");
        SORTIE_VOIT(src, r, "texte Merci ; bouton Quittance ; bouton Fermer]");
        SORTIE_VOIT(src, r, "vrai\nfaux\n");
        SORTIE_NE_VOIT_PAS(src, r, "Schliessen");
        SORTIE_NE_VOIT_PAS(src, r, "Danke");
        free(r);
    }
    /* points 3 et 4 : deux courriels dans la même action, l'allemand puis la session ; une langue non parlée, absente,
     * inconnue : échec de sorte langue, rien d'envoyé */
#define PORTEE_COURRIEL \
    "La base est chiffrée.\nL'application parle français et allemand.\n" \
    "Une messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n" \
    "    un compte de courriel (texte),\n    une clé de courriel (secret).\n" \
    "Un patient, conservé, a : un nom (texte), une langue (texte), facultative.\n" \
    "La m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n" \
    "    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n" \
    "    La clé de courriel vaut « s3cret ».\n" \
    "Le p vaut un nouveau patient :\n    Le nom vaut « Ana ».\n    La langue vaut « allemand ».\n" \
    "Le q vaut un nouveau patient :\n    Le nom vaut « Bob ».\n"
#define PORTEE_ENVOI(fin) \
    "Envoyer un courriel à « ana@exemple.ch », avec l'objet « Rappel », depuis m, et le texte « Montant : » suivi de 1234,50 " \
    "suivi de « / » suivi de (16.10.2026 en toutes lettres)" fin ".\n"
    {
        const char *src = PORTEE_COURRIEL "Pour envoyer :\n    " PORTEE_ENVOI(", en allemand") "    " PORTEE_ENVOI("")
                          "    " PORTEE_ENVOI(", dans la langue du p") "envoyer.\nAfficher vrai.\n";
        char *r = avec_courriel(src);
        total++;
        const char *a = strstr(r, "1'234.50/Freitag, 16. Oktober 2026]"), *b = a ? strstr(a, "1'234,50/vendredi 16 octobre 2026]") : NULL,
                   *c = b ? strstr(b, "1'234.50/Freitag, 16. Oktober 2026]") : NULL;
        if (!c || !strstr(r, "]vrai")) signaler(__LINE__, src, "allemand, session, allemand ; puis « vrai »", r);
        free(r);
    }
    {   /* registre, fix 2 : dans le texte rendu d'un courriel, une clé bâtie dans un morceau garde le style français ; seule
           la conversion finale de chaque morceau prend celui de la langue */
        const char *src = PORTEE_COURRIEL "Les tarifs valent la table où « T1,5 » vaut 3.\n"
                          "Envoyer un courriel à « ana@exemple.ch », avec l'objet « R », depuis m, et le texte « Clé : » suivi de "
                          "(la valeur de (« T » suivi de 1,5) dans les tarifs) suivi de « / » suivi de 1234,50, en allemand.\n";
        COURRIEL(src, "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|R|Clé :3/1'234.50]");
    }
    {   /* règle de sûreté (registre, fix 1) : l'adresse garde le style français ; l'objet et le texte, rendus, prennent
           celui de la langue */
        const char *src = PORTEE_COURRIEL "Envoyer un courriel à « ana » suivi de 1,5 suivi de « @exemple.ch », avec l'objet « R » "
                          "suivi de 1,5, depuis m, et le texte « x » suivi de 1,5 suivi de (16.10.2026 en toutes lettres), en allemand.\n";
        COURRIEL(src, "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana1,5@exemple.ch|R1.5|x1.5Freitag, 16. Oktober 2026]");
    }
    {   /* une clé bâtie dans la portée garde le style français : seul le texte rendu change */
        const char *src = PORTEE_COURRIEL "Les tarifs valent la table où « T1,5 » vaut « b@exemple.ch ».\n"
                          "Envoyer un courriel à la valeur de (« T » suivi de 1,5) dans les tarifs, avec l'objet "
                          "« R », depuis m, et le texte « x », en allemand.\n";
        COURRIEL(src, "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|b@exemple.ch|R|x]");
    }
    {
        const char *src = PORTEE_COURRIEL "Le x vaut « klingon ».\n"
                          "Essayer :\n    " PORTEE_ENVOI(", en italien") "En cas d'échec de langue :\n    Afficher le motif de l'échec.\n"
                          "Essayer :\n    " PORTEE_ENVOI(", dans la langue du q") "En cas d'échec de langue :\n    Afficher le motif de l'échec.\n"
                          "Essayer :\n    " PORTEE_ENVOI(", dans la langue de x") "En cas d'échec de langue :\n    Afficher le motif de l'échec.\n"
                          "Essayer :\n    " PORTEE_ENVOI(", dans la langue de m") "En cas d'échec de langue :\n    Afficher le motif de l'échec.\n";
        COURRIEL(src, "L'application ne parle pas italien : elle parle français et allemand.\n"
                      "La langue du q est absente.\n"
                      "« klingon » n'est pas une langue connue (français, allemand, italien ou anglais).\n"
                      "« messagerie » n'a pas de langue : « , dans la langue de … » attend un texte ou un objet qui a une langue.");
    }
#undef PORTEE_COURRIEL
#undef PORTEE_ENVOI
}
#undef PORTEE_DOC

/* Conception 7, étape 8 (grammaire 3.163, vm 2.103) : « la traduction de « … » avec … », un gabarit à trous, traduit dans la
 * langue de rendu ; ses valeurs écrites comme « suivi de » les écrirait au même endroit, jamais traduites ni relues ; et le
 * texte suivant d'un courriel, traduit d'un seul tenant. */
#define GAB "L'application parle français et allemand.\nEn allemand, « , en {1}. » se dit « , Zahlung: {1}. ».\n"
static void essais_gabarits(void) {
    /* la traduction allemande déplace les trous */
    PROG(GAB "En allemand, « {1} a payé {2} francs. » se dit « {2} Franken bezahlt von {1}. ».\nPasser l'application en allemand.\n"
             "Afficher la traduction de « {1} a payé {2} francs. » avec « Ana » et 12.",
         "12 Franken bezahlt von Ana.");
    /* en français, le français, trous remplis ; sans traduction pour cette clé, en allemand aussi */
    PROG(GAB "Afficher la traduction de « , en {1}. » avec « espèces ».", ", en espèces.");
    PROG(GAB "Passer l'application en allemand.\nAfficher la traduction de « {1} et {2} » avec 1 et « deux ».", "1 et deux");
    PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher la traduction de « {1} et {2} » "
         "avec 1 et « deux ».", "1 et deux");   /* sans catalogue du tout */
    /* revue finale, ruling : sans déclaration, un calcul « traduction » se lit comme avant ; avec elle, il l'emporte sur le
       gabarit (charte, art. 13.2) ; sans lui, le gabarit ; un champ « traduction » se lit toujours */
    PROG("La traduction d'un texte vaut le texte suivi de « ! ».\nAfficher la traduction de « mot ».", "mot!");
    PROG(GAB "La traduction d'un texte vaut le texte suivi de « ! ».\nPasser l'application en allemand.\n"
             "Afficher la traduction de « , en {1}. ».", ", en {1}.!");
    PROG(GAB "Passer l'application en allemand.\nAfficher la traduction de « , en {1}. » avec « mot ».", ", Zahlung: mot.");
    PROG(GAB "Un mot a : une traduction.\nLe m vaut un nouveau mot :\n    La traduction vaut « Wort ».\n"
             "Passer l'application en allemand.\nAfficher la traduction du m.\nAfficher la traduction de « , en {1}. » avec la traduction du m.",
         "Wort\n, Zahlung: Wort.");
    /* sans trou, sans « avec » */
    PROG(GAB "En allemand, « Bonjour » se dit « Guten Tag ».\nPasser l'application en allemand.\nAfficher la traduction de « Bonjour ».",
         "Guten Tag");
    /* point 2 : un trou répété */
    PROG(GAB "En allemand, « Salut {1} » se dit « {1}, hallo {1}! ».\nPasser l'application en allemand.\n"
             "Afficher la traduction de « Salut {1} » avec « Ana ».", "Ana, hallo Ana!");
    /* une valeur insérée n'est jamais relue : « {1} » dans une valeur reste tel quel */
    PROG(GAB "Passer l'application en allemand.\nAfficher la traduction de « , en {1}. » avec « {1} ».", ", Zahlung: {1}.");
    PROG(GAB "Afficher la traduction de « , en {1}. » avec « {1}{2} ».", ", en {1}{2}.");
    /* point 1 : un texte écrit inséré n'est pas traduit (règle de sûreté) */
    PROG(GAB "En allemand, « espèces » se dit « bar ».\nPasser l'application en allemand.\n"
             "Afficher la traduction de « , en {1}. » avec « espèces ».", ", Zahlung: espèces.");
    /* 3.173 : le champ à valeurs permises inséré seul se traduit, comme « Afficher le moyen de la p. » (TRADUIRE_VALEUR) ;
       un texte calculé à partir de lui, non */
    {
        const char *src = GAB "En allemand, « espèces » se dit « bar ».\nUne pièce, conservée, a : un moyen (« espèces » ou « carte »).\n"
                          "La p vaut une nouvelle pièce :\n    Le moyen vaut « espèces ».\nPasser l'application en allemand.\n"
                          "Afficher le moyen de la p.\nAfficher la traduction de « , en {1}. » avec le moyen de la p.\n"
                          "Afficher la traduction de « , en {1}. » avec (le moyen de la p suivi de « »).\n"
                          "Passer l'application en français.\nAfficher la traduction de « , en {1}. » avec le moyen de la p.";
        PROG(src, "bar\n, Zahlung: bar.\n, Zahlung: espèces.\n, en espèces.");
    }
    {   /* dans un calcul, rendu dans une portée allemande depuis une session française */
        const char *src = GAB "En allemand, « espèces » se dit « bar ».\nUne pièce, conservée, a : un moyen (« espèces » ou « carte »).\n"
                          "La mention d'une pièce :\n    Rendre la traduction de « , en {1}. » avec le moyen de la pièce.\n"
                          "La p vaut une nouvelle pièce :\n    Le moyen vaut « espèces ».\n"
                          "Afficher la mention de la p.\nDans la langue de « allemand » :\n    Afficher la mention de la p.";
        PROG(src, ", en espèces.\n, Zahlung: bar.");
    }
    /* chaque valeur comme « suivi de » l'écrirait : hors d'une portée, le style des nombres d'avant, en session allemande ;
       « en toutes lettres » d'un texte montré, dans la langue de session (ruling 27) */
    PROG(GAB "Passer l'application en allemand.\nAfficher la traduction de « , en {1}. » avec 1234,5.", ", Zahlung: 1'234,5.");
    PROG(GAB "Passer l'application en allemand.\nAfficher la traduction de « , en {1}. » avec 16.10.2026 en toutes lettres.",
         ", Zahlung: Freitag, 16. Oktober 2026.");
    PROG(GAB "Passer l'application en allemand.\nLe k vaut la traduction de « , en {1}. » avec 16.10.2026 en toutes lettres.\n"
             "Afficher k.", ", Zahlung: vendredi 16 octobre 2026.");   /* hors d'un texte montré : la date en français */
    PROG(GAB "Le b vaut 1 = 1.\nPasser l'application en allemand.\nAfficher la traduction de « , en {1}. » avec b.", ", Zahlung: vrai.");
    /* ruling 6 : hors d'un texte rendu (une clé, une comparaison), elle suit quand même la langue de rendu */
    PROG(GAB "Passer l'application en allemand.\nSi la traduction de « , en {1}. » avec 1 = « , Zahlung: 1. », afficher « oui ».", "oui");
    /* une valeur absente échoue, comme « suivi de » */
    PROG(GAB "Le x vaut absent.\nEssayer :\n    Afficher la traduction de « , en {1}. » avec x.\nEn cas d'échec :\n"
             "    Afficher la sorte de l'échec.", "absence");
    /* dans une portée : un courriel allemand ; ses nombres au style allemand, sa date en allemand */
    {
        const char *src = "La base est chiffrée.\n" GAB "En allemand, « Rappel {1} » se dit « Mahnung {1} ».\n"
            "En allemand, « Bonjour {1}, vous devez {2} francs. » se dit « Guten Tag {1}, Sie schulden {2} Franken. ».\n"
            "Une messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n"
            "    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
            "Un patient, conservé, a : un prénom (texte), une langue (texte).\n"
            "La m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n"
            "    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n"
            "    La clé de courriel vaut « s3cret ».\n"
            "Le p vaut un nouveau patient :\n    Le prénom vaut « Ana ».\n    La langue vaut « allemand ».\n"
            "Envoyer un courriel à « ana@exemple.ch », avec l'objet la traduction de « Rappel {1} » avec 1234,5, depuis m, "
            "dans la langue du p, et le texte suivant :\n    Bonjour {prénom du p}, vous devez {1234,5} francs.\n"
            "Envoyer un courriel à « ana@exemple.ch », avec l'objet la traduction de « Rappel {1} » avec 1234,5, depuis m, "
            "et le texte suivant :\n    Bonjour {prénom du p}, vous devez {1234,5} francs.\n";
        COURRIEL(src, "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|Mahnung 1'234.5|"
                      "Guten Tag Ana, Sie schulden 1'234.5 Franken.]"
                      "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|Rappel 1'234,5|"
                      "Bonjour Ana, vous devez 1'234,5 francs.]");
    }
    /* sans « L'application parle … », le texte suivant d'un courriel n'est pas un gabarit : vérifié par le désassemblage,
       dans tests/langues-catalogue (14, sans.grym) */
}
#undef GAB

/* Conception 7, étape 8 (grammaire 3.163) : le bloc « Dans la langue de x : », une portée de l'étape 7 autour d'une suite de
 * phrases (registre de l'étape 8, ruling 7) : LANGUE_RENDU à l'entrée, LANGUE_FIN à chaque sortie (la fin, « Rendre »,
 * « Sortir de la boucle », « Passer au tour suivant ») ; à un échec rattrapé, la remise à zéro de l'étape 7. Afficher,
 * document, courriel rendus à l'intérieur suivent x ; les clés restent françaises ; ni la langue de session ni l'écran
 * ouvert ne changent. */
#define BLOC "L'application parle français, allemand et italien.\nEn allemand, « Merci » se dit « Danke ».\n" \
    "En italien, « Merci » se dit « Grazie ».\n"
static void essais_bloc_langue(void) {
    /* le bloc, un bloc dans le bloc (la pile de l'étape 7) ; Afficher y est du texte rendu : le style des nombres de x ;
       une clé bâtie dedans garde le style français ; après, la session, le style d'avant */
    PROG(BLOC "Le x vaut « allemand ».\nDans la langue de x :\n    Afficher « Merci ».\n    Afficher 1234,5.\n"
              "    Afficher « n : » suivi de 1234,5 suivi de « / » suivi de (16.10.2026 en toutes lettres).\n"
              "    Le k vaut « K » suivi de 1,5.\n    Afficher k.\n    Afficher la langue de l'application.\n"
              "    Dans la langue d'« italien » :\n        Afficher « Merci ».\n    Afficher « Merci ».\n"
              "Afficher « Merci ».\nAfficher 1234,5.\nAfficher (16.10.2026 en toutes lettres).",
         "Danke\n1'234.5\nn :1'234.5/Freitag, 16. Oktober 2026\nK1,5\nfrançais\nGrazie\nDanke\nMerci\n1'234,5\n"
         "vendredi 16 octobre 2026");
    /* Afficher, dans le bloc : seul un texte écrit seul se traduit, pas un morceau d'un « suivi de » (règle de sûreté) */
    PROG(BLOC "Dans la langue d'« allemand » :\n    Afficher « Merci » suivi de « ! ».", "Merci!");
    /* la langue de rendu, pas la session : « la traduction de » et une valeur permise affichée suivent x */
    PROG(BLOC "En allemand, « , en {1}. » se dit « , Zahlung: {1}. ».\nEn allemand, « espèces » se dit « bar ».\n"
              "Une pièce, conservée, a : un moyen (« espèces » ou « carte »).\nLa p vaut une nouvelle pièce :\n    Le moyen vaut « espèces ».\n"
              "Dans la langue d'« allemand » :\n    Afficher la traduction de « , en {1}. » avec 1234,5.\n    Afficher le moyen de la p.\n"
              "Afficher le moyen de la p.",
         ", Zahlung: 1'234.5.\nbar\nespèces");
    /* les sorties anticipées : « Rendre » d'un calcul, « Sortir de la boucle », « Passer au tour suivant » ferment le bloc */
    PROG(BLOC "Le merci d'un n :\n    Dans la langue d'« allemand » :\n        Si n > 0, rendre la traduction de « Merci ».\n"
              "    Rendre « non ».\nAfficher le merci de 1.\nAfficher « Merci ».\nAfficher le merci de 0.\nAfficher « Merci ».",
         "Danke\nMerci\nnon\nMerci");
    PROG(BLOC "Répéter 3 fois :\n    Dans la langue d'« allemand » :\n        Afficher « Merci ».\n        Sortir de la boucle.\n"
              "Afficher « Merci ».\nPour chaque i de 1 à 2 :\n    Dans la langue d'« italien » :\n        Afficher « Merci ».\n"
              "        Passer au tour suivant.\n    Afficher « jamais ».\nAfficher « Merci ».",
         "Danke\nMerci\nGrazie\nGrazie\nMerci");
    PROG(BLOC "Pour chaque i de 1 à 2 :\n    Dans la langue d'« allemand » :\n        Essayer :\n"
              "            Dans la langue d'« italien » :\n                Afficher « Merci ».\n                Sortir de la boucle.\n"
              "        En cas d'échec :\n            Afficher « raté ».\nAfficher « Merci ».",
         "Grazie\nMerci");
    /* un échec rattrapé dans le bloc : la suite du bloc dans x ; rattrapé dehors : la langue d'avant l'essai */
    PROG(BLOC "Dans la langue d'« allemand » :\n    Essayer :\n        Dans la langue d'« italien » :\n            Afficher 1 ÷ 0.\n"
              "    En cas d'échec :\n        Afficher « Merci ».\n    Afficher « Merci ».\n"
              "Essayer :\n    Dans la langue d'« allemand » :\n        Afficher 1 ÷ 0.\nEn cas d'échec :\n    Afficher « Merci ».\n"
              "Afficher « Merci ».",
         "Danke\nDanke\nMerci\nMerci");
    /* point 3 : une langue absente, non parlée, inconnue : échec de sorte langue à l'entrée, rien de rendu, la langue d'avant */
    PROG(BLOC "Un patient a : une langue.\nLe q vaut un nouveau patient.\n"
              "Dans la langue d'« allemand » :\n    Essayer :\n        Dans la langue du q :\n            Afficher « rendu ».\n"
              "    En cas d'échec de langue :\n        Afficher le motif de l'échec.\n    Afficher « Merci ».\n"
              "Essayer :\n    Dans la langue d'« anglais » :\n        Afficher « rendu ».\nEn cas d'échec de langue :\n"
              "    Afficher le motif de l'échec.\nEssayer :\n    Dans la langue de « klingon » :\n        Afficher « rendu ».\n"
              "En cas d'échec de langue :\n    Afficher le motif de l'échec.\nAfficher « Merci ».",
         "Die Sprache des Empfängers fehlt.\nDanke\nL'application ne parle pas anglais : elle parle français, allemand et italien.\n"
         "« klingon » n'est pas une langue connue (français, allemand, italien ou anglais).\nMerci");
    const char *aucun[] = { "" };
    {   /* point 3 : dans un événement, le bloc ne touche ni la langue de session ni l'écran ouvert, ni l'événement suivant */
        const char *src = BLOC "En allemand, « Fermer » se dit « Schliessen ».\n"
                          "L'écran x montre :\n    le texte « Merci »,\n    un bouton « Quittance »,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Quittance » dans l'écran x :\n    Dans la langue d'« allemand » :\n"
                          "        Afficher « Merci ».\n        Afficher la langue de l'application.\n    Afficher « Merci ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Afficher « Merci ».\n    Fermer l'écran.\n"
                          "Ouvrir l'écran x.\n";
        const char *ev[] = { "clic Quittance", "clic Fermer" };
        char *r = avec_pages(src, ev, 2);
        SORTIE_VOIT(src, r, "texte Merci ; bouton Quittance ; bouton Fermer]");
        SORTIE_VOIT(src, r, "Danke\nfrançais\nMerci\nMerci\n");
        SORTIE_NE_VOIT_PAS(src, r, "Schliessen");
        SORTIE_NE_VOIT_PAS(src, r, "texte Danke");
        free(r);
    }
    {   /* un écran ouvert dans le bloc est dans la langue de session (ses événements aussi) ; à sa fermeture, le bloc reprend x */
        const char *src = BLOC "En allemand, « Fermer » se dit « Schliessen ».\n"
                          "L'écran x montre :\n    le texte « Merci »,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Afficher « Merci ».\n    Fermer l'écran.\n"
                          "Dans la langue d'« allemand » :\n    Afficher « Merci ».\n    Ouvrir l'écran x.\n    Afficher « Merci ».\n"
                          "Afficher « Merci ».\n";
        const char *ev[] = { "clic Fermer" };
        char *r = avec_pages(src, ev, 1);
        SORTIE_VOIT(src, r, "texte Merci ; bouton Fermer]");
        SORTIE_VOIT(src, r, "Danke\nMerci\n[fermer]\nDanke\nMerci");
        SORTIE_NE_VOIT_PAS(src, r, "Schliessen");
        SORTIE_NE_VOIT_PAS(src, r, "texte Danke");
        free(r);
    }
    {   /* une fiche ouverte dans le bloc, de même : dans la langue de session ; le bloc reprend x à son retour */
        const char *src = BLOC "En allemand, « Fermer » se dit « Schliessen ».\nUn patient, conservé, a : un nom (texte).\n"
                          "Le p vaut un nouveau patient :\n    Le nom vaut « Ana ».\nConserver p.\n"
                          "Dans la langue d'« allemand » :\n    Afficher « Merci ».\n    Ouvrir la fiche de p.\n    Afficher « Merci ».\n"
                          "Afficher « Merci ».\n";
        const char *ev[] = { "clic Fermer" };
        char *r = avec_pages(src, ev, 1);
        SORTIE_VOIT(src, r, "bouton Fermer]");
        SORTIE_VOIT(src, r, "[fermer]\nDanke\nMerci");
        SORTIE_NE_VOIT_PAS(src, r, "Schliessen");
        free(r);
    }
    {   /* un document ouvert dans le bloc, sans portée à lui : dans la langue de x ; après le bloc, la session */
        const char *src = BLOC "Le document de reçu montre :\n    le texte « Merci »,\n    le texte « Montant : » suivi de 1234,50.\n"
                          "Dans la langue d'« allemand » :\n    Ouvrir le document de reçu.\nOuvrir le document de reçu.\n";
        char *r = avec_pages(src, aucun, 0);
        PAGE_VOIT(src, r, 0, "Danke");
        PAGE_VOIT(src, r, 0, "1'234.50");
        PAGE_VOIT(src, r, 0, "<html lang=\"de\">");
        PAGE_VOIT(src, r, 1, "Merci");
        PAGE_VOIT(src, r, 1, "1'234,50");
        free(r);
    }
    {   /* un courriel écrit dans le bloc : la langue du patient, le style allemand ; une action appelée depuis le bloc rend
           comme lui (ruling 19 : la machine décide à l'exécution) ; hors du bloc, en français ; en session allemande sans
           portée, traduit, mais le style et la date en toutes lettres d'un courriel restent français */
        const char *src = "La base est chiffrée.\nL'application parle français et allemand.\n"
            "En allemand, « Bonjour {1}, vous devez {2} francs. » se dit « Guten Tag {1}, Sie schulden {2} Franken. ».\n"
            "Une messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n"
            "    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
            "Un patient, conservé, a : un prénom (texte), une langue (texte).\n"
            "La m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n"
            "    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n"
            "    La clé de courriel vaut « s3cret ».\n"
            "Le p vaut un nouveau patient :\n    Le prénom vaut « Ana ».\n    La langue vaut « allemand ».\n"
            "Pour relancer un patient :\n    Envoyer un courriel à « ana@exemple.ch », avec l'objet « R » suivi de 1,5 suivi de "
            "« / » suivi de (16.10.2026 en toutes lettres), depuis m, "
            "et le texte suivant :\n        Bonjour {prénom du patient}, vous devez {1234,5} francs.\n"
            "Dans la langue du p :\n    Envoyer un courriel à « ana@exemple.ch », avec l'objet « R » suivi de 1,5, depuis m, "
            "et le texte suivant :\n        Bonjour {prénom du p}, vous devez {1234,5} francs.\n    Relancer p.\nRelancer p.\n"
            "Passer l'application en allemand.\nRelancer p.\n";
        COURRIEL(src, "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|R1.5|"
                      "Guten Tag Ana, Sie schulden 1'234.5 Franken.]"
                      "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|R1.5/Freitag, 16. Oktober 2026|"
                      "Guten Tag Ana, Sie schulden 1'234.5 Franken.]"
                      "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|R1,5/vendredi 16 octobre 2026|"
                      "Bonjour Ana, vous devez 1'234,5 francs.]"
                      "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|R1,5/vendredi 16 octobre 2026|"
                      "Guten Tag Ana, Sie schulden 1'234,5 Franken.]");
    }
    /* ruling 19 (sonde P4) : Afficher dans une action appelée depuis le bloc, au style allemand ; hors du bloc, le style
       d'avant, la date en toutes lettres d'un texte montré dans la langue de session */
    PROG(BLOC "Pour annoncer un n :\n    Afficher n.\n    Afficher « Merci » suivi de n suivi de (16.10.2026 en toutes lettres).\n"
              "Dans la langue d'« allemand » :\n    Annoncer 1234,5.\nAnnoncer 1234,5.\nPasser l'application en allemand.\n"
              "Annoncer 1234,5.",
         "1'234.5\nMerci1'234.5Freitag, 16. Oktober 2026\n1'234,5\nMerci1'234,5vendredi 16 octobre 2026\n"
         "1'234,5\nMerci1'234,5Freitag, 16. Oktober 2026");
    {   /* sonde Q1 : un échec à l'ouverture d'un écran (son texte calculé), dans une action appelée d'un essai du bloc ; l'écran
           reste sans ÉCRAN_FERMER : les portées mises de côté reviennent, le rattrapage et la suite du bloc en allemand */
        const char *src = BLOC "L'écran x montre :\n    le texte « a » suivi de (1 ÷ 0).\n"
                          "Pour montrer :\n    Ouvrir l'écran x.\n"
                          "Dans la langue d'« allemand » :\n    Essayer :\n        Montrer.\n    En cas d'échec :\n"
                          "        Afficher « Merci ».\n    Afficher « Merci ».\nAfficher « Merci ».\n";
        char *r = avec_pages(src, aucun, 0);
        SORTIE_VOIT(src, r, "Danke\nDanke\nMerci");
        free(r);
    }
    /* revue finale, ruling : une question, « la réponse à » ou une saisie posée à l'employé dans le bloc parle la langue de
       session, sa relance comprise ; le bloc reprend ensuite (« Danke », le style allemand) ; dehors, rien ne change */
    {
        static const char *const L[] = { "abc", "1234,5", "x", "7" };
        verifier_saisie(__LINE__, BLOC "Dans la langue d'« allemand » :\n    La t vaut la réponse en nombre à « Taille ? ».\n"
                                  "    Afficher « Merci ».\n    Afficher t.\nLa u vaut la réponse en nombre à « Taille ? ».\nAfficher u.",
                        L, 4, "Taille ? « abc » n'est pas un nombre. Tape « . » seul pour annuler.\nTaille ? Danke\n1'234.5\n"
                              "Taille ? « x » n'est pas un nombre.\nTaille ? 7");
    }
    {   /* annulée dans le bloc : l'échec en français, rattrapé dans le bloc ; la suite du bloc en allemand */
        static const char *const L[] = { "." };
        verifier_saisie(__LINE__, BLOC "Dans la langue d'« allemand » :\n    Essayer :\n        La t vaut la réponse à « Nom ? ».\n"
                                  "    En cas d'échec :\n        Afficher le motif de l'échec.\n    Afficher « Merci ».\nAfficher « Merci ».",
                        L, 1, "Nom ? Saisie annulée.\nDanke\nMerci");
    }
    {   /* le formulaire d'une saisie, neuve ou à nouveau : libellés et refus en français ; la suite du bloc en allemand */
        static const char *const L[] = { "abc", "12", "x", "13" };
        verifier_saisie(__LINE__, BLOC "Un patient, conservé, a : une taille (nombre).\n"
                                  "Dans la langue d'« allemand » :\n    Le p vaut un nouveau patient saisi.\n    Conserver p.\n"
                                  "    Afficher « Merci ».\n    Saisir à nouveau p.\n    Afficher la taille du p + 0,5.\n",
                        L, 4, "Taille ? « abc » n'est pas un nombre. Tape « . » seul pour annuler.\nTaille ? Danke\n"
                              "Taille [12] ? « x » n'est pas un nombre.\nTaille [12] ? 13.5");
    }
}
#undef BLOC

/* 3.143 : les mots fixes de la console suivent la langue de session que la machine lui dit */
static char invite_vue[256];
static char *lire_invite(void *contexte, Chaine *sortie, const char *invite) {
    (void)contexte; (void)sortie;
    snprintf(invite_vue, sizeof invite_vue, "%s", invite);
    return grym_dupliquer("x");
}
static int valider_une_fois(void *contexte, size_t k, char **message) {
    int *deja = contexte;
    (void)k;
    if (*deja) return 0;
    *deja = 1;
    *message = grym_dupliquer("Nein.");
    return 1;
}
static void essai_console_langue(const char *code, const char *invite_attendue, const char *annonce_attendue) {
    Console c;
    memset(&c, 0, sizeof c);
    c.lire = lire_invite;
    Interface i = console_interface(&c);
    if (code) i.langue(i.contexte, code);
    Champ champ;
    memset(&champ, 0, sizeof champ);
    champ.libelle = "Nom";
    champ.valeur = "Ana";
    champ.videable = 1;
    Chaine sortie = {0};
    size_t arret = 0;
    int deja = 0;
    i.formulaire(i.contexte, &sortie, &champ, 1, &arret, valider_une_fois, &deja);
    total++;
    char *s = chaine_rendre(&sortie);
    char attendu[256];
    snprintf(attendu, sizeof attendu, "Nein.%s\n", annonce_attendue);
    if (strcmp(invite_vue, invite_attendue) != 0 || strcmp(s, attendu) != 0) {
        echecs++;
        printf("ÉCHEC (console %s) : invite « %s » (attendu « %s »), sortie « %s »\n", code ? code : "(aucune)", invite_vue, invite_attendue, s);
    }
    free(s);
    free(champ.ligne);
}

int main(void) {
#ifdef _WIN32
    _putenv_s("GRYM_LANGUE", "");   /* l'essai ne dépend pas de l'environnement de l'appelant */
#else
    { extern int unsetenv(const char *); unsetenv("GRYM_LANGUE"); }
#endif
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    essai_console_langue(NULL, "Nom [Ana] (- pour vider) ?", " Tape \xC2\xAB . \xC2\xBB seul pour annuler.");
    essai_console_langue("de", "Nom [Ana] (- zum Leeren) ?", " Nur \xE2\x80\x9E.\xE2\x80\x9C eingeben, um abzubrechen.");
    essai_console_langue("en", "Nom [Ana] (- to clear) ?", " Type just \xE2\x80\x9C.\xE2\x80\x9D to cancel.");

    /* --- Décimal exact (§ 3.2) --- */
    CALC("1,1 + 2,2", "3,3");
    CALC("0,1 + 0,2", "0,3");
    CALC("12,50 × 3", "37,50");
    CALC("100 − 100,00", "0,00");
    CALC("0,5 × 0,5", "0,25");
    CALC("1 − 3", "−2");
    CALC("−0", "0");
    CALC("1'234'567,891", "1'234'567,891");
    CALC("−1'000", "−1000");   /* un entier de quatre chiffres ne se groupe pas (§ 4.1) */
    CALC("999 + 1", "1000");
    CALC("9999 + 1", "10'000");   /* à partir de cinq chiffres, il se groupe */
    CALC("1000,00", "1'000,00");   /* un montant, avec décimales, aussi */
    CALC("123456", "123'456");
    CALC("0,001", "0,001");
    CALC("99999999999999999999 + 1", "100'000'000'000'000'000'000");

    /* --- Division --- */
    CALC("1 ÷ 3", "0,3333333333333333333333333333");
    CALC("2 ÷ 3", "0,6666666666666666666666666667");
    CALC("10 ÷ 3", "3,333333333333333333333333333");
    CALC("1 ÷ 7 × 7", "1,0000000000000000000000000003");   /* ÷ arrondit, × reste exact */
    CALC("1 ÷ 8", "0,125");
    CALC("10 ÷ 4", "2,5");
    CALC("6 ÷ 3", "2");
    CALC("1,0 ÷ 2", "0,5");
    CALC("12,50 ÷ 5", "2,50");
    CALC("1 ÷ 1024", "0,0009765625");
    CALC("−7 ÷ 2", "−3,5");
    CALC("100 ÷ 0,5", "200");
    CALC("0 ÷ 5", "0");
    CALC("1 ÷ 0", "ERREUR 1:3 Division par zéro.");
    CALC("1 ÷ (2 − 2)", "ERREUR 1:3 Division par zéro.");

    /* --- Puissance (§ 3.1) --- */
    CALC("2 ^ 10", "1024");
    CALC("2 ^ −1", "0,5");
    CALC("2 ^ −2", "0,25");
    CALC("3 ^ −1", "0,3333333333333333333333333333");
    CALC("−2 ^ 2", "−4");
    CALC("(−2) ^ 2", "4");
    CALC("(−2) ^ 3", "−8");
    CALC("2 ^ 3 ^ 2", "512");
    CALC("2 ^ 2,0", "4");
    CALC("1,5 ^ 2", "2,25");
    CALC("0 ^ 0", "1");
    CALC("1 ^ 1000000000000", "1");
    CALC("(−1) ^ 1000000000001", "−1");
    CALC("0 ^ −1", "ERREUR 1:3 Division par zéro.");
    CALC("2 ^ 0,5", "~Exposant non entier");
    CALC("10 ^ 2000", "~Nombre trop grand");
    CALC("2 ^ 1000000000000", "~Nombre trop grand");

    /* --- Programmes --- */
    PROG("Remarque : premier programme GrymoiR\n"
         "Le prix unitaire vaut 12,50.\n"
         "La quantité vaut 3.\n"
         "Le total vaut prix unitaire × quantité.\n"
         "Le total devient total + 1'000.\n"
         "Afficher « Total à payer : » puis le total.",
         "Total à payer : 1'037,50");
    PROG("Le x vaut 1.\nLe x devient x + 1.\nLe x devient x × 10.\nAfficher x.", "20");
    PROG("Afficher « a ».\nAfficher 1 puis 2 puis « b ».", "a\n1 2 b");
    PROG("Afficher “Bonjour”.", "Bonjour");
    PROG("Le taux vaut 7,7.\nLe montant vaut 250.\nAfficher le montant × le taux ÷ 100.",
         "19,25");
    PROG("Le x vaut 5.\nAfficher x.\nLe y vaut x ÷ 0.\nAfficher y.", "ERREUR 3:13 Division par zéro.");

    /* --- Conditions (grammaire, § 5) --- */
    PROG("Le x vaut 5.\nSi x > 3, afficher « grand ». Sinon, afficher « petit ».", "grand");
    PROG("Le x vaut 2.\nSi x > 3, afficher « grand ». Sinon, afficher « petit ».", "petit");
    PROG("Afficher 1,0 = 1 puis 2 > 3 puis 0 est nul puis −1 est négatif puis 0 est positif.",
         "vrai faux vrai vrai faux");
    PROG("Afficher 3 ≤ 3 puis 3 < 3 puis 3 ≥ 4 puis 3 ≠ 3,00 puis 2 n'est pas inférieur à 1.",
         "vrai faux faux faux vrai");
    PROG("Afficher vrai et faux puis vrai ou faux puis (faux ou faux) et vrai.",
         "faux vrai faux");
    PROG("Le t vaut vrai.\nLe u vaut vrai.\nAfficher t = u puis t ≠ u.", "vrai faux");
    PROG("Le total vaut 120.\nLe rabais vaut 0.\n"
         "Si le total est supérieur à 100 :\n    Le rabais devient 10.\n"
         "Sinon si le total est supérieur ou égal à 50 :\n    Le rabais devient 5.\n"
         "Afficher le rabais.", "10");
    PROG("Le total vaut 70.\nLe rabais vaut 0.\n"
         "Si le total est supérieur à 100 :\n    Le rabais devient 10.\n"
         "Sinon si le total est supérieur ou égal à 50 :\n    Le rabais devient 5.\n"
         "Afficher le rabais.", "5");
    PROG("Le total vaut 10.\nLe rabais vaut 0.\n"
         "Si le total est supérieur à 100 :\n    Le rabais devient 10.\n"
         "Sinon si le total est supérieur ou égal à 50 :\n    Le rabais devient 5.\n"
         "Afficher le rabais.", "0");
    PROG("Le x vaut 5.\nSi x > 0 :\n  Si x > 3 :\n    Afficher 1.\n  Sinon :\n    Afficher 2.\n  Afficher 3.\n"
         "Afficher 4.", "1\n3\n4");
    /* court-circuit : le second membre n'est pas calculé */
    PROG("Le x vaut 0.\nSi x ≠ 0 et 1 ÷ x > 1, afficher 1. Sinon, afficher 2.", "2");
    PROG("Le x vaut 0.\nSi x = 0 ou 1 ÷ x > 1, afficher 3.", "3");
    PROG("Le t vaut 2 > 1.\nSi le t, afficher « oui ».\nAfficher le t est faux.", "oui\nfaux");
    PROG("Le [frais et port] vaut 7,50.\nAfficher [frais et port] × 2.", "15,00");
    /* erreurs d'exécution */
    PROG("Le x vaut 3.\nSi x, afficher 1.", "ERREUR 2:4 Condition ni vraie ni fausse : la valeur est un nombre.");
    PROG("Le t vaut vrai.\nAfficher t + 1.", "~ADDITION impossible : un des opérandes est un booléen.");
    PROG("Le t vaut vrai.\nLe u vaut faux.\nAfficher t < u.", "~Seuls deux nombres ou deux dates se comparent par ordre");
    PROG("Le t vaut vrai.\nAfficher 1 = t.", "~Comparaison impossible entre un nombre et un booléen.");
    PROG("Le t vaut 3.\nAfficher t et vrai.", "~Condition ni vraie ni fausse");

    /* --- Formules (grammaire, § 9 ; docs/vm.md, § 3) --- */
    PROG("Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré de 7 puis le carré de −1,5.", "49 2,25");
    PROG("La moyenne d'un premier nombre et d'un second nombre vaut (premier nombre + second nombre) ÷ 2.\n"
         "Afficher la moyenne de 4 et de 6 puis la moyenne de 1 et de 2.", "5 1,5");
    PROG("La valeur absolue d'un nombre :\n    Si nombre est négatif, rendre −nombre.\n    Rendre nombre.\n"
         "Afficher la valeur absolue de −5 puis la valeur absolue de 3.", "5 3");
    PROG("La factorielle d'un nombre :\n    Si nombre ≤ 1, rendre 1.\n    Rendre nombre × la factorielle de (nombre − 1).\n"
         "Afficher la factorielle de 20.", "2'432'902'008'176'640'000");
    PROG("Le carré d'un nombre vaut nombre × nombre.\nLa somme des carrés d'un a et d'un b vaut carré de a + carré de b.\n"
         "Afficher la somme des carrés de 3 et de 4.", "25");
    PROG("Le double d'un nombre :\n    Le résultat vaut nombre × 2.\n    Le résultat devient résultat + 0.\n"
         "    Rendre résultat.\nAfficher le double de 21.", "42");
    PROG("Le total vaut 0.\nPour ajouter un montant :\n    Le total devient total + montant.\n"
         "Ajouter 5.\nAjouter 2,50.\nAfficher le total.", "7,50");
    PROG("Pour saluer :\n    Afficher « Bonjour ».\nSaluer.\nSaluer.", "Bonjour\nBonjour");
    /* § 9.2 : un argument logique entre parenthèses (2.38 ; avant, « Parenthèse fermante manquante ») */
    PROG("Pour montrer un a et un b et un c :\n    Afficher a puis b puis c.\nLe f vaut 3.\nLe p vaut 10.\n"
         "Montrer 1 et 2 et (le f > 1 et le p ≤ 15).\nMontrer (f = 3 ou p = 0) et (f + 1) × 2 et (f > 5).",
         "1 2 vrai\nvrai 8 faux");
    PROG("Pour payer un montant et une remise :\n    Afficher montant − remise.\nPayer 10 et 2.", "8");
    PROG("Le compteur vaut 0.\nPour compter un nombre :\n    Si nombre > 0 :\n        Le compteur devient compteur + 1.\n"
         "        Compter nombre − 1.\nCompter 50.\nAfficher le compteur.", "50");
    PROG("La boucle d'un nombre vaut la boucle de nombre + 1.\nAfficher la boucle de 1.",
         "~Trop d'appels imbriqués : plus de 1000.");
    PROG("L'inverse d'un nombre vaut 1 ÷ nombre.\nAfficher 1.\nAfficher l'inverse de 0.", "ERREUR 1:30 Division par zéro.");
    /* une action qui échoue n'écrit rien (charte, art. 7) */
    PROG("Le total vaut 1.\nPour casser :\n    Le total devient 99.\n    Le total devient total ÷ 0.\nCasser.",
         "ERREUR 4:28 Division par zéro.");

    /* --- Boucles et Selon (grammaire, § 10) --- */
    PROG("Le x vaut 3.\nTant que x > 0 :\n    Afficher x.\n    Le x devient x − 1.", "3\n2\n1");
    PROG("Répéter 3 fois, afficher « Bip ».", "Bip\nBip\nBip");
    PROG("Répéter 0 fois, afficher « jamais ».\nAfficher « fin ».", "fin");
    PROG("Répéter 2,00 fois, afficher 1.", "1\n1");
    PROG("Répéter 2,5 fois, afficher 1.",
         "ERREUR 1:9 Nombre de tours invalide : un entier positif ou nul est attendu, pas 2,5.");
    PROG("Répéter −1 fois, afficher 1.", "~pas −1");
    PROG("Pour chaque mois de 1 à 4, afficher mois.", "1\n2\n3\n4");
    PROG("Pour chaque n de 3 à 1, afficher n.", "3\n2\n1");
    PROG("Pour chaque n de 1 à 1, afficher n.", "1");
    PROG("Pour chaque n de 1 à 10 par pas de 4, afficher n.", "1\n5\n9");
    PROG("Pour chaque n de 10 à 1 par pas de −4, afficher n.", "10\n6\n2");
    PROG("Pour chaque n de 1 à 3 par pas de −1, afficher n.\nAfficher « rien ».", "rien");
    PROG("Le total vaut 0.\nPour chaque t de 0 à 1 par pas de 0,1, le total devient total + 1.\nAfficher le total.", "11");
    PROG("Pour chaque t de 0 à 0,5 par pas de 0,25, afficher t.", "0\n0,25\n0,50");
    PROG("Pour chaque n de 1 à 3 par pas de 0, afficher n.", "ERREUR 1:1 Pas nul : la boucle ne finirait jamais.");
    PROG("Pour chaque i de 1 à 5 :\n    Si i = 2, passer au tour suivant.\n    Si i = 4, sortir de la boucle.\n    Afficher i.",
         "1\n3");
    PROG("Le x vaut 0.\nTant que vrai :\n    Le x devient x + 1.\n    Si x = 3, sortir de la boucle.\nAfficher x.", "3");
    PROG("Le x vaut 0.\nTant que x < 5 :\n    Le x devient x + 1.\n    Si x < 3, passer au tour suivant.\n    Afficher x.",
         "3\n4\n5");
    PROG("Le n vaut 3.\nRépéter n fois :\n    Le n devient n + 1.\n    Si n > 10, sortir de la boucle.\nAfficher n.", "6");
    /* boucles imbriquées : Sortir ne quitte que la plus proche */
    PROG("Pour chaque i de 1 à 3 :\n    Pour chaque j de 1 à 3 :\n        Si j > i, sortir de la boucle.\n"
         "        Afficher i × 10 + j.", "11\n21\n22\n31\n32\n33");
    PROG("La somme d'un n :\n    Le total vaut 0.\n    Pour chaque i de 1 à n, le total devient total + i.\n"
         "    Rendre total.\nAfficher la somme de 100.", "5050");
    PROG("Le x vaut 7.\nSelon x :\n    Cas 1 ou 2 :\n        Afficher « un ou deux ».\n    Cas de 3 à 9 :\n"
         "        Afficher « chiffre ».\n    Autrement :\n        Afficher « autre ».", "chiffre");
    PROG("Le x vaut 10.\nSelon x :\n    Cas négatif, afficher « négatif ».\n    Cas supérieur ou égal à 10, afficher « grand ».\n"
         "    Cas 10, afficher « jamais atteint ».", "grand");
    PROG("Le x vaut 2.\nSelon x :\n    Cas 1, afficher 1.\nAfficher « fin ».", "fin");
    PROG("Le t vaut vrai.\nSelon le t :\n    Cas vrai, afficher « oui ».\n    Cas faux, afficher « non ».", "oui");
    PROG("Le carré d'un n vaut n × n.\nSelon le carré de 3 :\n    Cas 9, afficher « neuf ».", "neuf");
    PROG("Le x vaut 1.\nSelon x :\n    Cas vrai, afficher 1.", "~Comparaison impossible entre un nombre et un booléen.");
    /* interruption (Ctrl+C) : l'exécution s'arrête au premier saut arrière */
    {
        grym_interruption = 1;
        PROG("Le x vaut 0.\nTant que vrai, le x devient x + 1.", "~Interrompu (Ctrl+C).");
        grym_interruption = 0;
    }

    /* --- Objets (grammaire, § 13) --- */
    PROG("Un client a :\n    un nom,\n    un solde.\nLe c vaut un nouveau client :\n    Le nom vaut « Dupont ».\n"
         "    Le solde vaut 100.\nLe solde du c devient solde du c − 30.\nAfficher le nom du c puis le solde du c puis c.",
         "Dupont 70 un client");
    PROG("Un client a : un solde.\nPour créditer un client et un montant :\n    Le solde du client devient solde du client + montant.\n"
         "Le solde initial d'un client vaut solde du client × 2.\nLe c vaut un nouveau client :\n    Le solde vaut 5.\n"
         "Créditer c et 10.\nAfficher solde du c puis solde initial de c.", "15 30");
    PROG("Un client a : un nom.\nLe a vaut un nouveau client.\nLe b vaut a.\nLe c vaut un nouveau client.\n"
         "Afficher a = b puis a = c puis a ≠ c.", "vrai faux vrai");
    PROG("Un client a : un nom.\nLe b vaut un nouveau client.\nLe nom du b devient « x ».\nLe a vaut b.\n"
         "Le nom du a devient « y ».\nAfficher nom du b.", "y");
    PROG("Un client a : un solde.\nLe c vaut un nouveau client.\nAfficher le solde du c.",
         "ERREUR 3:10 Le champ « solde » n'a pas de valeur.");
    PROG("Un client a : un nom.\nUne facture a : un montant.\nLe c vaut un nouveau client.\nAfficher montant du c.",
         "ERREUR 4:10 Un client n'a pas de champ « montant ».");
    PROG("Un client a : un nom.\nLe x vaut 3.\nAfficher le nom du x.",
         "ERREUR 3:10 « nom » : la valeur n'est pas un objet, c'est un nombre.");
    PROG("Un nœud a : un suivant, une valeur.\nLe premier vaut un nouveau nœud :\n    La valeur vaut 1.\n"
         "Le courant vaut premier.\nPour chaque i de 2 à 5 :\n    Le suivant du courant devient un nouveau nœud :\n"
         "        La valeur vaut i.\n    Le courant devient suivant du courant.\n"
         "Afficher valeur du suivant du suivant du premier.", "3");

    /* --- Boucle interactive : une saisie ratée n'a aucun effet (§ 3.3, docs/vm.md § 6) --- */
    {
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        const char *saisies[] = { "Le a vaut 1.", "Le a devient 5. Le b vaut 1 ÷ 0.", "a", "b",
                                  "Le a devient a + 1. Le a devient a × 10. Le a devient a ÷ 0.", "a",
                                  "Si vrai :\n    Le a devient 7.\n    Le a devient a ÷ 0.", "a" };
        const char *attendus[] = { "", "~Division par zéro", "1", "~« b » inconnu",
                                   "~Division par zéro", "1", "~Division par zéro", "1" };
        /* Comme la boucle de grym : la machine annule ses écritures, la portée est restaurée. */
        for (int i = 0; i < 8; i++) {
            Portee *sp = portee_cloner(p);
            char *r = executer_source(p, m, saisies[i], 1);
            int echec = strncmp(r, "ERREUR", 6) == 0;
            int ok = attendus[i][0] == '~' ? strstr(r, attendus[i] + 1) != NULL
                                            : strcmp(r, attendus[i]) == 0;
            if (echec) { portee_detruire(p); p = sp; } else portee_detruire(sp);
            if (!ok) { signaler(__LINE__, saisies[i], attendus[i], r); free(r); break; }
            free(r);
        }
        machine_detruire(m);
        portee_detruire(p);
    }

    /* --- Héritage --- */
    PROG("Une personne a : un nom.\nUn membre est une personne.\nUn membre a : une licence.\n"
         "Le m vaut un nouveau membre :\n    Le nom vaut « Ana ».\n    La licence vaut 42.\n"
         "Le nom du m devient « Anna ».\nAfficher nom du m puis licence du m puis m.", "Anna 42 un membre");
    PROG("Un objet a : un nom.\nUn outil est un objet. Un outil a : un usage.\nUn marteau est un outil. Un marteau a : un poids.\n"
         "Le h vaut un nouveau marteau :\n    Le nom vaut « M ».\n    L'usage vaut « clouer ».\n    Le poids vaut 2.\n"
         "Afficher nom du h puis usage du h puis poids du h.", "M clouer 2");
    PROG("Une personne a : un nom.\nUn membre est une personne.\nUn invité est une personne.\n"
         "Pour saluer une personne :\n    Afficher « Bonjour » puis nom de personne.\n"
         "Le m vaut un nouveau membre :\n    Le nom vaut « Ana ».\nLe i vaut un nouvel invité :\n    Le nom vaut « Bo ».\n"
         "Saluer m.\nSaluer i.", "Bonjour Ana\nBonjour Bo");
    PROG("Une personne a : un nom.\nUne ville a : un nom.\nUn membre est une personne. Un membre a : une ville.\n"
         "Le m vaut un nouveau membre.\nLa ville du m devient une nouvelle ville :\n    Le nom vaut « Bulle ».\n"
         "Afficher nom de la ville du m.", "Bulle");

    /* --- Méthodes : la version la plus précise, selon la classe réelle --- */
    PROG("Une personne a : un nom.\nUn membre est une personne. Un membre a : une licence.\nUn invité est une personne.\n"
         "Pour saluer une personne :\n    Afficher « Bonjour » puis nom de la personne.\n"
         "Pour saluer un membre :\n    Afficher « Salut » puis nom du membre puis licence du membre.\n"
         "La description d'une personne vaut « personne ».\nLa description d'un invité vaut « invité ».\n"
         "Le m vaut un nouveau membre :\n    Le nom vaut « Ana ».\n    La licence vaut 7.\n"
         "Le i vaut un nouvel invité :\n    Le nom vaut « Bo ».\nSaluer m.\nSaluer i.\n"
         "Afficher la description de m puis la description de i.",
         "Salut Ana 7\nBonjour Bo\npersonne invité");
    PROG("Un objet a : un nom.\nUn outil est un objet.\nUn marteau est un outil.\n"
         "Le poids d'un objet vaut 1.\nLe poids d'un outil vaut 2.\nLe h vaut un nouveau marteau.\nAfficher poids de h.", "2");
    PROG("Une personne a : un nom.\nPour saluer une personne :\n    Afficher 1.\nSaluer 3.",
         "ERREUR 4:1 « saluer » choisit sa version selon la classe de son premier argument : "
         "celui-ci n'est pas un objet, c'est un nombre.");
    PROG("Une personne a : un nom.\nUne ville a : un nom.\nPour saluer une personne :\n    Afficher 1.\n"
         "La v vaut une nouvelle ville.\nSaluer v.", "ERREUR 6:1 Aucune version de « saluer » pour une ville.");

    /* --- Aptitudes : champs apportés, versions, ordre de choix --- */
    PROG(APT_M "Un membre est une personne horodatée.\nUn membre a : une licence.\n"
         "Pour dater une chose horodatée :\n    La date de la chose devient « lundi ».\n"
         "Le m vaut un nouveau membre :\n    Le nom vaut « Ana ».\n    La licence vaut 3.\n"
         "Dater m.\nAfficher nom du m puis date du m puis licence du m.", "Ana lundi 3");
    PROG(APT_M "Un document est une chose horodatée et numérotée.\n"
         "Le d vaut un nouveau document :\n    La date vaut 1.\n    Le numéro vaut 2.\nAfficher date du d puis numéro du d puis d.",
         "1 2 un document");
    /* la classe l'emporte sur ses aptitudes, qui l'emportent sur la classe parente */
    PROG(APT_M "Un employé est une personne horodatée.\nUn cadre est un employé.\n"
         "La sorte d'une personne vaut « personne ».\nLa sorte d'une chose horodatée vaut « horodatée ».\n"
         "La sorte d'un cadre vaut « cadre ».\n"
         "Le e vaut un nouvel employé.\nLe c vaut un nouveau cadre.\nLa p vaut une nouvelle personne.\n"
         "Afficher sorte de e puis sorte de c puis sorte de p.", "horodatée cadre personne");
    PROG(APT_M "Un membre est une personne horodatée et numérotée.\n"
         "Pour décrire une chose horodatée :\n    Afficher 1.\nPour décrire une chose numérotée :\n    Afficher 2.\n"
         "Pour décrire un membre :\n    Afficher 3.\nLe m vaut un nouveau membre.\nDécrire m.", "3");

    /* --- Dates (§ 14) --- */
    PROG("La facture vaut 21.09.2026.\nL'échéance vaut facture + 30.\n"
         "Afficher échéance puis échéance − facture puis facture − 5 puis 1 + facture.",
         "21.10.2026 30 16.09.2026 22.09.2026");
    PROG("Afficher 29.02.2024 + 365 puis 28.02.2023 + 1 puis 31.12.2026 + 1 puis 01.03.2024 − 1.",
         "28.02.2025 01.03.2023 01.01.2027 29.02.2024");
    PROG("Afficher 01.01.2027 − 01.01.2026 puis 01.01.2025 − 01.01.2024 puis 01.01.2026 − 21.09.2026.",
         "365 366 −263");
    PROG("Afficher 21.09.2026 + 3,00 puis 21.09.2026 < 22.09.2026 puis 21.09.2026 = 21.09.2026 puis 1.3.2026.",
         "24.09.2026 vrai vrai 01.03.2026");
    PROG("Pour chaque j de 30.12.2026 à 02.01.2027, afficher j.", "30.12.2026\n31.12.2026\n01.01.2027\n02.01.2027");
    PROG("Pour chaque j de 03.01.2026 à 01.01.2026, afficher j.", "03.01.2026\n02.01.2026\n01.01.2026");
    PROG("Pour chaque j de 01.01.2026 à 15.01.2026 par pas de 7, afficher j.", "01.01.2026\n08.01.2026\n15.01.2026");
    PROG("Le jour vaut 14.07.2026.\nSelon jour :\n    Cas de 01.07.2026 à 31.08.2026, afficher « été ».\n"
         "    Autrement, afficher « autre ».", "été");
    PROG("Afficher aujourd'hui = aujourd'hui puis aujourd'hui > 01.01.2026.", "vrai vrai");
    /* Mois, années, semaines, jours (§ 14.2) : ramenés au dernier jour du mois */
    PROG("La d vaut 31.01.2026.\nAfficher d + 1 mois puis d + 1 mois − 1 mois puis d + 13 mois puis d + −1 mois.",
         "28.02.2026 28.01.2026 28.02.2027 31.12.2025");
    PROG("Afficher 31.01.2024 + 1 mois puis 29.02.2028 + 1 an puis 29.02.2028 − 4 ans puis 15.03.2026 + 2 années.",
         "29.02.2024 28.02.2029 29.02.2024 15.03.2028");
    PROG("Afficher 31.01.2026 + 2 semaines puis 31.01.2026 − 10 jours puis 31.01.2026 + 0 jour puis 31.01.2026 + 3,00 mois.",
         "14.02.2026 21.01.2026 31.01.2026 30.04.2026");
    PROG("Le n vaut 3.\nAfficher 31.01.2026 + n mois puis 31.01.2026 + 2 × n mois puis 31.01.2026 + (n + 1) mois.",
         "30.04.2026 31.07.2026 31.05.2026");
    PROG("Afficher l'année de 21.09.2026 + 10 ans puis l'année de 21.09.2026 − 1 an.", "2036 2025");
    /* Arrondi (§ 3.4) : au plus proche, la moitié loin de zéro ; vers le bas, vers le haut, au pair */
    PROG("Le brut vaut 12,35.\nAfficher l'arrondi de brut × 1,081 à 0,05.", "13,35");
    PROG("Afficher l'arrondi de 2,5 à 1 puis l'arrondi de −2,5 à 1 puis l'arrondi de 2,49 à 1.", "3 −3 2");
    PROG("Afficher l'arrondi de 2,5 à 1 au pair puis l'arrondi de 3,5 à 1 au pair puis l'arrondi de 2,25 à 0,1 au pair.",
         "2 4 2,2");
    PROG("Afficher l'arrondi de 2,1 à 1 vers le haut puis l'arrondi de −2,1 à 1 vers le haut.", "3 −2");
    PROG("Afficher l'arrondi de 2,9 à 1 vers le bas puis l'arrondi de −2,1 à 1 vers le bas.", "2 −3");
    PROG("Afficher l'arrondi de 1234,5678 à 0,01 puis l'arrondi de 1234 à 100 puis l'arrondi de 0,001 à 0,01.",
         "1'234,57 1200 0,00");
    PROG("Afficher l'arrondi de 1 ÷ 3 à 0,01 puis l'arrondi de 7,03 à 0,05 puis l'arrondi de 7,024 à 0,05.",
         "0,33 7,05 7,00");
    PROG("Le pas vaut 0,05.\nLe brut vaut 2,02.\nAfficher l'arrondi du brut au pas + 1.", "3,00");
    PROG("Afficher l'arrondi de 0,4 à 1 = 0 puis l'arrondi de 10 ÷ 4 à 1 × 2.", "vrai 6");
    PROG("L'arrondi d'un nombre vaut nombre + 1.\nAfficher l'arrondi de 3.", "4");
    PROG("Un x a : un arrondi.\nLe o vaut un nouveau x :\n    L'arrondi vaut 4.\nAfficher l'arrondi de o.", "4");
    PROG("Afficher l'arrondi de 3 à 0.", "ERREUR 1:10 Un arrondi se fait à un pas positif (0,05, 1, 10…), pas à 0.");
    PROG("Afficher l'arrondi de 3 à −1.", "ERREUR 1:10 Un arrondi se fait à un pas positif (0,05, 1, 10…), pas à −1.");
    PROG("Afficher l'arrondi de « a » à 1.", "ERREUR 1:10 On n'arrondit qu'un nombre, pas un texte.");
    PROG("Afficher l'arrondi de 2 à « a ».", "ERREUR 1:10 Le pas d'un arrondi est un nombre, pas un texte.");
    /* Appeler une autre version (§ 13.8) */
    PROG("Une personne a : un nom.\nUn membre est une personne.\nUn membre a : une licence.\nUn cadet est un membre.\nUne ville a : un nom.\n" "Pour saluer une personne :\n    Afficher « Bonjour » puis nom de la personne.\n"
         "Pour saluer un membre :\n    Saluer le membre comme une personne.\n    Afficher « Licence : » puis licence du membre.\n"
         "Le titre d'une personne vaut « M. » suivi de nom de la personne.\n"
         "Le titre d'un membre vaut « membre » suivi du titre du membre comme une personne.\n"
         "Le c vaut un nouveau cadet :\n    Le nom vaut « Noé ».\n    La licence vaut « A-1 ».\n"
         "Saluer c.\nAfficher le titre de c puis le titre de c comme une personne.\nSaluer c comme une personne.",
         "Bonjour Noé\nLicence : A-1\nmembreM.Noé M.Noé\nBonjour Noé");
    PROG("Une personne a : un nom.\nUn membre est une personne.\nUn membre a : une licence.\nUn cadet est un membre.\nUne ville a : un nom.\n" "Pour saluer une personne :\n    Afficher 1.\nLe v vaut une nouvelle ville :\n    Le nom vaut « Bulle ».\n"
         "Saluer v comme une personne.", "ERREUR 10:1 « saluer » comme une personne : une ville n'en est pas une.");
    PROG("Une personne a : un nom.\nUn membre est une personne.\nUn membre a : une licence.\nUn cadet est un membre.\nUne ville a : un nom.\n" "Pour saluer une personne :\n    Afficher 1.\nLe p vaut une nouvelle personne :\n    Le nom vaut « a ».\n"
         "Saluer p comme un membre.", "ERREUR 10:1 « saluer » comme un membre : une personne n'en est pas un.");
    PROG("Une personne a : un nom.\nUn membre est une personne.\nUn membre a : une licence.\nUn cadet est un membre.\nUne ville a : un nom.\n" "Pour saluer un membre :\n    Afficher 1.\nLe c vaut un nouveau cadet :\n    Le nom vaut « a ».\n"
         "    La licence vaut « b ».\nSaluer c comme une personne.", "ERREUR 11:1 Aucune version de « saluer » pour une personne.");
    PROG("Pour saluer :\n    Afficher 1.\nUne personne a : un nom.\nSaluer comme une personne.",
         "ERREUR 4:8 « saluer » n'est pas une méthode : « comme une personne » ne choisit aucune version (§ 13.6).");
    /* Ensembles (§ 13.9) */
    PROG("Les couleurs valent « rouge », « vert » et « bleu ».\nLes couleurs gagnent « rouge ».\nLes couleurs gagnent « jaune ».\n"
         "Les couleurs perdent « vert ».\nAfficher les couleurs puis le nombre de couleurs.\n"
         "Afficher les couleurs jointes par « / ».\nSi « bleu » est parmi les couleurs, afficher « oui ».\n"
         "Si « vert » n'est pas parmi les couleurs, afficher « plus de vert ».\n",
         "rouge, bleu, jaune 3\nrouge/bleu/jaune\noui\nplus de vert");
    PROG("Les couleurs valent « a » et « b ».\nLes autres valent les couleurs.\nLes autres gagnent « c ».\n"
         "Afficher le nombre de couleurs puis le nombre d'autres.\nPour chaque couleur parmi les autres, afficher couleur.\n"
         "Les vides valent un ensemble vide.\nAfficher le nombre de vides.\nLes vides deviennent 1, 2 et 2,0.\nAfficher les vides.",
         "2 3\na\nb\nc\n0\n1, 2");
    PROG("Une personne a : un nom.\nLes invités valent un ensemble vide.\nPour chaque n de 1 à 3 :\n"
         "    Le p vaut une nouvelle personne :\n        Le nom vaut « P » suivi de n.\n    Les invités gagnent p.\n"
         "    Les invités gagnent p.\nAfficher le nombre d'invités.\nPour chaque invité parmi les invités, afficher nom de invité.",
         "3\nP1\nP2\nP3");
    PROG("Le total d'un nombre vaut nombre.\nLa somme de l'ensemble d'un n vaut n + 1.\nLes x valent 1.\nLes x valent 2.",
         "~« x » existe déjà");
    PROG("Les x valent 1.\nAfficher 3 est parmi les x.", "faux");
    /* « est parmi » hors d'un « dont » (3.19) : le champ multiple, la relation inverse, une liste calculée */
    PROG("Un genre, conservé, a :\n    un nom (texte), unique.\nUne œuvre, conservée, a :\n    un titre (texte), unique,\n"
         "    des genres (genre).\nLe baroque vaut un nouveau genre :\n    Le nom vaut « baroque ».\nConserver le baroque.\n"
         "Le sacré vaut un nouveau genre :\n    Le nom vaut « sacré ».\nConserver le sacré.\nLa m vaut une nouvelle œuvre :\n"
         "    Le titre vaut « Messe ».\nConserver la m.\nLes genres de m gagnent baroque.\n"
         "Si baroque est parmi les genres de m, afficher « oui ».\nSi sacré n'est pas parmi les genres de m, afficher « non ».\n"
         "Si sacré est parmi les genres de m, afficher « faux ».\nSi m est parmi les œuvres de baroque, afficher « inverse ».\n"
         "Si m n'est pas parmi les œuvres de sacré, afficher « pas inverse ».\n"
         "Le t vaut le texte suivant :\n    un\n    deux\nSi « deux » est parmi les lignes de t, afficher « ligne ».\n"
         "Si « trois » n'est pas parmi les lignes de t, afficher « pas ligne ».\nLes docs valent « a », « b ».\n"
         "Si « a » est parmi les docs, afficher « liste ».",
         "oui\nnon\ninverse\npas inverse\nligne\npas ligne\nliste");
    PROG("Un genre, conservé, a :\n    un nom (texte), unique.\nUne œuvre, conservée, a :\n    un titre (texte), unique,\n"
         "    des genres (genre).\nLa m vaut une nouvelle œuvre :\n    Le titre vaut « Messe ».\nConserver la m.\n"
         "Si 3 est parmi les genres de m, afficher 1.", "ERREUR 9:10 « parmi » cherche un objet dans ces objets, pas un nombre.");
    PROG("Un genre, conservé, a :\n    un nom (texte), unique.\nUne œuvre, conservée, a :\n    un titre (texte), unique,\n"
         "    des genres (genre).\nLa m vaut 1.\nSi m est parmi les genres, afficher 1.",
         "ERREUR 7:20 « genres » est un champ multiple : de quel objet ? « est parmi les genres de p ».");
    /* « vrai » et « faux » en argument d'un calcul (3.19) */
    PROG("L'inverse d'un état :\n    Si état, rendre faux.\n    Rendre vrai.\nLe double d'un nombre vaut nombre × 2.\n"
         "Afficher l'inverse de vrai puis l'inverse de (faux) puis l'inverse de (2 > 1) puis le double de (3) + 1.", "faux vrai faux 7");
    PROG("Le t vaut 1.\nLes t deviennent 2.", "ERREUR 2:5 « t » n'est pas un ensemble.");
    /* Listes (§ 13.10) : doublons gardés, gagner à la fin, perdre la première occurrence, rangs */
    /* Gestes simulés dans un scénario (3.08) */
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique,\n    un pays (texte).\nL'écran de saisie montre :\n    un nom (texte),\n    un pays (« Suisse » ou « France »),\n    un bouton « Enregistrer », actif si le nom de l'écran est présent,\n    un bouton « Fermer ».\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n        Le pays vaut le pays de l'écran.\n    Conserver le p.\nQuand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nScénario « créer » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On choisit « Suisse » dans le pays de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « fait ».\nScénario « inactif » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « choix » :\n    On choisit « Italie » dans le pays de l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « oublié » :\n    On clique sur « Fermer » dans l'écran de saisie.\nScénario « choisir un objet » :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n        Le pays vaut « France ».\n    Conserver le p.\n    On choisit le p dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « mauvais écran » :\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran de saisie.\n", 1, "fait");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique,\n    un pays (texte).\nL'écran de saisie montre :\n    un nom (texte),\n    un pays (« Suisse » ou « France »),\n    un bouton « Enregistrer », actif si le nom de l'écran est présent,\n    un bouton « Fermer ».\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n        Le pays vaut le pays de l'écran.\n    Conserver le p.\nQuand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nScénario « créer » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On choisit « Suisse » dans le pays de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « fait ».\nScénario « inactif » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « choix » :\n    On choisit « Italie » dans le pays de l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « oublié » :\n    On clique sur « Fermer » dans l'écran de saisie.\nScénario « choisir un objet » :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n        Le pays vaut « France ».\n    Conserver le p.\n    On choisit le p dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « mauvais écran » :\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran de saisie.\n", 2, "ERREUR 30:5 Geste de la ligne 29 : « Enregistrer » est inactif dans l'écran de saisie : le geste ne peut pas se faire.");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique,\n    un pays (texte).\nL'écran de saisie montre :\n    un nom (texte),\n    un pays (« Suisse » ou « France »),\n    un bouton « Enregistrer », actif si le nom de l'écran est présent,\n    un bouton « Fermer ».\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n        Le pays vaut le pays de l'écran.\n    Conserver le p.\nQuand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nScénario « créer » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On choisit « Suisse » dans le pays de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « fait ».\nScénario « inactif » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « choix » :\n    On choisit « Italie » dans le pays de l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « oublié » :\n    On clique sur « Fermer » dans l'écran de saisie.\nScénario « choisir un objet » :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n        Le pays vaut « France ».\n    Conserver le p.\n    On choisit le p dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « mauvais écran » :\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran de saisie.\n", 3, "ERREUR 33:5 Geste de la ligne 32 : « Italie » n'est pas un choix de la zone « pays » de l'écran de saisie.");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique,\n    un pays (texte).\nL'écran de saisie montre :\n    un nom (texte),\n    un pays (« Suisse » ou « France »),\n    un bouton « Enregistrer », actif si le nom de l'écran est présent,\n    un bouton « Fermer ».\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n        Le pays vaut le pays de l'écran.\n    Conserver le p.\nQuand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nScénario « créer » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On choisit « Suisse » dans le pays de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « fait ».\nScénario « inactif » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « choix » :\n    On choisit « Italie » dans le pays de l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « oublié » :\n    On clique sur « Fermer » dans l'écran de saisie.\nScénario « choisir un objet » :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n        Le pays vaut « France ».\n    Conserver le p.\n    On choisit le p dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « mauvais écran » :\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran de saisie.\n", 4, "[Le geste de la ligne 35 n'a pas servi : aucun écran ne l'a reçu.]");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique,\n    un pays (texte).\nL'écran de saisie montre :\n    un nom (texte),\n    un pays (« Suisse » ou « France »),\n    un bouton « Enregistrer », actif si le nom de l'écran est présent,\n    un bouton « Fermer ».\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n        Le pays vaut le pays de l'écran.\n    Conserver le p.\nQuand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nScénario « créer » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On choisit « Suisse » dans le pays de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « fait ».\nScénario « inactif » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « choix » :\n    On choisit « Italie » dans le pays de l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « oublié » :\n    On clique sur « Fermer » dans l'écran de saisie.\nScénario « choisir un objet » :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n        Le pays vaut « France ».\n    Conserver le p.\n    On choisit le p dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « mauvais écran » :\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran de saisie.\n", 5, "supprimé");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique,\n    un pays (texte).\nL'écran de saisie montre :\n    un nom (texte),\n    un pays (« Suisse » ou « France »),\n    un bouton « Enregistrer », actif si le nom de l'écran est présent,\n    un bouton « Fermer ».\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n        Le pays vaut le pays de l'écran.\n    Conserver le p.\nQuand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nScénario « créer » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On choisit « Suisse » dans le pays de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « fait ».\nScénario « inactif » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « choix » :\n    On choisit « Italie » dans le pays de l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « oublié » :\n    On clique sur « Fermer » dans l'écran de saisie.\nScénario « choisir un objet » :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n        Le pays vaut « France ».\n    Conserver le p.\n    On choisit le p dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « mauvais écran » :\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran de saisie.\n", 6, "ERREUR 48:5 Le geste de la ligne 47 attendait l'écran liste ; c'est l'écran de saisie qui est ouvert.");
    /* « , qui ferme l'écran » (3.22) : le bouton ferme son écran, après sa confirmation, sans événement écrit */
    SCENARIO("L'écran de saisie montre :\n    un nom (texte),\n    un bouton « Fermer », qui ferme l'écran, à confirmer par « Sûr ? » si l'écran est modifié.\n"
             "Quand on ferme l'écran de saisie :\n    Afficher « fermé ».\n"
             "Scénario « s » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On clique sur « Fermer » dans l'écran de saisie.\n"
             "    On confirme.\n    Ouvrir l'écran de saisie.\n    Afficher « après ».", 1, "fermé\naprès");
    PROG("L'écran x montre :\n    un bouton « Fermer », qui ferme l'écran.\nQuand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.",
         "ERREUR 2:5 Le bouton « Fermer » de l'écran « x » ferme déjà l'écran (« qui ferme l'écran ») : retire son « Quand on clique sur « Fermer » dans l'écran x : », ou retire « qui ferme l'écran ».");
    PROG("L'écran x montre :\n    un bouton « OK », qui ferme l'écran, qui ferme l'écran.", "ERREUR 2:42 « qui ferme l'écran » est déjà dit.");

    /* L'écran d'un objet (3.25) : « , pour un salarié, », les zones liées par leur nom, « Ouvrir l'écran … pour s. »,
     * « Enregistrer le salarié de l'écran. », « qui enregistre et ferme l'écran ». Les refus de l'analyse ici ; les
     * parcours dans tests/ecran-objet (les scénarios d'un programme entier). */
    /* 3.29 : le titre calculé se lit après la naissance de la classe de l'écran : il lit l'objet de l'écran */
    PROG("Un barème, conservé, a :\n    une année (nombre entier).\n"
         "L'écran du barème, (\"Barème \" suivi de l'année du barème de l'écran), pour un barème, montre :\n    une année (nombre entier).\n"
         "Afficher « ok ».", "ok");
    /* 3.30 : « pour un nouvel acte : … » ; les refus */
    PROG("Un acte, conservé, a :\n    un code (texte).\nUn soin, conservé, a :\n    un nom (texte).\n"
         "L'écran de l'acte, pour un acte, montre :\n    un code (texte).\n"
         "Ouvrir l'écran de l'acte pour un nouveau soin :\n    Le nom vaut « x ».",
         "ERREUR 7:31 L'écran « de l'acte » montre un objet « acte » : « pour » ne reçoit pas un soin.");
    /* 3.31 : une zone d'écran ne masque pas un calcul du même nom ; « la période de l'écran » reste la zone */
    PROG("La période d'une année vaut année + 1.\nL'écran x montre :\n    une période (nombre), facultative.\n"
         "Quand on ouvre l'écran x :\n    La période de l'écran devient la période de 2026.\nAfficher la période de 2026.", "2027");
#define ECRAN_OBJET_E "Un salarié, conservé, a :\n    un nom (texte),\n    un courriel (texte), facultatif,\n    un taux (nombre).\n"
    PROG(ECRAN_OBJET_E "L'écran x, pour une salarié, montre :\n    un nom (texte).", "ERREUR 5:17 Accord : « pour un salarié ».");
    PROG(ECRAN_OBJET_E "L'écran x, pour un client, montre :\n    un nom (texte).", "ERREUR 5:20 « client » n'est pas une entité conservée : un écran montre un objet conservé, « pour un salarié ».");
    PROG(ECRAN_OBJET_E "L'écran x, pour un salarié, montre :\n    un taux (texte).", "ERREUR 6:5 La zone « taux » est (texte), le champ « taux » du salarié est (nombre) : écris la zone comme le champ, ou ajoute « , non lié ».");
    PROG(ECRAN_OBJET_E "L'écran x, pour un salarié, montre :\n    un courriel (texte).", "ERREUR 6:5 Le champ « courriel » du salarié est facultatif : sa zone aussi, « , facultatif ».");
    PROG(ECRAN_OBJET_E "L'écran x montre :\n    un nom (texte), non lié.", "ERREUR 6:21 « non lié » ne sert que dans un écran « pour un … » (3.25).");
    PROG(ECRAN_OBJET_E "L'écran x, pour un salarié, montre :\n    une remarque (texte), non liée.", "ERREUR 6:5 « non liée » : le salarié n'a pas de champ « remarque » ; retire « non liée ».");
    PROG(ECRAN_OBJET_E "L'écran x, pour un salarié, montre :\n    un nom (texte), non liée.", "ERREUR 6:25 Accord : « non lié ».");
    PROG(ECRAN_OBJET_E "L'écran x, pour un salarié, montre :\n    un salarié (texte).", "ERREUR 6:5 La zone « salarié » porte le nom de l'objet de l'écran (« pour un salarié ») : « le salarié de l'écran » le désigne déjà. Nomme la zone autrement.");
    PROG(ECRAN_OBJET_E "L'écran x montre :\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran x :\n    Ouvrir l'écran x pour 3.", "ERREUR 8:22 L'écran « x » ne montre pas d'objet : déclare-le « L'écran x, pour un …, montre : » (3.25).");
    PROG(ECRAN_OBJET_E "L'écran y, pour un salarié, montre :\n    un nom (texte).\nL'écran x montre :\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran x :\n    Ouvrir l'écran y pour « a ».", "ERREUR 10:27 L'écran « y » montre un objet « salarié » : « pour » ne reçoit pas une valeur (texte).");
    PROG(ECRAN_OBJET_E "L'écran x montre :\n    un bouton « OK », qui enregistre et ferme l'écran.", "ERREUR 6:23 « qui enregistre » demande un écran qui montre un objet : « L'écran du salarié, pour un salarié, montre : » (3.25).");
    /* 3.32 : un document reçoit un objet comme un écran */
    PROG(ECRAN_OBJET_E "Le document d, pour un salarié, montre :\n    le texte le nom du salarié de l'écran.\nAfficher « ok ».", "ok");
    PROG(ECRAN_OBJET_E "Le document d montre :\n    le texte « a ».\nOuvrir le document d pour 3.", "ERREUR 7:22 Le document « d » ne montre pas d'objet : déclare-le « Le document d, pour une …, montre : » (3.32).");
    PROG(ECRAN_OBJET_E "L'écran x, pour un salarié, montre :\n    un bouton « OK », qui enregistre et ferme l'écran, qui ferme l'écran.", "ERREUR 6:56 Ce bouton ferme déjà l'écran : un seul « qui … ».");
    PROG(ECRAN_OBJET_E "L'écran x, pour un salarié, montre :\n    un nom (texte),\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran x :\n    Enregistrer le nom de l'écran.", "ERREUR 9:5 « Enregistrer » attend l'objet de l'écran, « Enregistrer le salarié de l'écran. », ou un fichier : « Enregistrer la photo dans « copie.jpg ». ».");

    /* « On est le … » (3.21) : la date du jour d'un scénario, aussi pour un écran ouvert ensuite */
    SCENARIO("Scénario « s » :\n    On est le 15.03.2027.\n    Afficher aujourd'hui.\n    On est le (aujourd'hui + 17 jours).\n"
             "    Afficher aujourd'hui − 01.01.2027.", 1, "15.03.2027\n90");
    SCENARIO("L'écran x montre :\n    le texte « … »,\n    un bouton « OK ».\nQuand on ouvre l'écran x :\n    Afficher aujourd'hui.\n"
             "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\n"
             "Scénario « s » :\n    On est le 29.02.2028.\n    On clique sur « OK » dans l'écran x.\n    Ouvrir l'écran x.", 1, "29.02.2028");
    SCENARIO("Scénario « s » :\n    On est le « demain ».", 1, "ERREUR 2:5 « On est le … » attend une date : « On est le 15.03.2027. »");
    PROG("On est le 15.03.2027.", "ERREUR 1:1 Un geste (« On clique sur … ») s'écrit dans un scénario (§ 9.7).");

    /* « On voit l'erreur « … » » : le refus attendu d'un écran (3.19) */
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran de saisie montre :\n    un nom (texte),\n    un bouton « Enregistrer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Si le nom de l'écran = « Zut », refuser « Pas de Zut ici. ».\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n    Conserver le p.\nScénario « refus attendu » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « refusé ».\nScénario « zone obligatoire » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « obligatoire » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Afficher « vide refusé ».\nScénario « autre erreur » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Autre chose » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « erreur qui ne vient pas » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « refus sans attente » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n", 1, "refusé");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran de saisie montre :\n    un nom (texte),\n    un bouton « Enregistrer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Si le nom de l'écran = « Zut », refuser « Pas de Zut ici. ».\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n    Conserver le p.\nScénario « refus attendu » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « refusé ».\nScénario « zone obligatoire » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « obligatoire » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Afficher « vide refusé ».\nScénario « autre erreur » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Autre chose » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « erreur qui ne vient pas » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « refus sans attente » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n", 2, "vide refusé");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran de saisie montre :\n    un nom (texte),\n    un bouton « Enregistrer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Si le nom de l'écran = « Zut », refuser « Pas de Zut ici. ».\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n    Conserver le p.\nScénario « refus attendu » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « refusé ».\nScénario « zone obligatoire » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « obligatoire » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Afficher « vide refusé ».\nScénario « autre erreur » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Autre chose » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « erreur qui ne vient pas » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « refus sans attente » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n", 3, "ERREUR 27:5 Geste de la ligne 26 : l'écran de saisie a montré « Pas de Zut ici. », pas « Autre chose ».");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran de saisie montre :\n    un nom (texte),\n    un bouton « Enregistrer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Si le nom de l'écran = « Zut », refuser « Pas de Zut ici. ».\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n    Conserver le p.\nScénario « refus attendu » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « refusé ».\nScénario « zone obligatoire » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « obligatoire » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Afficher « vide refusé ».\nScénario « autre erreur » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Autre chose » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « erreur qui ne vient pas » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « refus sans attente » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n", 4, "ERREUR 32:5 Geste de la ligne 31 : l'écran de saisie n'a montré aucune erreur ; « Pas de Zut » était attendue.");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran de saisie montre :\n    un nom (texte),\n    un bouton « Enregistrer ».\nQuand on clique sur « Enregistrer » dans l'écran de saisie :\n    Si le nom de l'écran = « Zut », refuser « Pas de Zut ici. ».\n    Le p vaut un nouveau patient :\n        Le nom vaut le nom de l'écran.\n    Conserver le p.\nScénario « refus attendu » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « refusé ».\nScénario « zone obligatoire » :\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « obligatoire » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n    Afficher « vide refusé ».\nScénario « autre erreur » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Autre chose » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « erreur qui ne vient pas » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    On voit l'erreur « Pas de Zut » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\nScénario « refus sans attente » :\n    On écrit « Zut » dans le nom de l'écran de saisie.\n    On clique sur « Enregistrer » dans l'écran de saisie.\n    Ouvrir l'écran de saisie.\n", 5, "ERREUR 36:5 L'écran de saisie a montré une erreur : Pas de Zut ici.");
    PROG("L'écran x montre :\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOn clique sur « OK » dans l'écran x.",
         "ERREUR 5:1 Un geste (« On clique sur … ») s'écrit dans un scénario (§ 9.7).");
    PROG("L'écran x montre :\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\n"
         "Scénario « a » :\n    On clique sur « Non » dans l'écran x.", "ERREUR 6:27 « Non » n'est pas un bouton de l'écran x.");
    /* Confirmations et documents dans un scénario (3.09) */
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer », destructif, à confirmer par « Supprimer ce patient ? »,\n    un bouton « Reçu ».\nLe document de reçu, « Reçu », montre :\n    le texte « Merci ».\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nQuand on clique sur « Reçu » dans l'écran liste :\n    Ouvrir le document de reçu.\nPour préparer :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n    Conserver le p.\nScénario « confirmer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On confirme.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « renoncer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On renonce.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « gardé ».\nScénario « sans réponse » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\nScénario « réponse seule » :\n    On confirme.\n    Ouvrir l'écran liste.\nScénario « document » :\n    On clique sur « Reçu » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Les d valent les documents sortis.\n    Afficher les d puis le nombre de d.\n", 1, "supprimé");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer », destructif, à confirmer par « Supprimer ce patient ? »,\n    un bouton « Reçu ».\nLe document de reçu, « Reçu », montre :\n    le texte « Merci ».\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nQuand on clique sur « Reçu » dans l'écran liste :\n    Ouvrir le document de reçu.\nPour préparer :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n    Conserver le p.\nScénario « confirmer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On confirme.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « renoncer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On renonce.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « gardé ».\nScénario « sans réponse » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\nScénario « réponse seule » :\n    On confirme.\n    Ouvrir l'écran liste.\nScénario « document » :\n    On clique sur « Reçu » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Les d valent les documents sortis.\n    Afficher les d puis le nombre de d.\n", 2, "gardé");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer », destructif, à confirmer par « Supprimer ce patient ? »,\n    un bouton « Reçu ».\nLe document de reçu, « Reçu », montre :\n    le texte « Merci ».\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nQuand on clique sur « Reçu » dans l'écran liste :\n    Ouvrir le document de reçu.\nPour préparer :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n    Conserver le p.\nScénario « confirmer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On confirme.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « renoncer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On renonce.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « gardé ».\nScénario « sans réponse » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\nScénario « réponse seule » :\n    On confirme.\n    Ouvrir l'écran liste.\nScénario « document » :\n    On clique sur « Reçu » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Les d valent les documents sortis.\n    Afficher les d puis le nombre de d.\n", 3, "ERREUR 37:5 Geste de la ligne 36 : « Supprimer » demande une confirmation (« Supprimer ce patient ? ») : écris « On confirme. » ou « On renonce. » juste après le clic.");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer », destructif, à confirmer par « Supprimer ce patient ? »,\n    un bouton « Reçu ».\nLe document de reçu, « Reçu », montre :\n    le texte « Merci ».\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nQuand on clique sur « Reçu » dans l'écran liste :\n    Ouvrir le document de reçu.\nPour préparer :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n    Conserver le p.\nScénario « confirmer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On confirme.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « renoncer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On renonce.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « gardé ».\nScénario « sans réponse » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\nScénario « réponse seule » :\n    On confirme.\n    Ouvrir l'écran liste.\nScénario « document » :\n    On clique sur « Reçu » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Les d valent les documents sortis.\n    Afficher les d puis le nombre de d.\n", 4, "ERREUR 40:5 Geste de la ligne 39 : « On confirme » ne répond à aucune question : il suit le clic d'un bouton « à confirmer par … ».");
    SCENARIO("Un patient, conservé, a :\n    un nom (texte), unique.\nL'écran liste montre :\n    la liste des patients conservés, avec le nom,\n    un bouton « Supprimer », destructif, à confirmer par « Supprimer ce patient ? »,\n    un bouton « Reçu ».\nLe document de reçu, « Reçu », montre :\n    le texte « Merci ».\nQuand on clique sur « Supprimer » dans l'écran liste :\n    Supprimer le patient choisi de l'écran.\nQuand on clique sur « Reçu » dans l'écran liste :\n    Ouvrir le document de reçu.\nPour préparer :\n    Le p vaut un nouveau patient :\n        Le nom vaut « Léa ».\n    Conserver le p.\nScénario « confirmer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On confirme.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 0.\n    Afficher « supprimé ».\nScénario « renoncer » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    On renonce.\n    Ouvrir l'écran liste.\n    Vérifier que le nombre de patients conservés = 1.\n    Afficher « gardé ».\nScénario « sans réponse » :\n    Préparer.\n    On choisit le patient conservé dans l'écran liste.\n    On clique sur « Supprimer » dans l'écran liste.\n    Ouvrir l'écran liste.\nScénario « réponse seule » :\n    On confirme.\n    Ouvrir l'écran liste.\nScénario « document » :\n    On clique sur « Reçu » dans l'écran liste.\n    Ouvrir l'écran liste.\n    Les d valent les documents sortis.\n    Afficher les d puis le nombre de d.\n", 5, "Reçu 1");
    PROG("Les d valent les documents sortis.", "ERREUR 1:14 « les documents sortis » se lisent dans un scénario (§ 9.7).");
    /* 3.75 : « le presse-papiers », le dernier texte copié dans le scénario ; absent avant ; refusé hors d'un scénario */
    SCENARIO("L'écran de note montre :\n    un bouton « Copier »,\n    un bouton « Fermer ».\nQuand on clique sur « Copier » dans l'écran de note :\n    Copier « bonjour » dans le presse-papiers.\nQuand on clique sur « Fermer » dans l'écran de note :\n    Fermer l'écran.\nScénario « copier » :\n    Vérifier que le presse-papiers est absent.\n    On clique sur « Copier » dans l'écran de note.\n    On clique sur « Fermer » dans l'écran de note.\n    Ouvrir l'écran de note.\n    Afficher le presse-papiers.\nScénario « faux » :\n    On clique sur « Copier » dans l'écran de note.\n    On clique sur « Fermer » dans l'écran de note.\n    Ouvrir l'écran de note.\n    Vérifier que le presse-papiers = « bonsoir ».\n", 1, "bonjour");
    SCENARIO("L'écran de note montre :\n    un bouton « Copier »,\n    un bouton « Fermer ».\nQuand on clique sur « Copier » dans l'écran de note :\n    Copier « bonjour » dans le presse-papiers.\nQuand on clique sur « Fermer » dans l'écran de note :\n    Fermer l'écran.\nScénario « copier » :\n    Vérifier que le presse-papiers est absent.\n    On clique sur « Copier » dans l'écran de note.\n    On clique sur « Fermer » dans l'écran de note.\n    Ouvrir l'écran de note.\n    Afficher le presse-papiers.\nScénario « faux » :\n    On clique sur « Copier » dans l'écran de note.\n    On clique sur « Fermer » dans l'écran de note.\n    Ouvrir l'écran de note.\n    Vérifier que le presse-papiers = « bonsoir ».\n", 2, "ERREUR 18:5 Vérification fausse : le presse-papiers = « bonsoir ».");
    PROG("Afficher le presse-papiers.", "ERREUR 1:10 « le presse-papiers » se lit dans un scénario (§ 9.7) : un programme le remplit, il ne le lit pas.");
    PROG("Un client a : un nom.\nScénario « a » :\n    Le c vaut un nouveau client.\n    Ouvrir la fiche de c.",
         "ERREUR 4:5 Un scénario n'ouvre pas de fiche : ses gestes ne se simulent pas. Il ouvre des écrans et des documents.");
    /* L'agenda dans un scénario (3.12) : un créneau, un déplacement ; la grille, une création de premier niveau */
    SCENARIO("Une séance, conservée, a :\n    une date (date),\n    une heure (heure),\n    une durée (nombre entier), facultative,\n    un nom (texte).\nLa grille de l'agenda vaut « 02.11.2026|13.11.2026|1 08:00-12:00 13:30-18:00|3 08:00-12:00 ».\nL'écran de l'agenda montre :\n    la liste des séances conservées, par date puis heure, avec la date, l'heure, la durée et le nom, en agenda selon la grille de l'agenda.\nQuand on choisit un créneau dans l'écran de l'agenda :\n    La s vaut une nouvelle séance :\n        La date vaut la date d'arrivée de l'écran.\n        L'heure vaut l'heure d'arrivée de l'écran.\n        Le nom vaut « nouvelle ».\n    Conserver la s.\nQuand on déplace une séance dans l'écran de l'agenda :\n    La date de la séance devient la date d'arrivée de l'écran.\n    L'heure de la séance devient l'heure d'arrivée de l'écran.\nScénario « créneau » :\n    On choisit le créneau du 05.11.2026 à 10:30 dans l'écran de l'agenda.\n    Ouvrir l'écran de l'agenda.\n    La s vaut la séance conservée.\n    Afficher la date de la s puis l'heure de la s.\nScénario « déplacer » :\n    La s vaut une nouvelle séance :\n        La date vaut 03.11.2026.\n        L'heure vaut 9:00.\n        Le nom vaut « Ana ».\n    Conserver la s.\n    On déplace la s au 06.11.2026 à 14:15 dans l'écran de l'agenda.\n    Ouvrir l'écran de l'agenda.\n    Afficher la date de la s puis l'heure de la s.\n", 1, "05.11.2026 10:30");
    SCENARIO("Une séance, conservée, a :\n    une date (date),\n    une heure (heure),\n    une durée (nombre entier), facultative,\n    un nom (texte).\nLa grille de l'agenda vaut « 02.11.2026|13.11.2026|1 08:00-12:00 13:30-18:00|3 08:00-12:00 ».\nL'écran de l'agenda montre :\n    la liste des séances conservées, par date puis heure, avec la date, l'heure, la durée et le nom, en agenda selon la grille de l'agenda.\nQuand on choisit un créneau dans l'écran de l'agenda :\n    La s vaut une nouvelle séance :\n        La date vaut la date d'arrivée de l'écran.\n        L'heure vaut l'heure d'arrivée de l'écran.\n        Le nom vaut « nouvelle ».\n    Conserver la s.\nQuand on déplace une séance dans l'écran de l'agenda :\n    La date de la séance devient la date d'arrivée de l'écran.\n    L'heure de la séance devient l'heure d'arrivée de l'écran.\nScénario « créneau » :\n    On choisit le créneau du 05.11.2026 à 10:30 dans l'écran de l'agenda.\n    Ouvrir l'écran de l'agenda.\n    La s vaut la séance conservée.\n    Afficher la date de la s puis l'heure de la s.\nScénario « déplacer » :\n    La s vaut une nouvelle séance :\n        La date vaut 03.11.2026.\n        L'heure vaut 9:00.\n        Le nom vaut « Ana ».\n    Conserver la s.\n    On déplace la s au 06.11.2026 à 14:15 dans l'écran de l'agenda.\n    Ouvrir l'écran de l'agenda.\n    Afficher la date de la s puis l'heure de la s.\n", 2, "06.11.2026 14:15");
    /* vrai et faux comme éléments d'un ensemble ou d'une liste (3.06 : « vrai » y était refusé) */
    PROG("Les v valent vrai et faux.\nAfficher les v.\nLes l valent la liste vrai, faux et vrai.\nAfficher les l puis le nombre de l.",
         "vrai, faux\nvrai, faux, vrai 3");
    /* Scénarios (§ 9.7) : en mode scénario, les déclarations et le scénario demandé, seul ; hors de ce mode, rien */
    compilateur_mode_scenario(1);
    PROG("Un client, conservé, a : un nom (texte).\nUne relance, conservée, a : un motif (texte).\nPour relancer un client :\n    La r vaut une nouvelle relance :\n        Le motif vaut nom du client.\n    Conserver la r.\nAfficher « le programme ne s'exécute pas ».\nScénario « une relance se crée » :\n    Le c vaut un nouveau client :\n        Le nom vaut « Ana ».\n    Conserver le c.\n    Relancer le c.\n    Afficher le nombre de relances conservées.\n    Vérifier que le nombre de relances conservées = 1.\nScénario « une base neuve » :\n    Vérifier que le nombre de relances conservées = 0.\nScénario « un échec se voit » :\n    Vérifier que 1 + 1 = 3.\n", "1");
    compilateur_mode_scenario(2);
    PROG("Un client, conservé, a : un nom (texte).\nUne relance, conservée, a : un motif (texte).\nPour relancer un client :\n    La r vaut une nouvelle relance :\n        Le motif vaut nom du client.\n    Conserver la r.\nAfficher « le programme ne s'exécute pas ».\nScénario « une relance se crée » :\n    Le c vaut un nouveau client :\n        Le nom vaut « Ana ».\n    Conserver le c.\n    Relancer le c.\n    Afficher le nombre de relances conservées.\n    Vérifier que le nombre de relances conservées = 1.\nScénario « une base neuve » :\n    Vérifier que le nombre de relances conservées = 0.\nScénario « un échec se voit » :\n    Vérifier que 1 + 1 = 3.\n", "");
    compilateur_mode_scenario(3);
    PROG("Un client, conservé, a : un nom (texte).\nUne relance, conservée, a : un motif (texte).\nPour relancer un client :\n    La r vaut une nouvelle relance :\n        Le motif vaut nom du client.\n    Conserver la r.\nAfficher « le programme ne s'exécute pas ».\nScénario « une relance se crée » :\n    Le c vaut un nouveau client :\n        Le nom vaut « Ana ».\n    Conserver le c.\n    Relancer le c.\n    Afficher le nombre de relances conservées.\n    Vérifier que le nombre de relances conservées = 1.\nScénario « une base neuve » :\n    Vérifier que le nombre de relances conservées = 0.\nScénario « un échec se voit » :\n    Vérifier que 1 + 1 = 3.\n", "ERREUR 18:5 Vérification fausse : 1 + 1 = 3.");
    compilateur_mode_scenario(4);
    PROG("Un client, conservé, a : un nom (texte).\nUne relance, conservée, a : un motif (texte).\nPour relancer un client :\n    La r vaut une nouvelle relance :\n        Le motif vaut nom du client.\n    Conserver la r.\nAfficher « le programme ne s'exécute pas ».\nScénario « une relance se crée » :\n    Le c vaut un nouveau client :\n        Le nom vaut « Ana ».\n    Conserver le c.\n    Relancer le c.\n    Afficher le nombre de relances conservées.\n    Vérifier que le nombre de relances conservées = 1.\nScénario « une base neuve » :\n    Vérifier que le nombre de relances conservées = 0.\nScénario « un échec se voit » :\n    Vérifier que 1 + 1 = 3.\n", "");   /* au-delà du dernier : les déclarations seules */
    compilateur_mode_scenario(0);
    PROG("Un client, conservé, a : un nom (texte).\nUne relance, conservée, a : un motif (texte).\nPour relancer un client :\n    La r vaut une nouvelle relance :\n        Le motif vaut nom du client.\n    Conserver la r.\nAfficher « le programme ne s'exécute pas ».\nScénario « une relance se crée » :\n    Le c vaut un nouveau client :\n        Le nom vaut « Ana ».\n    Conserver le c.\n    Relancer le c.\n    Afficher le nombre de relances conservées.\n    Vérifier que le nombre de relances conservées = 1.\nScénario « une base neuve » :\n    Vérifier que le nombre de relances conservées = 0.\nScénario « un échec se voit » :\n    Vérifier que 1 + 1 = 3.\n", "le programme ne s'exécute pas");
    PROG("Vérifier que 1 = 1.", "ERREUR 1:1 « Vérifier que … » s'écrit dans un scénario (§ 9.7).");
    PROG("Le total vaut 3.\nScénario « a » :\n    Afficher total.",
         "ERREUR 3:14 « total » est une variable du programme : un scénario ne la voit pas, le programme ne s'exécute pas pendant les scénarios. Crée-la dans le scénario.");
    PROG("Scénario « a » :\n    Afficher 1.\nScénario « a » :\n    Afficher 2.", "ERREUR 3:10 Le scénario « a » existe déjà : chacun a son titre.");
    PROG("L'écran x montre :\n    le texte « a ».\nScénario « a » :\n    Ouvrir l'écran x.",
         ""   /* 3.08 : un scénario ouvre un écran ; sans geste, il se ferme seul */);
    PROG("Pour agir :\n    Afficher 1.\n    Scénario « a » :\n        Afficher 2.", "ERREUR 3:5 Un scénario se place au premier niveau du fichier, hors d'une formule.");
    /* La commande (§ 15.10) : sans shell ; les échecs, de sorte « commande » ; le navigateur refuse */
#ifndef _WIN32
    COMMANDE("Les arguments valent la liste « -n », « un », « deux ; rm -rf / » et 3.\n"
             "Afficher la sortie de la commande « echo » avec les arguments.\nLes v valent les lignes de la sortie de la commande « echo ».\n"
             "Afficher le nombre de v.", "un deux ; rm -rf / 3\n1");
    COMMANDE("Essayer :\n    Afficher la sortie de la commande « grymoir-inexistant ».\nEn cas d'échec de commande :\n"
             "    Afficher le motif de l'échec.", "La commande « grymoir-inexistant » est introuvable.");
    COMMANDE("Les a valent la liste « -c » et « echo oups >&2 ; exit 3 ».\nEssayer :\n    Afficher la sortie de la commande « sh » avec les a.\n"
             "En cas d'échec, afficher la sorte de l'échec puis le motif de l'échec.", "commande La commande « sh » a échoué (code 3) : oups");
    COMMANDE("Les a valent la liste « -c » et « printf 'a\\000b' ».\nAfficher la sortie de la commande « sh » avec les a.",
             "ERREUR 2:10 La sortie de la commande « sh » n'est pas un texte en UTF-8.");
    COMMANDE("Un client a : un nom.\nLe c vaut un nouveau client.\nLes a valent la liste c.\nAfficher la sortie de la commande « echo » avec les a.",
             "ERREUR 4:10 L'argument 1 d'une commande est un texte ou un nombre, pas un objet.");
#endif
    commande_absente = 1;
    COMMANDE("Afficher la sortie de la commande « echo ».",
             "ERREUR 1:10 Une commande se lance dans la console, l'atelier ou une application fabriquée, pas dans le navigateur.");
    commande_absente = 0;
    PROG("Le texte d'un x vaut la sortie de la commande « echo ».", "ERREUR 1:22 Un calcul ne lance pas de commande : lance-la dans une action.");
    /* Les lignes, le JSON (§ 15.9) */
    PROG("Les articles valent la liste « pain » et « lait ».\n"
         "Les données valent la table où « client » vaut « Ana », « total » vaut 12,50 et « articles » vaut les articles.\n"
         "Afficher le JSON des données.\nLe b vaut 1 > 2.\nLes vides valent une table vide.\n"
         "Afficher le JSON de « a\"b\\c » puis le JSON de 01.01.2026 puis le JSON de 9:05 puis le JSON du b.\n"
         "Afficher le JSON des vides.",
         "{\"client\": \"Ana\", \"total\": 12.50, \"articles\": [\"pain\", \"lait\"]}\n\"a\\\"b\\\\c\" \"2026-01-01\" \"09:05\" false\n{}");
    PROG("Le t vaut le texte suivant :\n    alpha\n    beta\n\n    gamma\n"
         "Pour chaque ligne parmi les lignes de t, afficher « [ » suivi de ligne suivi de « ] ».\nLes ls valent les lignes de t.\n"
         "Les v valent les lignes de « ».\nAfficher le nombre de ls puis le nombre de v.\nLes n valent la table où 1 vaut les ls.\nAfficher le JSON des n.",
         "[alpha]\n[beta]\n[]\n[gamma]\n4 0\n{\"1\": [\"alpha\", \"beta\", \"\", \"gamma\"]}");
    PROG("Un client a : un nom.\nLe c vaut un nouveau client.\nLes t valent la table où « c » vaut c.\nAfficher le JSON des t.",
         "ERREUR 4:10 Un objet ne s'écrit pas en JSON : range ses champs dans une table.");
    PROG("Le b vaut 1 > 2.\nLes t valent une table vide.\nDans les t, b vaut 3.\nAfficher le JSON des t.",
         "ERREUR 4:10 Une clé JSON est un texte, un nombre ou une date, pas un booléen.");
    PROG("Afficher les lignes de 3.", "ERREUR 1:10 « les lignes de » se lisent dans un texte ou un fichier, pas dans un nombre.");
    /* Un JSON lu en table, en liste (3.70) : les clés sans les connaître, et une table rendue telle quelle par « le JSON de » */
    PROG("Le t vaut « {\"nom\": \"Ana\", \"total\": 12.50, \"payé\": true, \"articles\": [\"pain\", \"lait\"], \"rien\": null, "
         "\"coef\": 5e-7, \"grand\": 1E+3, \"neg\": -0.05} ».\nLes données valent t en table.\n"
         "Pour chaque clé parmi les clés des données, afficher clé.\n"
         "Afficher la valeur de « total » dans les données + 1.\nSi la valeur de « payé » dans les données, afficher « payé ».\n"
         "Les articles valent la valeur de « articles » dans les données en liste.\nAfficher le nombre d'articles puis le 2e élément des articles.\n"
         "Afficher la valeur de « coef » dans les données × 2000000 puis la valeur de « grand » dans les données.\n"
         "Afficher le JSON des données.",
         "nom\ntotal\npayé\narticles\ncoef\ngrand\nneg\n13,50\npayé\n2 lait\n1,0000000 1000\n"
         "{\"nom\": \"Ana\", \"total\": 12.50, \"payé\": true, \"articles\": [\"pain\", \"lait\"], \"coef\": 0.0000005, \"grand\": 1000, \"neg\": -0.05}");
    PROG("Les données valent « {\"retouche\": {\"lum\": 0.1, \"con\": -0.05, \"filtre\": \"aucun\"}, \"x\": 1} » en table.\n"
         "Les sorties valent une table vide.\nDans les sorties, « retouche » vaut la valeur de « retouche » dans les données.\n"
         "Afficher le JSON des sorties.\nLes réglages valent la valeur de « retouche » dans les données en table.\n"
         "Pour chaque k parmi les clés des réglages, afficher k puis la valeur de k dans les réglages.\n"
         "Les réglages deviennent « {\"a\": {}} » en table.\nAfficher le JSON des réglages.",
         "{\"retouche\": {\"lum\": 0.1, \"con\": -0.05, \"filtre\": \"aucun\"}}\nlum 0,1\ncon −0,05\nfiltre aucun\n{\"a\": {}}");
    PROG("Les points valent « [1, 2.5, \"a\", [true, {\"b\": []}]] » en liste.\nAfficher le nombre de points puis le JSON des points.\n"
         "Les doubles valent « {\"a\": 1, \"a\": 2} » en table.\nAfficher le JSON des doubles.\n"
         "Afficher le JSON de (« { \"z\" : 1 , \"y\" : [ ] } » en table).",
         "4 [1, 2.5, \"a\", [true, {\"b\": []}]]\n{\"a\": 2}\n{\"z\": 1, \"y\": []}");
    {   /* un fichier se lit de même */
        const char *j = "{\"app\": \"le-clap\", \"version\": 2}";
        creer_fichier("essai-table.json", j, strlen(j));
        PROG("Les données valent le fichier « essai-table.json » en table.\nAfficher le JSON des données.", "{\"app\": \"le-clap\", \"version\": 2}");
        remove("essai-table.json");
    }
    PROG("Les données valent « [1] » en table.", "ERREUR 1:28 Ce JSON est un tableau : il se lit « en liste », pas « en table ».");
    PROG("Les points valent « {\"a\": 1} » en liste.", "ERREUR 1:32 Ce JSON est un objet : il se lit « en table », pas « en liste ».");
    PROG("Les points valent « [1, null] » en liste.", "ERREUR 1:33 Une liste n'a pas de valeur absente : l'élément 2 de ce tableau JSON est « null ».");
    PROG("Les données valent « {\"a\": [null]} » en table.", "ERREUR 1:38 Une liste n'a pas de valeur absente : l'élément 1 de ce tableau JSON est « null ».");
    PROG("Les données valent « {a: 1} » en table.", "~Ce texte n'est pas du JSON : il ne se lit pas « en table ».");
    PROG("Les données valent « <a>1</a> » en table.", "ERREUR 1:33 « en table » lit du JSON ; ceci est du XML : lis-le avec « le champ « … » de ».");
    PROG("Les données valent 3 en table.", "ERREUR 1:22 « en table » lit un texte ou un fichier en JSON, pas un nombre.");
    PROG("Le r vaut absent.\nLes données valent r en table.", "ERREUR 2:22 Rien à lire « en table » : la valeur est absente.");
    PROG("Les données valent « {\"a\": 1} » en table.\nAfficher le 1er élément des données.", "~une liste ou un ensemble attendu");
    PROG("Les données valent « {\"a\": 1} » en table.\nAfficher la valeur de « a » dans les données en table.",
         "ERREUR 2:46 « en table » lit un texte ou un fichier en JSON, pas un nombre.");
    /* Contrats d'aptitude (§ 13.7 bis) */
    PROG("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'une chose payable.\nUne chose payable doit savoir : encaisser une chose payable et un mode.\nUne facture est une chose payable.\n"
         "Un abonnement est une chose payable.\nLe montant dû d'une facture vaut montant de la facture.\n"
         "Le montant dû d'un abonnement vaut montant de l'abonnement × 12.\nPour encaisser une chose payable et un mode :\n"
         "    Afficher « encaissé » puis le montant dû de la chose puis mode.\nLa f vaut une nouvelle facture :\n    Le montant vaut 100.\n"
         "Le a vaut un nouvel abonnement :\n    Le montant vaut 10.\nAfficher le montant dû de la f puis le montant dû du a.\n"
         "Encaisser le a et « TWINT ».", "100 120\nencaissé 120 TWINT");
    PROG("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'une chose payable.\nUne facture est une chose payable.\nUne facture urgente est une facture.\nLe montant dû d'une facture vaut 7.\n"
         "La u vaut une nouvelle facture urgente.\nAfficher le montant dû de la u.", "7");
    PROG("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'une chose payable.\nLe montant dû d'une chose payable vaut 1.\nUne facture est une chose payable.\nLa f vaut une nouvelle facture.\n"
         "Afficher le montant dû de la f.", "1");
    PROG("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'une chose payable.\nUne facture est une chose payable.\nUne facture urgente est une facture.\nLe montant dû d'une facture urgente vaut 9.",
         "ERREUR 4:1 « facture » est une chose payable : il lui faut sa version de « montant dû », que l'aptitude exige. Écris : Le montant dû d'une facture …");
    PROG("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'une chose payable.\nUne chose payable doit savoir : encaisser une chose payable.\nUn abonnement est une chose payable.\n"
         "Le montant dû d'un abonnement vaut 1.",
         "ERREUR 5:1 « abonnement » est une chose payable : il lui faut sa version de « encaisser », que l'aptitude exige. Écris : Pour encaisser un abonnement …");
    PROG("Une chose payable doit savoir : le montant dû d'une chose payable.",
         "ERREUR 1:11 L'aptitude « payable » n'est pas déclarée (avant ce contrat) : « Une chose payable a : … ».");
    PROG("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'un nombre.",
         "ERREUR 3:47 Le premier paramètre d'un contrat est l'aptitude elle-même : « une chose payable ».");
    PROG("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'une chose payable.\nLe montant dû d'une chose payable et d'un taux vaut 1.", "ERREUR 4:4 « montant dû » a déjà 1 paramètre : toutes ses versions en ont autant.");
    /* Annotations (§ 16.16, 3.00) */
    PROG("Le total (nombre) vaut 0.\nLe total devient total + 5.\nAfficher total.\nLe carré d'un x (nombre) vaut x × x.\n"
         "Afficher le carré de 4.\nPour relancer un client et un délai (nombre) :\n    Afficher client puis délai.\nRelancer « Ana » et 30.\n"
         "Le ok (vrai ou faux) vaut 1 > 2.\nAfficher ok.", "5\n16\nAna 30\nfaux");
    PROG("Le total (nombre) vaut « a ».", "ERREUR 1:24 « total » est déclaré (nombre) : il ne reçoit pas un texte.");
    PROG("Le d (date) vaut 01.01.2026.\nLe d devient 3.", "ERREUR 2:14 « d » est déclaré (date) : il ne reçoit pas un nombre.");
    PROG("Le t (texte) vaut « a ».\nLe x vaut 2.\nLe t devient x.", "ERREUR 3:1 « t » est déclaré (texte) : il ne reçoit pas un nombre.");
    PROG("Le x (couleur) vaut 1.", "ERREUR 1:7 « couleur » n'est pas un type : texte, nombre, date, heure, vrai ou faux, ou un type déclaré plus haut (§ 16.16).");
    PROG("Le carré d'un x (nombre) vaut x × x.\nAfficher le carré de « a ».", "ERREUR 2:22 « x » est déclaré (nombre) : il ne reçoit pas un texte.");
    PROG("Le carré d'un x (nombre) vaut x × x.\nLe n vaut « 3 ».\nAfficher le carré de n.", "ERREUR 1:12 « x » est déclaré (nombre) : il ne reçoit pas un texte.");
    PROG("Un état est « a » ou « b ».\nPour marquer un s (état) :\n    Afficher s.\nMarquer « a ».\nLe v vaut « z ».\nMarquer v.",
         "ERREUR 2:14 « z » n'est pas une valeur permise de « état » : « a » ou « b ».");
    PROG("Pour fixer un n (nombre) :\n    Le n devient « x ».", "ERREUR 2:18 « n » est déclaré (nombre) : il ne reçoit pas un texte.");
    /* Types nommés (§ 16.16) */
    PROG("Un état est « à faire », « en cours » ou « fini ».\nUne tâche, conservée, a : un titre (texte), un statut (état).\nLe prochain (état) vaut « à faire ».\nAfficher prochain.\n"
         "Le prochain devient « fini ».\nAfficher prochain.\nLa t vaut une nouvelle tâche :\n    Le titre vaut « écrire ».\n"
         "    Le statut vaut « en cours ».\nConserver t.\nAfficher statut de la t.", "à faire\nfini\nen cours");
    PROG("Un état est « a » ou « b ».\nL'état vaut 3.\nAfficher état.\nUne tâche, conservée, a : un état (état).\nLa t vaut une nouvelle tâche :\n"
         "    L'état vaut « b ».\nLe s (état) vaut l'état de la t.\nAfficher s.", "3\nb");
    PROG("Un état est « à faire », « en cours » ou « fini ».\nLe p (état) vaut « fermé ».", "ERREUR 2:18 « fermé » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ».");
    PROG("Un état est « à faire », « en cours » ou « fini ».\nLe p (état) vaut « fini ».\nLe p devient « x ».", "ERREUR 3:14 « x » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ».");
    PROG("Un état est « à faire », « en cours » ou « fini ».\nLe x vaut « fer ».\nLe p (état) vaut x suivi de « mé ».",
         "ERREUR 3:1 « fermé » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ».");
    PROG("Un état est « à faire », « en cours » ou « fini ».\nLe p (état) vaut 3.", "ERREUR 2:18 3 n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ».");
    PROG("Un état est « a » ou « b ».\nLe p (état) vaut « a ».\nPour donner un x :\n    Rendre x.\nDonner « b », qui donne le p.\nAfficher p.\n"
         "Donner « z », qui donne le p.", "ERREUR 7:1 « z » n'est pas une valeur permise de « état » : « a » ou « b ».");
    PROG("Un état est « à faire », « en cours » ou « fini ».\nLe p (statut) vaut « fini ».", "ERREUR 2:7 « statut » n'est pas un type : texte, nombre, date, heure, vrai ou faux, ou un type déclaré plus haut (§ 16.16).");
    PROG("Un état est « à faire », « en cours » ou « fini ».\nUn état est « a » ou « b ».", "ERREUR 2:4 Le type « état » existe déjà.");
    PROG("Un état est « a ».", "ERREUR 1:18 Au moins deux valeurs : « Un état est « ouvert » ou « fermé ». »");
    PROG("Un état est « a » ou « a ».", "ERREUR 1:22 « a » est déjà dans la liste.");
    PROG("Une couleur est « rouge » ou « bleu ».\nLa c (couleur) vaut « vert ».",
         "ERREUR 2:21 « vert » n'est pas une valeur permise de « couleur » : « rouge » ou « bleu ».");
    /* Paramètres facultatifs des actions (§ 9.3 bis) */
    PROG("Un client a : un nom.\nPour relancer un client, avec un délai de 30 et un ton de « poli » :\n    Afficher nom du client puis délai puis ton.\nLe c vaut un nouveau client :\n    Le nom vaut « Ana ».\nRelancer le c.\nRelancer le c, avec le ton de « ferme ».\nRelancer le c, avec le délai de 10 et le ton de « ferme ».\n"
         "Relancer le c, avec le ton du nom du c et le délai de 2 + 3.", "Ana 30 poli\nAna 30 ferme\nAna 10 ferme\nAna 5 Ana");
    PROG("Pour payer un c, avec un délai de 1 et un délai de paiement de 2 :\n    Afficher délai puis délai de paiement.\n"
         "Payer 0, avec le délai de paiement de 9.\nPayer 0, avec le délai de 7.", "1 9\n7 2");
    PROG("Pour saluer, avec une formule de « Bonjour » et une date de 01.01.2026 et un rappel de vrai et un écart de −2 :\n"
         "    Afficher formule puis date puis rappel puis écart.\nSaluer.\nSaluer, avec la formule de « Salut ».",
         "Bonjour 01.01.2026 vrai −2\nSalut 01.01.2026 vrai −2");
    PROG("Pour noter un n, avec un facteur de 2 :\n    Rendre n × facteur.\nNoter 5, qui donne le r.\nNoter 5, avec le facteur de 3, qui donne le s.\n"
         "Afficher r puis s.", "10 15");
    PROG("Un client a : un nom.\nPour relancer un client, avec un délai de 30 et un ton de « poli » :\n    Afficher nom du client puis délai puis ton.\nLe c vaut un nouveau client :\n    Le nom vaut « Ana ».\nRelancer le c, avec le style de 2.", "ERREUR 6:24 « relancer » a pour facultatifs « délai » ou « ton », suivis de « de » et de leur valeur : « , avec le délai de … ».");
    PROG("Un client a : un nom.\nPour relancer un client, avec un délai de 30 et un ton de « poli » :\n    Afficher nom du client puis délai puis ton.\nLe c vaut un nouveau client :\n    Le nom vaut « Ana ».\nRelancer le c, avec le délai de 2 et le délai de 3.", "ERREUR 6:41 Le facultatif « délai » est déjà donné.");
    PROG("Un client a : un nom.\nPour relancer un client, avec un délai de 30 et un ton de « poli » :\n    Afficher nom du client puis délai puis ton.\nLe c vaut un nouveau client :\n    Le nom vaut « Ana ».\nRelancer le c, avec délai de 2.", "ERREUR 6:21 Un facultatif s'écrit avec son article : « , avec le délai de 10 ».");
    PROG("Un client a : un nom.\nPour relancer un client, avec un délai de 30 et un ton de « poli » :\n    Afficher nom du client puis délai puis ton.\nLe c vaut un nouveau client :\n    Le nom vaut « Ana ».\nRelancer.", "ERREUR 6:1 « relancer » attend 1 paramètre (et des facultatifs, après « , avec »), 0 donné.");
    PROG("Le x vaut 3.\nPour relancer un c, avec un délai de x :\n    Afficher c.",
         "ERREUR 2:40 Valeur de départ attendue : « un délai de 30 », « un ton de « poli » ». C'est une constante : un texte, un nombre, une date, une heure, vrai ou faux.");
    PROG("Pour relancer un c, avec un c de 3 :\n    Afficher c.", "ERREUR 1:26 Paramètre « c » déjà nommé.");
    /* Trier (§ 13.12) : une nouvelle liste ; les textes dans l'ordre de la base (sans accents ni casse) ; stable */
    PROG("Les notes valent la liste 6, 4,5 et 5.\nAfficher les notes triées.\nAfficher les notes triées par ordre décroissant.\n"
         "Afficher les notes triées par ordre croissant puis les notes.\nLes noms valent la liste « élodie », « Zoé », « Émile » et « eve ».\n"
         "Afficher les noms triés.\nLes d valent 15.03.2026 et 01.01.2026.\nAfficher les d triés.\nLes v valent une liste vide.\n"
         "Les w valent les v triés.\nAfficher le nombre de w.",
         "4,5, 5, 6\n6, 5, 4,5\n4,5, 5, 6 6, 4,5, 5\nélodie, Émile, eve, Zoé\n01.01.2026, 15.03.2026\n0");
    PROG("Un inscrit a : un nom, un prénom, une cotisation, une remarque, facultative.\n"
         "Le a vaut un nouvel inscrit :\n    Le nom vaut « Roth ».\n    Le prénom vaut « Zoé ».\n    La cotisation vaut 10.\n"
         "Le b vaut un nouvel inscrit :\n    Le nom vaut « Ammann ».\n    Le prénom vaut « Léa ».\n    La cotisation vaut 30.\n"
         "Le c vaut un nouvel inscrit :\n    Le nom vaut « Roth ».\n    Le prénom vaut « Ana ».\n    La cotisation vaut 10.\n"
         "Les inscrits valent la liste a, b et c.\nLes p valent les inscrits triés par prénom.\nLes r valent les p triés par nom.\n"
         "Pour chaque i parmi les r, afficher prénom du i.\n"
         "Pour chaque i parmi les inscrits triés par cotisation décroissant, afficher prénom du i.\n"
         "Afficher prénom du premier élément des r.",
         "Léa\nAna\nZoé\nLéa\nZoé\nAna\nLéa");
    PROG("Les v valent la liste 1 et « a ».\nAfficher les v triés.", "ERREUR 2:16 Tri impossible : un nombre et un texte ne se comparent pas.");
    PROG("Un x a : un nom.\nLe a vaut un nouveau x.\nLes v valent la liste a et a.\nAfficher les v triés.",
         "ERREUR 4:16 Tri impossible : un objet ne se trie pas.");   /* sans champ : « triés par nom » */
    PROG("Les v valent la liste 1 et 2.\nAfficher les v triés par nom.", "ERREUR 2:16 « nom » : l'élément 1 n'a pas ce champ.");
    PROG("Un inscrit a : un nom, une remarque, facultative.\nLe a vaut un nouvel inscrit :\n    Le nom vaut « x ».\n"
         "Les i valent la liste a.\nEssayer :\n    Afficher les i triés par remarque.\nEn cas d'échec d'absence, afficher le motif de l'échec.",
         "Le champ « remarque » est absent : vérifie-le d'abord avec « est présent ».");
    PROG("Les dossiers triés manuellement valent la liste 2 et 1.\nAfficher les dossiers triés manuellement triés.", "1, 2");
    /* Trier par un calcul (2.97) : une clé par élément, une fois ; stable ; dans un calcul, dans une boucle */
    PROG("Le poids d'un mot vaut la longueur de mot.\nLes termes valent les mots de « le chat dort profondément ».\n"
         "Afficher les termes triés par le calcul poids.\nAfficher les termes triés par le calcul poids décroissant.\n"
         "Le plus court d'une phrase :\n    Les t valent les mots de phrase.\n    Les u valent les t triés par le calcul poids.\n"
         "    Rendre le premier élément des u.\nAfficher le plus court de « ccc a bb ».\n"
         "Pour chaque m parmi les mots de « x yy » triés par le calcul poids décroissant, afficher m.",
         "le, chat, dort, profondément\nprofondément, chat, dort, le\na\nyy\nx");
    PROG("Le compte vaut 0.\nLa clé d'un n vaut 0 - n.\nLes m valent la liste 1, 3 et 2.\nAfficher les m triés par le calcul clé.",
         "3, 2, 1");
    PROG("Les m valent la liste 1.\nAfficher les m triés par le calcul poids.", "ERREUR 2:36 « poids » n'est pas un calcul déclaré.");
    PROG("La somme d'un a et d'un b vaut a + b.\nLes m valent la liste 1.\nAfficher les m triés par le calcul somme.",
         "ERREUR 3:36 « somme » attend 2 paramètres : pour trier, un calcul n'en a qu'un, l'élément.");
    PROG("L'inverse d'un n vaut 1 / n.\nLes m valent la liste 2, 0 et 1.\nAfficher les m triés par le calcul inverse.",
         "ERREUR 1:25 Division par zéro.");
    /* Racine carrée, plus grand, plus petit, somme et moyenne d'une liste (§ 3.7) ; les racines comparées à Python : la
     * grammaire ; ici, des valeurs exactes, des zéros de queue, des extrêmes */
    PROG("Afficher la racine carrée de 2,25 puis la racine carrée de 2.\n"
         "Afficher le plus grand de 3 et de 7 puis le plus petit de 3, de 7 et de 2.\nLes notes valent la liste 4,5, 5 et 6.\n"
         "Afficher la somme des notes puis la moyenne des notes.\n"
         "Afficher le plus grand élément des notes puis le plus petit élément des notes.\nLe x vaut 9.\n"
         "Afficher la racine carrée du x puis le plus grand de (x + 1) et de 2.\nAfficher le plus grand de 01.01.2026 et de 15.03.2026.",
         "1,5 1,414213562373095048801688724\n7 2\n15,5 5,166666666666666666666666667\n6 4,5\n3 10\n15.03.2026");
    PROG("Afficher la racine carrée de 100 puis la racine carrée de 1,00 puis la racine carrée de 0 puis la racine carrée de 0,0001.\n"
         "Afficher la racine carrée de 1000000000000000000000000000000000000000000000000000000000000.\n"
         "Les v valent une liste vide.\nAfficher la somme des v.\nLes c valent 3 et 3.\nAfficher la somme des c.",
         "10 1,0 0 0,01\n1'000'000'000'000'000'000'000'000'000'000\n0\n3");
    PROG("Une facture, conservée, a : un montant (nombre).\nLes montants valent la liste 1 et 2.\nLa f vaut une nouvelle facture :\n"
         "    Le montant vaut 40.\nConserver f.\nAfficher la somme des montants des factures conservées puis la somme des montants.\n"
         "La moyenne d'un a et d'un b vaut (a + b) / 2.\nAfficher la moyenne de 4 et de 6 puis la moyenne des montants.\n"
         "Le plus grand d'un a et d'un b vaut 99.\nAfficher le plus grand de 1 et de 2.", "40 3\n5 1,5\n99");
    PROG("Le x vaut 0 - 4.\nAfficher la racine carrée du x.",
         "ERREUR 2:10 La racine carrée de −4 n'existe pas : un nombre négatif n'a pas de racine carrée réelle.");
    /* 3.44 : un nombre négatif s'écrit directement après « de », comme pour un calcul déclaré (§ 9.6) et pour « la valeur
     * absolue de −3 » (§ 3.5) ; avant, « « − » inattendu » */
    PROG("Afficher la racine carrée de −4.",
         "ERREUR 1:10 La racine carrée de −4 n'existe pas : un nombre négatif n'a pas de racine carrée réelle.");
    PROG("Afficher le plus grand de −1 et de 2 puis le plus petit de 3, de −7 et de 2 puis le plus petit de −1,5 et de −2.\n"
         "Afficher le plus grand de - 3 et de −4.", "2 −7 −2\n−3");
    /* 3.46 : l'argument se lit comme celui d'un calcul déclaré (§ 9.1) : la puissance et la conversion en font partie.
     * Avant, « le plus grand de 2 ^ 2 et de 3 » était refusé, et « la racine carrée de 2 ^ 2 » valait (√2)², arrondi. */
    PROG("Le double d'un nombre vaut nombre × 2.\nAfficher le double de 2 ^ 3 puis le plus grand de 2 ^ 2 et de 3 puis le plus petit de −2 ^ 2 et de 3.\n"
         "Afficher la racine carrée de 2 ^ 2 puis (la racine carrée de 2) ^ 2.\nLe x vaut 0 − 3.\nAfficher la racine carrée du x ^ 2.\n"
         "Afficher la racine carrée de « 2,25 » en nombre puis le plus grand de 1 et de 2 + 10.",
         "16 4 −4\n2 1,999999999999999999999999999406884266566382314188748176\n3\n1,5 12");
    /* 3.47 : entre parenthèses, « et de » continue les arguments d'un calcul (§ 9.1) ; ce n'est pas le « et » logique.
     * Avant, « (la moyenne de 4 et de 6) + 2 » était refusé (« « + » inattendu ») : la parenthèse passait pour une condition. */
    PROG("La moyenne d'un a et d'un b vaut (a + b) ÷ 2.\nLe x vaut 3.\n"
         "Afficher (la moyenne de 4 et de 6) + 2 puis (le plus grand de 1 et de 2) ^ 2 puis 2 × (le plus petit de 3 et du x).\n"
         "Si (x > 2 et x < 5) et (la moyenne de x et de 5) = 4, afficher « oui ».\nAfficher (x > 2 et x < 5).", "7 4 6\noui\nvrai");

    /* 3.44 : deux messages. L'exposant non entier ne parle plus de la v0.1 ; « b = vrai » dit comment l'écrire (§ 5.1) */
    PROG("Afficher 2 ^ 0,5.", "ERREUR 1:12 Exposant non entier : la puissance n'accepte qu'un exposant entier (2 ^ 3, 2 ^ −1).");
    PROG("Le b vaut vrai.\nSi b = vrai, afficher 1.", "ERREUR 2:8 « = vrai » s'écrit « est vrai » : « Si le paiement est vrai, … » (§ 5.1).");
    PROG("Le b vaut vrai.\nAfficher b ≠ faux.", "ERREUR 2:14 « ≠ faux » s'écrit « n'est pas faux » : « Si le paiement n'est pas faux, … » (§ 5.1).");
    PROG("Le b vaut vrai.\nLe c vaut faux.\nAfficher b = c puis b est vrai puis (b) = (c).", "faux vrai faux");
    PROG("Les v valent une liste vide.\nAfficher la moyenne des v.", "ERREUR 2:10 La moyenne d'une liste vide n'existe pas.");
    PROG("Les v valent la liste 1 et « a ».\nAfficher la somme des v.", "ERREUR 2:10 La somme d'une liste : « a » est un texte, pas un nombre.");
    PROG("Afficher le plus grand de 1 et de 01.01.2026.", "ERREUR 1:10 Comparaison impossible entre un nombre et une date.");
    PROG("Afficher le plus petit de « a » et de « b ».",
         "ERREUR 1:10 Seuls des nombres, des dates ou des heures se comparent par ordre : la valeur est un texte.");
    PROG("Le x vaut 1.\nAfficher le plus grand de x + 1 et de 2.", "ERREUR 2:29 « et de » attendu : « le plus grand de a et de b ».");
    PROG("Le x vaut 0 - 4.\nLes v valent une liste vide.\nEssayer :\n    Afficher la racine carrée du x.\n"
         "En cas d'échec de nombre, afficher la sorte de l'échec.\nEssayer :\n    Afficher le plus petit élément des v.\n"
         "En cas d'échec d'absence, afficher la sorte de l'échec.", "nombre\nabsence");
    /* Les courriels (§ 22.27) : ce que l'interface reçoit ; la clé, lue par l'instruction seule ; les refus, de sorte réseau */
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n    une clé de courriel (secret).\nLa m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n    La clé de courriel vaut « s3cret ».\nLe prénom vaut « Ana ».\nEnvoyer un courriel à « ana@exemple.ch », avec l'objet « Votre séance », depuis m, et le texte suivant :\n"
             "    Bonjour {prénom},\n    à bientôt.\nAfficher « parti ».",
             "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|Votre séance|Bonjour Ana,\nà bientôt.]parti");
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n    une clé de courriel (secret).\nLa m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n    La clé de courriel vaut « s3cret ».\nAfficher la clé de courriel de m.", "ERREUR 12:10 « clé de courriel » est un secret : il ne se lit que pour être envoyé.");
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n    une clé de courriel (secret).\nLa m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n    La clé de courriel vaut « s3cret ».\nEssayer :\n    Envoyer un courriel à « ana », avec l'objet « o », depuis m, et le texte « t ».\n"
             "En cas d'échec de réseau, afficher le motif de l'échec.", "« ana » n'est pas une adresse de courriel.");
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n    une clé de courriel (secret).\nLa m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n    La clé de courriel vaut « s3cret ».\nLe t vaut le texte suivant :\n    a\n    b\nEnvoyer un courriel à « a@b.ch », avec l'objet t, depuis m, et le texte « x ».",
             "ERREUR 15:1 L'objet d'un courriel tient sur une ligne.");
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n"
             "    une clé de courriel (texte).\nLa m vaut une nouvelle messagerie.\n"
             "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « x ».",
             "ERREUR 8:1 « clé de courriel » est un secret : écris « une clé de courriel (secret) ».");
    COURRIEL("Un patient a : un nom.\nLe p vaut un nouveau patient.\n"
             "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis p, et le texte « x ».",
             "ERREUR 3:1 La messagerie n'a pas de champ « adresse de courriel ».");
    /* une messagerie retrouvée dans la base, envoyée telle quelle : ses champs se lisent (3.65 ; avant, « vide ») */
    courriel_garde = 1;
    effacer_base("_essai_courriel.grymd");
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n"
             "    un compte de courriel (texte),\n    une clé de courriel (secret).\nLa m vaut une nouvelle messagerie :\n"
             "    L'adresse de courriel vaut « cabinet@exemple.ch ».\n    Le serveur de courriel vaut « mail.exemple.ch ».\n"
             "    Le compte de courriel vaut « compte ».\n    La clé de courriel vaut « s3cret ».\nConserver la m.", "");
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n"
             "    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
             "Envoyer un courriel à « ana@exemple.ch », avec l'objet « o », depuis la messagerie conservée, et le texte « t ».",
             "[mail.exemple.ch|compte|s3cret|cabinet@exemple.ch|ana@exemple.ch|o|t]");
    courriel_garde = 0;
    effacer_base("_essai_courriel.grymd");
    courriel_absent = 1;
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n    une clé de courriel (secret).\nLa m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n    La clé de courriel vaut « s3cret ».\nEnvoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « x ».",
         "ERREUR 12:1 Un courriel s'envoie dans l'atelier ou dans une application fabriquée.");
    courriel_absent = 0;
    courriel_refuse = 1;
    COURRIEL("La base est chiffrée.\nUne messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n    un compte de courriel (texte),\n    une clé de courriel (secret).\nLa m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « compte ».\n    La clé de courriel vaut « s3cret ».\nEssayer :\n    Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « x ».\n"
             "En cas d'échec de réseau, afficher le motif de l'échec.", "Le destinataire est refusé : le serveur a répondu 550 Boîte inconnue");
    courriel_refuse = 0;
    PROG("Le carré d'un n :\n    Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis n, et le texte « x ».\n    Rendre n.",
         "ERREUR 2:5 Un calcul n'envoie rien : envoie le courriel dans une action.");
    /* Le texte suivant (§ 4.7) : retrait de la première ligne, retrait plus grand gardé, lignes vides du milieu gardées,
     * de la fin ôtées, saut de ligne après une accolade gardé (un défaut de la première version le perdait) */
    PROG("Une séance a : un prénom, une date, une heure, un tarif.\nLa s vaut une nouvelle séance :\n    Le prénom vaut « Ana ».\n"
         "    La date vaut 13.11.2026.\n    L'heure vaut 9:30.\n    Le tarif vaut 1200.\nLe rappel vaut le texte suivant :\n"
         "    Bonjour {prénom de la s},\n\n    Votre séance du {date de la s en toutes lettres} à {heure de la s}\n"
         "    est confirmée : {tarif de la s} CHF.\n      Merci.\n    Les {{accolades}} doublées.\n\n\nAfficher le rappel.\n"
         "Afficher la longueur du rappel.",
         "Bonjour Ana,\n\nVotre séance du vendredi 13 novembre 2026 à 09:30\nest confirmée : 1200 CHF.\n  Merci.\n"
         "Les {accolades} doublées.\n124");
    PROG("Le x vaut le texte suivant :\n    {1}\n    {2}\nAfficher x puis « | ».", "1\n2 |");
    PROG("Une n a : une note, facultative.\nLe m vaut une nouvelle n.\nAfficher le texte suivant :\n    {note du m}",
         "ERREUR 4:6 Le champ « note » est absent : vérifie-le d'abord avec « est présent ».");
    /* Les sortes d'échec (§ 18.2) : une par sorte, car la sorte est promise et le motif ne l'est pas */
    PROG("Essayer :\n    Afficher 1 ÷ 0.\nEn cas d'échec, afficher la sorte de l'échec.", "division");
    PROG("Essayer :\n    Afficher 2 ^ 0,5.\nEn cas d'échec, afficher la sorte de l'échec.", "nombre");
    PROG("Essayer :\n    Afficher « abc » en nombre.\nEn cas d'échec, afficher la sorte de l'échec.", "lecture");
    PROG("Une note a : une remarque, facultative.\nEssayer :\n    Le n vaut une nouvelle note.\n    Afficher la remarque du n + 1.\nEn cas d'échec, afficher la sorte de l'échec.", "absence");
    PROG("Essayer :\n    Les t valent une table vide.\n    Afficher la valeur de 1 dans les t.\nEn cas d'échec, afficher la sorte de l'échec.", "clé");
    PROG("Essayer :\n    Les l valent la liste 1.\n    Afficher le 2e élément des l.\nEn cas d'échec, afficher la sorte de l'échec.", "rang");
    PROG("Essayer :\n    Afficher le 4e caractère de « abc ».\nEn cas d'échec, afficher la sorte de l'échec.", "rang");
    PROG("Essayer :\n    Afficher « abc » après « z ».\nEn cas d'échec, afficher la sorte de l'échec.", "texte");
    PROG("Un membre, conservé, a :\n    un nom (texte), unique.\nEssayer :\n    Le a vaut un nouveau membre :\n        Le nom vaut « A ».\n    Conserver a.\n    Le b vaut un nouveau membre :\n        Le nom vaut « A ».\n    Conserver b.\nEn cas d'échec, afficher la sorte de l'échec.", "unicité");
    PROG("Un membre, conservé, a :\n    un nom (texte),\n    un parrain (membre), facultatif.\nEssayer :\n    Le a vaut un nouveau membre :\n        Le nom vaut « A ».\n    Le b vaut un nouveau membre :\n        Le nom vaut « B ».\n        Le parrain vaut a.\n    Conserver b.\nEn cas d'échec, afficher la sorte de l'échec.", "lien");
    PROG("Essayer :\n    Afficher le fichier « _pas_de_fichier.txt ».\nEn cas d'échec, afficher la sorte de l'échec.", "fichier");
    PROG("Essayer :\n    La r vaut l'envoi à « https://exemple.ch/api » de :\n        « n » : 3.\n    Afficher r.\nEn cas d'échec, afficher la sorte de l'échec.", "réseau");
    PROG("Essayer :\n    Afficher la réponse de « grymoir-pas-de-port » à « FA; », à 4800 bauds.\nEn cas d'échec, afficher la sorte de l'échec.", "port");
    PROG("Essayer :\n    Refuser « non ».\nEn cas d'échec, afficher la sorte de l'échec.", "refus");
    PROG("Le x vaut « a ».\nEssayer :\n    Afficher x + 1.\nEn cas d'échec, afficher la sorte de l'échec.", "autre");
    /* 3.24 : la sorte se pose avec le motif, jamais d'après ses mots. Jusqu'à la 3.23, une table cherchait des fragments
     * dans le motif, données du programme comprises : « désignation » en faisait un lien, « absent » une absence. */
    PROG("Essayer :\n    Afficher « désignation » en nombre.\nEn cas d'échec, afficher la sorte de l'échec.", "lecture");
    PROG("Essayer :\n    Afficher « est unique : » en date.\nEn cas d'échec, afficher la sorte de l'échec.", "lecture");
    PROG("Les t valent une table vide.\nEssayer :\n    Afficher la valeur de « Division par zéro » dans les t.\n"
         "En cas d'échec, afficher la sorte de l'échec.", "clé");
    PROG("Essayer :\n    Afficher « absent » après « désign ».\nEn cas d'échec, afficher la sorte de l'échec.", "texte");
    PROG("Les l valent la liste « absent ».\nEssayer :\n    Afficher le 2e élément des l.\nEn cas d'échec, afficher la sorte de l'échec.",
         "rang");
    PROG("Essayer :\n    Afficher « Saisie annulée » en vrai ou faux.\nEn cas d'échec, afficher la sorte de l'échec.", "lecture");
    PROG("Le x vaut « absent ».\nEssayer :\n    Afficher x + 1.\nEn cas d'échec, afficher la sorte de l'échec.", "autre");
    PROG("Le x vaut absent.\nEssayer :\n    Afficher x + 1.\nEn cas d'échec, afficher la sorte de l'échec.", "absence");
    PROG("Les l valent une liste vide.\nEssayer :\n    Afficher la moyenne des l.\nEn cas d'échec, afficher la sorte de l'échec.", "absence");
    PROG("Essayer :\n    Afficher la racine carrée de (0 − 4).\nEn cas d'échec, afficher la sorte de l'échec.", "nombre");
    /* 3.44 : « Afficher « a » = « a ». » : un texte entre guillemets se compare dans Afficher comme ailleurs ; avant, « « = »
     * inattendu », alors que « Afficher n = « a ». » et « Si « a » = « a » » passaient */
    PROG("Afficher « a » = « a » puis « a » ≠ « a » puis « a » est égal à « b » puis « a » n'est pas égal à « b ».\n"
         "Afficher « b » puis « a » = « a ».\nAfficher « x » sur 3 puis « a » suivi de « b ».", "vrai faux faux vrai\nb vrai\nx   ab");
    PROG("Afficher « a » < « b ».", "ERREUR 1:16 Seuls deux nombres ou deux dates se comparent par ordre : la valeur est un texte.");

    PROG("Essayer :\n    Afficher les caractères 3 à 2 de « absent ».\nEn cas d'échec, afficher la sorte de l'échec.", "rang");
    PROG("Essayer :\n    Afficher 1 ÷ 0.\nEn cas d'échec de clé :\n    Afficher « clé ».\nEn cas d'échec de division ou de nombre :\n"
         "    Afficher « division : » puis la sorte de l'échec.\nEn cas d'échec :\n    Afficher « autre ».\n"
         "Essayer :\n    Essayer :\n        Refuser « Stock vide ».\n    En cas d'échec de division :\n        Afficher « jamais ».\n"
         "En cas d'échec :\n    Afficher la sorte de l'échec puis le motif de l'échec.",
         "division : division\nrefus Stock vide");
    /* sans bloc qui convienne, l'échec remonte, avec sa position d'origine ; ce que l'essai a fait reste annulé */
    PROG("Le x vaut 1.\nEssayer :\n    Le x devient 2.\n    Afficher « abc » en nombre.\nEn cas d'échec de réseau :\n    Afficher « jamais ».",
         "ERREUR 4:22 « abc » n'est pas un nombre.");
    PROG("Le x vaut 1.\nEssayer :\n    Essayer :\n        Le x devient 2.\n        Afficher 1 ÷ 0.\n    En cas d'échec d'unicité, afficher 0.\n"
         "En cas d'échec de division, afficher x.", "1");
    /* 3.26 : deux champs du même objet dans une condition « dont » ; un absent rend faux ; 10 ≥ 9,5 en décimal */
    PROG("Une catégorie, conservée, a :\n" \
         "    un nom (texte), unique,\n" \
         "    un plafond (nombre).\n" \
         "Une facture, conservée, a :\n" \
         "    un numéro (texte), unique,\n" \
         "    un montant (nombre),\n" \
         "    un payé (nombre), facultatif,\n" \
         "    un rang (nombre entier),\n" \
         "    une échéance (date),\n" \
         "    un envoi (date), facultatif,\n" \
         "    une catégorie (catégorie), facultative.\n" \
         "La c vaut une nouvelle catégorie :\n" \
         "    Le nom vaut « A ».\n" \
         "    Le plafond vaut 75.\n" \
         "Conserver la c.\n" \
         "Pour créer un numéro et un montant et un payé et un rang et une échéance et un envoi :\n" \
         "    La f vaut une nouvelle facture :\n" \
         "        Le numéro vaut numéro.\n" \
         "        Le montant vaut montant.\n" \
         "        Le payé vaut payé.\n" \
         "        Le rang vaut rang.\n" \
         "        L'échéance vaut échéance.\n" \
         "        L'envoi vaut envoi.\n" \
         "        La catégorie vaut c.\n" \
         "    Conserver la f.\n" \
         "Créer « F1 » et 100 et 40 et 100 et 01.10.2026 et 20.10.2026.\n" \
         "Créer « F2 » et 100 et 100 et 9 et 01.10.2026 et 01.09.2026.\n" \
         "Créer « F3 » et 9,5 et 10 et 9 et 01.11.2026 et absent.\n" \
         "Créer « F4 » et 80 et absent et 80 et 01.12.2026 et 01.12.2026.\n" \
         "Afficher « payé < montant : » puis le nombre de factures conservées dont le payé < le montant.\n" \
         "Afficher « payé ≥ montant : » puis le nombre de factures conservées dont le payé ≥ le montant.\n" \
         "Afficher « rang = montant : » puis le nombre de factures conservées dont le rang = le montant.\n" \
         "Afficher « rang > montant : » puis le nombre de factures conservées dont le rang > le montant.\n" \
         "Afficher « envoi > échéance : » puis le nombre de factures conservées dont l'envoi > l'échéance.\n" \
         "Afficher « montant > plafond : » puis le nombre de factures conservées dont le montant > le plafond de la catégorie.\n" \
         "Afficher « à travers et et : » puis le nombre de factures conservées dont le payé < le montant et l'envoi > l'échéance.\n" \
         "Pour chaque facture conservée dont l'échéance > l'envoi, par numéro :\n" \
         "    Afficher le numéro de la facture.\n",
         "payé < montant : 1\npayé ≥ montant : 2\nrang = montant : 2\nrang > montant : 0\nenvoi > échéance : 1\nmontant > plafond : 3\nà travers et et : 1\nF2");
#define EXISTE_E "Un barème, conservé, a :\n    une année (nombre entier), unique,\n    un taux (nombre).\nUne facture, conservée, a :\n    un montant (nombre),\n    un payé (nombre).\n"
    /* 3.27 : « S'il existe un … conservé dont … », « S'il n'existe aucun … », « Sinon s'il … » */
    PROG("Un barème, conservé, a :\n" \
         "    une année (nombre entier), unique,\n" \
         "    un taux (nombre).\n" \
         "Une facture, conservée, a :\n" \
         "    un montant (nombre),\n" \
         "    un payé (nombre).\n" \
         "Le b vaut un nouveau barème :\n" \
         "    L'année vaut 2026.\n" \
         "    Le taux vaut 5,3.\n" \
         "Conserver le b.\n" \
         "S'il existe un barème conservé dont l'année est 2026, afficher « 2026 existe ».\n" \
         "S'il existe un barème conservé dont l'année est 2027, afficher « 2027 existe ».\n" \
         "Sinon, afficher « pas de 2027 ».\n" \
         "S'il n'existe aucun barème conservé dont l'année est 2027 :\n" \
         "    Afficher « aucun 2027 ».\n" \
         "S'il n'existe aucune facture conservée, afficher « aucune facture ».\n" \
         "Si 1 > 2, afficher « non ».\n" \
         "Sinon s'il existe un barème conservé, afficher « sinon s'il ».\n" \
         "S'il existe une facture conservée dont le payé < le montant, afficher « impayée ».\n",
         "2026 existe\npas de 2027\naucun 2027\naucune facture\nsinon s'il");
    PROG(EXISTE_E "S'il existe une barème conservé, afficher 1.", "ERREUR 7:13 Accord : « un barème ».");
    PROG(EXISTE_E "S'il n'existe aucun facture conservée, afficher 1.", "ERREUR 7:15 Accord : « aucune facture ».");
    PROG(EXISTE_E "S'il existe un barème supprimé, afficher 1.", "ERREUR 7:23 « il existe » cherche parmi les objets conservés, pas dans la corbeille.");
    PROG(EXISTE_E "Si il existe un barème conservé, afficher 1.", "ERREUR 7:1 « si il » s'élide : « S'il existe un barème conservé dont … », « S'il n'existe aucun … ».");
    PROG(EXISTE_E "S'il existe le barème conservé, afficher 1.", "ERREUR 7:13 « un » ou « une » attendu : « S'il existe un barème conservé dont … ».");
    PROG(EXISTE_E "S'il existe un client conservé, afficher 1.", "ERREUR 7:16 Une entité conservée attendue : « S'il existe un barème conservé dont … ».");
    PROG(EXISTE_E "S'il y a un barème conservé, afficher 1.", "ERREUR 7:6 « il existe » attendu : « S'il existe un barème conservé dont l'année est 2027, … ».");
    /* 3.28 : les adjectifs définis. L'objet (« Si la facture est impayée ») et la recherche (« les factures conservées
     * impayées ») passent par la même définition, dans la base : leurs comptes doivent être égaux, absents compris. */
    PROG("Une personne, conservée, a :\n" \
         "    un nom (texte), unique.\n" \
         "Une facture, conservée, a :\n" \
         "    un numéro (texte), unique,\n" \
         "    un montant (nombre),\n" \
         "    un payé (nombre), facultatif,\n" \
         "    une échéance (date),\n" \
         "    une catégorie (texte), facultative,\n" \
         "    un client (personne), facultatif.\n" \
         "Une facture est impayée si le payé < le montant ou le payé est absent.\n" \
         "Une facture est échue si l'échéance < 15.03.2027.\n" \
         "Une facture est en litige si la catégorie est « litige » et le nom du client commence par « A ».\n" \
         "Une facture est soldée si le payé ≥ le montant.\n" \
         "Le a vaut une nouvelle personne :\n" \
         "    Le nom vaut « Ana ».\n" \
         "Conserver le a.\n" \
         "Le b vaut une nouvelle personne :\n" \
         "    Le nom vaut « Bob ».\n" \
         "Conserver le b.\n" \
         "Le k vaut 0.\n" \
         "Répéter 12 fois :\n" \
         "    Le k devient k + 1.\n" \
         "    La f vaut une nouvelle facture :\n" \
         "        Le numéro vaut « F » suivi de k.\n" \
         "        Le montant vaut k × 10.\n" \
         "        L'échéance vaut 01.03.2027.\n" \
         "    Si le reste de k par 3 = 0, le payé de la f devient k × 10.\n" \
         "    Si le reste de k par 3 = 1, le payé de la f devient k × 5.\n" \
         "    Si le reste de k par 2 = 0, l'échéance de la f devient 01.04.2027.\n" \
         "    Si le reste de k par 4 = 0, la catégorie de la f devient « litige ».\n" \
         "    Si le reste de k par 5 < 3, le client de la f devient a.\n" \
         "    Sinon, le client de la f devient b.\n" \
         "    Conserver la f.\n" \
         "Pour vérifier un adjectif et un compte et un autre compte :\n" \
         "    Si compte = autre compte, afficher adjectif puis « : » puis compte.\n" \
         "    Sinon, afficher adjectif puis « : DIFFÉRENT » puis compte puis « / » puis autre compte.\n" \
         "Le n1 vaut 0.\n" \
         "Le n2 vaut 0.\n" \
         "Le n3 vaut 0.\n" \
         "Le n4 vaut 0.\n" \
         "Pour chaque facture conservée :\n" \
         "    Si la facture est impayée, le n1 devient n1 + 1.\n" \
         "    Si la facture est échue, le n2 devient n2 + 1.\n" \
         "    Si la facture est en litige, le n3 devient n3 + 1.\n" \
         "    Si la facture n'est pas soldée, le n4 devient n4 + 1.\n" \
         "Vérifier « impayée » et le nombre de factures conservées impayées et n1.\n" \
         "Vérifier « échue » et le nombre de factures conservées échues et n2.\n" \
         "Vérifier « en litige » et le nombre de factures conservées en litige et n3.\n" \
         "Vérifier « non soldée » et 12 − le nombre de factures conservées soldées et n4.\n",
         "impayée : 8\néchue : 6\nen litige : 1\nnon soldée : 8");
    PROG("Une facture, conservée, a :\n" \
         "    un numéro (texte), unique,\n" \
         "    un montant (nombre),\n" \
         "    un payé (nombre),\n" \
         "    une échéance (date).\n" \
         "Une facture est impayée si le payé < le montant.\n" \
         "Une facture est en retard si l'échéance < aujourd'hui et le payé < le montant.\n" \
         "Pour créer un numéro et un montant et un payé et une échéance :\n" \
         "    La f vaut une nouvelle facture :\n" \
         "        Le numéro vaut numéro.\n" \
         "        Le montant vaut montant.\n" \
         "        Le payé vaut payé.\n" \
         "        L'échéance vaut échéance.\n" \
         "    Conserver la f.\n" \
         "Créer « F1 » et 100 et 40 et 01.10.2026.\n" \
         "Créer « F2 » et 100 et 100 et 01.10.2026.\n" \
         "Créer « F3 » et 50 et 0 et 01.01.2030.\n" \
         "Afficher le nombre de factures conservées impayées.\n" \
         "Afficher le nombre de factures conservées en retard.\n" \
         "Pour chaque facture conservée impayée dont le montant > 60, par numéro :\n" \
         "    Afficher le numéro de la facture.\n" \
         "S'il existe une facture conservée en retard, afficher « du retard ».\n" \
         "La g vaut la facture conservée dont le numéro est « F2 ».\n" \
         "Si la g est impayée, afficher « F2 impayée ».\n" \
         "Si la g n'est pas impayée, afficher « F2 payée ».\n" \
         "Le payé de la g devient 10.\n" \
         "Si la g est impayée, afficher « F2 impayée maintenant ».\n",
         "2\n1\nF1\ndu retard\nF2 payée\nF2 impayée maintenant");
    PROG("Un client, conservé, a :\n" \
         "    un nom (texte),\n" \
         "    un solde (nombre).\n" \
         "Un membre, conservé, est un client.\n" \
         "Un client est débiteur si le solde < 0.\n" \
         "Le m vaut un nouveau membre :\n" \
         "    Le nom vaut « M ».\n" \
         "    Le solde vaut −5.\n" \
         "Conserver le m.\n" \
         "Le c vaut un nouveau client :\n" \
         "    Le nom vaut « C ».\n" \
         "    Le solde vaut 5.\n" \
         "Conserver le c.\n" \
         "Afficher le nombre de clients conservés débiteurs.\n" \
         "Afficher le nombre de membres conservés débiteurs.\n" \
         "Si le m est débiteur, afficher « m débiteur ».\n" \
         "Si le c n'est pas débiteur, afficher « c pas débiteur ».\n",
         "1\n1\nm débiteur\nc pas débiteur");
#define ADJ_E "Une personne, conservée, a :\n    un nom (texte), unique.\nUne facture, conservée, a :\n    un numéro (texte), unique,\n    un montant (nombre),\n    un payé (nombre), facultatif,\n    une échéance (date),\n    une catégorie (texte), facultative,\n    un client (personne), facultatif.\n"
    PROG(ADJ_E "Un client est impayé si le payé < le montant.", "ERREUR 10:4 « client » n'est pas une entité conservée : un adjectif se définit pour une entité, « Une facture est impayée si … » (3.28).");
    PROG(ADJ_E "Un facture est impayée si le payé < le montant.", "ERREUR 10:1 Accord : « Une facture ».");
    PROG(ADJ_E "Une facture est positive si le payé > 0.", "ERREUR 10:17 « positive » est un mot du langage (« est positive ») : choisis un autre adjectif.");
    PROG(ADJ_E "Une facture est chère si le prix > 100.", "ERREUR 10:29 « prix » inconnu.");
    PROG(ADJ_E "Une facture est impayée si le payé < le montant.\nUne facture est impayée si le payé < 3.", "ERREUR 11:17 « impayée » est déjà défini pour une facture (ligne 10).");
    PROG(ADJ_E "Une facture est impayée si le payé < le montant.\nAfficher le nombre de factures conservées impayée.", "ERREUR 11:43 Accord : « conservées impayées ».");
    PROG(ADJ_E "Une facture est impayée si le payé < le montant.\nPour chaque facture conservée :\n    Si la facture est impayées, afficher 1.", "ERREUR 12:23 Accord : « est impayée ».");
    PROG(ADJ_E "Une facture est impayée si le payé < le montant.\nLa f vaut une nouvelle facture :\n    Le numéro vaut « X ».\n    Le montant vaut 3.\n    L'échéance vaut 01.01.2027.\nSi la f est impayée, afficher 1.", "ERREUR 15:4 Cette facture n'est pas conservée : un adjectif défini se vérifie dans la base. Conserve-la d'abord.");
    PROG(ADJ_E "Une facture est impayée si le payé < le montant.\nLe a vaut une nouvelle personne :\n    Le nom vaut « Z ».\nConserver le a.\nSi le a est impayée, afficher 1.", "ERREUR 14:4 L'adjectif se dit d'une facture : cet objet est une personne.");
    /* Tables (§ 13.11) */
    PROG("Les tarifs valent la table où « 7601 » vaut 24 et « 7602 » vaut 12.\nLes compteurs valent une table vide.\n"
         "Dans les compteurs, « CQ » vaut 0.\nDans les compteurs, « CQ » devient la valeur de « CQ » dans les compteurs + 1.\n"
         "Afficher la valeur de « 7601 » dans les tarifs.\nPour chaque code parmi les clés des tarifs :\n"
         "    Afficher code puis la valeur de code dans les tarifs.\n"
         "Si « 7603 » n'est pas parmi les clés des tarifs, afficher « inconnu ».\nLes tarifs perdent « 7602 ».\n"
         "Les tarifs perdent « absent ».\nAfficher le nombre de tarifs puis les tarifs.\n"
         "Afficher les compteurs puis les valeurs des compteurs.",
         "24\n7601 24\n7602 12\ninconnu\n1 7601 : 24\nCQ : 1 1");
    PROG("Les t valent la table où 1 vaut « un » et 2 vaut « deux ».\nLes u valent les t.\nDans les u, 3 vaut « trois ».\n"
         "Dans les t, 1,0 devient « UN ».\nAfficher les t puis les u.\n"
         "Les a valent la table où 1 vaut 2 et 3 vaut 4.\nLes b valent la table où 3 vaut 4 et 1 vaut 2.\n"
         "Les c valent la table où 1 vaut 2 et 3 vaut 5.\nAfficher (les a = les b) puis (les a = les c).\n"
         "Les k valent les clés des a.\nAfficher le dernier élément des k.",
         "1 : UN, 2 : deux 1 : un, 2 : deux, 3 : trois\nvrai faux\n3");
    PROG("Un membre a : un nom.\nLe m vaut un nouveau membre :\n    Le nom vaut « Ana ».\nLes rôles valent une table vide.\n"
         "Dans les rôles, m vaut « trésorière ».\nAfficher la valeur de m dans les rôles.", "trésorière");
    PROG("La somme d'un n :\n    Les t valent une table vide.\n    Dans les t, « x » vaut n.\n"
         "    Dans les t, « x » devient la valeur de « x » dans les t × 2.\n    Rendre la valeur de « x » dans les t.\n"
         "Afficher la somme de 21.", "42");
    PROG("Les t valent une table vide.\nDans les t, « a » vaut 1.\nDans les t, « a » vaut 2.",
         "ERREUR 3:1 « a » est déjà une clé des t. Pour changer sa valeur, écris : Dans les t, « a » devient …");
    PROG("Les t valent une table vide.\nDans les t, « a » devient 2.",
         "ERREUR 2:1 « a » n'est pas une clé des t. Pour l'ajouter, écris : Dans les t, « a » vaut …");
    PROG("Les t valent une table vide.\nAfficher la valeur de « z » dans les t.", "ERREUR 2:10 « z » n'est pas une clé des t.");
    PROG("Les t valent la table où « a » vaut 1 et « a » vaut 2.", "ERREUR 1:14 « a » est déjà une clé des t.");
    PROG("Les t valent la table où 2026 vaut 1 et 2026 vaut 2.", "ERREUR 1:14 2026 est déjà une clé des t.");
    /* Découper un texte (§ 4.6) */
    PROG("La r vaut « FA014074000; ».\nAfficher (la r après « FA » avant « ; ») en nombre.\nAfficher les caractères 3 à 11 de la r.\n"
         "Afficher les 2 premiers caractères de la r puis le dernier caractère de la r.\n"
         "Afficher le 3e caractère de « été » puis la position de « 4 » dans la r.\n"
         "Les cellules valent les morceaux de « Ana;Bob;;Zoé » séparés par « ; ».\n"
         "Afficher le nombre de cellules puis le 4e élément des cellules.\nLe n vaut 2.\n"
         "Afficher le caractère de rang n + 1 de la r puis les n derniers caractères de la r.",
         "14'074'000\n014074000\nFA ;\né 5\n4 Zoé\n0 0;");
    PROG("Afficher les 5 premiers caractères de « abc » puis les 0 derniers caractères de « abc » suivi de « | ».\n"
         "Afficher la position de « z » dans « abc » puis la position de « bc » dans « abcbc » puis le 1er caractère de « œuf ».\n"
         "Les v valent les morceaux de « » séparés par « ; ».\nLes u valent les morceaux de « a » séparés par « ; ».\n"
         "Afficher le nombre de v puis le nombre de u puis « ÉTÉ » après « É ».",
         "abc |\n0 2 œ\n1 1 TÉ");
    /* un nom déclaré l'emporte sur les tournures (§ 4.6, § 13.10) : Praxis a « la position d'essai » */
    PROG("La position d'essai vaut 3.\nLe premier caractère de rang vaut 4.\nLe dernier élément vaut 5.\n"
         "Afficher la position d'essai puis le premier caractère de rang puis le dernier élément.", "3 4 5");
    PROG("Afficher « a;b » après « ; » avant « x ».",
         "ERREUR 1:10 « x » n'est pas dans « b » : vérifie-le d'abord avec « contient ».");
    PROG("Afficher « abc » après « ».", "ERREUR 1:10 « après » cherche un texte vide : rien à trouver.");
    PROG("Afficher les morceaux de « a » séparés par « ».",
         "ERREUR 1:10 « séparés par » attend un séparateur, pas un texte vide.");
    PROG("Afficher le 4e caractère de « abc ».", "ERREUR 1:10 Pas de 4e caractère : le texte n'en a que 3.");
    PROG("Afficher le premier caractère de « ».", "ERREUR 1:10 Pas de premier caractère : le texte est vide.");
    PROG("Afficher les caractères 3 à 2 de « abc ».",
         "ERREUR 1:10 Les caractères 3 à 2 : la première borne dépasse la seconde.");
    PROG("Afficher les caractères 2 à 9 de « abc ».", "ERREUR 1:10 Pas de 9e caractère : le texte n'en a que 3.");
    PROG("Afficher les 2,5 premiers caractères de « abc ».",
         "ERREUR 1:10 Un nombre de caractères est un nombre entier positif ou nul, pas 2,5.");
    PROG("Afficher le caractère de rang 0 de « abc ».", "ERREUR 1:10 Un rang est un nombre entier à partir de 1, pas 0.");
    PROG("Afficher le 1er caractère de 12.", "ERREUR 1:10 « le 3e caractère de » s'applique à un texte, pas à un nombre.");
    PROG("Afficher la position de 1 dans « a ».", "ERREUR 1:10 « la position de » cherche un texte, pas un nombre.");
    PROG("Les étapes valent la liste « tri », « lavage », « tri » et « séchage ».\nLes étapes gagnent « tri ».\n"
         "Afficher les étapes puis le nombre d'étapes.\nAfficher le 3e élément des étapes puis le premier élément des étapes "
         "puis le dernier élément des étapes.\nLe n vaut 1.\nAfficher l'élément de rang n + 1 des étapes.\n"
         "Les étapes perdent « tri ».\nAfficher les étapes.\nLes étapes perdent « absent ».\nAfficher le nombre d'étapes.",
         "tri, lavage, tri, séchage, tri 5\ntri tri tri\nlavage\nlavage, tri, séchage, tri\n4");
    PROG("Les étapes valent la liste 1 et 1.\nLes autres valent les étapes.\nLes autres gagnent 1.\n"
         "Afficher le nombre d'étapes puis le nombre d'autres.\nLes étapes deviennent 2 et 2.\nAfficher les étapes.\n"
         "Les v valent une liste vide.\nLes v gagnent 3.\nLes v gagnent 3.\nAfficher les v jointes par « + ».",
         "2 3\n2, 2\n3+3");
    PROG("Les c valent « a », « b » et « a ».\nAfficher le 2e élément des c puis le dernier élément des c.", "b b");
    PROG("Les m valent les mots de « CQ CQ de HB9 ».\nAfficher le nombre de m puis le 2e élément des m.", "4 CQ");
    PROG("La r vaut « {\"collection\": [1, 2, 2]} ».\nLes e valent les éléments du champ « collection » de la r.\n"
         "Afficher le nombre de e puis le dernier élément des e.", "3 2");
    PROG("Un membre a : un nom.\nLe a vaut un nouveau membre :\n    Le nom vaut « Ana ».\nLes l valent la liste a et a.\n"
         "Afficher le nom du 1er élément des l puis le nom de l'élément de rang 2 des l.", "Ana Ana");
    /* égalité : deux listes dans l'ordre, deux ensembles dans un ordre quelconque, jamais l'une avec l'autre ;
     * comparer deux ensembles plantait la machine avant la 2.89 */
    PROG("Les x valent la liste 1, 2 et 2.\nLes y valent la liste 1, 2 et 2.\nLes z valent la liste 2, 1 et 2.\n"
         "Les e valent 2 et 1.\nLes f valent 1 et 2.\nLes g valent 1 et 2.\nLes h valent la liste 1 et 2.\n"
         "Afficher (les x = les y) puis (les x = les z) puis (les e = les f) puis (les g = les h) puis (les e ≠ les f).",
         "vrai faux vrai faux faux");
    PROG("Le deuxième d'un nombre vaut nombre.\nLes l valent la liste 1 et 2.\nAfficher le deuxième du 2e élément des l.", "2");
    PROG("Les l valent la liste 1 et 2.\nAfficher l'élément de rang 2,5 des l.",
         "ERREUR 2:10 Un rang est un nombre entier à partir de 1, pas 2,5.");
    PROG("Les l valent la liste 1 et 2.\nAfficher l'élément de rang « a » des l.",
         "ERREUR 2:10 Un rang est un nombre entier à partir de 1, pas un texte.");
    PROG("Les l valent la liste 1 et 2.\nAfficher le 5e élément des l.", "ERREUR 2:10 Pas de 5e élément : il n'y en a que 2.");
    PROG("Les l valent une liste vide.\nAfficher le 1er élément des l.", "ERREUR 2:10 Pas de 1er élément : la liste est vide.");
    PROG("Les l valent une liste vide.\nAfficher le premier élément des l.", "ERREUR 2:10 Pas de premier élément : la liste est vide.");
    PROG("Les l valent une liste vide.\nAfficher le dernier élément des l.", "ERREUR 2:10 Pas de dernier élément : la liste est vide.");
    /* Exemples (§ 9.6) : ignorés à l'exécution, vérifiés en mode exemples */
    PROG("Le carré d'un nombre vaut nombre × nombre.\nExemple : le carré de 2 vaut 5.\nAfficher 1.", "1");
    compilateur_mode_exemples(1);
    PROG("Le carré d'un nombre vaut nombre × nombre.\nExemple : le carré de 7 vaut 49.\nExemple : le carré de 2 vaut 5.\n"
         "Exemple : le carré de « a » vaut 1.\nExemple : « a » en majuscules vaut « A ».\nAfficher 1.\nLe x vaut 2.",
         "✓ ligne 2 : le carré de 7 vaut 49\n✗ ligne 3 : le carré de 2 vaut 5 ; obtenu : 4\n"
         "✗ ligne 4 : le carré de « a » vaut 1 ; erreur : MULTIPLICATION impossible : un des opérandes est un texte.\n"
         "✓ ligne 5 : « a » en majuscules vaut « A »");
    compilateur_mode_exemples(0);
    PROG("Le x vaut 3.\nExemple : x vaut 3.", "~« x » n'est pas visible dans un calcul");
    PROG("Le carré d'un nombre :\n    Exemple : 1 vaut 1.\n    Rendre nombre.", "~Un exemple se place au premier niveau");
    PROG("Exemple : 1 + 1.", "~Un exemple dit ce que vaut une expression");
    /* Écart entre deux dates (§ 14.6), hasard (§ 3.6) */
    PROG("Afficher le nombre de mois entre 31.01.2026 et 28.02.2026 puis le nombre de mois entre 31.01.2026 et 27.02.2026.\n"
         "Afficher le nombre d'années entre 21.09.1990 et 20.09.2026 puis le nombre d'ans entre 21.09.1990 et 21.09.2026.\n"
         "Afficher le nombre de jours entre 01.01.2026 et 01.03.2026 puis le nombre de semaines entre 01.01.2026 et 01.03.2026.\n"
         "Afficher le nombre de mois entre 15.03.2026 et 14.01.2026 puis le nombre d'années entre 21.09.2026 et 21.09.1990.\n"
         "Afficher le nombre d'années entre 29.02.2024 et 28.02.2025 puis le nombre de jours entre 01.01.2026 et 01.01.2026 + 3.",
         "1 0\n35 36\n59 8\n−2 −36\n1 3");
    PROG("Afficher le nombre de mois entre 3 et 01.01.2026.", "ERREUR 1:10 Un écart se mesure entre deux dates, pas avec un nombre.");
    PROG("Afficher le nombre d'mois entre 01.01.2026 et 01.02.2026.", "~« le nombre de mois entre … »");
    PROG("Les vus valent un ensemble vide.\nLe juste vaut vrai.\nRépéter 600 fois :\n    Le n vaut un nombre au hasard de 6 à 1.\n"
         "    Si n < 1 ou n > 6, le juste devient faux.\n    Les vus gagnent n.\nAfficher juste puis le nombre de vus.\n"
         "Les faces valent « pile » et « face ».\nAfficher un élément au hasard parmi les faces est parmi les faces.",
         "vrai 6\nvrai");
    PROG("Le dé d'un n vaut un nombre au hasard de 1 à n.", "~Un calcul ne dépend pas du hasard");
    /* Heures (§ 14.7) */
    PROG("Une réunion, conservée, a : un titre (texte), un début (heure), une fin (heure), facultative.\n"
         "La r vaut une nouvelle réunion :\n    Le titre vaut « Comité ».\n    Le début vaut 19:30.\nConserver r.\n"
         "La s vaut une nouvelle réunion :\n    Le titre vaut « Tir ».\n    Le début vaut 8:05.\nConserver s.\n"
         "Pour chaque réunion conservée, par début, afficher début de la réunion puis titre de la réunion.\n"
         "Afficher le nombre de réunions conservées dont le début est supérieur à 12:00.",
         "08:05 Tir\n19:30 Comité\n1");
    PROG("Afficher 23:50 + 15 minutes puis 8:05 − 2 heures puis 14:30 − 8:05 puis le nombre d'heures entre 8:05 et 19:30.\n"
         "Afficher 8:05 < 19:30 puis 12:00 = 12:00 puis « 7:45 » en heure + 1 heure puis le nombre de minutes entre 19:30 et 8:05.",
         "00:05 06:05 385 11\nvrai vrai 08:45 −685");
    PROG("Le t vaut maintenant.\nAfficher t ≥ 0:00 et t ≤ 23:59.", "vrai");
    PROG("Afficher 24:00.", "~L'heure « 24:00 » n'existe pas : de 0:00 à 23:59.");
    PROG("Un rendez-vous a : un titre.", "ERREUR 1:10 « rendez-vous » : un nom ne prend pas de trait d'union, « - » est une "
         "soustraction (§ 1.4). Écris « rendez vous », en deux mots.");
    PROG("Le total vaut 3.\nLe remise vaut 1.\nAfficher total-remise puis total-1.", "2 2");
    PROG("Afficher 8:05 + 1.", "~ADDITION impossible avec une heure");
    PROG("Afficher 8:05 + 1 jour.", "~Une heure se décale de minutes ou d'heures, pas de jours.");
    PROG("Afficher 01.01.2026 + 3 minutes.", "~Des minutes s'ajoutent à une heure, pas à une date.");
    PROG("Afficher « 25:00 » en heure.", "~« 25:00 » n'est pas une heure : écris heures:minutes (14:30).");
    /* 2.60 : la liste d'un champ JSON, son nombre d'éléments ; les fuseaux (l'heure suisse, été et hiver) */
    PROG("La r vaut « {\"c\":[{\"u\":\"a\"},{\"u\":\"b\"},{\"u\":\"a\"}],\"x\":1} ».\n"
         "Afficher le nombre d'éléments du champ « c » de la r.\n"
         "Pour chaque élément du champ « c » de la r :\n    Afficher le champ « u » de l'élément.",
         "3\na\nb\na");
    PROG("La r vaut « {\"x\":1} ».\nAfficher le nombre d'éléments du champ « x » de la r.", "~Le champ « x » n'est pas une liste.");
    /* 2.84 : un XML lu par « le champ » : la racine omise, les préfixes ignorés, un répété en liste, un seul aussi, les
       attributs d'un texte chez son parent, les entités, CDATA et commentaires ; un XML mal formé */
    PROG("La r vaut « <?xml version=\"1.0\"?><!-- avis --><ns:Doc xmlns:ns=\"urn:x\"><ns:A><ns:N Ccy=\"CHF\"> 1.50 </ns:N>"
         "<ns:N Ccy=\"EUR\">2</ns:N><ns:T>a &amp; b &#233;<![CDATA[<c>]]></ns:T></ns:A><ns:B><ns:K>seul</ns:K></ns:B></ns:Doc> ».\n"
         "Afficher le nombre d'éléments du champ « A.N » de la r.\n"
         "Afficher le champ « A.N » de la r puis le champ « A.N.1 » de la r puis le champ « A.N@Ccy » de la r.\n"
         "Afficher le champ « A.T » de la r.\n"
         "Pour chaque b du champ « B » de la r :\n    Afficher le champ « K » du b.\n"
         "Afficher le champ « B.0.K » de la r puis le champ « B.1.K » de la r est absent puis le champ « Z » de la r est absent.",
         "2\n1.50 2 CHF\na & b é<c>\nseul\nseul vrai vrai");
    PROG("La r vaut « <a><b>1</a> ».\nAfficher le champ « b » de la r.",
         "~Ce n'est pas un XML lisible : « b » ne s'y lit pas. XML mal formé, ligne 1 : la balise fermante ne répond pas à l'élément ouvert.");
    PROG("La r vaut « <a><b>1</b></a> ».\nPour chaque x du champ « c » de la r :\n    Afficher x.", "~Aucun élément « c » dans ce XML.");
    PROG("Afficher le champ « a » de 3.", "~« le champ « … » de » lit un texte (la réponse d'un envoi) ou un fichier.");
    /* 3.62 : un calendrier iCalendar lu par « le champ » (RFC 5545) : VCALENDAR pour racine, un composant répété en liste, un
       seul aussi, une propriété en champ (son nom en majuscules), un paramètre en « PROPRIÉTÉ@PARAMÈTRE », les lignes pliées
       dépliées, les échappements du texte ; une propriété à fuseau garde « TZID=… : » devant sa valeur */
    PROG("Le c vaut le texte suivant :\n    BEGIN:VCALENDAR\n    VERSION:2.0\n    BEGIN:VEVENT\n    UID:a1@x\n"
         "    SUMMARY:Séance\\, salle 2\\; étage\\\\ bas\n      et fin\n    DESCRIPTION:un\\ndeux\n"
         "    DTSTART;TZID=Europe/Zurich:20261128T130000\n    ATTENDEE;CN=\"Dupont; Jean: chef\":mailto:j@x.ch\n"
         "    ATTENDEE:mailto:k@x.ch\n    BEGIN:VALARM\n    TRIGGER:-PT15M\n    END:VALARM\n    END:VEVENT\n"
         "    BEGIN:VEVENT\n    UID:a2@x\n    summary:Deux\n    DTSTART:20261129T090000Z\n    END:VEVENT\n    END:VCALENDAR\n"
         "Afficher le champ « VERSION » du c.\nAfficher le nombre d'éléments du champ « VEVENT » du c.\n"
         "Pour chaque e du champ « VEVENT » du c :\n    Afficher le champ « UID » de e puis le champ « SUMMARY » de e.\n"
         "Afficher le champ « VEVENT.0.DESCRIPTION » du c.\n"
         "Afficher le champ « VEVENT.0.ATTENDEE@CN » du c.\nAfficher le nombre d'éléments du champ « VEVENT.0.ATTENDEE » du c.\n"
         "Afficher le champ « VEVENT.0.ATTENDEE.1 » du c.\nAfficher le champ « VEVENT.0.VALARM.TRIGGER » du c.\n"
         "Afficher le champ « VEVENT.0.DTSTART » du c puis le champ « VEVENT.0.DTSTART@TZID » du c.\n"
         "Afficher le champ « VEVENT.1.DTSTART » du c puis le champ « VEVENT.2.UID » du c est absent.",
         "2.0\n2\na1@x Séance, salle 2; étage\\ bas et fin\na2@x Deux\nun\ndeux\nDupont; Jean: chef\n2\nmailto:k@x.ch\n-PT15M\n"
         "TZID=Europe/Zurich:20261128T130000 Europe/Zurich\n20261129T090000Z vrai");
    /* un composant seul se lit aussi : c'est ce qu'une liste rend, le composant tel qu'écrit */
    PROG("Le c vaut le texte suivant :\n    BEGIN:VEVENT\n    UID:seul\n    END:VEVENT\nAfficher le champ « UID » du c.", "seul");
    PROG("Le c vaut le texte suivant :\n    BEGIN:VCALENDAR\n    BEGIN:VEVENT\n    UID:seul\n    END:VEVENT\n    END:VCALENDAR\n"
         "Pour chaque e du champ « VEVENT » du c :\n    Afficher e.", "BEGIN:VEVENT\nUID:seul\nEND:VEVENT");
    PROG("Le c vaut le texte suivant :\n    BEGIN:VEVENT\n    UID:seul\n    END:VEVENT\n"
         "Pour chaque t du champ « VTODO » du c :\n    Afficher t.", "~Aucun élément « VTODO » dans ce calendrier.");
    PROG("Le c vaut le texte suivant :\n    BEGIN:VCALENDAR\n    BEGIN:VEVENT\n    END:VCALENDAR\nAfficher le champ « X » du c.",
         "~Ce n'est pas un calendrier lisible : « X » ne s'y lit pas. Calendrier mal formé, ligne 3 : « END:VCALENDAR » ne ferme pas « VEVENT ».");
    PROG("Le c vaut le texte suivant :\n    BEGIN:VCALENDAR\n    VERSION:2.0\nAfficher le champ « X » du c.",
         "~Calendrier mal formé, ligne 2 : « VCALENDAR » n'est pas fermé.");
    PROG("Le c vaut le texte suivant :\n    BEGIN:VCALENDAR\n    sans deux points\n    END:VCALENDAR\nAfficher le champ « X » du c.",
         "~Calendrier mal formé, ligne 2 : « : » attendu après le nom de la propriété.");
    PROG("Le c vaut le texte suivant :\n    BEGIN:VCALENDAR\n    END:VCALENDAR\n    VERSION:2.0\nAfficher le champ « X » du c.",
         "~Calendrier mal formé, ligne 3 : du contenu après la fin du calendrier.");
#ifndef _WIN32
    /* L'heure suisse, quel que soit l'ordinateur, par TZ. Pas sous Windows : son C (UCRT) n'a ni setenv ni la base
       des fuseaux (« Europe/Zurich »), et sa forme « CET-1CEST » suit les dates d'été américaines ; l'exécution
       y prend le fuseau du système, celui de l'utilisateur, que ces essais ne peuvent pas fixer. */
    {
        extern int setenv(const char *, const char *, int);
        extern void tzset(void);
        setenv("TZ", "Europe/Zurich", 1);
        tzset();
    }
    PROG("Afficher « 2026-10-28T13:30:00Z » en date locale puis « 2026-10-28T13:30:00Z » en heure locale.", "28.10.2026 14:30");
    PROG("Afficher « 2026-07-01T13:30:00.000000Z » en heure locale puis « 2026-10-28T23:30:00Z » en date locale.", "15:30 29.10.2026");
    PROG("Afficher 28.10.2026 en format universel puis 01.07.2026 en format universel.", "2026-10-27T23:00:00Z 2026-06-30T22:00:00Z");
    /* 3.62 : les moments d'un calendrier (RFC 5545, § 3.3.5) : la forme de base en UTC ; sans fuseau, l'heure de
       l'ordinateur ; avec le fuseau de l'ordinateur ; un autre fuseau refusé ; un jour entier n'a pas d'heure */
    PROG("Afficher « 20261028T133000Z » en date locale puis « 20261028T133000Z » en heure locale.", "28.10.2026 14:30");
    PROG("Afficher « 20261028T233000Z » en date locale puis « 20260701T133000 » en heure locale.", "29.10.2026 13:30");
    PROG("Afficher « TZID=Europe/Zurich:20261128T130000 » en date locale puis « TZID=Europe/Zurich:20261128T130000 » en heure locale.",
         "28.11.2026 13:00");
    PROG("Afficher « TZID=America/New_York:20261128T130000 » en heure locale.",
         "~Le fuseau « America/New_York » n'est pas celui de l'ordinateur (« Europe/Zurich ») : GrymoiR ne le convertit pas encore.");
    PROG("Afficher « 20261128 » en date locale puis « 20261128 » en heure locale est absent.", "28.11.2026 vrai");
    PROG("Afficher « 20261340T000000Z » en date locale.", "~n'est pas un moment avec son fuseau");
    /* 3.63 : un calendrier déclaré s'écrit en iCalendar (RFC 5545) : un événement par « l'événement : », son identifiant
       (un objet conservé ou un texte), son début à l'heure de l'ordinateur écrit en temps universel, sa durée ou sa fin ;
       un champ absent n'est pas écrit ; le fichier se relit par « le champ » (3.62) */
    PROG("Une séance, conservée, a :\n    une date (date),\n    une heure (heure),\n    une durée (nombre entier),\n    un titre (texte), facultatif.\n"
         "La a vaut une nouvelle séance :\n    La date vaut 28.11.2026.\n    L'heure vaut 14:00.\n    La durée vaut 60.\n    Le titre vaut « Bilan; suite, fin ».\nConserver la a.\n"
         "La b vaut une nouvelle séance :\n    La date vaut 01.07.2026.\n    L'heure vaut 9:30.\n    La durée vaut 45.\nConserver la b.\n"
         "Le calendrier des séances, « Praxis », montre :\n    Pour chaque séance conservée, par date :\n        l'événement :\n"
         "            l'identifiant : la séance,\n            le début : la date de la séance à l'heure de la séance,\n"
         "            la durée : la durée de la séance,\n            le titre : le titre de la séance,\n            le lieu : « Cabinet ».\n"
         "Le f vaut le calendrier des séances.\nAfficher le nom de fichier du f.\nAfficher le nombre d'éléments du champ « VEVENT » du f.\n"
         "Pour chaque e du champ « VEVENT » du f :\n"
         "    Afficher le champ « UID » de e puis le champ « DTSTART » de e puis le champ « DTEND » de e puis le champ « SUMMARY » de e est absent.\n"
         "Afficher le champ « VEVENT.1.SUMMARY » du f puis le champ « VEVENT.1.LOCATION » du f.\n"
         "Afficher le champ « VERSION » du f puis le champ « PRODID » du f puis le champ « X-WR-CALNAME » du f.\n"
         "Afficher le champ « VEVENT.1.DTSTART » du f en heure locale puis le champ « VEVENT.0.DTSTAMP » du f est absent.",
         "Praxis.ics\n2\nséance-2@grymoir 20260701T073000Z 20260701T081500Z vrai\nséance-1@grymoir 20261128T130000Z 20261128T140000Z faux\n"
         "Bilan; suite, fin Cabinet\n2.0 -//GrymoiR//Praxis//FR Praxis\n14:00 faux");
    /* un jour entier, avec sa fin (le dernier jour compris) ; un identifiant en texte ; une description sur deux lignes ;
       un titre long, plié à l'écriture et rendu entier à la lecture ; la taille dit les lignes pliées et les CRLF */
    PROG("Le calendrier de garde, « Garde 2026 », montre :\n    l'événement :\n        l'identifiant : « noel »,\n        le début : 24.12.2026,\n"
         "        la fin : 26.12.2026,\n        le titre : « Fermeture annuelle du cabinet, réouverture le lundi : les urgences appellent le numéro de garde affiché à la porte »,\n"
         "        la description : le texte suivant :\n            un\n            deux\n"
         "Le f vaut le calendrier de garde.\nAfficher le nom de fichier du f.\n"
         "Afficher le champ « VEVENT.DTSTART » du f puis le champ « VEVENT.DTSTART@VALUE » du f puis le champ « VEVENT.DTEND » du f.\n"
         "Afficher le champ « VEVENT.SUMMARY » du f.\nAfficher le champ « VEVENT.DESCRIPTION » du f.\n"
         "Afficher le champ « VEVENT.DTSTART » du f en date locale puis la taille du f.",
         "Garde 2026.ics\n20261224 DATE 20261227\n"
         "Fermeture annuelle du cabinet, réouverture le lundi : les urgences appellent le numéro de garde affiché à la porte\nun\ndeux\n24.12.2026 397");
    /* un calendrier sans événement est un calendrier ; un calendrier à valeur, comme un XML (2.63) */
    PROG("Le calendrier du vide, « Vide », montre :\n    Si faux :\n        l'événement :\n            l'identifiant : « x ».\n"
         "Le f vaut le calendrier du vide.\nAfficher le nom de fichier du f puis le champ « VERSION » du f.", "Vide.ics 2.0");
    /* les refus, à l'exécution puis à l'analyse */
#define CAL(corps) "Le calendrier de c, « C », montre :\n    l'événement :\n" corps "Le f vaut le calendrier de c."
    PROG(CAL("        le début : 24.12.2026.\n"), "~Un événement a son identifiant : sans lui, le téléphone le dédouble à chaque lecture.");
    PROG(CAL("        l'identifiant : « a ».\n"), "~Un événement a son début : « le début : la date à l'heure ».");
    PROG(CAL("        l'identifiant : « a »,\n        le début : 24.12.2026,\n        le titre : « x »,\n        le titre : « y ».\n"),
         "~L'événement a déjà son titre.");
    PROG(CAL("        l'identifiant : « a »,\n        le début : 24.12.2026,\n        la durée : 60.\n"),
         "~Un événement d'un jour entier n'a pas de durée : donne l'heure de son début (« le début : la date à 14:00 »), ou sa fin.");
    PROG(CAL("        l'identifiant : « a »,\n        le début : 24.12.2026 à 14:00,\n        la durée : 60,\n        la fin : 24.12.2026 à 15:00.\n"),
         "~Un événement a sa durée ou sa fin, pas les deux.");
    PROG(CAL("        l'identifiant : « a »,\n        le début : 24.12.2026 à 14:00,\n        la fin : 24.12.2026 à 13:00.\n"),
         "~La fin de l'événement précède son début.");
    PROG(CAL("        l'identifiant : « a »,\n        le début : 24.12.2026 à 14:00,\n        la fin : 25.12.2026.\n"),
         "~Le début et la fin d'un événement vont ensemble : deux jours entiers, ou deux moments avec leur heure.");
    PROG(CAL("        l'identifiant : 3,\n        le début : 24.12.2026.\n"), "~L'identifiant d'un événement est un objet conservé ou un texte.");
    PROG(CAL("        l'identifiant : « »,\n        le début : 24.12.2026.\n"), "~L'identifiant d'un événement est un objet conservé ou un texte.");
    PROG(CAL("        l'identifiant : « a »,\n        le début : « demain ».\n"),
         "~Le début d'un événement est une date, ou une date et une heure : « le début : la date à 14:00 ».");
    PROG(CAL("        l'identifiant : « a »,\n        le début : 24.12.2026 à 3.\n"),
         "~Le début d'un événement est une date, ou une date et une heure : « le début : la date à 14:00 ».");
    PROG(CAL("        l'identifiant : « a »,\n        le début : 24.12.2026 à 14:00,\n        la durée : 0.\n"),
         "~La durée d'un événement est un nombre entier de minutes, supérieur à zéro.");
    PROG(CAL("        l'identifiant : absent,\n        le début : 24.12.2026.\n"), "~Un événement a son identifiant");
#undef CAL
    PROG("Une s, conservée, a :\n    un n (texte).\nLe calendrier de c, « C », montre :\n    l'événement :\n        l'identifiant : une nouvelle s,\n"
         "        le début : 24.12.2026.\nLe f vaut le calendrier de c.", "~L'identifiant d'un événement est un objet conservé ou un texte.");
    PROG("Le calendrier de c, « C », montre :\n    le titre : « x ».\nLe f vaut le calendrier de c.", "~« le titre » s'écrit dans un événement : « l'événement : ».");
    PROG("Le f vaut le calendrier des oublis.", "~« calendrier des oublis » inconnu.");
    PROG("Le calendrier de c, « C », montre :\n    l'événement :\n        l'identifiant : « a ».\n"
         "Le calendrier de c, « D », montre :\n    l'événement :\n        l'identifiant : « a ».", "~Le calendrier de c est déjà déclaré.");
    PROG("Le calendrier de c, « a/b », montre :\n    l'événement :\n        l'identifiant : « a ».",
         "~Le nom d'un calendrier devient un nom de fichier : un texte court, sans « / », « \\ » ni « : ».");
    PROG("Le calendrier de c, « C », montre :\n    l'événement :\n        l'attribut « k » : 1.", "~");
    PROG("Le c vaut le texte suivant :\n    BEGIN:VCALENDAR\n    BEGIN:VEVENT\n    DTSTART;TZID=Europe/Zurich:20260701T130000\n    END:VEVENT\n"
         "    BEGIN:VEVENT\n    DTSTART:20260701T130000Z\n    END:VEVENT\n    END:VCALENDAR\n"
         "Pour chaque e du champ « VEVENT » du c :\n    Afficher le champ « DTSTART » de e en date locale puis le champ « DTSTART » de e en heure locale.",
         "01.07.2026 13:00\n01.07.2026 15:00");
#endif
    PROG("Afficher « hier » en heure locale.", "~n'est pas un moment avec son fuseau");
    /* 2.58 : une action pour plusieurs écrans ; une zone qui manque à l'un */
    PROG("L'écran a montre :\n    un nom (texte).\nL'écran b montre :\n    un âge (nombre).\n"
         "Pour remplir, dans l'écran a ou l'écran b :\n    L'âge de l'écran devient 3.",
         "~L'écran « a » n'a pas de zone « âge »");
    /* 2.57 : une action qui rend ; appelée en phrase, sa valeur s'oublie ; « , qui donne » sur une action qui ne rend rien */
    PROG("Pour doubler un nombre :\n    Rendre nombre × 2.\nDoubler 3, qui donne le d.\nDoubler 4.\nDoubler le d, qui donne le d.\nAfficher le d.",
         "12");
    PROG("Pour dire un mot :\n    Afficher mot.\nDire « a », qui donne le d.", "~« dire » ne rend rien");
    PROG("Pour chercher un nombre :\n    Si nombre > 2, rendre nombre.\nChercher 1, qui donne le r.\nAfficher le r est absent.", "vrai");
    /* 2.56 : une partie inconnue ; une partie qui s'utilise elle-même */
    PROG("L'écran x montre :\n    la partie « rien »,\n    un bouton « OK ».", "~La partie « rien » n'est pas déclarée");
    PROG("La partie « a » montre :\n    la partie « a ».\nL'écran x montre :\n    la partie « a ».", "~La partie « a » s'utilise elle-même.");
    /* 10 novembre 2026 (trouvé par outils/essais-par-mutation, puis par AddressSanitizer sur la correction) : un usage
     * avant la partie qui s'utilise elle-même, et deux parties qui s'utilisent l'une l'autre, libéraient deux fois les
     * jetons du premier usage (abandon de grym, de grym lsp et de l'atelier) ; au-delà de 64 parties, les suivantes
     * passaient pour « pas déclarées » */
    PROG("L'écran x montre :\n    la partie « a »,\n    le texte « fin ».\nLa partie « a » montre :\n    la partie « a ».",
         "ERREUR 5:5 La partie « a » s'utilise elle-même.");
    PROG("L'écran x montre :\n    la partie « a »,\n    le texte « fin ».\nLa partie « a » montre :\n    la partie « b ».\n"
         "La partie « b » montre :\n    la partie « a ».", "~s'utilise elle-même.");
    /* des parties imbriquées, déclarées avant l'écran : le corps de « a » se lisait après que son usage de « b » eut été
     * libéré (lecture de mémoire libérée, puis une erreur fausse) */
    PROG("La partie « b » montre :\n    le texte « y ».\nLa partie « a » montre :\n    le texte « x »,\n    la partie « b ».\n"
         "L'écran x montre :\n    la partie « a »,\n    le texte « fin ».\nAfficher 1.", "1");
    {
        Chaine s70 = {0};
        for (int k = 0; k < 70; k++) {
            char *d = grym_formater("La partie « p%d » montre :\n    le texte « %d ».\n", k, k);
            chaine_ajouter(&s70, d);
            free(d);
        }
        chaine_ajouter(&s70, "L'écran x montre :\n");
        for (int k = 0; k < 70; k++) {
            char *u = grym_formater("    la partie « p%d »%s\n", k, k < 69 ? "," : ".");
            chaine_ajouter(&s70, u);
            free(u);
        }
        chaine_ajouter(&s70, "Afficher 1.");
        char *src70 = chaine_rendre(&s70);
        PROG(src70, "1");
        free(src70);
    }
    /* 2.55 : une action dans un écran ; un écran inconnu ; « l'écran » hors d'un écran, refusé */
    PROG("Pour remplir le nom, dans l'écran y :\n    Afficher 1.", "~L'écran « y » n'est pas déclaré");
    PROG("L'écran x montre :\n    un nom (texte).\nPour remplir le nom :\n    Le nom de l'écran devient « A ».",
         "~« l'écran » ne se lit que dans un événement");
    /* 2.54 : une heure saisie se tape aussi « 13h30 », « 1330 », « 9.05 », « 13h » */
    PROG("Afficher « 13h30 » en heure puis « 1330 » en heure puis « 9.05 » en heure puis « 13h » en heure puis « 930 » en heure.",
         "13:30 13:30 09:05 13:00 09:30");
    PROG("Afficher « 2530 » en heure.", "~« 2530 » n'est pas une heure");
    PROG("Afficher « 13h30x » en heure.", "~« 13h30x » n'est pas une heure");
    PROG("L'arrivée d'une h vaut maintenant.", "~Un calcul ne dépend pas de l'heure");
    PROG("Afficher un nombre au hasard de 1 à 2,5.", "~Un nombre au hasard se tire entre deux nombres entiers");
    PROG("Les vides valent un ensemble vide.\nAfficher un élément au hasard parmi les vides.",
         "ERREUR 2:10 Un élément au hasard ne se tire pas d'un ensemble vide.");
    PROG("Une personne a : un nom.\nUn membre est une personne.\nUn membre a : une licence.\nUn cadet est un membre.\nUne ville a : un nom.\n" "Pour saluer une personne :\n    Afficher 1.\nLe p vaut une nouvelle personne :\n    Le nom vaut « a ».\n"
         "Saluer p comme un personne.", "ERREUR 10:16 Accord : « comme une personne ».");
    /* Reste, partie entière, valeur absolue (§ 3.5) */
    PROG("Afficher le reste de 17 par 5 puis le reste de −7 par 3 puis le reste de 7 par −3 puis le reste de 7,5 par 2.",
         "2 −1 1 1,5");
    PROG("Le n vaut 10.\nAfficher le reste du n par 3 puis le reste de n × 2 + 1 par 4 puis le reste de 17 par 5 + 1.", "1 1 3");
    PROG("Afficher la valeur absolue de −3,50 puis la partie entière de −2,7 puis la partie entière de 2,7 puis "
         "la partie entière de (10 ÷ 4).", "3,50 −2 2 2");
    PROG("Le n vaut 10.\nAfficher la valeur absolue de n − 20 puis la valeur absolue de (n − 20).", "−10 10");
    PROG("Le reste vaut 4.\nAfficher le reste puis le reste + 1.", "4 5");
    PROG("La valeur absolue d'un nombre vaut 7.\nAfficher la valeur absolue de −1.", "7");
    PROG("Afficher le reste de 3 par 0.", "ERREUR 1:10 Division par zéro.");
    PROG("Afficher le reste de « a » par 2.", "ERREUR 1:10 Le reste se calcule entre deux nombres, pas avec un texte.");
    PROG("Afficher le reste de 3.", "ERREUR 1:23 Le reste se calcule par un diviseur : « le reste de 17 par 5 ».");
    /* Textes (§ 4.5) : longueur, majuscules, conversions, contient */
    PROG("Le nom vaut « Élodie Müller ».\nAfficher la longueur du nom puis nom en majuscules puis nom en minuscules.",
         "13 ÉLODIE MÜLLER élodie müller");
    PROG("Afficher la longueur de « été » puis « œuvre » en majuscules puis la longueur de « ».", "3 ŒUVRE 0");
    /* 3.49 : les ligatures comptent pour leurs deux lettres dans « contient », « commence par », « finit par », comme les
     * accents ne comptent pas : « œuvre » contient « oe ». La base suit (grym_contient) ; le tri et l'égalité ne changent pas. */
    PROG("Afficher « œuvre » contient « OE » puis « Cœur » commence par « coe » puis « ex æquo » finit par « AEQUO ».\n"
         "Afficher « Oeuvre » contient « œ » puis « Straße » contient « strasse » puis « bob » contient « œ » puis « œ » = « oe ».",
         "vrai vrai vrai\nvrai vrai faux faux");
    PROG("Une personne, conservée, a : un nom (texte).\nLa p vaut une nouvelle personne :\n    Le nom vaut « Sœur Anne ».\nConserver la p.\n"
         "La q vaut une nouvelle personne :\n    Le nom vaut « Bob ».\nConserver la q.\n"
         "Afficher le nombre de personnes conservées dont le nom contient « soeur ».\n"
         "Afficher le nombre de personnes conservées dont le nom ne commence pas par « SOE ».", "1\n1");
    PROG("Le nom vaut « Élodie Müller ».\nSi le nom contient « MUL », afficher « a ».\n"
         "Si le nom commence par « elo » et nom finit par « ER », afficher « b ».\n"
         "Si le nom ne contient pas « x », afficher « c ».\nSi le nom ne commence pas par « m », afficher « d ».\n"
         "Si le nom ne finit pas par « r », afficher « e ».", "a\nb\nc\nd");
    PROG("Afficher « ŒUVRE » contient « œu » puis « abc » contient « » puis « ab » contient « abc ».", "vrai vrai faux");
    /* « sans » (2.64) : chaque occurrence retirée ; à la suite ; après un texte écrit ; ses refus */
    PROG("Le n vaut « 756.1234.5678.97 ».\nAfficher le n sans « . » puis (le n sans « . ») sans « 56 » puis « a b c » sans \" \".",
         "7561234567897 712347897 abc");
    PROG("Le n vaut « 756.12 ».\nAfficher la longueur de (le n sans « . ») puis le n sans « 9 ».", "5 756.12");
    PROG("Afficher 12 sans « 1 ».", "ERREUR 1:10 « sans » s'applique à un texte, pas à un nombre.");
    PROG("Afficher « abc » sans « ».", "ERREUR 1:10 « sans » retire un texte vide : rien à retirer.");
    PROG("Le code vaut « 1'234,50 ».\nAfficher code en nombre + 1 puis « −3 » en nombre entier puis « 21.09.2026 » en date + 1.",
         "1'235,50 −3 22.09.2026");
    PROG("Afficher « Oui » en vrai ou faux puis « 1747 » en année puis (« a » suivi de « b ») en majuscules.", "vrai 1747 AB");
    PROG("Un mur a : une longueur.\nLe m vaut un nouveau mur :\n    La longueur vaut 4.\nAfficher la longueur du m.", "4");
    PROG("La longueur d'un texte vaut 7.\nAfficher la longueur de « a ».", "7");
    PROG("Afficher « abc » en nombre.", "ERREUR 1:18 « abc » n'est pas un nombre.");
    PROG("Afficher « 2,5 » en nombre entier.", "ERREUR 1:18 « 2,5 » n'est pas un nombre entier.");
    PROG("Afficher « » en date.", "ERREUR 1:14 Un texte vide n'est pas une date.");
    PROG("Afficher 3 en majuscules.", "ERREUR 1:12 « en majuscules » s'applique à un texte, pas à un nombre.");
    PROG("Si 3 contient « 3 », afficher 1.", "ERREUR 1:6 « contient » compare deux textes, pas un nombre.");
    PROG("Pour chaque e du 31.01.2026 au 31.05.2026 par pas de 1 mois, afficher e.",
         "31.01.2026\n28.02.2026\n31.03.2026\n30.04.2026\n31.05.2026");
    PROG("Pour chaque e du 31.12.2026 au 31.01.2026 par pas de −3 mois, afficher e.",
         "31.12.2026\n30.09.2026\n30.06.2026\n31.03.2026");
    PROG("Pour chaque e du 29.02.2024 au 01.03.2028 par pas de 2 ans, afficher e.", "29.02.2024\n28.02.2026\n29.02.2028");
    PROG("Pour chaque e du 01.01.2026 au 20.01.2026 par pas de 1 semaine, afficher e.",
         "01.01.2026\n08.01.2026\n15.01.2026");
    PROG("Pour chaque e du 01.01.2026 au 01.03.2026 par pas de 1 mois :\n    Si e > 01.01.2026, passer au tour suivant.\n"
         "    Afficher e.", "01.01.2026");
    PROG("Pour chaque e du 01.01.2026 au 01.03.2026 par pas de 0 mois, afficher e.",
         "ERREUR 1:1 Pas nul : la boucle ne finirait jamais.");
    PROG("Pour chaque e de 1 à 5 par pas de 1 mois, afficher e.", "ERREUR 1:37 Des mois s'ajoutent à une date, pas à un nombre.");
    PROG("Afficher 3 + 2 mois.", "ERREUR 1:12 Des mois s'ajoutent à une date, pas à un nombre.");
    PROG("Afficher 31.01.2026 + 1,5 mois.", "ERREUR 1:21 Une date se décale d'un nombre entier de mois.");
    PROG("Afficher 31.01.2026 + « a » semaines.", "ERREUR 1:21 Une date se décale d'un nombre entier de semaines.");
    PROG("Afficher 31.12.9999 + 1 mois.", "ERREUR 1:21 Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
    PROG("Afficher 01.01.0001 − 1 an.", "ERREUR 1:21 Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
    PROG("Afficher 31.01.2026 + 99999999 mois.", "ERREUR 1:21 Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
    PROG("Afficher l'année de 21.09.2026 + 1 mois.", "ERREUR 1:32 Une année se décale d'années, pas de mois.");
    PROG("Afficher l'année de 21.09.2026 + 9000 ans.", "ERREUR 1:32 Année hors du calendrier : de 1 à 9999.");
    PROG("Afficher 21.09.2026 + 21.09.2026.", "ERREUR 1:21 On n'additionne pas deux dates.");
    PROG("Afficher 21.09.2026 + 0,5.", "ERREUR 1:21 Une date se décale d'un nombre entier de jours.");
    PROG("Afficher 31.12.9999 + 1.", "ERREUR 1:21 Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
    PROG("Afficher 01.01.0001 − 1.", "ERREUR 1:21 Date hors du calendrier : du 01.01.0001 au 31.12.9999.");
    PROG("Afficher 21.09.2026 + 99999999.", "ERREUR 1:21 Une date se décale d'un nombre entier de jours.");
    PROG("Afficher 3 − 21.09.2026.", "ERREUR 1:12 On ne soustrait pas une date d'un nombre.");
    PROG("Afficher 21.09.2026 + « a ».", "ERREUR 1:21 ADDITION impossible entre une date et un texte.");
    PROG("Afficher 21.09.2026 < 3.", "ERREUR 1:21 Comparaison impossible entre une date et un nombre.");
    PROG("Afficher −21.09.2026.", "ERREUR 1:10 Opposé impossible : la valeur est une date.");
    PROG("Répéter 21.09.2026 fois, afficher 1.",
         "~Nombre de tours invalide : un entier positif ou nul est attendu, pas une date.");
    {
        total++;
        char *attendu = date_suisse(date_aujourdhui());
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        char *r = executer_source(p, m, "Afficher aujourd'hui.", 0);
        if (strcmp(r, attendu) != 0) signaler(__LINE__, "Afficher aujourd'hui.", attendu, r);
        free(r);
        free(attendu);
        machine_detruire(m);
        portee_detruire(p);
    }

    /* --- Fichiers (§ 15) --- */
    {
        static const unsigned char PNG[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 0, 0, 0, 13 };
        static const unsigned char JPEG[] = { 0xFF, 0xD8, 0xFF, 0xE0, 0, 16 };
        static const unsigned char WEBP[] = { 'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P' };
        static const unsigned char FAUX_WEBP[] = { 'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'A', 'V', 'E' };
        creer_fichier("_essai.png", PNG, sizeof PNG);
        creer_fichier("_essai.jpg", JPEG, sizeof JPEG);
        creer_fichier("_essai.gif", "GIF89a....", 10);
        creer_fichier("_essai.webp", WEBP, sizeof WEBP);
        creer_fichier("_essai.wav", FAUX_WEBP, sizeof FAUX_WEBP);
        creer_fichier("_essai.txt", "bonjour", 7);
        creer_fichier("_essai1.bin", "x", 1);
        static char gros[2345678];
        memset(gros, 'x', sizeof gros);
        creer_fichier("_essai_gros.bin", gros, sizeof gros);
        creer_fichier("_essai_1000.bin", gros, 1000);
        creer_fichier("_essai_1050.bin", gros, 1050);
        creer_fichier("_essai_999.bin", gros, 999);
        remove("_essai_copie.png");
        remove("_essai_copie2.png");
        remove("_essai_rate.png");

        PROG("La photo vaut le fichier « _essai.png ».\n"
             "Afficher photo puis taille de la photo puis format de la photo puis nom de fichier de la photo.",
             "une image PNG de 12 octets 12 PNG _essai.png");
        PROG("Afficher format du fichier « _essai.jpg » puis format du fichier « _essai.gif » "
             "puis format du fichier « _essai.webp » puis format du fichier « _essai.wav ».",
             "JPEG GIF WebP WAV");   /* un WAV n'est pas une WebP, mais un son (§ 15.7) */
        PROG("Afficher le fichier « _essai.txt » puis le fichier « _essai1.bin ».",
             "un fichier de 7 octets un fichier de 1 octet");
        PROG("Afficher le fichier « _essai_999.bin ».\nAfficher le fichier « _essai_1000.bin ».\n"
             "Afficher le fichier « _essai_1050.bin ».\nAfficher le fichier « _essai_gros.bin ».",
             "un fichier de 999 octets\nun fichier de 1 Ko\nun fichier de 1,1 Ko\nun fichier de 2,3 Mo");
        PROG("Afficher le fichier « _essai.png » = le fichier « _essai.png » puis "
             "le fichier « _essai.png » = le fichier « _essai.jpg ».", "vrai faux");
        PROG("Le chemin vaut « _essai.txt ».\nAfficher taille du fichier (chemin).", "7");
        PROG("Afficher le fichier « _absent.png ».", "ERREUR 1:10 Fichier « _absent.png » introuvable ou illisible.");
        PROG("Afficher le fichier (3).", "ERREUR 1:10 Le chemin d'un fichier est un texte, pas un nombre.");
        PROG("La photo vaut le fichier « _essai.png ».\nAfficher poids de la photo.", "ERREUR 2:10 « poids de la photo » inconnu.");
        PROG("Une personne a : un nom, une photo.\nLa p vaut une nouvelle personne :\n"
             "    La photo vaut le fichier « _essai.jpg ».\nAfficher photo de la p puis format de la photo de la p.",
             "une image JPEG de 6 octets JPEG");
        /* écriture différée : rien n'est écrit si l'exécution échoue */
        PROG("Enregistrer le fichier « _essai.png » dans « _essai_rate.png ».\nAfficher 1 ÷ 0.",
             "ERREUR 2:12 Division par zéro.");
        total++;
        if (fichier_existe("_essai_rate.png")) signaler(__LINE__, "écriture annulée", "absent", "présent");
        PROG("Enregistrer le fichier « _essai.png » dans « _essai_copie.png ».\nAfficher « écrit ».", "écrit");
        PROG("Afficher le fichier « _essai_copie.png » = le fichier « _essai.png ».", "vrai");
        PROG("Enregistrer le fichier « _essai.txt » dans « _essai_copie.png ».",
             "ERREUR 1:1 « _essai_copie.png » existe déjà : il n'est jamais écrasé.");
        PROG("Enregistrer le fichier « _essai.txt » dans « _essai_copie2.png ».\n"
             "Enregistrer le fichier « _essai.txt » dans « _essai_copie2.png ».",
             "ERREUR 2:1 « _essai_copie2.png » est déjà enregistré par cette exécution.");
        total++;
        if (fichier_existe("_essai_copie2.png")) signaler(__LINE__, "écriture annulée", "absent", "présent");
        PROG("Enregistrer 3 dans « _essai_x ».", "ERREUR 1:1 Seul un fichier s'enregistre : la valeur est un nombre.");
        PROG("La photo vaut le fichier « _essai.png ».\nAfficher photo < photo.",
             "~Seuls deux nombres ou deux dates se comparent par ordre");

        const char *essais[] = { "_essai.png", "_essai.jpg", "_essai.gif", "_essai.webp", "_essai.wav", "_essai.txt",
                                 "_essai1.bin", "_essai_gros.bin", "_essai_1000.bin", "_essai_1050.bin",
                                 "_essai_999.bin", "_essai_copie.png" };
        for (size_t k = 0; k < sizeof essais / sizeof *essais; k++) remove(essais[k]);
    }

    /* --- Entités : typage strict avant toute écriture (§ 16.2) --- */
    PROG("Un client, conservé, a : un nom (texte), un âge (nombre entier), un solde (nombre), un actif (vrai ou faux), "
         "une inscription (date).\nLe c vaut un nouveau client :\n    Le nom vaut « Ana ».\n    L'âge vaut 30.\n"
         "    Le solde vaut 12,50.\n    L'actif vaut vrai.\n    L'inscription vaut 21.09.2026.\n"
         "Afficher nom du c puis âge du c puis solde du c puis actif du c puis inscription du c.",
         "Ana 30 12,50 vrai 21.09.2026");
    PROG("Un client, conservé, a : un âge (nombre entier).\nLe v vaut 2,5.\nLe c vaut un nouveau client :\n    L'âge vaut v.",
         "ERREUR 4:5 Le champ « âge » attend un nombre entier, pas 2,5.");
    PROG("Un client, conservé, a : un nom (texte).\nLe c vaut un nouveau client.\nLe x vaut 3.\nLe nom du c devient x.",
         "ERREUR 4:1 Le champ « nom » attend un texte, pas 3.");
    PROG("Un client, conservé, a : un parrain (client).\nUne personne a : un nom.\nLe p vaut une nouvelle personne.\n"
         "Le c vaut un nouveau client.\nLe parrain du c devient p.",
         "ERREUR 5:1 Le champ « parrain » attend un client, pas une personne.");
    PROG("Un client, conservé, a : un parrain (client).\nUn membre, conservé, est un client.\n"
         "Le m vaut un nouveau membre.\nLe c vaut un nouveau client.\nLe parrain du c devient m.\nAfficher parrain du c.",
         "un membre");
    PROG("Une chose datée a : une date (date).\nUn document, conservé, est une chose datée.\nLe x vaut « lundi ».\n"
         "Le d vaut un nouveau document.\nLa date du d devient x.",
         "ERREUR 5:1 Le champ « date » attend une date, pas un texte.");
    /* « suivi de » écrit un nombre comme « Afficher » : le séparateur de milliers fait partie du texte (§ 4) */
    PROG("Afficher « P- » suivi de 49999 puis « P- » suivi de 2026.", "P-49'999 P-2026");
    PROG("Un client, conservé, a : un nom (texte).\nUne personne a : un nom.\nLe p vaut une nouvelle personne.\n"
         "Le nom du p devient 3.\nAfficher nom du p.", "3");
    {
        static const unsigned char PNG[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
        creer_fichier("_essai_img.png", PNG, sizeof PNG);
        creer_fichier("_essai_doc.pdf", "%PDF-1.7", 8);
        PROG("Un client, conservé, a : une photo (image), un contrat (fichier).\nLe c vaut un nouveau client :\n"
             "    La photo vaut le fichier « _essai_img.png ».\n    Le contrat vaut le fichier « _essai_doc.pdf ».\n"
             "Afficher photo du c puis contrat du c.", "une image PNG de 8 octets un fichier de 8 octets");
        PROG("Un client, conservé, a : une photo (image).\nLe c vaut un nouveau client :\n"
             "    La photo vaut le fichier « _essai_doc.pdf ».",
             "ERREUR 3:5 « _essai_doc.pdf » n'est pas une image (PNG, JPEG, GIF ou WebP).");
        /* un son (§ 15.7) : reconnu à sa signature ; un autre fichier refusé */
        static const unsigned char WAV[] = { 'R', 'I', 'F', 'F', 36, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' };
        creer_fichier("_essai_son.wav", WAV, sizeof WAV);
        creer_fichier("_essai_son.mp3", "ID3\x04\x00\x00\x00\x00\x00\x00", 10);
        creer_fichier("_essai_son.ogg", "OggS\x00\x02\x00\x00", 8);
        creer_fichier("_essai_son.flac", "fLaC\x00\x00\x00\x22", 8);
        PROG("Une visite, conservée, a : un mémo (son).\n"
             "Le a vaut une nouvelle visite :\n    Le mémo vaut le fichier « _essai_son.wav ».\n"
             "Le b vaut une nouvelle visite :\n    Le mémo vaut le fichier « _essai_son.mp3 ».\n"
             "Le c vaut une nouvelle visite :\n    Le mémo vaut le fichier « _essai_son.ogg ».\n"
             "Le d vaut une nouvelle visite :\n    Le mémo vaut le fichier « _essai_son.flac ».\n"
             "Afficher le format du mémo de a puis le format du mémo de b puis le format du mémo de c puis le format du mémo de d.",
             "WAV MP3 Ogg FLAC");
        PROG("Une visite, conservée, a : un mémo (son).\nLe v vaut une nouvelle visite :\n"
             "    Le mémo vaut le fichier « _essai_doc.pdf ».",
             "~« _essai_doc.pdf » n'est pas un son (WAV, MP3, M4A, Ogg, WebM ou FLAC).");
        PROG("Une visite, conservée, a : un mémo (son).\nLe v vaut une nouvelle visite :\n"
             "    Le mémo vaut le fichier « _essai_img.png ».",
             "~« _essai_img.png » n'est pas un son");   /* une image n'est pas un son */
        /* la transcription (§ 15.8) : le texte arrive dans la note, survit à la base, reste modifiable */
        PROG("Une visite, conservée, a :\n    un lieu (texte),\n    un mémo (son),\n    une note (texte), facultative, transcrite du mémo.\n"
             "Le v vaut une nouvelle visite :\n    Le lieu vaut « Bulle ».\n    Le mémo vaut le fichier « _essai_son.wav ».\n"
             "Afficher la note de v.\nConserver v.\n"
             "Pour chaque visite conservée :\n    Afficher la note de la visite.\n    La note de la visite devient « corrigée ».\n"
             "Pour chaque visite conservée :\n    Afficher la note de la visite.",
             "transcription de 16 octets\ntranscription de 16 octets\ncorrigée");
        /* un échec ou un silence se disent dans le champ, au lieu de le laisser vide sans raison (24 octobre 2026) */
        {
            unsigned char long17[17], long18[18];
            memcpy(long17, WAV, sizeof WAV); long17[16] = 0;
            memcpy(long18, WAV, sizeof WAV); long18[16] = 0; long18[17] = 0;
            creer_fichier("_essai_son17.wav", long17, sizeof long17);
            creer_fichier("_essai_son18.wav", long18, sizeof long18);
            PROG("Une visite, conservée, a :\n    un mémo (son),\n    une note (texte), facultative, transcrite du mémo.\n"
                 "Le v vaut une nouvelle visite :\n    Le mémo vaut le fichier « _essai_son17.wav ».\nAfficher la note de v.\n"
                 "Le w vaut une nouvelle visite :\n    Le mémo vaut le fichier « _essai_son18.wav ».\nAfficher la note de w.",
                 "⚠ Transcription impossible : modèle absent.\n⚠ Rien n'a été reconnu dans cet enregistrement.");
            /* les segments (3.39) : des textes JSON, lus par « le champ » ; un échec, une liste vide */
            PROG("Une visite, conservée, a : un mémo (son).\nLe v vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son.wav ».\n"
                 "Pour chaque s parmi les segments du mémo de v :\n"
                 "    Afficher le champ « langue » de s puis le champ « début » de s puis le champ « fin » de s puis le champ « texte » de s.\n"
                 "    Pour chaque mot du champ « mots » de s :\n"
                 "        Afficher le champ « mot » du mot puis le champ « douteux » du mot.",
                 "tr 0.5 2.25 Merhaba, nasılsınız?\nMerhaba, faux\nnasılsınız? vrai\nfr 3.75 5 Bonjour.\nBonjour. faux");
            PROG("Une visite, conservée, a : un mémo (son).\nLe v vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son.wav ».\n"
                 "Les morceaux valent les segments du mémo de v.\n"
                 "Afficher le nombre de morceaux puis le champ « texte » du dernier élément des morceaux.\n"
                 "Le dernier vaut le dernier élément des morceaux.\n"
                 "Afficher (le champ « fin » du dernier en remplaçant « . » par « , ») en nombre\n"
                 "    - (le champ « début » du dernier en remplaçant « . » par « , ») en nombre.\n"
                 "Le w vaut une nouvelle visite :\n    Le mémo vaut le fichier « _essai_son17.wav ».\n"
                 "Les rien valent les segments du mémo de w.\nAfficher le nombre de rien.",
                 "2 Bonjour.\n1,25\n0");
            PROG("Afficher les segments de « bonjour ».", "~« les segments de » se lisent dans un son, pas dans un texte.");
            /* les voix (3.40) : qui parle quand ; le nombre de personnes, connu ou non ; un échec qui se dit et se rattrape */
            PROG("Une visite, conservée, a : un mémo (son).\nLe v vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son.wav ».\n"
                 "Pour chaque p parmi les voix du mémo de v :\n"
                 "    Afficher le champ « voix » de p puis le champ « début » de p puis le champ « fin » de p.\n"
                 "Les tours valent les 3 voix du mémo de v.\nAfficher le champ « voix » du dernier élément des tours.\n"
                 "Le n vaut 2.\nPour chaque p parmi les (n) voix du mémo de v :\n    Afficher le champ « voix » de p.",
                 "1 0.5 3.25\n2 3.5 8\n1 8.25 9\n3\n1\n2\n2");
            PROG("Une visite, conservée, a : un mémo (son).\nLe w vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son17.wav ».\n"
                 "Essayer :\n    Les v valent les voix du mémo de w.\nEn cas d'échec :\n    Afficher le motif de l'échec.",
                 "Les voix ne se séparent pas : les modèles des voix sont introuvables.");
            PROG("Une visite, conservée, a : un mémo (son).\nLe w vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son.wav ».\nLes v valent les 0 voix du mémo de w.",
                 "~Le nombre de voix est un nombre entier de 1 à 20.");
            /* écouter (3.41) : en entier, d'une seconde à une autre, l'arrêt ; les refus */
            jeux[0] = 0;
            PROG("Une visite, conservée, a : un mémo (son).\nLe v vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son.wav ».\n"
                 "Écouter le mémo de v.\nÉcouter le mémo du v, de 1,5 à 2 + 1,25.\nArrêter l'écoute.\nAfficher « fait ».", "fait");
            {
                char attendu[128];
                long t = 0;
                FILE *fs = fopen("_essai_son.wav", "rb");
                if (fs) { fseek(fs, 0, SEEK_END); t = ftell(fs); fclose(fs); }
                snprintf(attendu, sizeof attendu, "%ld:0.00:-1.00;%ld:1.50:3.25;stop;", t, t);
                total++;
                if (strcmp(jeux, attendu) != 0) { echecs++; printf("ÉCHEC : écouter : « %s » au lieu de « %s »\n", jeux, attendu); }
            }
            PROG("Une visite, conservée, a : un mémo (son).\nLe v vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son.wav ».\nÉcouter le mémo de v, de 3 à 2.",
                 "~Une écoute va d'une seconde positive à une seconde plus loin.");
            PROG("Écouter « bonjour ».", "~« Écouter » joue un son, pas un texte.");
            /* « x en MP3 » (3.43) : le son allégé, son nom en .mp3 ; absent reste absent ; les refus */
            PROG("Une visite, conservée, a : un mémo (son), facultatif.\nLe v vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son.wav ».\n"
                 "Le léger vaut le mémo de v en MP3.\nAfficher la taille du léger puis le format du léger.\n"
                 "Le mémo de v devient le mémo de v en MP3.\nAfficher le format du mémo de v.\n"
                 "Le w vaut une nouvelle visite.\nLe rien vaut le mémo de w en MP3.\nSi le rien est absent, afficher « absent ».",
                 "5 MP3\nMP3\nabsent");
            PROG("Une visite, conservée, a : un mémo (son).\nLe w vaut une nouvelle visite :\n"
                 "    Le mémo vaut le fichier « _essai_son17.wav ».\nLe léger vaut le mémo de w en MP3.",
                 "~Le son ne se compresse pas : il ne se décode pas.");
            PROG("Afficher « bonjour » en MP3.", "~« en MP3 » s'applique à un son, pas à un texte.");
            remove("_essai_son17.wav");
            remove("_essai_son18.wav");
        }
        remove("_essai_son.wav");
        remove("_essai_son.mp3");
        remove("_essai_son.ogg");
        remove("_essai_son.flac");
        remove("_essai_img.png");
        remove("_essai_doc.pdf");
    }

    /* --- La base : conserver, modifier, supprimer (§ 16.3), base en mémoire --- */
#define CLIENT "Un client, conservé, a : un nom (texte), un parrain (client), une licence (texte), unique.\n"
#define ANA "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A-1 ».\n    Le parrain vaut a.\n"
    PROG(CLIENT ANA "Afficher « avant ».", "ERREUR 5:21 « a » inconnu.");   /* un objet ne se désigne qu'une fois créé */
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A-1 ».\n"
         "Le parrain du a devient a.\nConserver a.\nLe nom du a devient « Anna ».\nAfficher nom du a puis nom du parrain du a.",
         "Anna Anna");
    PROG("Une personne a : un nom.\nLa p vaut une nouvelle personne.\nConserver p.",
         "ERREUR 3:1 « personne » n'est pas une entité : ses objets ne se conservent pas. "
         "Déclare « Une personne, conservée, a : ».");
    PROG("Conserver 3.", "ERREUR 1:1 Seul un objet se conserve : la valeur est un nombre.");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\nConserver a.",
         "ERREUR 4:1 Le champ « parrain » n'a pas de valeur : un client incomplet ne se conserve pas.");
    PROG(CLIENT "Le b vaut un nouveau client :\n    Le nom vaut « Bo ».\n    La licence vaut « B ».\n"
         "Le parrain du b devient b.\nLe a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "    Le parrain vaut b.\nConserver a.",
         "ERREUR 10:1 Le champ « parrain » désigne un client qui n'est pas conservé : conserve-le d'abord.");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nConserver a.",
         "ERREUR 7:1 Un client déjà conservé ne se conserve pas deux fois.");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nLe b vaut un nouveau client :\n    Le nom vaut « Bo ».\n"
         "    La licence vaut « A ».\n    Le parrain vaut a.\nConserver b.",
         "ERREUR 11:1 « licence » est unique : un autre client conservé a déjà « A ».");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nLe b vaut un nouveau client :\n    Le nom vaut « Bo ».\n"
         "    La licence vaut « B ».\n    Le parrain vaut a.\nConserver b.\nLa licence du b devient « A ».",
         "ERREUR 12:1 « licence » est unique : un autre client conservé a déjà « A ».");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nLe b vaut un nouveau client :\n    Le nom vaut « Bo ».\n"
         "    La licence vaut « B ».\n    Le parrain vaut a.\nConserver b.\nSupprimer a définitivement.",
         "ERREUR 12:1 Ce client est encore désigné par le champ « parrain » d'un client.");
    /* la suppression simple ne casse rien : toujours permise, même désigné (§ 16.12) */
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nLe b vaut un nouveau client :\n    Le nom vaut « Bo ».\n"
         "    La licence vaut « B ».\n    Le parrain vaut a.\nConserver b.\nSupprimer a.\n"
         "Afficher le nombre de clients conservés puis nom du parrain du b.", "1 Ana");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nSupprimer a définitivement.\nSupprimer a.",
         "ERREUR 8:1 Un client qui n'est pas conservé ne se supprime pas.");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nSupprimer a.\nSupprimer a.",
         "ERREUR 8:1 Ce client est déjà supprimé : « Supprimer … définitivement » l'efface de la base.");
    PROG(CLIENT "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La licence vaut « A ».\n"
         "Le parrain du a devient a.\nConserver a.\nSupprimer a définitivement.\nConserver a.\nAfficher nom du a.", "Ana");
    PROG("Une adhésion, conservée, a : un numéro (nombre entier).\nLa x vaut une nouvelle adhésion :\n"
         "    Le numéro vaut 99999999999999999999.\nConserver x.",
         "ERREUR 4:1 Le champ « numéro » est trop grand pour la base : un nombre entier y tient entre "
         "−9'223'372'036'854'775'808 et 9'223'372'036'854'775'807.");
    PROG("Une facture, conservée, a : un montant (nombre).\nUn avoir, conservé, est une facture.\n"
         "Un contrat, conservé, a : une facture (facture).\nL'a vaut un nouvel avoir :\n    Le montant vaut −5.\n"
         "Conserver a.\nLe c vaut un nouveau contrat :\n    La facture vaut a.\nConserver c.\nSupprimer a définitivement.",
         "ERREUR 10:1 Cet avoir est encore désigné par le champ « facture » d'un contrat.");
    /* une saisie ratée rend à l'objet son état « non conservé » */
    {
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        const char *saisies[] = { "Un client, conservé, a : un nom (texte).",
                                  "Le c vaut un nouveau client :\n    Le nom vaut « Ana ».",
                                  "Conserver c. Afficher 1 ÷ 0.", "Conserver c. Afficher « conservé »." };
        const char *attendus[] = { "", "", "~Division par zéro", "conservé" };
        for (int i = 0; i < 4; i++) {
            Portee *sp = portee_cloner(p);
            char *r = executer_source(p, m, saisies[i], 1);
            int echec = strncmp(r, "ERREUR", 6) == 0;
            int ok = attendus[i][0] == '~' ? strstr(r, attendus[i] + 1) != NULL : strcmp(r, attendus[i]) == 0;
            if (echec) { portee_detruire(p); p = sp; } else portee_detruire(sp);
            if (!ok) { signaler(__LINE__, saisies[i], attendus[i], r); free(r); break; }
            free(r);
        }
        machine_detruire(m);
        portee_detruire(p);
    }
    /* --- Retrouver (§ 16.4), base en mémoire --- */
#define RC "Un client, conservé, a : un nom (texte), un solde (nombre), un actif (vrai ou faux), un parrain (client), " \
           "une inscription (date), un rang (nombre entier).\n" \
           "Pour créer un nom et un solde et un actif et une inscription et un rang :\n" \
           "    Le c vaut un nouveau client :\n        Le nom vaut nom.\n        Le solde vaut solde.\n" \
           "        L'actif vaut actif.\n        L'inscription vaut inscription.\n        Le rang vaut rang.\n" \
           "    Le parrain du c devient c.\n    Conserver c.\nLe oui vaut vrai.\nLe non vaut faux.\n" \
           "Créer « Zoé » et −12,50 et oui et 01.03.2026 et 3.\nCréer « émile » et 10 et oui et 15.01.2025 et 1.\n" \
           "Créer « Ana » et 9 et non et 21.09.2026 et 10.\nCréer « Bob » et −3 et oui et 01.01.2026 et 2.\n" \
           "Créer « Élodie » et 100,000000000000000001 et oui et 31.12.2025 et 20.\n"
    PROG(RC "Pour chaque client conservé, par nom, afficher nom du client.", "Ana\nBob\nÉlodie\némile\nZoé");
    PROG(RC "Pour chaque client conservé, afficher nom du client.", "Zoé\némile\nAna\nBob\nÉlodie");
    PROG(RC "Pour chaque client conservé dont le nom contient « E », par nom, afficher nom du client.", "Élodie\némile\nZoé");
    PROG(RC "Afficher le nombre de clients conservés dont le nom commence par « é » puis le nombre de clients conservés "
         "dont le nom ne finit pas par « E ».", "2 2");
    /* Moyenne, plus grand, plus petit, objet au champ extrême (§ 16.4) */
    PROG(RC "Afficher la moyenne des rangs des clients conservés puis le plus grand solde des clients conservés "
         "puis le plus petit rang des clients conservés.", "7,2 100,000000000000000001 1");
    PROG(RC "Afficher la moyenne des soldes des clients conservés dont l'actif est vrai.", "23,62500000000000000025");
    PROG(RC "Afficher nom du client conservé au plus grand solde puis nom du client conservé au plus petit rang dont "
         "l'actif est faux.", "Élodie Ana");
    PROG(RC "Afficher la moyenne des soldes des clients conservés dont le rang est supérieur à 100.",
         "~Aucun client conservé n'a de « solde » : pas de moyenne.");
    PROG(RC "Afficher nom du client conservé au plus grand solde dont le rang est supérieur à 100.",
         "~Aucun client conservé répondant à la condition n'a de « solde ».");
    PROG(RC "Afficher la plus grand solde des clients conservés.", "~Accord : « le plus grand solde ».");
    PROG(RC "Afficher la moyenne des noms des clients conservés.",
         "~« nom » est un champ texte : « la moyenne des » s'applique à un nombre.");
    /* Exporter (§ 15.4) : un tableau CSV, écrit à la fin de l'exécution */
    remove("_exp.csv");
    PROG(RC "Exporter les clients conservés dont le rang est inférieur à 3, par nom, avec le nom, le solde, l'actif "
         "et le nom du parrain dans « _exp.csv ».", "");
    {
        FILE *f = fopen("_exp.csv", "rb");
        char t[512] = {0};
        size_t n = f ? fread(t, 1, sizeof t - 1, f) : 0;
        if (f) fclose(f);
        const char *att = "\xEF\xBB\xBF" "Nom;Solde;Actif;Nom du parrain\r\nBob;-3;vrai;Bob\r\némile;10;vrai;émile\r\n";
        total++;
        if (n != strlen(att) || memcmp(t, att, n) != 0) signaler(__LINE__, "export", att, t);
    }
    /* Un rapport (§ 15.6) : le total dans un CSV ; une page HTML, avec titre, nombres à droite, total, date d'édition */
    /* les marques invisibles de relecture (§ 15.8) ne passent pas dans un tableur */
    remove("_marques.csv");
    PROG("Une note, conservée, a :\n    un texte (texte).\nLe n vaut une nouvelle note :\n"
         "    Le texte vaut « \xe2\x81\xa4Pour \xe2\x81\xa2" "deux\xe2\x81\xa3 francs ».\nConserver n.\n"
         "Exporter les notes conservées dans « _marques.csv ».", "");
    {
        FILE *f = fopen("_marques.csv", "rb");
        char t[256] = {0};
        size_t nl = f ? fread(t, 1, sizeof t - 1, f) : 0;
        if (f) fclose(f);
        const char *att = "\xEF\xBB\xBF" "Texte\r\nPour deux francs\r\n";
        total++;
        if (nl != strlen(att) || memcmp(t, att, nl) != 0) signaler(__LINE__, "marques retirées", att, t);
        remove("_marques.csv");
    }
    remove("_tot.csv");
    PROG(RC "Exporter les clients conservés dont le rang est inférieur à 3, par nom, avec le nom et le solde, "
         "avec le total du solde, dans « _tot.csv ».", "");
    {
        FILE *f = fopen("_tot.csv", "rb");
        char t[512] = {0};
        size_t n = f ? fread(t, 1, sizeof t - 1, f) : 0;
        if (f) fclose(f);
        const char *att = "\xEF\xBB\xBF" "Nom;Solde\r\nBob;-3\r\némile;10\r\nTotal;7\r\n";
        total++;
        if (n != strlen(att) || memcmp(t, att, n) != 0) signaler(__LINE__, "export avec total", att, t);
        remove("_tot.csv");
    }
    remove("_rap.html");
    PROG(RC "Exporter les clients conservés dont le rang est inférieur à 3, par nom, avec le nom et le solde, "
         "avec le titre « Clients & soldes », avec le total du solde, dans « _rap.html ».", "");
    {
        FILE *f = fopen("_rap.html", "rb");
        char t[4096] = {0};
        if (f) { size_t n = fread(t, 1, sizeof t - 1, f); t[n] = 0; fclose(f); }
        const char *attendus[] = {"<h1>Clients &amp; soldes</h1>", "<th align=\"left\">Nom</th><th class=\"n\" align=\"right\">Solde</th>",
                                  "<td>émile</td><td class=\"n\" align=\"right\">10</td>",
                                  "<tr class=\"total\"><td><b>Total</b></td><td class=\"n\" align=\"right\"><b>7</b></td></tr>",
                                  "<p class=\"edite\">Édité le ", "thead{display:table-header-group}"};
        for (size_t i = 0; i < sizeof attendus / sizeof *attendus; i++) {
            total++;
            if (!strstr(t, attendus[i])) signaler(__LINE__, "rapport html", attendus[i], t);
        }
        remove("_rap.html");
    }
    PROG(RC "Exporter les clients conservés dans « _rap.pdf ».", "~Un PDF se fabrique dans l'atelier ou dans une application fabriquée");
    PROG(RC "Exporter les clients conservés, avec le nom, avec le total du solde, dans « _x.csv ».",
         "~Le total porte sur une colonne exportée : ajoute « solde » aux colonnes.");
    PROG(RC "Exporter les clients conservés, avec le titre 3, dans « _x.csv ».", "~Titre attendu");
    PROG(RC "Exporter les clients conservés dans « _exp.csv ».", "~« _exp.csv » existe déjà : il n'est jamais écrasé.");
    remove("_exp.csv");
    PROG(RC "Exporter les clients conservés dans « _exp.csv ».\nExporter les clients conservés dans « _exp.csv ».",
         "~« _exp.csv » est déjà enregistré par cette exécution.");
    {
        FILE *f = fopen("_exp.csv", "rb");
        total++;
        if (f) { fclose(f); signaler(__LINE__, "export raté", "aucun fichier", "un fichier écrit"); }
    }
    PROG(RC "Exporter les clients conservés, avec le nom et le prix dans « _exp.csv ».", "~Colonne « le prix »");
    PROG("Pour exporter les clients :\n    Afficher 1.\nExporter les clients.", "1");
    /* Lire un tableau (§ 15.5) */
    {
        FILE *f = fopen("_imp.csv", "wb");
        if (f) {
            fputs("\xEF\xBB\xBFNom;Cotisation;Ville\r\n\"M\xC3\xBCller; \xC3\x89lodie\";1234,50;Bulle\r\nBob;-3;\r\n\r\n", f);
            fclose(f);
        }
        f = fopen("_imp2.csv", "wb");
        if (f) { fputs("a,b\n1,2,3\n", f); fclose(f); }
        f = fopen("_imp3.csv", "wb");
        if (f) { fputs("x\ty\n\"1\"\"\"\t\"2\n", f); fclose(f); }
    }
    PROG("Un membre, conservé, a : un nom (texte), unique, une cotisation (nombre), une ville (texte), facultative.\n"
         "Pour chaque ligne du tableau « _imp.csv » :\n    Le m vaut un nouveau membre :\n"
         "        Le nom vaut la colonne « Nom » de la ligne.\n"
         "        La cotisation vaut la colonne « cotisation » de la ligne en nombre.\n"
         "    La ville du m devient la colonne « Ville » de la ligne.\n    Conserver m.\n    Afficher ligne.\n"
         "Pour chaque membre conservé, par nom, afficher nom du membre puis cotisation du membre puis ville du membre.",
         "Müller; Élodie ; 1234,50 ; Bulle\nBob ; -3 ; \nBob −3 absent\nMüller; Élodie 1'234,50 Bulle");
    PROG("Pour chaque l du tableau « _imp.csv », afficher la colonne « Pays » de l.",
         "ERREUR 1:49 Aucune colonne « Pays » dans ce tableau : Nom, Cotisation, Ville.");
    PROG("Pour chaque l du tableau « _imp2.csv », afficher l.", "ERREUR 1:1 « _imp2.csv », ligne 2 : 3 cellules pour 2 colonnes.");
    PROG("Pour chaque l du tableau « _imp3.csv », afficher l.", "ERREUR 1:1 « _imp3.csv » : un guillemet n'est pas refermé.");
    PROG("Le t vaut « a ».\nAfficher la colonne « x » de t.", "~« la colonne » se lit dans une ligne de tableau, pas dans un texte.");
    PROG("Le n de la ligne d'un texte vaut 1.\nLa colonne d'un x vaut 2.\nAfficher la colonne de 3.", "2");
    remove("_imp.csv");
    remove("_imp2.csv");
    remove("_imp3.csv");
    /* Valeurs permises (§ 16.15) */
    PROG("Une tâche, conservée, a : un titre (texte), un état (« à faire », « en cours » ou « fini »).\n" "Le t vaut une nouvelle tâche :\n    Le titre vaut « a ».\n    L'état vaut « à faire ».\n"
         "L'état du t devient « en cours ».\nConserver t.\nAfficher état de t puis le nombre de tâches conservées dont "
         "l'état est « en cours ».", "en cours 1");
    PROG("Une tâche, conservée, a : un titre (texte), un état (« à faire », « en cours » ou « fini »).\n" "Le e vaut « fermé ».\nLe t vaut une nouvelle tâche :\n    Le titre vaut « a ».\n    L'état vaut e.",
         "~« fermé » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ».");
    PROG("Une tâche, conservée, a : un titre (texte), un état (« à faire », « en cours » ou « fini »).\n" "Le t vaut une nouvelle tâche :\n    Le titre vaut « a ».\n    L'état vaut « fermé ».",
         "ERREUR 4:17 « fermé » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ».");
    PROG("Une tâche, conservée, a : un titre (texte), un état (« à faire », « en cours » ou « fini »).\n" "Afficher le nombre de tâches conservées dont l'état est « fermée ».",
         "ERREUR 2:57 « fermée » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ».");
    PROG("Une tâche, conservée, a : un état (« a »).", "~Au moins deux valeurs permises");
    PROG("Une tâche, conservée, a : un état (« a », « b », « a »).", "~« a » est déjà dans la liste.");
    PROG(RC "Pour chaque client conservé dont le solde contient « 1 », afficher 1.",
         "~contient, commence par et finit par s'appliquent à un texte");
    PROG(RC "Pour chaque client conservé, par solde décroissant, afficher solde du client.",
         "100,000000000000000001\n10\n9\n−3\n−12,50");
    PROG(RC "Pour chaque client conservé dont le solde est négatif et l'actif est vrai, par solde décroissant, "
         "afficher nom du client.", "Bob\nZoé");
    PROG(RC "Afficher le nombre de clients conservés dont le solde > 9 puis le nombre de clients conservés dont le solde ≥ 9 "
         "puis le nombre de clients conservés dont le solde = 10,00 puis le nombre de clients conservés.", "2 3 1 5");
    PROG(RC "Afficher le nombre de clients conservés dont l'inscription < 01.01.2026 puis "
         "le nombre de clients conservés dont le rang ≥ 2,5 puis le nombre de clients conservés dont l'actif est faux.",
         "2 3 1");
    PROG(RC "Pour chaque client conservé dont le nom > « b », par nom, afficher nom du client.", "Bob\nÉlodie\némile\nZoé");
    PROG(RC "Le a vaut le client conservé dont le nom est « Ana ».\nAfficher solde du a puis parrain du a = a puis "
         "a = le client conservé dont le rang est 10.", "9 vrai vrai");
    PROG(RC "Le a vaut le client conservé dont le nom est « Ana ».\nLe solde du a devient 1000.\n"
         "Afficher le nombre de clients conservés dont le solde ≥ 1000.", "1");
    PROG(RC "Afficher le client conservé dont le solde > 5.",
         "ERREUR 18:10 3 clients conservés répondent à cette condition : « le client conservé dont … » en attend un seul.");
    PROG(RC "Afficher le client conservé dont le nom est « Personne ».",
         "ERREUR 18:10 Aucun client conservé ne répond à cette condition.");
    PROG(RC "Le a vaut le client conservé dont le nom est « Ana ».\n"
         "Afficher le nombre de clients conservés dont le parrain est a puis le nombre de clients conservés dont le parrain n'est pas a.",
         "1 4");
    PROG(RC "Le x vaut « 9 ».\nAfficher le nombre de clients conservés dont le solde = x.",
         "ERREUR 19:10 Le champ « solde » se compare à un nombre.");
    /* la liste d'une boucle est figée à son début ; sortir, passer */
    PROG(RC "Pour chaque client conservé, par nom :\n    Si nom du client = « Bob », passer au tour suivant.\n"
         "    Si nom du client = « émile », sortir de la boucle.\n    Créer « N » et 0 et oui et 01.01.2026 et 0.\n"
         "    Afficher nom du client.\nAfficher le nombre de clients conservés.", "Ana\nÉlodie\n7");
    PROG(RC "Le compte vaut 0.\nPour chaque client conservé :\n    Le d vaut un nouveau client :\n"
         "        Le nom vaut « X ».\n        Le solde vaut 0.\n        L'actif vaut vrai.\n        L'inscription vaut 01.01.2026.\n"
         "        Le rang vaut 0.\n    Le parrain du d devient d.\n    Conserver d.\n    Le compte devient compte + 1.\n"
         "Afficher compte puis le nombre de clients conservés.", "5 10");
    /* héritage : un membre est un client */
    PROG("Un client, conservé, a : un nom (texte).\nUn membre, conservé, est un client. Un membre a : une cotisation (nombre).\n"
         "Le c vaut un nouveau client :\n    Le nom vaut « C ».\nConserver c.\nLe m vaut un nouveau membre :\n"
         "    Le nom vaut « M ».\n    La cotisation vaut 5.\nConserver m.\n"
         "Pour chaque client conservé, par nom, afficher nom du client puis client.\n"
         "Pour chaque membre conservé dont le nom est « M », afficher cotisation du membre.",
         "C un client\nM un membre\n5");
    /* --- Champs facultatifs (§ 16.9) --- */
#define FAC "Un compositeur, conservé, a : un nom (texte), unique, un maître (compositeur), facultatif.\n" \
            "Une partition, conservée, a : un titre (texte), un arrangeur (compositeur), facultatif, " \
            "une édition (date), facultative, un tirage (nombre entier), facultatif.\n"
    PROG(FAC "La p vaut une nouvelle partition :\n    Le titre vaut « A ».\nConserver p.\n"
         "Afficher arrangeur de p puis édition de p puis arrangeur de p est absent puis tirage de p est présent.",
         "absent absent vrai faux");
    PROG(FAC "La p vaut une nouvelle partition :\n    Le titre vaut « A ».\nAfficher tirage de p + 1.",
         "ERREUR 5:22 Le champ « tirage » est absent : vérifie-le d'abord avec « est présent ».");
    PROG(FAC "La p vaut une nouvelle partition :\n    Le titre vaut « A ».\nAfficher nom de l'arrangeur de p.",
         "ERREUR 5:10 Le champ « arrangeur » est absent : vérifie-le d'abord avec « est présent ».");
    PROG(FAC "La p vaut une nouvelle partition :\n    Le titre vaut « A ».\nAfficher édition de p = 01.01.2026.",
         "~Le champ « édition » est absent");
    PROG(FAC "Le c vaut un nouveau compositeur.\nLe nom du c devient absent.",
         "ERREUR 4:1 Le champ « nom » n'est pas facultatif : il ne devient pas absent.");
    /* deux objets neufs qui se désignent l'un l'autre : possible grâce au champ facultatif */
    PROG(FAC "Le a vaut un nouveau compositeur :\n    Le nom vaut « A ».\nConserver a.\n"
         "Le b vaut un nouveau compositeur :\n    Le nom vaut « B ».\n    Le maître vaut a.\nConserver b.\n"
         "Le maître du a devient b.\nAfficher nom du maître du maître du a.", "A");
    PROG(FAC "Pour créer un titre et une édition :\n    La p vaut une nouvelle partition :\n        Le titre vaut titre.\n"
         "    Si édition est présente, l'édition de p devient édition.\n    Conserver p.\n"
         "Créer « C » et 01.01.2000.\nCréer « A » et absente.\nCréer « B » et 01.01.1990.\n"
         "Pour chaque partition conservée, par édition, afficher titre de la partition.\n"
         "Pour chaque partition conservée, par édition décroissant, afficher titre de la partition.\n"
         "Afficher le nombre de partitions conservées dont l'édition est absente puis "
         "le nombre de partitions conservées dont l'édition < 01.01.2020.",
         "B\nC\nA\nC\nB\nA\n1 2");
    {   /* migration : un champ facultatif s'ajoute à une entité qui a déjà des objets */
        remove("_essai_fac.grymd");
        const char *etapes[][2] = {
            { "Un livre, conservé, a : un titre (texte).\nLe l vaut un nouveau livre :\n    Le titre vaut « X ».\nConserver l.\n", "" },
            { "Un livre, conservé, a : un titre (texte), un auteur (texte), facultatif, un parrain (livre), facultatif.\n"
              "Afficher auteur du livre conservé dont le titre est « X » puis le nombre de livres conservés dont l'auteur est absent.\n",
              "absent 1" },
            { "Un livre, conservé, a : un titre (texte), facultatif, un auteur (texte), facultatif, un parrain (livre), facultatif.\n",
              "~« titre » ne peut pas devenir facultatif" },
        };
        for (int i = 0; i < 3; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai_fac.grymd");
            char *r = executer_source(p, m, etapes[i][0], 0);
            const char *att = etapes[i][1];
            int ok = att[0] == '~' ? strstr(r, att + 1) != NULL : strcmp(r, att) == 0;
            if (!ok) signaler(__LINE__, etapes[i][0], att, r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        remove("_essai_fac.grymd");
    }

    /* --- Relations inverses (§ 16.10) --- */
#define INV "Une personne, conservée, a : un nom (texte), unique.\n" \
            "Un membre, conservé, est une personne.\n" \
            "Une chanson, conservée, a : un titre (texte), un compositeur (personne), un auteur (personne), facultatif.\n" \
            "Une œuvre, conservée, a : un titre (texte), un compositeur (personne).\n" \
            "Pour ajouter un titre et une musique et une parole :\n    La c vaut une nouvelle chanson :\n" \
            "        Le titre vaut titre.\n        Le compositeur vaut musique.\n" \
            "    Si parole est présente, l'auteur de c devient parole.\n    Conserver c.\n" \
            "La brel vaut une nouvelle personne :\n    Le nom vaut « Brel ».\nConserver brel.\n" \
            "Le rauber vaut un nouveau membre :\n    Le nom vaut « Rauber ».\nConserver rauber.\n" \
            "Ajouter « Ne me quitte pas » et brel et brel.\nAjouter « La Valse » et brel et absent.\n" \
            "Ajouter « Madeleine » et rauber et brel.\n" \
            "La b vaut une nouvelle œuvre :\n    Le titre vaut « Sonate ».\n    Le compositeur vaut rauber.\nConserver b.\n"
    PROG(INV "Pour chaque œuvre de rauber, afficher titre de l'œuvre.\nAfficher le nombre d'œuvres de brel.", "Sonate\n0");
    PROG(INV "Pour chaque chanson conservée dont brel est l'auteur, par titre, afficher titre de la chanson.\n"
         "Afficher le nombre de chansons conservées dont brel est le compositeur et rauber n'est pas l'auteur.",
         "Madeleine\nNe me quitte pas\n1");
    PROG(INV "Afficher le nombre de chansons de brel.",
         "~Plusieurs champs d'une chanson peuvent désigner une personne : « compositeur » et « auteur ».");
    PROG(INV "Pour chaque œuvre de 3, afficher 1.",
         "~« de … » désigne un objet : un nombre, un texte ou une date n'a pas de liens.");
    PROG(INV "La x vaut une nouvelle chanson :\n    Le titre vaut « X ».\n    Le compositeur vaut brel.\n"
         "Afficher le nombre d'œuvres de l'auteur de x.", "~Le champ « auteur » est absent");
    PROG(INV "Pour chaque œuvre de b, afficher 1.", "~Aucun champ d'une œuvre ne peut désigner une œuvre");
    PROG(INV "Pour chaque œuvre de rauber dont le titre = « Sonate », par titre décroissant, afficher titre de l'œuvre.",
         "Sonate");

    /* --- Corbeille et cascade (§ 16.12) --- */
#define SD "Une partition, conservée, a : un titre (texte), une cote (texte), unique.\n" \
           "Un pupitre, conservé, a : une partition (partition), et disparaît avec elle, un instrument (texte).\n" \
           "Une note, conservée, a : une partition (partition), un texte (texte).\n" \
           "Pour créer un titre et une cote :\n    La p vaut une nouvelle partition :\n        Le titre vaut titre.\n" \
           "        La cote vaut cote.\n    Conserver p.\n    Le v vaut un nouveau pupitre :\n        La partition vaut p.\n" \
           "        L'instrument vaut « violon ».\n    Conserver v.\n" \
           "Créer « Offrande » et « A-1 ».\nCréer « Sonate » et « A-2 ».\n" \
           "La o vaut la partition conservée dont la cote est « A-1 ».\n" \
           "La s vaut la partition conservée dont la cote est « A-2 ».\n"
    PROG(SD "Supprimer o.\nAfficher le nombre de partitions conservées puis le nombre de partitions supprimées puis "
         "le nombre de pupitres conservés puis le nombre de pupitres supprimés puis titre de o.\n"
         "Pour chaque partition supprimée, afficher titre de la partition.\nRétablir o.\n"
         "Afficher le nombre de partitions conservées puis le nombre de pupitres conservés.",
         "1 1 1 1 Offrande\nOffrande\n2 2");
    PROG(SD "La n vaut une nouvelle note :\n    La partition vaut s.\n    Le texte vaut « x ».\nConserver n.\n"
         "Supprimer s.\nAfficher texte de n puis titre de la partition de n.\nSupprimer n.\nSupprimer s définitivement.",
         "~Cette partition est encore désignée par le champ « partition » d'une note supprimée : supprime-la "
         "définitivement d'abord.");
    PROG(SD "Supprimer s.\nLa m vaut une nouvelle note :\n    La partition vaut s.\n    Le texte vaut « y ».\nConserver m.",
         "~Le champ « partition » désignerait une partition supprimée : rétablis-la d'abord.");
    PROG(SD "Supprimer s.\nLa q vaut une nouvelle partition :\n    Le titre vaut « Z ».\n    La cote vaut « A-2 ».\nConserver q.",
         "~« cote » est unique : « A-2 » appartient à une partition supprimée. Rétablis-la, ou supprime-la définitivement.");
    PROG(SD "Rétablir s.", "~Cette partition n'est pas supprimée.");
    PROG(SD "Supprimer s.\nLe pu vaut le pupitre supprimé dont l'instrument est « violon ».\nRétablir pu.",
         "~Ce pupitre a disparu avec un autre objet : rétablis celui-là, et il reviendra avec lui.");
    PROG(SD "Supprimer s.\nSupprimer o définitivement.\nAfficher le nombre de partitions supprimées puis "
         "le nombre de pupitres conservés puis le nombre de pupitres supprimés.\nConserver o.\n"
         "Afficher le nombre de partitions conservées puis titre de o.",
         "1 0 1\n1 Offrande");
    {   /* une base d'avant la corbeille reçoit ses colonnes, et ses objets restent conservés */
        remove("_essai_corbeille.grymd");
        sqlite3 *db = NULL;
        sqlite3_open("_essai_corbeille.grymd", &db);
        sqlite3_exec(db, "CREATE TABLE grym_objet (id INTEGER PRIMARY KEY AUTOINCREMENT, classe TEXT NOT NULL);"
                         "CREATE TABLE grym_schema (entite TEXT PRIMARY KEY, definition TEXT NOT NULL);"
                         "INSERT INTO grym_objet (classe) VALUES ('livre');"
                         "CREATE TABLE \"e livre\" (id INTEGER PRIMARY KEY REFERENCES grym_objet(id) ON DELETE CASCADE,"
                         " \"c titre\" TEXT NOT NULL);"
                         "INSERT INTO \"e livre\" VALUES (1, 'X');"
                         "INSERT INTO grym_schema VALUES ('livre', 'parent=;titre:texte');", NULL, NULL, NULL);
        sqlite3_close(db);
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        machine_base(m, "_essai_corbeille.grymd");
        char *r = executer_source(p, m, "Un livre, conservé, a : un titre (texte).\n"
                                        "Afficher le nombre de livres conservés puis le nombre de livres supprimés.\n"
                                        "Supprimer le livre conservé dont le titre est « X ».\n"
                                        "Afficher le nombre de livres supprimés.", 0);
        if (strcmp(r, "1 0\n1") != 0) signaler(__LINE__, "base d'avant la corbeille", "1 0\n1", r);
        free(r);
        machine_detruire(m);
        portee_detruire(p);
        remove("_essai_corbeille.grymd");
    }

    /* --- Relire, dans une autre exécution, ce qu'une première a conservé --- */
    {
        remove("_essai_relire.grymd");
        const char *decl = "Un client, conservé, a : un nom (texte), un parrain (client), une photo (fichier).\n"
                           "Un membre, conservé, est un client. Un membre a : une cotisation (nombre).\n";
        char *ecrire = grym_formater("%s"
            "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\n    La photo vaut le fichier « _essai_relire.txt ».\n"
            "Le parrain du a devient a.\nConserver a.\n"
            "Le m vaut un nouveau membre :\n    Le nom vaut « Mo ».\n    Le parrain vaut a.\n"
            "    La photo vaut le fichier « _essai_relire.txt ».\n    La cotisation vaut 12,50.\nConserver m.\n", decl);
        char *lire = grym_formater("%s"
            "Pour chaque client conservé, par nom :\n"
            "    Afficher nom du client puis client puis nom du parrain du client puis photo du client.\n"
            "Le m vaut le membre conservé dont le nom est « Mo ».\nAfficher cotisation du m puis parrain du m = "
            "le client conservé dont le nom est « Ana ».\nLa cotisation du m devient 20.\n", decl);
        char *relire = grym_formater("%sAfficher cotisation du membre conservé dont le nom est « Mo ».\n"
            "Supprimer le membre conservé dont le nom est « Mo ».\nAfficher le nombre de clients conservés.\n", decl);
        creer_fichier("_essai_relire.txt", "bonjour", 7);
        const char *sources[] = { ecrire, lire, relire };
        const char *attendus[] = { "", "Ana un client Ana un fichier de 7 octets\nMo un membre Ana un fichier de 7 octets\n12,50 vrai",
                                   "20\n1" };
        for (int i = 0; i < 3; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai_relire.grymd");
            char *r = executer_source(p, m, sources[i], 0);
            if (strcmp(r, attendus[i]) != 0) signaler(__LINE__, sources[i], attendus[i], r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        free(ecrire);
        free(lire);
        free(relire);
        remove("_essai_relire.txt");
        remove("_essai_relire.grymd");
    }
    /* --- 2.36 : un champ facultatif retiré dont aucune valeur n'est présente part ; une seule valeur, et il reste --- */
    {
        remove("_essai_mig2.grymd");
        const char *etapes[][2] = {
            { "Une séance, conservée, a : un prix (nombre), un rappel (date), facultatif, une note (texte), facultative.\n"
              "Le s vaut une nouvelle séance :\n    Le prix vaut 10.\n    La note vaut « x ».\nConserver s.\n", "" },
            { "Une séance, conservée, a : un prix (nombre), une note (texte), facultative.\nAfficher le nombre de séances conservées.\n", "1" },
            { "Une séance, conservée, a : un prix (nombre).\n", "~« note » a disparu de « séance » : 1 valeur conservée serait perdue." },
        };
        for (int i = 0; i < 3; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai_mig2.grymd");
            char *r = executer_source(p, m, etapes[i][0], 0);
            const char *att = etapes[i][1];
            int ok = att[0] == '~' ? strstr(r, att + 1) != NULL : strcmp(r, att) == 0;
            if (!ok) signaler(__LINE__, etapes[i][0], att, r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        remove("_essai_mig2.grymd");
    }
    /* --- 2.49 : un champ abandonné, plein, part avec ses valeurs ; on ne le lit plus --- */
    {
        remove("_essai_mig3.grymd");
        const char *etapes[][2] = {
            { "Une séance, conservée, a : un prix (nombre), un code (texte), facultatif.\n"
              "Le s vaut une nouvelle séance :\n    Le prix vaut 10.\n    Le code vaut « x ».\nConserver s.\n", "" },
            { "Une séance, conservée, a : un prix (nombre), un code (texte), abandonné.\n"
              "Afficher le nombre de séances conservées.\n", "1" },
            { "Une séance, conservée, a : un prix (nombre), un code (texte), abandonné.\n"
              "Pour chaque séance conservée, afficher le code de la séance.\n", "~« code" },
            { "Une séance, conservée, a : un prix (nombre).\nAfficher le nombre de séances conservées.\n", "1" },
        };
        for (int i = 0; i < 4; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai_mig3.grymd");
            char *r = executer_source(p, m, etapes[i][0], 0);
            const char *att = etapes[i][1];
            int ok = att[0] == '~' ? strstr(r, att + 1) != NULL : strcmp(r, att) == 0;
            if (!ok) signaler(__LINE__, etapes[i][0], att, r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        remove("_essai_mig3.grymd");
    }
    /* --- Migrations (§ 16.7) : une même base, des déclarations qui évoluent --- */
    {
        remove("_essai_mig.grymd");
        const char *etapes[][2] = {
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre entier).\n"
              "Le c vaut un nouveau client :\n    Le nom vaut « Ana ».\n    L'âge vaut 30.\nConserver c.\n", "" },
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre entier), un pays (texte).\n",
              "~« pays » est nouveau, et 1 client est déjà conservé : donne-lui une valeur de départ" },
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre entier), un pays (texte), « Suisse » au départ, "
              "un actif (vrai ou faux), vrai au départ.\nPour chaque client conservé, afficher pays du client puis actif du client.\n",
              "Suisse vrai" },
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre), un pays (texte), un actif (vrai ou faux).\n"
              "Le a vaut le client conservé dont le nom est « Ana ».\nL'âge du a devient 30,5.\n"
              "Afficher le nombre de clients conservés dont l'âge > 30,25.\n", "1" },
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre), un pays (texte).\n",
              "~« actif » a disparu de « client » : 1 valeur conservée serait perdue." },
            { "Un client, conservé, a : un nom (nombre), un âge (nombre), un pays (texte), un actif (vrai ou faux).\n",
              "~« nom » ne peut pas passer de « texte » à « nombre »" },
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre), un pays (texte), un actif (vrai ou faux), "
              "un parrain (client).\n", "~un lien n'a pas de valeur de départ" },
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre), un pays (texte), unique, un actif (vrai ou faux).\n"
              "Le d vaut un nouveau client :\n    Le nom vaut « Bo ».\n    L'âge vaut 1.\n    Le pays vaut « Suisse ».\n"
              "    L'actif vaut faux.\nConserver d.\n", "~« pays » est unique : un autre client conservé a déjà « Suisse »." },
            { "Un client, conservé, a : un nom (texte), unique, un âge (nombre), un pays (texte), un actif (vrai ou faux).\n"
              "Afficher âge du client conservé dont le nom est « Ana » puis le nombre de clients conservés.\n", "30,5 1" },
        };
        for (int i = 0; i < 9; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai_mig.grymd");
            char *r = executer_source(p, m, etapes[i][0], 0);
            const char *att = etapes[i][1];
            int ok = att[0] == '~' ? strstr(r, att + 1) != NULL : strcmp(r, att) == 0;
            if (!ok) signaler(__LINE__, etapes[i][0], att, r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        total++;
        sqlite3 *db = NULL;
        sqlite3_stmt *st = NULL;
        char lu[100] = "";
        if (sqlite3_open("_essai_mig.grymd", &db) == SQLITE_OK
            && sqlite3_prepare_v2(db, "PRAGMA integrity_check", -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW)
            snprintf(lu, sizeof lu, "%s", (const char *)sqlite3_column_text(st, 0));
        sqlite3_finalize(st);
        sqlite3_close(db);
        if (strcmp(lu, "ok") != 0) signaler(__LINE__, "intégrité après migrations", "ok", lu);
        remove("_essai_mig.grymd");
    }
    /* --- Message d'annulation (§ 3.3) --- */
    {
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        char *r = executer_source(p, m, "Un client, conservé, a : un nom (texte).\nAfficher 1 ÷ 0.", 0);
        char *a = machine_annulation(m, 0), *b = machine_annulation(m, 1);
        if (!a || strcmp(a, "Exécution annulée : rien n'a été conservé dans la base.") != 0
            || strcmp(b, "Saisie annulée : aucun nom n'a changé, rien n'a été conservé dans la base.") != 0)
            signaler(__LINE__, "annulation", "Exécution annulée : rien n'a été conservé dans la base.", a ? a : "(rien)");
        free(r); free(a); free(b);
        machine_detruire(m);
        portee_detruire(p);
        p = portee_creer();
        m = machine_creer();
        r = executer_source(p, m, "Afficher 1 ÷ 0.", 0);
        a = machine_annulation(m, 0);
        total++;
        if (a) signaler(__LINE__, "annulation sans base", "(rien)", a);
        free(r); free(a);
        machine_detruire(m);
        portee_detruire(p);
    }

    /* --- La base dans un fichier : ce qui est validé y reste, le reste n'y entre pas --- */
    {
        remove("_essai.grymd");
        const char *prog = "Un client, conservé, a : un nom (texte), un solde (nombre), une date (date), un actif (vrai ou faux).\n"
                           "Le a vaut un nouveau client :\n    Le nom vaut « Thérèse ».\n    Le solde vaut 0,1.\n"
                           "    La date vaut 21.09.2026.\n    L'actif vaut vrai.\nConserver a.\n";
        const char *rate = "Un client, conservé, a : un nom (texte), un solde (nombre), une date (date), un actif (vrai ou faux).\n"
                           "Le b vaut un nouveau client :\n    Le nom vaut « Bo ».\n    Le solde vaut 1.\n"
                           "    La date vaut 01.01.2026.\n    L'actif vaut faux.\nConserver b.\nAfficher 1 ÷ 0.\n";
        const char *autre = "Un client, conservé, a : un nom (texte).\n";
        const char *sources[] = { prog, rate, autre };
        const char *attendus[] = { "", "~Division par zéro", "~« solde » a disparu de « client » : 1 valeur conservée serait perdue." };
        for (int i = 0; i < 3; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai.grymd");
            char *r = executer_source(p, m, sources[i], 0);
            int ok = attendus[i][0] == '~' ? strstr(r, attendus[i] + 1) != NULL : strcmp(r, attendus[i]) == 0;
            if (!ok) signaler(__LINE__, sources[i], attendus[i], r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        total++;
        sqlite3 *db = NULL;
        sqlite3_stmt *st = NULL;
        char lu[200] = "";
        if (sqlite3_open("_essai.grymd", &db) == SQLITE_OK
            && sqlite3_prepare_v2(db, "SELECT (SELECT count(*) FROM grym_objet) || ' ' || \"c nom\" || ' ' || \"c solde\" "
                                      "|| ' ' || \"c date\" || ' ' || \"c actif\" FROM \"e client\"", -1, &st, NULL) == SQLITE_OK
            && sqlite3_step(st) == SQLITE_ROW)
            snprintf(lu, sizeof lu, "%s", (const char *)sqlite3_column_text(st, 0));
        sqlite3_finalize(st);
        sqlite3_close(db);
        if (strcmp(lu, "1 Thérèse 0.1 2026-09-21 1") != 0) signaler(__LINE__, "contenu de la base", "1 Thérèse 0.1 2026-09-21 1", lu);
        remove("_essai.grymd");
    }

    /* --- Ramasse-miettes : cycles et objets abandonnés --- */
    {
        total++;
        const char *src =
            "Un maillon a : un autre.\nLe dernier vaut un nouveau maillon.\n"
            "Répéter 50000 fois :\n    Le a vaut un nouveau maillon.\n    Le b vaut un nouveau maillon.\n"
            "    L'autre du a devient b.\n    L'autre du b devient a.\n    Le dernier devient a.\n";
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        char *r = executer_source(p, m, src, 0);
        size_t vivants = machine_objets_vivants(m);
        if (strcmp(r, "") != 0 || vivants != 2) {
            char *o = grym_formater("sortie « %s », %lu objets vivants", r, (unsigned long)vivants);
            signaler(__LINE__, "ramasse-miettes", "2 objets vivants (le dernier maillon et son vis-à-vis)", o);
            free(o);
        }
        free(r);
        machine_detruire(m);
        portee_detruire(p);
    }
    /* un champ modifié par une saisie ratée retrouve sa valeur */
    {
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        const char *saisies[] = { "Un client a : un solde.", "Le c vaut un nouveau client :\n    Le solde vaut 100.",
                                  "Le solde du c devient 5. Afficher 1 ÷ 0.", "solde du c" };
        const char *attendus[] = { "", "", "~Division par zéro", "100" };
        for (int i = 0; i < 4; i++) {
            Portee *sp = portee_cloner(p);
            char *r = executer_source(p, m, saisies[i], 1);
            int echec = strncmp(r, "ERREUR", 6) == 0;
            int ok = attendus[i][0] == '~' ? strstr(r, attendus[i] + 1) != NULL : strcmp(r, attendus[i]) == 0;
            if (echec) { portee_detruire(p); p = sp; } else portee_detruire(sp);
            if (!ok) { signaler(__LINE__, saisies[i], attendus[i], r); free(r); break; }
            free(r);
        }
        machine_detruire(m);
        portee_detruire(p);
    }

    /* --- Une nouvelle version, ajoutée dans une saisie ultérieure --- */
    {
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        const char *saisies[] = { "Une personne a : un nom.\nUn membre est une personne.",
                                  "La sorte d'une personne vaut « personne ».", "Le m vaut un nouveau membre.",
                                  "sorte de m", "La sorte d'un membre vaut « membre ».", "sorte de m" };
        const char *attendus[] = { "", "", "", "personne", "", "membre" };
        for (int i = 0; i < 6; i++) {
            Portee *sp = portee_cloner(p);
            char *r = executer_source(p, m, saisies[i], 1);
            if (strncmp(r, "ERREUR", 6) == 0) { portee_detruire(p); p = sp; } else portee_detruire(sp);
            if (strcmp(r, attendus[i]) != 0) { signaler(__LINE__, saisies[i], attendus[i], r); free(r); break; }
            free(r);
        }
        machine_detruire(m);
        portee_detruire(p);
    }

    /* --- Formules dans la boucle interactive --- */
    {
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        const char *saisies[] = {
            "Le carré d'un nombre vaut nombre × nombre.",
            "carré de 9",
            "Le cube d'un nombre vaut nombre × carré de nombre. Afficher 1 ÷ 0.",
            "cube de 2",
            "Le total vaut 1.",
            "Pour doubler :\n    Le total devient total × 2.",
            "Doubler.",
            "total",
            "Doubler. Le total devient total ÷ 0.",
            "total"
        };
        const char *attendus[] = { "", "81", "~Division par zéro", "~« cube de » inconnu", "", "", "", "2",
                                   "~Division par zéro", "2" };
        for (int i = 0; i < 10; i++) {
            Portee *sp = portee_cloner(p);
            char *r = executer_source(p, m, saisies[i], 1);
            int echec = strncmp(r, "ERREUR", 6) == 0;
            int ok = attendus[i][0] == '~' ? strstr(r, attendus[i] + 1) != NULL
                                            : strcmp(r, attendus[i]) == 0;
            if (echec) { portee_detruire(p); p = sp; } else portee_detruire(sp);
            if (!ok) { signaler(__LINE__, saisies[i], attendus[i], r); free(r); break; }
            free(r);
        }
        machine_detruire(m);
        portee_detruire(p);
    }

    /* --- Module à plusieurs blocs : désassemblage et fichier --- */
    {
        total++;
        const char *src = "Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré de 3.";
        const char *attendu =
            "Programme\n"
            "   2  0000  CONSTANTE         0     ; 3\n"
            "      0003  APPELER           0     ; carré (1 argument, rend une valeur)\n"
            "      0008  AFFICHER          1\n"
            "      0011  RETOUR\n"
            "\n"
            "Calcul « carré » : 1 paramètre, 1 case locale\n"
            "   1  0000  LIRE_LOCAL        0     ; paramètre 1\n"
            "      0003  LIRE_LOCAL        0     ; paramètre 1\n"
            "      0006  MULTIPLICATION\n"
            "      0007  RENDRE\n";
        Portee *p = portee_creer();
        Programme prog;
        Diagnostic d;
        analyser(src, strlen(src), p, 0, &prog, &d);
        Module *b = compiler(&prog, &d);
        programme_liberer(&prog);
        portee_detruire(p);
        char *r = module_desassembler(b);
        if (strcmp(r, attendu) != 0) signaler(__LINE__, src, attendu, r);
        free(r);
        /* aller-retour et exécution du fichier relu */
        total++;
        size_t taille;
        unsigned char *octets = module_serialiser(b, &taille);
        char *err = NULL;
        Module *relu = module_lire(octets, taille, &err);
        Machine *m = machine_creer();
        Chaine s = {0};
        if (!relu || !machine_executer(m, relu, &s, &d)) signaler(__LINE__, "relecture", "9", err ? err : d.message);
        else if (strcmp(s.d, "9\n") != 0) signaler(__LINE__, "relecture", "9", s.d);
        free(s.d);
        free(err);
        machine_detruire(m);
        module_detruire(relu);
        free(octets);
        module_detruire(b);

        /* Sigles (2.21, § 2.4) : le module les emporte (SIGLES) ; relu dans un registre vide, la fiche les écrit */
        {
            const char *sg = "Un cabinet a : un numéro RCC, un nom.\n"
                             "Le c vaut un nouveau cabinet :\n    Le numéro RCC vaut « A1 ».\n    Le nom vaut « N ».\n"
                             "Afficher la fiche du c.\n";
            total++;
            Portee *ps = portee_creer();
            Programme ps_prog;
            analyser(sg, strlen(sg), ps, 0, &ps_prog, &d);
            Module *ms = compiler(&ps_prog, &d);
            programme_liberer(&ps_prog);
            portee_detruire(ps);
            char *dis = module_desassembler(ms);
            if (!strstr(dis, "SIGLES")) signaler(__LINE__, sg, "SIGLES", dis);
            free(dis);
            size_t ts;
            unsigned char *os = module_serialiser(ms, &ts);
            module_detruire(ms);
            sigles_oublier();
            char *es = NULL;
            Module *rs = module_lire(os, ts, &es);
            Machine *mm = machine_creer();
            Chaine ss = {0};
            if (!rs || !machine_executer(mm, rs, &ss, &d)) signaler(__LINE__, "sigles relus", "fiche", es ? es : d.message);
            else if (!strstr(ss.d, "Numéro RCC  A1")) signaler(__LINE__, "sigles relus", "Numéro RCC  A1", ss.d);
            free(ss.d);
            free(es);
            free(os);
            machine_detruire(mm);
            module_detruire(rs);
        }

        /* un fichier au format 1 (un seul bloc) reste lisible */
        total++;
        const unsigned char v1[] = { 'G','R','Y','M', 1,0, 0,0,0,0, 0,0,0,0, 1,0,0,0, I_RETOUR, 0,0,0,0 };
        Module *ancien = module_lire(v1, sizeof v1, &err);
        if (!ancien) signaler(__LINE__, "format 1", "lisible", err);
        free(err);
        err = NULL;
        module_detruire(ancien);

        /* appel d'une formule absente (fichier fabriqué) */
        total++;
        Bloc *x = bloc_creer();
        long k = bloc_nom(x, "fantôme");
        bloc_emettre_appel(x, (uint16_t)k, 0, 0, 1, 1);
        bloc_emettre(x, I_RETOUR, 0, 1, 1);
        Module *mx = module_creer();
        module_ajouter(mx, x);
        Machine *m2 = machine_creer();
        Chaine s2 = {0};
        if (machine_executer(m2, mx, &s2, &d) || !strstr(d.message, "Formule « fantôme » inconnue"))
            signaler(__LINE__, "formule absente", "Formule « fantôme » inconnue", d.message ? d.message : "(acceptée)");
        else diagnostic_liberer(&d);
        free(s2.d);
        machine_detruire(m2);
        module_detruire(mx);
    }

    /* --- Désassemblage (docs/vm.md, § 12) --- */
    {
        total++;
        const char *src =
            "Le prix unitaire vaut 12,50.\n"
            "La quantité vaut 3.\n"
            "Le total vaut prix unitaire × quantité.\n"
            "Afficher « Total : » puis −total.";
        const char *attendu =
            "   1  0000  CONSTANTE         0     ; 12,50\n"
            "      0003  ÉCRIRE            0     ; prix unitaire\n"
            "   2  0006  CONSTANTE         1     ; 3\n"
            "      0009  ÉCRIRE            1     ; quantité\n"
            "   3  0012  LIRE              0     ; prix unitaire\n"
            "      0015  LIRE              1     ; quantité\n"
            "      0018  MULTIPLICATION\n"
            "      0019  ÉCRIRE            2     ; total\n"
            "   4  0022  CONSTANTE         2     ; « Total : »\n"
            "      0025  LIRE              2     ; total\n"
            "      0028  NÉGATION\n"
            "      0029  AFFICHER          2\n"
            "      0032  RETOUR\n";
        Portee *p = portee_creer();
        Programme prog;
        Diagnostic d;
        char *r = NULL;
        if (analyser(src, strlen(src), p, 0, &prog, &d)) {
            Module *b = compiler(&prog, &d);
            r = module_desassembler(b);
            module_detruire(b);
            programme_liberer(&prog);
        } else {
            r = grym_dupliquer(d.message);
            diagnostic_liberer(&d);
        }
        if (strcmp(r, attendu) != 0) signaler(__LINE__, src, attendu, r);
        free(r);
        portee_detruire(p);
    }

    /* --- Fichier .grymb : aller-retour et fichiers corrompus (docs/vm.md, § 4 et 9) --- */
    {
        const char *src = "Le x vaut 2 ^ 10.\nAfficher « x = » puis x ÷ 4.";
        Portee *p = portee_creer();
        Programme prog;
        Diagnostic d;
        analyser(src, strlen(src), p, 0, &prog, &d);
        Module *b = compiler(&prog, &d);
        programme_liberer(&prog);
        portee_detruire(p);
        size_t taille;
        unsigned char *octets = module_serialiser(b, &taille);

        /* aller-retour : même désassemblage, même résultat */
        total++;
        char *err = NULL;
        Module *relu = module_lire(octets, taille, &err);
        char *d1 = module_desassembler(b), *d2 = relu ? module_desassembler(relu) : grym_dupliquer(err);
        if (strcmp(d1, d2) != 0) signaler(__LINE__, "aller-retour .grymb", d1, d2);
        free(d1); free(d2); free(err);
        total++;
        if (relu) {
            Machine *m = machine_creer();
            Chaine s = {0};
            machine_executer(m, relu, &s, &d);
            char *r = chaine_rendre(&s);
            if (strcmp(r, "x = 256\n") != 0) signaler(__LINE__, "exécution du .grymb relu", "x = 256", r);
            free(r);
            machine_detruire(m);
            module_detruire(relu);
        } else {
            signaler(__LINE__, "exécution du .grymb relu", "x = 256", "fichier illisible");
        }

        /* corruptions : chaque cas doit être refusé avec un message, sans planter */
        struct { const char *nom; size_t pos; int octet; size_t coupe; const char *fragment; } cas[] = {
            { "en-tête",           0, 'X', 0, "en-tête" },
            { "version",           4, 99,  0, "version" },
            { "fichier tronqué",   0, -1,  7, "tronqué" },
            { "octet en trop",     0, -1,  (size_t)-1, "en trop" },
        };
        for (size_t k = 0; k < sizeof cas / sizeof *cas; k++) {
            total++;
            size_t t = cas[k].coupe == (size_t)-1 ? taille + 1 : cas[k].coupe ? cas[k].coupe : taille;
            unsigned char *copie = grym_allouer(t);
            memcpy(copie, octets, t < taille ? t : taille);
            if (t > taille) copie[taille] = 0;
            if (cas[k].octet >= 0) copie[cas[k].pos] = (unsigned char)cas[k].octet;
            char *e = NULL;
            Module *x = module_lire(copie, t, &e);
            if (x || !e || !strstr(e, cas[k].fragment))
                signaler(__LINE__, cas[k].nom, cas[k].fragment, e ? e : "(accepté)");
            module_detruire(x);
            free(e);
            free(copie);
        }
        free(octets);

        /* code invalide : vérification avant exécution */
        struct { const char *nom; uint8_t code[16]; size_t n; const char *fragment; } codes[] = {
            { "code inconnu",       { 200 }, 1, "inconnu" },
            { "pile vide",          { I_ADDITION, I_RETOUR }, 2, "pile insuffisante" },
            { "constante absente",  { I_CONSTANTE, 7, 0, I_RETOUR }, 4, "inexistante" },
            { "sans RETOUR",        { I_CONSTANTE, 0, 0, I_AFFICHER, 1, 0 }, 6, "RETOUR" },
            { "pile non vide",      { I_CONSTANTE, 0, 0, I_RETOUR }, 4, "non vide" },
            { "saut hors code",     { I_SAUTER, 9, 0, 0, 0, I_RETOUR }, 6, "ne commence pas une instruction" },
            { "saut au milieu",     { I_SAUTER, 1, 0, 0, 0, I_RETOUR }, 6, "ne commence pas une instruction" },
            { "sortie sans RETOUR", { I_CONSTANTE, 0, 0, I_SAUTER_SI_FAUX, 11, 0, 0, 0 }, 8, "RETOUR" },
            { "pile incohérente",   { I_CONSTANTE, 0, 0, I_SAUTER_SI_FAUX, 11, 0, 0, 0,
                                      I_CONSTANTE, 0, 0, I_AFFICHER, 1, 0, I_RETOUR }, 15, "Bytecode invalide" },
            { "opérande tronqué",   { I_CONSTANTE, 0 }, 2, "tronqué" },
        };
        for (size_t k = 0; k < sizeof codes / sizeof *codes; k++) {
            total++;
            Bloc *x = bloc_creer();
            bloc_constante(x, C_NOMBRE, "1");
            x->code = grym_allouer(codes[k].n);
            memcpy(x->code, codes[k].code, codes[k].n);
            x->taille_code = x->cap_code = codes[k].n;
            Module *mx = module_creer();
            module_ajouter(mx, x);
            Machine *m = machine_creer();
            Chaine s = {0};
            Diagnostic dd;
            int ok = machine_executer(m, mx, &s, &dd);
            if (ok || !dd.message || !strstr(dd.message, codes[k].fragment))
                signaler(__LINE__, codes[k].nom, codes[k].fragment, dd.message ? dd.message : "(accepté)");
            if (!ok) diagnostic_liberer(&dd);
            free(s.d);
            machine_detruire(m);
            module_detruire(mx);
        }
        module_detruire(b);
    }

    /* --- Plusieurs vers plusieurs (§ 16.13) --- */
#define MUL "Une personne, conservée, a : un nom (texte), unique.\n" \
            "Un genre, conservé, a : un nom (texte).\n" \
            "Une œuvre, conservée, a : un titre (texte), un compositeur (personne), des interprètes (personne), " \
            "des genres (genre), des travaux (travail) (genre).\n" \
            "Pour créer un nom :\n    La p vaut une nouvelle personne :\n        Le nom vaut nom.\n    Conserver p.\n" \
            "Pour classer un nom :\n    Le g vaut un nouveau genre :\n        Le nom vaut nom.\n    Conserver g.\n" \
            "Créer « Bach ».\nCréer « Callas ».\nClasser « baroque ».\nClasser « sacré ».\n" \
            "La bach vaut la personne conservée dont le nom est « Bach ».\n" \
            "La callas vaut la personne conservée dont le nom est « Callas ».\n" \
            "Le baroque vaut le genre conservé dont le nom est « baroque ».\n" \
            "Le sacré vaut le genre conservé dont le nom est « sacré ».\n" \
            "L'o vaut une nouvelle œuvre :\n    Le titre vaut « Messe ».\n    Le compositeur vaut bach.\nConserver o.\n" \
            "Les genres de o gagnent baroque.\nLes genres de o gagnent sacré.\nLes genres de o gagnent baroque.\n" \
            "Les interprètes de o gagnent callas.\n"
    PROG(MUL "Pour chaque genre de o, par nom décroissant, afficher nom du genre.\nAfficher le nombre de genres de o.",
         "sacré\nbaroque\n2");
    PROG(MUL "Pour chaque interprète de o, afficher nom de l'interprète.\nAfficher le nombre d'interprètes de o.",
         "Callas\n1");
    PROG(MUL "Pour chaque œuvre de sacré, afficher titre de l'œuvre.",
         "~Plusieurs champs relient une œuvre à un genre : « genres » et « travaux ». "
         "Précise avec « dont … est parmi les genres » ou « dont … est parmi les travaux ».");
    PROG(MUL "Afficher le nombre d'œuvres de callas.",
         "~Plusieurs champs relient une œuvre à une personne : « compositeur » et « interprètes ». "
         "Précise avec « dont … est le compositeur » ou « dont … est parmi les interprètes ».");
    PROG(MUL "Afficher le nombre de travaux de o.\nPour chaque travail de o, afficher 1.", "0");
    PROG(MUL "Pour chaque œuvre conservée dont sacré est parmi les genres, afficher titre de l'œuvre.", "Messe");
    PROG(MUL "Les travaux de o gagnent sacré.\nPour chaque travail de o, afficher nom du travail.\n"
         "Afficher le nombre de genres de o.", "sacré\n2");
    PROG(MUL "Afficher le nombre d'œuvres conservées dont callas est parmi les interprètes puis "
         "le nombre d'œuvres conservées dont bach est parmi les interprètes puis "
         "le nombre d'œuvres conservées dont sacré n'est pas parmi les genres puis "
         "le nombre d'œuvres conservées dont bach est le compositeur et baroque est parmi les genres.", "1 0 0 1");
    PROG(MUL "Les genres de o perdent sacré.\nLes genres de o perdent sacré.\nAfficher le nombre de genres de o.", "1");
    /* corbeille : un genre supprimé disparaît des lectures et ne se gagne pas */
    PROG(MUL "Supprimer sacré.\nAfficher le nombre de genres de o.\nRétablir sacré.\nAfficher le nombre de genres de o.",
         "1\n2");
    PROG(MUL "Supprimer sacré.\nLes genres de o gagnent sacré.",
         "~Le champ « genres » gagnerait un genre supprimé : rétablis-le d'abord.");
    /* effacer : une œuvre emporte ses liaisons ; un genre encore gagné ne s'efface pas */
    PROG(MUL "Supprimer baroque définitivement.",
         "~Ce genre est encore désigné par le champ « genres » d'une œuvre.");
    PROG(MUL "Supprimer o définitivement.\nSupprimer baroque définitivement.\nAfficher le nombre de genres conservés.", "1");
    PROG(MUL "Le g vaut un nouveau genre :\n    Le nom vaut « x ».\nLes genres de o gagnent g.",
         "~Le champ « genres » gagnerait un genre qui n'est pas conservé : conserve-le d'abord.");
    PROG(MUL "La n vaut une nouvelle œuvre :\n    Le titre vaut « N ».\n    Le compositeur vaut bach.\n"
         "Les genres de n gagnent baroque.",
         "~Une œuvre qui n'est pas conservée ne gagne rien : ses « genres » vivent dans la base.");
    PROG(MUL "Les genres de o gagnent bach.", "~Le champ « genres » attend un genre, pas une personne.");
    PROG(MUL "Les genres de o gagnent 3.", "~Le champ « genres » attend un genre, pas un nombre.");
    PROG(MUL "Afficher le genres de o.", "~« genres » est un champ multiple, pas une valeur");
    /* un champ multiple qui porte le nom d'une entité : repli sur la relation inverse quand l'objet ne l'a pas */
    PROG("Un genre, conservé, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte), un genre (genre).\n"
         "Une personne, conservée, a : un nom (texte), des œuvres (œuvre).\n"
         "Le g vaut un nouveau genre :\n    Le nom vaut « b ».\nConserver g.\n"
         "L'o vaut une nouvelle œuvre :\n    Le titre vaut « O ».\n    Le genre vaut g.\nConserver o.\n"
         "La p vaut une nouvelle personne :\n    Le nom vaut « P ».\nConserver p.\n"
         "Pour chaque œuvre de g, afficher titre de l'œuvre.\nAfficher le nombre d'œuvres de p.\n"
         "Les œuvres de p gagnent o.\nPour chaque œuvre de p, afficher titre de l'œuvre.\n"
         "Afficher le nombre de personnes conservées dont o est parmi les œuvres.", "O\n0\nO\n1");
    {   /* migrations : ajout sur une entité peuplée, retrait refusé tant qu'une liaison existe */
        remove("_essai_mul.grymd");
        const char *etapes[][2] = {
            { "Un genre, conservé, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte).\n"
              "L'o vaut une nouvelle œuvre :\n    Le titre vaut « X ».\nConserver o.\n", "" },
            { "Un genre, conservé, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte), des genres (genre).\n"
              "Le g vaut un nouveau genre :\n    Le nom vaut « b ».\nConserver g.\n"
              "Les genres de l'œuvre conservée dont le titre est « X » gagnent g.\n"
              "Afficher le nombre de genres de l'œuvre conservée dont le titre est « X ».\n", "1" },
            { "Un genre, conservé, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte).\n",
              "~« genres » a disparu de « œuvre » : 1 liaison serait perdue." },
            { "Un genre, conservé, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte), un genres (genre), facultatif.\n",
              "~« genres » ne peut pas devenir un lien simple" },
            { "Un genre, conservé, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte), des genres (genre).\n"
              "Les genres de l'œuvre conservée dont le titre est « X » perdent le genre conservé dont le nom est « b ».\n", "" },
            { "Un genre, conservé, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte).\nAfficher 1.\n", "1" },
        };
        for (int i = 0; i < 6; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai_mul.grymd");
            char *r = executer_source(p, m, etapes[i][0], 0);
            const char *att = etapes[i][1];
            int ok = att[0] == '~' ? strstr(r, att + 1) != NULL : strcmp(r, att) == 0;
            if (!ok) signaler(__LINE__, etapes[i][0], att, r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        remove("_essai_mul.grymd");
    }

    /* --- Années (§ 14.5) --- */
#define AN "Une œuvre, conservée, a : un titre (texte), une composition (année), une révision (année), facultative.\n" \
           "Pour créer un titre et une année :\n    L'o vaut une nouvelle œuvre :\n        Le titre vaut titre.\n" \
           "        La composition vaut année.\n    Conserver o.\n" \
           "Créer « A » et 1747.\nCréer « B » et l'année de 21.09.1685.\nCréer « C » et 12.\n" \
           "L'a vaut l'œuvre conservée dont le titre est « A ».\n"
    PROG(AN "Afficher composition de a puis composition de a + 3 puis composition de a − 1000 puis "
         "composition de a − composition de l'œuvre conservée dont le titre est « B ».", "1747 1750 747 62");
    PROG(AN "Afficher composition de a > 1700 puis 1747 = composition de a puis composition de a ≠ 1747,0 puis "
         "l'année de 31.12.2026 puis révision de a.", "vrai vrai faux 2026 absent");
    PROG(AN "Pour chaque œuvre conservée dont la composition < 1700, par composition décroissant, afficher titre de l'œuvre.\n"
         "Afficher le nombre d'œuvres conservées dont la composition ≥ 12.", "B\nC\n3");
    PROG(AN "Pour chaque an de composition de a à 1749, afficher an.\nPour chaque an de 1749 à composition de a par pas de −2, "
         "afficher an.", "1747\n1748\n1749\n1749\n1747");
    PROG(AN "Selon composition de a :\n    Cas de 1700 à 1750, afficher « baroque ».\n    Autrement, afficher « autre ».", "baroque");
    PROG("Le premier d'un d vaut l'année de d.\nAfficher le premier de 01.01.2000.", "2000");
    PROG(AN "Afficher composition de a + composition de a.", "~On n'additionne pas deux années.");
    PROG(AN "Afficher composition de a × 2.", "~On ne multiplie pas une année.");
    PROG(AN "Afficher −composition de a.", "~On ne prend pas l'opposé d'une année.");
    PROG(AN "Afficher 3 − composition de a.", "~On ne soustrait pas une année d'un nombre.");
    PROG(AN "Afficher composition de a + 0,5.", "~Une année se décale d'un nombre entier d'années.");
    PROG(AN "Afficher composition de a + 8300.", "~Année hors du calendrier : de 1 à 9999.");
    PROG(AN "Afficher composition de a < 01.01.2000.", "~Une année ne se compare pas à une date");
    PROG(AN "Afficher composition de a = « 1747 ».", "~Comparaison impossible entre une année et un texte.");
    PROG(AN "Le x vaut 2,5.\nLa composition de a devient x.", "~Le champ « composition » attend une année (de 1 à 9999), pas 2,5.");
    PROG(AN "Le x vaut 0.\nLa composition de a devient x.", "~attend une année (de 1 à 9999), pas 0.");
    PROG("Afficher le mois de 01.01.2000.", "1");   /* § 14.8 : le mois d'une date */
    /* § 14.8 et § 14.6 : valeurs confirmées par le module datetime de Python */
    PROG("Le a vaut 16.10.2026.\nAfficher le jour de la semaine de a puis le mois de a puis le jour de a.", "vendredi 10 16");
    PROG("Afficher le jour de la semaine de 29.02.2024 puis le jour de la semaine de 01.01.1900 puis le jour de la semaine de 14.07.1789.",
         "jeudi lundi mardi");
    PROG("Afficher 16.10.2026 en toutes lettres.\nAfficher 01.08.2026 en toutes lettres.", "vendredi 16 octobre 2026\nsamedi 1er août 2026");
    PROG("Afficher le nombre de jours ouvrables entre 12.10.2026 et 16.10.2026.\n"
         "Afficher le nombre de jours ouvrables entre 16.10.2026 et 19.10.2026.\n"
         "Afficher le nombre de jours ouvrables entre 01.01.2026 et 31.12.2026.\n"
         "Afficher le nombre de jours ouvrables entre 19.10.2026 et 16.10.2026.", "4\n1\n260\n−1");
    PROG("Afficher « x » en toutes lettres.", "~« en toutes lettres » s'applique à une date, pas à un texte.");
    /* conception 7, étape 1 (grammaire 3.128, vm 2.68) : la langue de session, que « en toutes lettres » emploie dans un texte
     * montré (Afficher, écran, document : ruling 27 précisé) */
    PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher 16.10.2026 en toutes lettres.",
         "Freitag, 16. Oktober 2026");
    PROG("Afficher 16.10.2026 en toutes lettres.", "vendredi 16 octobre 2026");
    /* ruling 27 (registre de l'étape 7, règle de sûreté) : hors d'un texte rendu, « en toutes lettres » ne dépend pas de la
     * langue de session : une clé bâtie en session allemande est celle d'une session française */
    PROG("L'application parle français et allemand.\nPasser l'application en allemand.\n"
         "Le k vaut « K » suivi de (16.10.2026 en toutes lettres).\nSi k = « Kvendredi 16 octobre 2026 » :\n"
         "    Afficher « même clé ».\nSinon :\n    Afficher k.", "même clé");
    /* un argument d'Afficher (une clé) n'est pas un morceau du texte montré : au français */
    PROG("L'application parle français et allemand.\nPasser l'application en allemand.\n"
         "Afficher (« K » suivi de (16.10.2026 en toutes lettres)) = « Kvendredi 16 octobre 2026 ».", "wahr");
    /* vrai, faux et absent affichés nus suivent la langue de session ; « suivi de » ne bouge pas (conception 7, § 4.2) */
    PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher vrai.\nAfficher 2 > 3.", "wahr\nfalsch");
    PROG("Afficher vrai.", "vrai");
    PROG("Le t vaut vrai.\nAfficher « x » suivi de t suivi de 21.09.2026.", "xvrai21.09.2026");   /* la sortie actuelle, relevée avant le codage */
    PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nLe t vaut vrai.\n"
         "Afficher « x » suivi de t suivi de 21.09.2026.", "xvrai21.09.2026");
    PROG("L'application parle allemand et français.\nAfficher 16.10.2026 en toutes lettres.", "Freitag, 16. Oktober 2026");   /* la langue de départ */
    PROG("L'application parle français et allemand.\nAfficher la langue de l'application.\nPasser l'application en allemand.\n"
         "Afficher la langue de l'application.", "français\nallemand");
    PROG("L'application parle français et allemand.\nPasser l'application en italien.",
         "ERREUR 2:1 L'application ne parle pas italien : elle parle français et allemand.");
    PROG("L'application parle anglais, français et allemand.\nPasser l'application en italien.",
         "ERREUR 2:1 L'application ne parle pas italien : elle parle anglais, français et allemand.");
    PROG("L'application parle français.\nPasser l'application en anglais.",
         "ERREUR 2:1 L'application ne parle pas anglais : elle parle français.");
    PROG("L'application parle français et allemand.\nEssayer :\n    Passer l'application en italien.\nEn cas d'échec de langue :\n"
         "    Afficher « rattrapé ».", "rattrapé");
    PROG("L'application parle français et allemand.\nEssayer :\n    Passer l'application en italien.\nEn cas d'échec :\n"
         "    Afficher la sorte de l'échec.", "langue");
    /* point d'attention 3 : un échec rattrapé ne défait pas le passage, la langue n'est pas un état de la base */
    PROG("L'application parle français et allemand.\nEssayer :\n    Passer l'application en allemand.\n    Afficher 1 / 0.\n"
         "En cas d'échec :\n    Afficher 16.10.2026 en toutes lettres.", "Freitag, 16. Oktober 2026");
    PROG("L'application parle italien et anglais.\nAfficher 16.10.2026 en toutes lettres.\nPasser l'application en anglais.\n"
         "Afficher 16.10.2026 en toutes lettres.", "venerdì 16 ottobre 2026\nFriday 16 October 2026");
    PROG("Afficher la langue de l'application.", "français");   /* sans déclaration : le français, rien d'autre */
    /* conception 7, étape 2 (grammaire 3.133, vm 2.73) : les textes du développeur dans la langue de session */
    PROG("L'application parle français et allemand.\nEn allemand, « Bonjour » se dit « Guten Tag ».\n"
         "Passer l'application en allemand.\nAfficher « Bonjour ».", "Guten Tag");
    PROG("L'application parle français et allemand.\nEn allemand, « Bonjour » se dit « Guten Tag ».\nAfficher « Bonjour ».",
         "Bonjour");   /* la session en français */
    PROG("L'application parle français et allemand.\nEn allemand, « Bonjour » se dit « Guten Tag ».\n"
         "Passer l'application en allemand.\nAfficher « Au revoir ».", "Au revoir");   /* une clé absente : le français */
    PROG("L'application parle français et allemand.\nEn allemand, « Bonjour » se dit « Guten Tag ».\n"
         "Passer l'application en allemand.\nAfficher « Bonjour » puis « Bonjour ».", "Guten Tag Guten Tag");
    PROG("L'application parle français et allemand.\nEn allemand, « Montant négatif. » se dit « Negativer Betrag. ».\n"
         "Passer l'application en allemand.\nEssayer :\n    Refuser « Montant négatif. ».\n"
         "En cas d'échec :\n    Afficher le motif de l'échec.\n    Afficher la sorte de l'échec.",
         "Negativer Betrag.\nrefus");
    PROG("L'application parle français et allemand.\nEn allemand, « Attention » se dit « Achtung ».\n"
         "Passer l'application en allemand.\nSignaler « Attention ».", "Achtung");
    /* règle de sûreté (§ 4.2) : un texte assemblé hors d'un écran ne se traduit pas, même quand ses morceaux le sont */
    PROG("L'application parle français et allemand.\nEn allemand, « Bon » se dit « Gut ».\nEn allemand, « jour » se dit « Tag ».\n"
         "Passer l'application en allemand.\nAfficher « Bon » suivi de « jour ».", "Bonjour");
    PROG("L'application parle français et allemand.\nEn allemand, « Bon » se dit « Gut ».\n"
         "Passer l'application en allemand.\nLe t vaut « Bon ».\nAfficher t.", "Bon");   /* une valeur rangée garde son texte */
    PROG("Pour changer :\n    Passer l'application en allemand.\nL'application parle français et allemand.\nAfficher 1.",
         "~« Passer l'application » demande « L'application parle … » en tête du programme.");
    PROG("Le d vaut 01.01.2000.\nAfficher taille de d.", "~Une date n'a pas de champ « taille » : « année », « mois », « jour » ou « jour de la semaine ».");
    PROG("Un p a : une taille.\nLa q vaut un nouveau p :\n    La taille vaut 3.\nAfficher 1747 puis taille de q.", "1747 3");
    {   /* migrations : nombre entier ↔ année */
        remove("_essai_an.grymd");
        const char *etapes[][2] = {
            { "Un livre, conservé, a : un titre (texte), un an (nombre entier).\n"
              "Le l vaut un nouveau livre :\n    Le titre vaut « X ».\n    L'an vaut 20000.\nConserver l.\n", "" },
            { "Un livre, conservé, a : un titre (texte), un an (année).\n",
              "~« an » ne peut pas devenir une année : 1 valeur conservée est hors de 1 à 9999." },
            { "Un livre, conservé, a : un titre (texte), un an (nombre entier).\n"
              "Le l vaut le livre conservé dont le titre est « X ».\nL'an du l devient 1990.\n", "" },
            { "Un livre, conservé, a : un titre (texte), un an (année), une sortie (année), 2000 au départ.\n"
              "Le l vaut le livre conservé dont le titre est « X ».\nAfficher an du l + 1 puis sortie du l.\n", "1991 2000" },
            { "Un livre, conservé, a : un titre (texte), un an (nombre entier), une sortie (année).\n"
              "Le l vaut le livre conservé dont le titre est « X ».\nAfficher an du l + 1.\n", "1991" },
        };
        for (int i = 0; i < 5; i++) {
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            machine_base(m, "_essai_an.grymd");
            char *r = executer_source(p, m, etapes[i][0], 0);
            const char *att = etapes[i][1];
            int ok = att[0] == '~' ? strstr(r, att + 1) != NULL : strcmp(r, att) == 0;
            if (!ok) signaler(__LINE__, etapes[i][0], att, r);
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        remove("_essai_an.grymd");
    }

    /* --- Questions à l'utilisateur (§ 17) --- */
#define SAISIE_INTER(src, att)  verifier(__LINE__, src, att, 1)
#define SAISIE(src, att, ...) do { static const char *const L[] = { __VA_ARGS__ }; \
    verifier_saisie(__LINE__, src, L, sizeof L / sizeof *L, att); } while (0)
    /* Le formulaire déduit demande aussi le courriel, le téléphone, l'adresse web : des textes vérifiés (§ 22.13) ;
       un mot de passe facultatif n'y passe pas (il ne serait pas haché) */
    SAISIE("Un contact, conservé, a :\n    un nom (texte), unique,\n    un courriel (courriel), facultatif,\n"
           "    un portable (téléphone),\n    un site (adresse web), facultatif,\n    un code (mot de passe), facultatif.\n"
           "Le c vaut un nouveau contact saisi.\nConserver c.\n"
           "Afficher le nom du c puis le courriel du c puis le portable du c.\n",
           "~n'est pas un courriel (nom@domaine.ch). Tape « . » seul pour annuler.\nCourriel ? Portable ? « 12 » n'est pas "
           "un numéro de téléphone (+41 26 912 34 56).\nPortable ? Site ? Anne anne@tilleul.ch "
           "079 123 45 67",
           "Anne", "anne@", "anne@tilleul.ch", "12", "079 123 45 67", "");
    SAISIE("Le nom vaut la réponse à « Nom ? ».\nAfficher « Bonjour » puis nom.", "Nom ? Bonjour Ana", "  Ana  ");
    SAISIE("Essayer :\n    Le x vaut la réponse à « ? ».\nEn cas d'échec, afficher la sorte de l'échec.", "? saisie", ".");   /* § 18.2 */
    SAISIE("Une tâche, conservée, a : un titre (texte), un état (« à faire », « en cours » ou « fini »).\n" "Le t vaut une nouvelle tâche saisie.\nAfficher état de t.",
           "~État (« à faire », « en cours » ou « fini ») ? en cours", "Courses", "fermé", "en cours");
    SAISIE("L'âge vaut la réponse en nombre entier à « Âge ? ».\nAfficher âge + 1.", "Âge ? 34", "33");
    SAISIE("Le x vaut la réponse en nombre à « x ? ».\nAfficher x × 2.", "x ? 2'469,00", "1'234,50");
    SAISIE("Le d vaut la réponse en date à « Né le ? ».\nAfficher d + 1.", "Né le ? 02.02.1990", "01.02.1990");
    SAISIE("L'an vaut la réponse en année à « An ? ».\nAfficher an.", "An ? 1747", "1747");
    SAISIE("Si la réponse en vrai ou faux à « Sûr ? », afficher « oui ». Sinon, afficher « non ».",
           "Sûr ? non", "NON");
    SAISIE("La q vaut « Qui ? ».\nAfficher la réponse à (q).", "Qui ? Ana", "Ana");
    /* relance : la réponse fautive est annoncée, la question se repose */
    SAISIE("L'âge vaut la réponse en nombre entier à « Âge ? ».\nAfficher âge.",
           "Âge ? « x » n'est pas un nombre. Tape « . » seul pour annuler.\nÂge ? « 2,5 » n'est pas un nombre entier.\nÂge ? 7", "x", "2,5", "7");
    SAISIE("Le d vaut la réponse en date à « Jour ? ».\nAfficher d.",
           "Jour ? « 21.9.26 » n'est pas une date : écris jour.mois.année (21.09.2026). Tape « . » seul pour annuler.\nJour ? 21.09.2026",
           "21.9.26", "21.09.2026");
    SAISIE("L'an vaut la réponse en année à « An ? ».\nAfficher an.",
           "An ? « 12000 » n'est pas une année : de 1 à 9999. Tape « . » seul pour annuler.\nAn ? 1900", "12000", "1900");
    SAISIE("Le x vaut la réponse en vrai ou faux à « ? ».\nAfficher x.",
           "? Réponds par oui ou non. Tape « . » seul pour annuler.\n? vrai", "peut-être", "vrai");
    SAISIE("Le x vaut la réponse en nombre à « ? ».\nAfficher x.", "? Une réponse est attendue. Tape « . » seul pour annuler.\n? 3", "", "3");
    SAISIE("Le x vaut la réponse à « ? ».\nAfficher « [ » puis x puis « ] ».", "? [  ]", "");
    /* fin de l'entrée, pureté, boucle interactive */
    {   /* fin de l'entrée : aucune réponse à lire */
        static const char *const L[] = { "" };
        verifier_saisie(__LINE__, "Le x vaut la réponse à « Nom ? ».\nAfficher x.", L, 0,
                        "~Plus rien à lire : la réponse à « Nom ? » manque.");
    }
    PROG("Le x vaut la réponse à « Nom ? ».\nAfficher x.", "~Aucune entrée : la question ne peut pas être posée ici.");
    PROG("Le double d'un x vaut la réponse en nombre à « ? ».\nAfficher le double de 1.",
         "~Un calcul ne pose pas de question : demande dans une action.");
    SAISIE_INTER("Le x vaut la réponse à « ? ».", "~La question se pose dans un programme lancé, pas dans la boucle interactive.");
    {   /* une question valide ce qui la précède ; l'erreur suivante n'annule que depuis là */
        remove("_essai_q.grymd");
        static const char *const L[] = { "Ana", "Bob" };
        const char *src = "Un client, conservé, a : un nom (texte).\n"
                          "Le a vaut un nouveau client :\n    Le nom vaut la réponse à « 1 ? ».\nConserver a.\n"
                          "Le b vaut un nouveau client :\n    Le nom vaut la réponse à « 2 ? ».\nConserver b.\n"
                          "Afficher 1 ÷ 0.\n";
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        Script sc = { L, 2, 0 };
        machine_lecteur(m, reponses, &sc);
        machine_base(m, "_essai_q.grymd");
        char *r = executer_source(p, m, src, 0);
        char *annule = machine_annulation(m, 0);
        int ok = strstr(r, "Division par zéro") != NULL && annule
                 && strcmp(annule, "Exécution annulée : rien n'a été conservé depuis la dernière question.") == 0;
        if (!ok) signaler(__LINE__, src, "annulation depuis la dernière question", annule ? annule : r);
        free(annule);
        free(r);
        machine_detruire(m);
        portee_detruire(p);

        total++;
        p = portee_creer();
        m = machine_creer();
        machine_base(m, "_essai_q.grymd");
        r = executer_source(p, m, "Un client, conservé, a : un nom (texte).\n"
                                  "Pour chaque client conservé, par nom, afficher nom du client.", 0);
        if (strcmp(r, "Ana") != 0) signaler(__LINE__, "clients conservés", "Ana", r);
        free(r);
        machine_detruire(m);
        portee_detruire(p);
        remove("_essai_q.grymd");
    }

    /* --- Mise en forme de l'affichage (§ 4.1, § 4.2) --- */
    PROG("Afficher « Berthoud » sur 5 puis « |ab ».", "Berth |ab");
    PROG("Afficher « ab » sur 5 puis « | ».", "ab    |");
    PROG("Afficher « ab » sur 5 à droite puis « | ».", "   ab |");
    PROG("Afficher 12,5 sur 6 puis « | ».", "  12,5 |");
    PROG("Afficher 12,5 sur 6 à gauche puis « | ».", "12,5   |");
    PROG("Afficher « été » sur 4 puis « | ».", "été  |");   /* caractères, pas octets */
    PROG("Le l vaut 3.\nAfficher « ab » sur l + 1 puis « | ».", "ab   |");
    PROG("Afficher « a » sur 3, sans passer à la ligne.\nAfficher « b ».", "a  b");
    PROG("Afficher « a ».\nAfficher « ».\nAfficher « b ».", "a\n\nb");
    PROG("Le x vaut « ab » sur 4.\nAfficher x puis « | ».", "ab   |");
    /* 3.48 : les tranches d'une liste, comme celles d'un texte (§ 4.6) : une nouvelle liste, l'origine intacte */
    PROG("Les n valent la liste 5, 6, 7 et 8.\nAfficher les 2 premiers éléments des n.\nAfficher les 3 derniers éléments des n.\n"
         "Afficher les éléments 2 à 3 des n.\nAfficher les 9 premiers éléments des n puis le nombre de n.\n"
         "Les d valent les 2 derniers éléments des n.\nLes d gagnent 8.\nAfficher les d.\n"
         "Pour chaque e parmi les éléments 1 à 2 des n, afficher e.\nLe k vaut 1.\nAfficher les k + 1 premiers éléments des n.\n"
         "Les v valent les 0 premiers éléments des n.\nAfficher le nombre de v.\nAfficher les éléments k à k + 2 des n triés par ordre décroissant.\n"
         "Afficher la somme des d puis le premier élément des d.",
         "5, 6\n6, 7, 8\n6, 7\n5, 6, 7, 8 4\n7, 8, 8\n5\n6\n5, 6\n0\n7, 6, 5\n23 7");
    PROG("Les c valent « a », « b » et « c ».\nLes d valent les 2 premiers éléments des c.\nLes d gagnent « a ».\nAfficher les d.", "a, b, a");
    PROG("Les n valent la liste 5 et 6.\nAfficher les 2,5 premiers éléments des n.",
         "ERREUR 2:10 Un nombre d'éléments est un nombre entier positif ou nul, pas 2,5.");
    PROG("Les n valent la liste 5 et 6.\nAfficher les éléments 2 à 1 des n.", "ERREUR 2:10 Les éléments 2 à 1 : la première borne dépasse la seconde.");
    PROG("Les n valent la liste 5 et 6.\nAfficher les éléments 2 à 9 des n.", "ERREUR 2:10 Pas de 9e élément : il n'y en a que 2.");
    PROG("Les n valent la liste 5 et 6.\nAfficher les éléments 0 à 1 des n.", "ERREUR 2:10 Un rang est un nombre entier à partir de 1, pas 0.");
    PROG("Les n valent la liste 5 et 6.\nAfficher les éléments 1 des n.", "ERREUR 2:25 « à » attendu : « les éléments 2 à 4 des étapes ».");
    PROG("Les t valent la table où « a » vaut 1.\nAfficher les 2 premiers éléments des t.",
         "ERREUR 2:34 « les 3 premiers éléments des … » : une liste ou un ensemble attendu (§ 13.9, § 13.10).");
    PROG("Les t valent la table où « a » vaut 1.\nAfficher les éléments 1 à 2 des t.",
         "ERREUR 2:29 « les éléments 2 à 4 des … » : une liste ou un ensemble attendu (§ 13.9, § 13.10).");
    PROG("Les éléments valent la liste 5 et 6.\nLes premiers éléments valent la liste 1 et 2.\nAfficher les éléments puis les premiers éléments.", "5, 6 1, 2");
    /* 3.45 : un nombre qui ne tient pas dans la largeur s'écrit en croisillons, comme dans un tableur ; avant, il était
     * coupé (« 12' » pour 12345 sur 3), et la colonne montrait un chiffre faux. Un texte reste coupé. */
    PROG("Afficher 12345 sur 3 puis « | ».\nAfficher −5 sur 1 puis 12345 sur 6 puis 12345 sur 5 à gauche puis « | ».", "### |\n# 12'345 ##### |");
    PROG("Afficher 12,5 sur 4 puis 12,5 sur 3 puis l'année de 21.09.2026 sur 4 puis l'année de 21.09.2026 sur 3.", "12,5 ### 2026 ###");
    PROG("Le x vaut 1234567 sur 4.\nAfficher x suivi de « | ».\nAfficher « Berthoud » sur 3.", "####|\nBer");
    PROG("Afficher 1 sur 0.", "~Largeur invalide : un nombre entier de 1 à 1000 est attendu.");
    PROG("Afficher 1 sur 2,5.", "~Largeur invalide");
    PROG("Afficher 1 sur 1001.", "~Largeur invalide");
    PROG("Afficher 1 sur « a ».", "~Largeur invalide");
    /* style des nombres (§ 4.1) */
    PROG("Afficher 1234567,25.", "1'234'567,25");
    PROG("Les nombres s'affichent sans séparateur.\nAfficher 1234567,25.", "1234567,25");
    PROG("Les nombres s'affichent à la suisse.\nAfficher 1234567,25.", "1'234'567,25");
    PROG("Les nombres s'affichent à la française.\nAfficher 1234567,25 puis −1000.", "1\u202f234\u202f567,25 −1000");
    PROG("Les nombres s'affichent à la française.\nLe d vaut 01.02.1990.\nAfficher l'année de d puis d.",
         "1990 01.02.1990");   /* une année et une date gardent leur forme */
    PROG("Afficher 1.\nLes nombres s'affichent à la suisse.", "~se déclare avant le premier affichage");
    PROG("Les nombres s'affichent à la suisse.\nLes nombres s'affichent à la française.", "~une seule fois");
    PROG("Pour f :\n    Les nombres s'affichent à la suisse.", "~au premier niveau du programme");
    PROG("Les nombres s'affichent à la belge.", "~Style attendu");
    /* La somme (§ 16.4) : décimal exact, dont, lien inverse, pluriel au premier mot, 0 sur rien ; les refus */
#define PUPITRES "Une partition, conservée, a :\n    une cote (texte), unique.\n" \
         "Un pupitre, conservé, a :\n    une partition (partition),\n    un instrument (texte),\n" \
         "    un nombre de parties (nombre entier),\n    un prix (nombre), facultatif.\n" \
         "Pour placer une partition et un instrument et un nombre et un prix :\n    Le n vaut un nouveau pupitre :\n" \
         "        La partition vaut partition.\n        L'instrument vaut instrument.\n        Le nombre de parties vaut nombre.\n" \
         "        Le prix vaut prix.\n    Conserver le n.\n" \
         "La p vaut une nouvelle partition :\n    La cote vaut « A-1 ».\nConserver la p.\n" \
         "Placer la p et « violon » et 12 et 0,10.\nPlacer la p et « alto » et 6 et 0,20.\n" \
         "Placer la p et « violoncelle » et 5 et 1234,70.\n"
    PROG(PUPITRES "Afficher la somme des nombres de parties des pupitres conservés.", "23");
    PROG(PUPITRES "Afficher la somme des prix des pupitres conservés.", "1'235,00");
    PROG(PUPITRES "Afficher la somme des nombres de parties des pupitres de la p.", "23");
    PROG(PUPITRES "Afficher la somme des nombres de parties des pupitres conservés dont l'instrument ≠ « alto ».", "17");
    PROG(PUPITRES "Afficher la somme des prix des pupitres conservés dont l'instrument = « contrebasse ».", "0");
    PROG(PUPITRES "Si la somme des prix des pupitres conservés > 1000, afficher « cher ».", "cher");
    PROG(PUPITRES "Afficher la somme des instruments des pupitres conservés.", "~« instrument » est un champ texte : seul un nombre s'additionne.");
    /* un calcul lit la base (§ 9.4) : recherche, somme, nombre, boucle ; jamais il n'y écrit */
    PROG(PUPITRES "Le total d'un n vaut la somme des prix des pupitres conservés + n.\nAfficher le total de 1.", "1'236,00");
    PROG(PUPITRES "Le prix total d'une partition vaut la somme des prix des pupitres de partition.\nAfficher le prix total de p.", "1'235,00");
    PROG(PUPITRES "Le compte d'un n :\n    Le r vaut 0.\n    Pour chaque pupitre conservé dont le nombre de parties > n, le r devient r + 1.\n    Rendre r.\n"
                  "Afficher le compte de 5.", "2");
    PROG(PUPITRES "Le premier d'un n vaut la partition conservée dont la cote est « A-1 ».\nAfficher cote du premier de 0.", "A-1");
    PROG(PUPITRES "Le f d'un x :\n    Supprimer x.\n    Rendre 1.", "~Un calcul ne");
    PROG(PUPITRES "La somme des prix vaut 3.\nAfficher la somme des prix.", "3");   /* un nom ordinaire reste un nom */
#undef PUPITRES

#define ADHESIONS "Une catégorie, conservée, a :\n    un nom (texte), unique.\n" \
    "Un membre, conservé, a :\n    un nom (texte),\n    une catégorie (catégorie), facultative.\n" \
    "Une cotisation, conservée, a :\n    un membre (membre),\n    un montant (nombre).\n" \
    "La j vaut une nouvelle catégorie :\n    Le nom vaut « Junior ».\nConserver la j.\n" \
    "L'm1 vaut un nouveau membre :\n    Le nom vaut « Élodie ».\n    La catégorie vaut j.\nConserver l'm1.\n" \
    "L'm2 vaut un nouveau membre :\n    Le nom vaut « Sans ».\nConserver l'm2.\n" \
    "Pour chaque membre conservé :\n    La c vaut une nouvelle cotisation :\n        Le membre vaut membre.\n        Le montant vaut 40,00.\n    Conserver la c.\n"
    /* Un champ lu à travers un lien, dans une condition dont (§ 16.4) : un lien absent rend la condition fausse */
    PROG(ADHESIONS "Pour chaque cotisation conservée dont le nom de la catégorie du membre est « Junior », afficher nom du membre de la cotisation.", "Élodie");
    PROG(ADHESIONS "Afficher le nombre de cotisations conservées dont le nom de la catégorie du membre ≠ « Junior ».", "0");
    PROG(ADHESIONS "Afficher le nombre de cotisations conservées dont la catégorie du membre est absente.", "1");
    PROG(ADHESIONS "Afficher la somme des montants des cotisations conservées dont le nom du membre = « Élodie ».", "40,00");
    PROG(ADHESIONS "Afficher le nombre de cotisations conservées dont la couleur du membre est « x ».", "~« couleur » n'est pas un champ du membre.");
    PROG(ADHESIONS "Afficher le nombre de cotisations conservées dont le nom du montant est « x ».", "~« montant » n'est pas un lien vers une entité");
    PROG(ADHESIONS "Afficher le nombre de cotisations conservées dont la nom de la catégorie du membre = « x ».", "~« nom » est un champ masculin.");
#undef ADHESIONS

#define COMPTA "Une écriture, conservée, a :\n    une pièce (texte), unique,\n    une comptabilisation (date), facultative.\n" \
    "Une ligne, conservée, a :\n    une écriture (écriture),\n    un débit (nombre),\n    un crédit (nombre).\n" \
    "Chaque écriture conservée dont la comptabilisation est présente vérifie :\n" \
    "    la somme des débits des lignes de l'écriture = la somme des crédits des lignes de l'écriture,\n" \
    "    sinon « L'écriture » puis la pièce de l'écriture puis « n'est pas équilibrée. ».\n" \
    "Pour noter une pièce et un débit et un crédit et une date :\n" \
    "    L'e vaut une nouvelle écriture :\n        La pièce vaut pièce.\n    Conserver l'e.\n" \
    "    La l vaut une nouvelle ligne :\n        L'écriture vaut e.\n        Le débit vaut débit.\n        Le crédit vaut 0.\n    Conserver la l.\n" \
    "    La m vaut une nouvelle ligne :\n        L'écriture vaut e.\n        Le débit vaut 0.\n        Le crédit vaut crédit.\n    Conserver la m.\n" \
    "    La comptabilisation de l'e devient date.\n"
    /* Contrainte d'entité (§ 16.14) : vérifiée à la fin de la transaction, sur les objets que le filtre retient */
    PROG(COMPTA "Noter « P-1 » et 300 et 300 et 01.01.2026.\nAfficher « ok ».", "ok");
    PROG(COMPTA "Noter « P-1 » et 300 et 30 et 01.01.2026.\nAfficher « ok ».", "~L'écriture P-1 n'est pas équilibrée.");
    PROG(COMPTA "L'e vaut une nouvelle écriture :\n    La pièce vaut « B-1 ».\nConserver l'e.\n"
                "La l vaut une nouvelle ligne :\n    L'écriture vaut e.\n    Le débit vaut 5.\n    Le crédit vaut 0.\nConserver la l.\n"
                "Afficher « brouillon ».", "brouillon");   /* sans comptabilisation, le filtre l'écarte */
    /* un Essayer ne contourne pas la règle : elle attend la fin de la transaction, pas celle de l'essai */
    PROG(COMPTA "Essayer :\n    Noter « P-1 » et 300 et 30 et 01.01.2026.\nEn cas d'échec, afficher « rattrapé ».\nAfficher « suite ».",
         "~n'est pas équilibrée.");
    /* deux règles ; la seconde, sans filtre */
    PROG(COMPTA "Chaque ligne conservée vérifie :\n    le débit de la ligne = 0 ou le crédit de la ligne = 0,\n    sinon « Une ligne est au débit ou au crédit. ».\n"
                "L'e vaut une nouvelle écriture :\n    La pièce vaut « B-1 ».\nConserver l'e.\n"
                "La l vaut une nouvelle ligne :\n    L'écriture vaut e.\n    Le débit vaut 5.\n    Le crédit vaut 5.\nConserver la l.",
         "~Une ligne est au débit ou au crédit.");
    /* une règle est un calcul : elle ne voit pas les variables du programme, n'écrit rien */
    PROG("Le seuil vaut 3.\nUne écriture, conservée, a :\n    une pièce (texte).\n"
         "Chaque écriture conservée vérifie :\n    seuil > 0,\n    sinon « non ».", "~n'est pas visible dans un calcul");
    PROG("Une écriture, conservée, a :\n    une pièce (texte).\nChaque écriture conservée vérifie :\n    vrai.",
         "~« , sinon « message ». » attendu après la condition d'une règle.");
    PROG("Un point a : un x.\nChaque point conservé vérifie :\n    vrai,\n    sinon « non ».", "~une entité conservée");
    PROG("Si vrai :\n    Chaque écriture conservée vérifie :\n        vrai,\n        sinon « non ».", "~premier niveau");
#undef COMPTA

    /* Refuser (§ 18.1) : le message, écrit comme Afficher l'écrirait ; Essayer le rattrape ; tout est annulé */
    PROG("Refuser « Non. ».", "~Non.");
    PROG("Le d vaut 1234,5.\nRefuser « Débits : » puis d puis « , crédits : » puis 0.", "~Débits : 1'234,5 , crédits : 0");
    PROG("Essayer :\n    Refuser « Écriture déséquilibrée. ».\nEn cas d'échec :\n    Afficher « Refusé : » puis le motif de l'échec.",
         "Refusé : Écriture déséquilibrée.");
    PROG("Le x vaut 1.\nEssayer :\n    Le x devient 2.\n    Refuser « Non. ».\nEn cas d'échec, afficher x.", "1");
    PROG("Le carré d'un nombre :\n    Si nombre < 0, refuser « Négatif. ».\n    Rendre nombre × nombre.\nAfficher le carré de −2.",
         "~Négatif.");
    PROG("Une chose absente a : un nom, facultatif.\nRefuser 1.", "~1");
    PROG("Pour refuser :\n    Afficher 1.", "~commence une construction du langage");
    PROG("Refuser.", "~Expression incomplète");

    /* Apparence des écrans (§ 22.5) : sans écran, en console, rien ne se voit ; les règles de la phrase */
    PROG("Les écrans ont la couleur verte.\nAfficher 1.", "1");
    PROG("Les écrans ont la couleur vert.", "~Accord : « verte »");
    PROG("Les écrans ont la couleur rouge.", "~Couleur attendue : bleue, verte, turquoise, violette, grise, ou une couleur libre");
    /* 2.13 : couleur libre, fond, police, logo SVG ; les contrastes vérifiés dès l'analyse */
    PROG("Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police "
         "« vendor/atkinson/AtkinsonHyperlegibleNext-Regular.ttf » et le logo « vendor/lucide/check.svg ».\nAfficher 1.", "1");
    PROG("Les écrans ont la couleur « #E93A69 ».", "~La couleur « #E93A69 » sur le fond « #F5EFE6 » : contraste de 3,4:1, il faut au moins 4,5:1");
    PROG("Les écrans ont la couleur « #46433B » et le fond « #606060 ».", "~Le texte secondaire sur le fond « #606060 »");
    PROG("Les écrans ont la couleur « 46433B ».", "~Couleur « 46433B » mal écrite");
    PROG("Les écrans ont le fond « #E8E2D6 » et la couleur verte.", "~Les réglages s'écrivent dans cet ordre");
    PROG("Les écrans ont la couleur verte, le fond « #E8E2D6 ».", "~Le dernier réglage se relie par « et »");
    PROG("Les écrans ont la police « README.md ».", "~n'est pas une police (TrueType ou OpenType");
    PROG("Les écrans ont le logo « exemples/pixel.png » et la signature « README.md ».", "~n'est pas une image (PNG, JPEG, GIF, WebP ou SVG)");
    PROG("Les écrans ont la signature « exemples/pixel.png » et le logo « exemples/pixel.png ».", "~Les réglages s'écrivent dans cet ordre");
    PROG("Les écrans ont le logo « README.md ».", "~n'est pas une image (PNG, JPEG, GIF, WebP ou SVG)");
    PROG("Les écrans ont le logo « n'existe-pas.png ».", "~introuvable ou illisible");
    PROG("Les écrans ont le logo « exemples/pixel.png » et la couleur verte.", "~Les réglages s'écrivent dans cet ordre : la couleur, le fond, la police, le logo");
    PROG("Les écrans ont la couleur verte.\nLes écrans ont la couleur grise.", "~une seule fois");
    PROG("Pour f :\n    Les écrans ont la couleur grise.", "~au premier niveau du programme");
    PROG("L'écran d'accueil montre :\n    un bouton « B ».\nOuvrir l'écran d'accueil.\nLes écrans ont la couleur grise.",
         "~avant le premier « Ouvrir »");
    PROG("Afficher 1 à droite.", "~« à gauche » et « à droite » suivent une largeur");

    /* --- Effacer l'écran (§ 4.3) : hors d'un terminal, la phrase n'écrit rien --- */
    PROG("Afficher « a ».\nEffacer l'écran.\nAfficher « b ».", "a\nb");
    PROG("Le double d'un x :\n    Effacer l'écran.\n    Rendre x.", "~Un calcul n'affiche rien");
    PROG("Effacer.", "~Écris « Effacer l'écran. ».");
    PROG("Effacer l'écran et le reste.", "~« et » inattendu, attendu : un point final.");

    /* --- Essayer, En cas d'échec (§ 18) --- */
#define ESS(corps, echec) "Essayer :\n" corps "En cas d'échec :\n" echec
    PROG(ESS("    Afficher 1 ÷ 0.\n", "    Afficher « échec : » puis le motif de l'échec.\n") "Afficher « suite ».",
         "échec : Division par zéro.\nsuite");
    PROG("Le n vaut 0.\n" ESS("    Le n devient 1.\n    Afficher 1 ÷ 0.\n", "    Afficher n.\n") "Afficher n.", "0\n0");
    PROG("Le n vaut 0.\n" ESS("    Le n devient 1.\n", "    Afficher « jamais ».\n") "Afficher n.", "1");
    PROG("Essayer :\n    Afficher 1.\nEn cas d'échec, afficher 2.\nAfficher 3.", "1\n3");
    /* un objet d'avant l'essai retrouve ses champs ; les cases locales d'une action aussi */
    PROG("Un point a : un x.\nLe p vaut un nouveau point :\n    Le x vaut 1.\n"
         ESS("    Le x du p devient 9.\n    Afficher 1 ÷ 0.\n", "    Afficher x du p.\n"), "1");
    PROG("Pour tester un nombre :\n    Le l vaut 1.\n    Essayer :\n        Le l devient 2.\n        Afficher 1 ÷ nombre.\n"
         "    En cas d'échec :\n        Afficher « l : » puis l.\n    Afficher « après : » puis l.\nTester 0.\nTester 4.",
         "l : 1\naprès : 1\n0,25\naprès : 2");
    /* l'erreur remonte des appels imbriqués ; leurs cadres disparaissent */
    PROG("Pour plonger un nombre :\n    Si nombre = 0, afficher 1 ÷ nombre.\n    Sinon, plonger nombre − 1.\n"
         ESS("    Plonger 50.\n", "    Afficher le motif de l'échec.\n") "Afficher « suite ».",
         "Division par zéro.\nsuite");
    /* imbrication : l'essai interne rattrape ; l'échec externe annule aussi ce que l'interne a gardé */
    PROG("Le n vaut 0.\nLe m vaut 0.\nEssayer :\n    Essayer :\n        Le n devient 1.\n        Afficher 1 ÷ 0.\n"
         "    En cas d'échec :\n        Le m devient 5.\n    Afficher n puis m.\n    Afficher 1 ÷ 0.\n"
         "En cas d'échec :\n    Afficher n puis m.\n", "0 5\n0 0");
    /* une erreur dans le bloc d'échec n'est pas rattrapée par son propre essai */
    PROG(ESS("    Afficher 1 ÷ 0.\n", "    Afficher 2 ÷ 0.\n"), "ERREUR 4:16 Division par zéro.");
    PROG("Essayer :\n    Essayer :\n        Afficher 1 ÷ 0.\n    En cas d'échec :\n        Afficher 2 ÷ 0.\n"
         "En cas d'échec :\n    Afficher « externe : » puis le motif de l'échec.\n", "externe : Division par zéro.");
    /* Rendre, Sortir de la boucle et Passer au tour suivant quittent l'essai proprement */
    PROG("La valeur sûre d'un nombre :\n    Essayer :\n        Si nombre > 100, rendre 1.\n        Rendre 10 ÷ nombre.\n"
         "    En cas d'échec :\n        Rendre −1.\n    Rendre 0.\n"
         "Afficher la valeur sûre de 4 puis la valeur sûre de 0 puis la valeur sûre de 200.", "2,5 −1 1");
    PROG("Pour chaque i de 1 à 5 :\n    Essayer :\n        Si i = 4, sortir de la boucle.\n        Si i = 2, passer au tour suivant.\n"
         "        Afficher i.\n    En cas d'échec :\n        Afficher « non ».\n"
         ESS("    Afficher 1 ÷ 0.\n", "    Afficher « rattrapé ».\n"), "1\n3\nrattrapé");
    /* le ramasse-miettes garde ce que la photographie des cases locales désigne */
    PROG("Un point a : un x.\nPour tester :\n    Le o vaut un nouveau point :\n        Le x vaut 5.\n"
         "    Essayer :\n        Le o devient 0.\n        Répéter 30000 fois :\n            Le q vaut un nouveau point.\n"
         "        Afficher 1 ÷ 0.\n    En cas d'échec :\n        Afficher x du o.\nTester.", "5");
    /* analyse */
    PROG("Afficher le motif de l'échec.", "~« le motif de l'échec » ne s'emploie que dans un bloc « En cas d'échec ».");
    PROG("Essayer :\n    Afficher 1.\nAfficher 2.", "~« Essayer » attend son « En cas d'échec », aligné sur lui");
    PROG("Essayer :\n    Afficher 1.", "~« Essayer » attend son « En cas d'échec »");
    PROG("Essayer :\n    Afficher 1.\n    En cas d'échec :\n        Afficher 2.", "~« En cas d'échec » sans « Essayer » correspondant");
    PROG("En cas d'échec, afficher 1.", "~« En cas d'échec » sans « Essayer » correspondant");
    PROG("Essayer, afficher 1.", "~« Essayer » ouvre un bloc");
    PROG("Pour essayer :\n    Afficher 1.", "~« essayer » commence une construction du langage");
    PROG("Essayer :\n    Afficher 1.\nEn cas d'échec :\n    Afficher 2.\nAfficher le motif de l'échec.",
         "~ne s'emploie que dans un bloc « En cas d'échec »");
    /* hors d'un bloc d'échec, les mots gardent leur sens ordinaire */
    PROG("Un rapport a : un motif.\nL'échec vaut un nouveau rapport :\n    Le motif vaut « panne ».\n"
         "Afficher le motif de l'échec.", "panne");
    PROG("Le double d'un x :\n    Essayer :\n        Rendre x × 2.\n    En cas d'échec :\n        Rendre 0.\n    Rendre 0.\n"
         "Afficher le double de 4.", "8");
    SAISIE_INTER("Essayer :\n    Afficher 1 ÷ 0.\nEn cas d'échec, afficher le motif de l'échec.", "Division par zéro.");
    /* entités : l'essai ne garde rien de ce qu'il a conservé ; le programme continue */
    {
        remove("_essai_ess.grymd");
        const char *src = "Un contact, conservé, a : un nom (texte), unique.\n"
                          "Pour ajouter un nom :\n    Le c vaut un nouveau contact :\n        Le nom vaut nom.\n    Conserver c.\n"
                          "Essayer :\n    Ajouter « Ana ».\n    Ajouter « Bob ».\n    Ajouter « Ana ».\n"
                          "En cas d'échec :\n    Afficher le motif de l'échec.\n"
                          "Ajouter « Zoé ».\nAfficher le nombre de contacts conservés.\n";
        const char *att = "« nom » est unique : un autre contact conservé a déjà « Ana ».\n1";
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        machine_base(m, "_essai_ess.grymd");
        char *r = executer_source(p, m, src, 0);
        if (strcmp(r, att) != 0) signaler(__LINE__, src, att, r);
        free(r);
        machine_detruire(m);
        portee_detruire(p);
        total++;
        p = portee_creer();
        m = machine_creer();
        machine_base(m, "_essai_ess.grymd");
        r = executer_source(p, m, "Un contact, conservé, a : un nom (texte), unique.\n"
                                  "Pour chaque contact conservé, afficher nom du contact.", 0);
        if (strcmp(r, "Zoé") != 0) signaler(__LINE__, "base relue", "Zoé", r);
        free(r);
        machine_detruire(m);
        portee_detruire(p);
        remove("_essai_ess.grymd");
    }
    /* fichiers : un enregistrement prévu dans un essai raté n'a pas lieu */
    {
        creer_fichier("_essai_src.txt", "abc", 3);
        remove("_essai_rate.txt");
        remove("_essai_garde.txt");
        PROG("Le f vaut le fichier « _essai_src.txt ».\n"
             ESS("    Enregistrer f dans « _essai_rate.txt ».\n    Afficher 1 ÷ 0.\n", "    Afficher « raté ».\n")
             "Enregistrer f dans « _essai_garde.txt ».", "raté");
        total++;
        if (fichier_existe("_essai_rate.txt") || !fichier_existe("_essai_garde.txt"))
            signaler(__LINE__, "écritures d'un essai raté", "rate absent, garde présent", "autre");
        remove("_essai_src.txt");
        remove("_essai_rate.txt");
        remove("_essai_garde.txt");
    }
    /* une question dans un essai : l'échec n'annule que depuis elle */
    SAISIE("Le n vaut 0.\n" ESS("    Le n devient 1.\n    Le x vaut la réponse à « ? ».\n    Le n devient 2.\n"
           "    Afficher 1 ÷ 0.\n", "    Afficher n.\n"), "? 1", "oui");
    SAISIE("Pour tester :\n    Le l vaut 1.\n    Essayer :\n        Le l devient 2.\n        Le x vaut la réponse à « ? ».\n"
           "        Le l devient 3.\n        Afficher 1 ÷ 0.\n    En cas d'échec :\n        Afficher l.\nTester.", "? 2", "oui");
    {   /* la fin de l'entrée n'est jamais rattrapée : sinon un menu tournerait sans fin */
        static const char *const L[] = { "" };
        verifier_saisie(__LINE__, ESS("    Le x vaut la réponse à « ? ».\n", "    Afficher « rattrapé ».\n"), L, 0,
                        "~Plus rien à lire");
    }
    {   /* base : ce qui précède la question reste conservé malgré l'échec */
        remove("_essai_essq.grymd");
        static const char *const L[] = { "ok" };
        const char *src = "Un contact, conservé, a : un nom (texte).\n"
                          "Pour ajouter un nom :\n    Le c vaut un nouveau contact :\n        Le nom vaut nom.\n    Conserver c.\n"
                          "Essayer :\n    Ajouter « Ana ».\n    Le x vaut la réponse à « ? ».\n    Ajouter « Bob ».\n"
                          "    Afficher 1 ÷ 0.\nEn cas d'échec :\n    Afficher le nombre de contacts conservés.\n";
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        Script sc = { L, 1, 0 };
        machine_lecteur(m, reponses, &sc);
        machine_base(m, "_essai_essq.grymd");
        char *r = executer_source(p, m, src, 0);
        if (strcmp(r, "? 1") != 0) signaler(__LINE__, src, "? 1", r);
        free(r);
        machine_detruire(m);
        portee_detruire(p);
        remove("_essai_essq.grymd");
    }

    /* --- Formulaire : « un nouveau … saisi » (§ 19) --- */
#define FC "Un compositeur, conservé, a : un nom (texte), unique.\n" \
           "Le b vaut un nouveau compositeur :\n    Le nom vaut « Bach ».\nConserver b.\n"
#define FP "Une partition, conservée, a : un titre (texte), une cote (texte), unique, un compositeur (compositeur), " \
           "un arrangeur (compositeur), facultatif, une édition (date), facultative, un prix (nombre), 20 au départ, " \
           "une création (année), un actif (vrai ou faux).\n"
#define FA "Afficher titre de p puis cote de p puis nom du compositeur de p puis arrangeur de p puis édition de p " \
           "puis prix de p puis création de p puis actif de p."
    SAISIE(FC FP "Le p vaut une nouvelle partition saisie.\nConserver p.\n" FA,
           "Titre ? Cote ? Compositeur ? Arrangeur ? Édition ? Prix [20] ? Création ? Actif ? "
           "Toccata A-1 Bach absent absent 20 1705 vrai",
           "Toccata", "A-1", "Bach", "", "", "", "1705", "oui");
    /* relances : vide obligatoire, lien introuvable, type, puis valeurs */
    SAISIE(FC FP "Le p vaut une nouvelle partition saisie.\n" FA,
           "Titre ? Une réponse est attendue. Tape « . » seul pour annuler.\nTitre ? Cote ? Compositeur ? Aucun compositeur conservé n'a « Brahms » pour nom.\n"
           "Compositeur ? Arrangeur ? Édition ? « 1.2.3 » n'est pas une date : écris jour.mois.année (21.09.2026).\n"
           "Édition ? Prix [20] ? Création ? Actif ? T C Bach un compositeur 01.02.1900 12,5 1720 faux",
           "", "T", "C", "Brahms", "Bach", "Bach", "1.2.3", "01.02.1900", "12,5", "1720", "non");
    /* unique : refusé dès la réponse, même pour un objet de la corbeille */
    SAISIE(FC FP "Le a vaut une nouvelle partition saisie.\nConserver a.\nSupprimer a.\n"
           "Le p vaut une nouvelle partition saisie.\nAfficher cote de p.",
           "~Cote ? « A-1 » est déjà pris. Tape « . » seul pour annuler.\nCote ? Compositeur ",
           "x", "A-1", "Bach", "", "", "", "1", "oui", "y", "A-1", "B-2", "Bach", "", "", "", "1", "oui");
    /* les champs du bloc ne sont pas demandés */
    SAISIE(FC FP "Le p vaut une nouvelle partition saisie :\n    Le titre vaut « Messe ».\n    Le compositeur vaut b.\n"
           "Afficher titre de p puis nom du compositeur de p.",
           "Cote ? Arrangeur ? Édition ? Prix [20] ? Création ? Actif ? Messe Bach", "M", "", "", "", "1", "non");
    /* un lien sans champ texte unique ne se demande pas */
    SAISIE("Une ville, conservée, a : un nom (texte).\nUn club, conservé, a : un nom (texte), une ville (ville).\n"
           "Le c vaut un nouveau club saisi.", "~« ville » n'a aucun champ texte unique", "Club");
    SAISIE("Une ville, conservée, a : un nom (texte).\nUn club, conservé, a : un nom (texte), une ville (ville), facultative.\n"
           "Le c vaut un nouveau club saisi.\nAfficher nom du c puis ville du c.", "Nom ? Club absent", "Club");
    /* fichier : un chemin ; une image refuse ce qui n'en est pas une */
    {
        creer_fichier("_essai_form.txt", "abc", 3);
        SAISIE("Un document, conservé, a : un contenu (fichier), une vignette (image), facultative.\n"
               "Le d vaut un nouveau document saisi.\nAfficher taille du contenu du d.",
               "Contenu ? Fichier « _absent.txt » introuvable ou illisible. Tape « . » seul pour annuler.\nContenu ? Vignette ? "
               "« _essai_form.txt » n'est pas une image (PNG, JPEG, GIF ou WebP).\nVignette ? 3",
               "_absent.txt", "_essai_form.txt", "_essai_form.txt", "");
        remove("_essai_form.txt");
    }
    /* héritage : les champs hérités d'abord ; le formulaire s'arrête avec l'entrée */
    SAISIE("Une personne, conservée, a : un nom (texte).\nUn membre, conservé, est une personne.\nUn membre a : une licence (texte).\n"
           "Le m vaut un nouveau membre saisi.\nAfficher nom du m puis licence du m.", "Nom ? Licence ? Ana L-1", "Ana", "L-1");
    SAISIE(FC FP "Le p vaut une nouvelle partition saisie.", "~Plus rien à lire : la réponse à « Cote ? » manque.", "T");
    /* dans un essai : un échec à la conservation reprend le menu */
    SAISIE(FC ESS("    Le c vaut un nouveau compositeur saisi.\n    Conserver c.\n    Afficher 1 ÷ 0.\n",
                  "    Afficher le motif de l'échec.\n") "Afficher le nombre de compositeurs conservés.",
           "Nom ? Division par zéro.\n1", "Liszt");
    /* analyse */
    PROG("Un point a : un x.\nLe p vaut un nouveau point saisi.", "~« point » n'est pas une entité");
    PROG(FC FP "Le p vaut une nouvelle partition saisi.", "~Accord : « saisie ».");
    PROG(FC "Le double d'un x :\n    Le c vaut un nouveau compositeur saisi.\n    Rendre x.", "~Un calcul ne pose pas de question");
    SAISIE_INTER(FC "Le c vaut un nouveau compositeur saisi.", "~pas dans la boucle interactive");

    /* retours de la Partothèque (exemples/partotheque.grym) */
    SAISIE(FC FP "Le p vaut une nouvelle partition saisie :\n    Le titre vaut « T ».\n    La cote vaut « C ».\n"
           "Une pièce, conservée, a : une cote (texte), unique, une partition (partition).\n"
           "Conserver p.\nLe q vaut une nouvelle pièce saisie.",
           "~Partition ? Aucune partition conservée n'a « Z » pour cote. Tape « . » seul pour annuler.\nPartition ? ",
           "Bach", "", "", "", "1", "oui", "K", "Z", "C");
    PROG("Un genre, conservé, a : un nom (texte), unique.\nPour f :\n    Le nom vaut « x ».\n"
         "    Afficher le nombre de genres conservés dont le nom est nom.\nF.",
         "~« nom » est aussi un champ du genre : dans une condition « dont », il désigne le champ de l'objet examiné");
    {   /* l'application d'exemple, d'un bout à l'autre */
        FILE *f = fopen("exemples/partotheque.grym", "rb");
        char *src = NULL;
        if (f) {
            fseek(f, 0, SEEK_END);
            long n = ftell(f);
            fseek(f, 0, SEEK_SET);
            src = grym_allouer((size_t)n + 1);
            src[fread(src, 1, (size_t)n, f)] = '\0';
            fclose(f);
        }
        static const char *const L[] = { "1", "Johann Sebastian Bach", "", "2", "BWV 1079", "L'Offrande musicale",
                                         "Johann Sebastian Bach", "1747", "canon", "baroque", "", "3", "P-1", "BWV 1079",
                                         "Bärenreiter", "", "violon", "2", "", "7", "P-9", "4", "6", "P-1", "0" };
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        Script sc = { L, sizeof L / sizeof *L, 0 };
        machine_lecteur(m, reponses, &sc);
        char *r = src ? executer_source(p, m, src, 0) : grym_dupliquer("exemples/partotheque.grym introuvable");
        if (!strstr(r, "BWV 1079     L'Offrande musicale            Johann Sebastian Bach (1747)\n· baroque\n· canon")
            || !strstr(r, "Rien n'a changé : Aucune partition conservée ne répond à cette condition.")
            || !strstr(r, "- violon × 2") || !strstr(r, "Au revoir."))
            signaler(__LINE__, "exemples/partotheque.grym", "séance complète", r);
        free(r);
        free(src);
        machine_detruire(m);
        portee_detruire(p);
    }

    /* « . » seul annule une question ou un formulaire ; un essai le rattrape (§ 17) */
    SAISIE("Le x vaut la réponse à « ? ».\nAfficher x.", "~Saisie annulée.", " . ");
    SAISIE(ESS("    Le x vaut la réponse en nombre à « ? ».\n    Afficher x.\n", "    Afficher le motif de l'échec.\n")
           "Afficher « suite ».", "? « a » n'est pas un nombre. Tape « . » seul pour annuler.\n? Saisie annulée.\nsuite",
           "a", ".");
    SAISIE(FC ESS("    Le c vaut un nouveau compositeur saisi.\n    Conserver c.\n", "    Afficher le motif de l'échec.\n")
           "Le d vaut un nouveau compositeur saisi.\nConserver d.\nAfficher le nombre de compositeurs conservés.",
           "Nom ? Saisie annulée.\nNom ? 2", ".", "Liszt");
    SAISIE("Le x vaut la réponse à « ? ».\nAfficher x.", "? ..", "..");
    /* après une annulation rattrapée, la base est de nouveau sous transaction : l'échec suivant l'annule */
    SAISIE(FC "Le l vaut un nouveau compositeur :\n    Le nom vaut « Liszt ».\nLe r vaut un nouveau compositeur :\n"
           "    Le nom vaut « Reger ».\n"
           ESS("    Le x vaut la réponse à « ? ».\n",
               "    Conserver l.\n    Essayer :\n        Conserver r.\n        Afficher 1 ÷ 0.\n    En cas d'échec, afficher « non ».\n")
           "Afficher le nombre de compositeurs conservés.", "? non\n2", ".");

    /* --- Assembler des textes : « suivi de », élision de « de » et « que » (§ 4.4) --- */
    PROG("L'an vaut 1747.\nAfficher « ( » suivi de an suivi de « ) ».", "(1747)");
    PROG("Le v vaut vrai.\nAfficher « a » suivi de 1,50 suivi de 21.09.2026 suivi de v.", "a1,5021.09.2026vrai");
    PROG("Le nom vaut « Anton ».\nAfficher 3 puis « œuvres » puis de nom.", "3 œuvres d'Anton");
    PROG("Afficher de « Bach » puis de « Élodie » puis de « œil » puis de « Yves » puis de « Hélène » puis de « 1 ».",
         "de Bach d'Élodie d'œil d'Yves de Hélène de 1");
    PROG("Afficher « plus » puis que « Ana » puis que « Bob ».", "plus qu'Ana que Bob");
    PROG("Le nom vaut « Ana ».\nLe t vaut « ami » suivi de de nom suivi du nom.\nAfficher t.\nAfficher t = « amid'AnaAna ».",
         "amid'AnaAna\nvrai");
    PROG("Afficher « x » suivi de « y » sur 3 suivi de « z ».", "xy  z");
    PROG("Les nombres s'affichent sans séparateur.\nAfficher « n° » suivi de 1234.", "n°1234");
    PROG("Un point a : un b, facultatif.\nLe x vaut un nouveau point.\nAfficher « ( » suivi de b du x.",
         "~Le champ « b » est absent : vérifie-le d'abord avec « est présent ».");
    PROG("Le carré d'un n vaut n × n.\nAfficher « = » suivi du carré de 3.", "=9");
    PROG("Si « a » suivi de « b », afficher 1.", "~Condition attendue après « Si »");
    PROG("Afficher « a » suivi « b ».", "~« suivi » attend « de »");
    PROG("Le suivi vaut 1.", "~« suivi » est un mot réservé");

    /* --- Modifier par formulaire : « Saisir à nouveau » (§ 19) --- */
#define FM "Un compositeur, conservé, a : un nom (texte), unique.\n" \
           "Une partition, conservée, a : une cote (texte), unique, un titre (texte), un compositeur (compositeur), " \
           "un arrangeur (compositeur), facultatif, une édition (date), facultative.\n" \
           "Pour préparer :\n    Le b vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n    Conserver b.\n" \
           "    Le w vaut un nouveau compositeur :\n        Le nom vaut « Webern ».\n    Conserver w.\n" \
           "    La p vaut une nouvelle partition :\n        La cote vaut « P-1 ».\n        Le titre vaut « Offrande ».\n" \
           "        Le compositeur vaut b.\n        L'arrangeur vaut w.\n    Conserver p.\n" \
           "    La q vaut une nouvelle partition :\n        La cote vaut « P-2 ».\n        Le titre vaut « Fugue ».\n" \
           "        Le compositeur vaut b.\n    Conserver q.\nPréparer.\n" \
           "La p vaut la partition conservée dont la cote est « P-1 ».\n"
#define FMA "Afficher cote de p puis titre de p puis nom du compositeur de p puis arrangeur de p puis édition de p."
    /* ligne vide : la valeur reste ; « - » vide un champ facultatif ; sa propre valeur unique n'est pas un doublon */
    SAISIE(FM "Saisir à nouveau p.\n" FMA,
           "Cote [P-1] ? Titre [Offrande] ? Compositeur [Bach] ? Arrangeur [Webern] (- pour vider) ? Édition ? "
           "P-1 Offrande musicale Webern absent 01.02.1900",
           "P-1", "Offrande musicale", "Webern", "-", "01.02.1900");
    SAISIE(FM "Saisir à nouveau p.\n" FMA,
           "Cote [P-1] ? Titre [Offrande] ? Compositeur [Bach] ? Arrangeur [Webern] (- pour vider) ? Édition ? "
           "P-1 Offrande Bach un compositeur absent", "", "", "", "", "");
    SAISIE(FM "Saisir à nouveau p.", "~Cote [P-1] ? « P-2 » est déjà pris. Tape « . » seul pour annuler.\nCote [P-1] ? ",
           "P-2", "P-3", "", "", "", "");
    /* tout ou rien : une annulation au milieu ne change aucun champ */
    SAISIE(FM ESS("    Saisir à nouveau p.\n", "    Afficher le motif de l'échec.\n") FMA,
           "Cote [P-1] ? Titre [Offrande] ? Compositeur [Bach] ? Saisie annulée.\nP-1 Offrande Bach un compositeur absent",
           "P-9", "Nouveau", ".");
    {   /* la base suit, et relue par une autre exécution */
        remove("_essai_resaisir.grymd");
        static const char *const L[] = { "", "Toccata", "", "", "" };
        const char *src = FM "Saisir à nouveau p.";
        total++;
        Portee *p = portee_creer();
        Machine *m = machine_creer();
        Script sc = { L, 5, 0 };
        machine_lecteur(m, reponses, &sc);
        machine_base(m, "_essai_resaisir.grymd");
        char *r = executer_source(p, m, src, 0);
        free(r);
        machine_detruire(m);
        portee_detruire(p);
        p = portee_creer();
        m = machine_creer();
        machine_base(m, "_essai_resaisir.grymd");
        r = executer_source(p, m, "Un compositeur, conservé, a : un nom (texte), unique.\n"
            "Une partition, conservée, a : une cote (texte), unique, un titre (texte), un compositeur (compositeur), "
            "un arrangeur (compositeur), facultatif, une édition (date), facultative.\n"
            "Pour chaque partition conservée, par cote, afficher titre de la partition.", 0);
        if (strcmp(r, "Toccata\nFugue") != 0) signaler(__LINE__, "base relue après Saisir à nouveau", "Toccata\nFugue", r);
        free(r);
        machine_detruire(m);
        portee_detruire(p);
        remove("_essai_resaisir.grymd");
    }
    SAISIE(FM "Supprimer p.\nSaisir à nouveau p.", "~est dans la corbeille : rétablis-le d'abord.", "");
    /* un objet pas encore conservé : les champs sans valeur se demandent comme à la création */
    SAISIE(FM "La n vaut une nouvelle partition :\n    La cote vaut « N ».\nSaisir à nouveau n.\nAfficher titre de n.",
           "Cote [N] ? Titre ? Compositeur ? Arrangeur ? Édition ? T", "", "T", "Bach", "", "");
    PROG("Un point a : un x.\nLe p vaut un nouveau point.\nPour f :\n    Saisir à nouveau p.\nF.", "~Seul un objet d'une entité se saisit.");
    PROG(FC "Le carré d'un n :\n    Saisir à nouveau b.\n    Rendre n.", "~Un calcul ne pose pas de question");
    PROG("Pour saisir un x :\n    Afficher 1.", "~« saisir » commence une construction du langage");

    /* --- Un index par colonne de lien (§ 16.10, § 16.14) : base neuve, et base d'avant les index --- */
    {
        const char *B = "_essai_index.grymd";
        const char *prog = "Une écriture, conservée, a : une pièce (texte).\nUne ligne, conservée, a : une écriture (écriture).\n"
                           "Afficher le nombre de lignes conservées.";
        remove(B);
        char *r = lancer_sur(B, prog);
        total++;
        if (strcmp(r, "0") != 0 || index_existe(B, "l ligne.écriture") != 1) signaler(__LINE__, "index, base neuve", "0, index", r);
        free(r);
        sql_direct(B, "DROP INDEX \"l ligne.écriture\";");   /* une base créée avant les index */
        r = lancer_sur(B, prog);
        total++;
        if (strcmp(r, "0") != 0 || index_existe(B, "l ligne.écriture") != 1) signaler(__LINE__, "index, base ancienne", "0, index", r);
        free(r);
        remove(B);
    }

    /* --- Format des bases (charte, art. 13) --- */
    {
        const char *B = "_essai_format.grymd";
        const char *prog = "Un client, conservé, a : un nom (texte).\nPour f :\n    Le c vaut un nouveau client :\n"
                           "        Le nom vaut « Ana ».\n    Conserver c.\nF.\nAfficher le nombre de clients conservés.";
        char *r;
        /* une base neuve reçoit le format courant */
        remove(B);
        r = lancer_sur(B, prog);
        total++;
        if (strcmp(r, "1") != 0 || format_base(B) != 2) signaler(__LINE__, "base neuve", "1, format 2", r);
        free(r);
        /* une base d'avant le numéro (et d'avant la corbeille) s'ouvre, reçoit ses colonnes et le format */
        remove(B);
        sql_direct(B, "CREATE TABLE grym_objet (id INTEGER PRIMARY KEY AUTOINCREMENT, classe TEXT NOT NULL);"
                      "CREATE TABLE grym_schema (entite TEXT PRIMARY KEY, definition TEXT NOT NULL);");
        r = lancer_sur(B, prog);
        total++;
        if (strcmp(r, "1") != 0 || format_base(B) != 2) signaler(__LINE__, "base ancienne", "1, format 2", r);
        free(r);
        /* une base plus récente se refuse, sans être touchée */
        remove(B);
        sql_direct(B, "PRAGMA user_version = 3;");
        r = lancer_sur(B, prog);
        total++;
        if (!strstr(r, "a le format 3, plus récent que celui de ce grym (2)") || !strstr(r, "Elle n'a pas été modifiée."))
            signaler(__LINE__, "base plus récente", "refus", r);
        free(r);
        {
            sqlite3 *db = NULL;
            sqlite3_stmt *st = NULL;
            int tables = -1;
            if (sqlite3_open_v2(B, &db, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK
                && sqlite3_prepare_v2(db, "SELECT count(*) FROM sqlite_master;", -1, &st, NULL) == SQLITE_OK
                && sqlite3_step(st) == SQLITE_ROW)
                tables = sqlite3_column_int(st, 0);
            sqlite3_finalize(st);
            sqlite3_close(db);
            total++;
            if (tables != 0 || format_base(B) != 3) signaler(__LINE__, "base plus récente intacte", "0 table, format 3", "modifiée");
        }
        remove(B);
    }


    /* --- Fichiers en base, format 2 (docs/vm.md, § 8) : octets dans grym_fichier, lus au premier besoin --- */
    {
        const char *B = "_essai_fichiers.grymd";
        remove(B);
        static const unsigned char PNG[] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A, 1, 2, 3, 4 };
        creer_fichier("_essai_f1.png", PNG, sizeof PNG);
        creer_fichier("_essai_f2.txt", "deuxième", 9);
        creer_fichier("_essai_f3.txt", "deuxième", 9);
#define DOC "Un document, conservé, a : un titre (texte), unique, un contenu (fichier), une vignette (image), facultative.\n"
#define ESSAI_F(src, attendu, quoi) do { char *r_ = lancer_sur(B, DOC src); total++; \
            if (strcmp(r_, attendu) != 0) { signaler(__LINE__, quoi, attendu, r_); } free(r_); } while (0)
        ESSAI_F("Le a vaut un nouveau document :\n    Le titre vaut « A ».\n    Le contenu vaut le fichier « _essai_f2.txt ».\n"
                "    La vignette vaut le fichier « _essai_f1.png ».\nConserver a.\n"
                "Le b vaut un nouveau document :\n    Le titre vaut « B ».\n    Le contenu vaut le fichier « _essai_f3.txt ».\n"
                "Conserver b.\nAfficher 1.", "1", "conserver deux fichiers");
        total++;
        if (sql_nombre(B, "SELECT count(*) FROM grym_fichier") != 3
            || sql_nombre(B, "SELECT count(*) FROM \"e document\" WHERE typeof(\"c contenu\") = 'integer'") != 2
            || format_base(B) != 2)
            signaler(__LINE__, "rangement à part", "3 lignes, 2 numéros, format 2", "autre");
        /* relus : taille, format et nom sans les octets ; égalité par contenu, puis affichage */
        ESSAI_F("Le a vaut le document conservé dont le titre est « A ».\n"
                "Le b vaut le document conservé dont le titre est « B ».\n"
                "Afficher taille du contenu du a puis format de la vignette du a puis nom de fichier du contenu du b.\n"
                "Afficher contenu du a = contenu du b puis contenu du a = vignette du a puis contenu du a = le fichier « _essai_f3.txt ».\n"
                "Afficher vignette du a.", "9 PNG _essai_f3.txt\nvrai faux vrai\nune image PNG de 12 octets", "relire");
        /* copie d'un objet à l'autre, sans passer par la mémoire ; l'ancienne ligne part */
        ESSAI_F("Le a vaut le document conservé dont le titre est « A ».\n"
                "Le b vaut le document conservé dont le titre est « B ».\n"
                "La vignette du b devient la vignette du a.\nAfficher vignette du b = vignette du a.", "vrai", "copier");
        total++;
        if (sql_nombre(B, "SELECT count(*) FROM grym_fichier") != 4) signaler(__LINE__, "copie", "4 lignes", "autre");
        /* remplacé : l'ancien contenu, gardé dans une variable, se lit encore ; sa ligne est partie */
        ESSAI_F("Le a vaut le document conservé dont le titre est « A ».\nLe vieux vaut le contenu du a.\n"
                "Le contenu du a devient le fichier « _essai_f1.png ».\n"
                "Afficher vieux = le fichier « _essai_f2.txt » puis taille du contenu du a.", "vrai 12", "remplacer");
        total++;
        if (sql_nombre(B, "SELECT count(*) FROM grym_fichier") != 4) signaler(__LINE__, "remplacement", "4 lignes", "autre");
        /* une écriture d'un fichier vers le disque lit ses octets en base */
        remove("_essai_sortie.png");
        ESSAI_F("Le a vaut le document conservé dont le titre est « A ».\n"
                "Enregistrer la vignette du a dans « _essai_sortie.png ».\nAfficher 1.", "1", "écrire sur le disque");
        {
            FILE *f = fopen("_essai_sortie.png", "rb");
            unsigned char t[32];
            size_t n = f ? fread(t, 1, sizeof t, f) : 0;
            if (f) fclose(f);
            total++;
            if (n != sizeof PNG || memcmp(t, PNG, n) != 0) signaler(__LINE__, "écrit sur le disque", "12 octets PNG", "autre");
            remove("_essai_sortie.png");
        }
        /* suppression : la corbeille garde tout ; la suppression définitive efface les fichiers */
        ESSAI_F("Supprimer le document conservé dont le titre est « B ».\nAfficher 1.", "1", "corbeille");
        total++;
        if (sql_nombre(B, "SELECT count(*) FROM grym_fichier") != 4) signaler(__LINE__, "corbeille", "4 lignes", "autre");
        ESSAI_F("Le b vaut le document supprimé dont le titre est « B ».\nLe c vaut contenu du b.\n"
                "Supprimer b définitivement.\nAfficher taille du c.", "9", "suppression définitive");
        total++;
        if (sql_nombre(B, "SELECT count(*) FROM grym_fichier") != 2) signaler(__LINE__, "suppression définitive", "2 lignes", "autre");
#undef ESSAI_F
#undef DOC
        remove(B);
        /* unicité : par le contenu, puisque la colonne ne garde que des numéros */
        char *r = lancer_sur(B, "Une pièce, conservée, a : un scan (fichier), unique.\n"
                                "La p vaut une nouvelle pièce :\n    Le scan vaut le fichier « _essai_f2.txt ».\nConserver p.\n"
                                "La q vaut une nouvelle pièce :\n    Le scan vaut le fichier « _essai_f3.txt ».\nConserver q.\n");
        total++;
        if (!strstr(r, "« scan » est unique : une autre pièce conservée a déjà ce fichier."))
            signaler(__LINE__, "fichier unique", "refus", r);
        free(r);
        r = lancer_sur(B, "Une pièce, conservée, a : un scan (fichier), unique.\n"
                          "La p vaut une nouvelle pièce :\n    Le scan vaut le fichier « _essai_f2.txt ».\nConserver p.\n"
                          "La q vaut une nouvelle pièce :\n    Le scan vaut le fichier « _essai_f1.png ».\nConserver q.\n"
                          "Le scan de la q devient le fichier « _essai_f3.txt ».\n");
        total++;
        if (!strstr(r, "« scan » est unique : une autre pièce conservée a déjà ce fichier."))
            signaler(__LINE__, "fichier unique modifié", "refus", r);
        free(r);
        remove(B);
        /* base d'avant le format 2 : fichiers dans la table ; l'essai de migration le dit sans rien changer,
         * la première exécution les déménage */
        const char *DOCS = "Un document, conservé, a : un titre (texte), un contenu (fichier).\n";
        r = lancer_sur(B, "Un document, conservé, a : un titre (texte), un contenu (fichier).\n"
                          "Le a vaut un nouveau document :\n    Le titre vaut « A ».\n    Le contenu vaut le fichier « _essai_f2.txt ».\n"
                          "Conserver a.\n");
        free(r);
        sql_direct(B, "UPDATE \"e document\" SET \"c contenu\" = (SELECT octets FROM grym_fichier WHERE id = \"c contenu\");"
                      "DROP TABLE grym_fichier; PRAGMA user_version = 1;");
        r = essai_migration(B, DOCS);
        total++;
        if (!strstr(r, "Les fichiers conservés (1) quittent les tables de leurs entités pour grym_fichier")
            || format_base(B) != 1 || sql_nombre(B, "SELECT count(*) FROM sqlite_master WHERE name = 'grym_fichier'") != 0)
            signaler(__LINE__, "essai de migration, format 1", "rapport, base intacte", r);
        free(r);
        char *lire = grym_formater("%sLe a vaut le document conservé dont le titre est « A ».\n"
                                   "Afficher contenu du a = le fichier « _essai_f2.txt ».", DOCS);
        r = lancer_sur(B, lire);
        total++;
        if (strcmp(r, "vrai") != 0 || format_base(B) != 2
            || sql_nombre(B, "SELECT count(*) FROM \"e document\" WHERE typeof(\"c contenu\") = 'integer'") != 1)
            signaler(__LINE__, "conversion au format 2", "vrai, format 2", r);
        free(r);
        free(lire);
        remove(B);
        remove("_essai_f1.png");
        remove("_essai_f2.txt");
        remove("_essai_f3.txt");
    }


    /* --- Règles ciblées (docs/vm.md, § 3.3) : une règle ne se revérifie que si une entité qu'elle a lue a changé --- */
    {
        const char *B = "_essai_regles.grymd";
#define REGLES "Une ligne, conservée, a : un montant (nombre).\nUne note, conservée, a : un texte (texte).\n" \
               "Chaque ligne conservée vérifie : le montant de la ligne ≥ 0, sinon « Montant négatif. ».\n"
#define LIGNE(n, x) "La " n " vaut une nouvelle ligne :\n    Le montant vaut " x ".\nConserver " n ".\n"
#define NOTE(n) "La " n " vaut une nouvelle note :\n    Le texte vaut « vu ».\nConserver " n ".\n"
        static const char *const L[] = { "a", "b", "c", "d", "e" };
        const char *sources[] = {
            /* 1, 2, 3 : écrire une ligne, une note, une ligne, modifier la note : la règle ne revient que pour les lignes */
            REGLES LIGNE("l", "5") "Le x vaut la réponse à « 1 ? ».\n" NOTE("n") "Le y vaut la réponse à « 2 ? ».\n"
                   LIGNE("l2", "3") "Le z vaut la réponse à « 3 ? ».\nLe texte de n devient « revu ».\n"
                   "Le w vaut la réponse à « 4 ? ».\nAfficher « fin ».",
            /* une ligne fautive, après des transactions sautées, est toujours refusée */
            REGLES LIGNE("l", "5") "Le x vaut la réponse à « 1 ? ».\n" NOTE("n") "Le y vaut la réponse à « 2 ? ».\n"
                   LIGNE("l2", "-1"),
            /* un autre programme casse la règle pendant la question : la transaction suivante, qui n'écrit qu'une
             * note, la revérifie quand même */
            REGLES LIGNE("l", "5") "Le x vaut la réponse à « 1 ? ».\n" NOTE("n") "Le y vaut la réponse à « casser ? ».\n"
                   NOTE("n2"),
            /* une écriture annulée par un essai compte quand même : la règle se vérifie une fois, puis plus */
            REGLES "Pour ajouter :\n    " "La l vaut une nouvelle ligne :\n        Le montant vaut 5.\n    Conserver l.\n"
                   "    Refuser « non ».\n"
                   "Essayer :\n    Ajouter.\nEn cas d'échec :\n    Afficher le motif de l'échec.\n"
                   NOTE("n") "Le x vaut la réponse à « 1 ? ».\n" NOTE("n2") "Afficher « fin ».",
        };
        const char *attendus[] = {
            "1 ? 2 ? 3 ? 4 ? fin", "~Montant négatif.", "~Montant négatif.", "~non\n1 ? fin" };
        const size_t verifiees[] = { 2, 2, 2, 1 };
        for (size_t i = 0; i < sizeof sources / sizeof *sources; i++) {
            remove(B);
            total++;
            Portee *p = portee_creer();
            Machine *m = machine_creer();
            ScriptCasseur sc = { { L, 5, 0 }, B };
            machine_lecteur(m, reponses_casseur, &sc);
            machine_base(m, B);
            char *r = executer_source(p, m, sources[i], 0);
            int ok = attendus[i][0] == '~' ? strstr(r, attendus[i] + 1) != NULL : strcmp(r, attendus[i]) == 0;
            size_t n = machine_regles_verifiees(m);
            if (!ok || n != verifiees[i]) {
                char *o = grym_formater("%s (règle vérifiée %lu fois)", r, (unsigned long)n);
                char *a = grym_formater("%s (règle vérifiée %lu fois)", attendus[i], (unsigned long)verifiees[i]);
                signaler(__LINE__, sources[i], a, o);
                free(o);
                free(a);
            }
            free(r);
            machine_detruire(m);
            portee_detruire(p);
        }
        remove(B);
#undef REGLES
#undef LIGNE
#undef NOTE
    }

    /* --- Interface d'entrée et de sortie (docs/vm.md, § 13) : une page au lieu de la console --- */
    {
        static const char *const R1[] = { "Toccata", "A-1", "Bach", "", "x", "", "1705", "oui", "01.02.1900" };
        char *r = avec_page(FC FP "Le p vaut une nouvelle partition saisie.\nConserver p.\n" FA, R1, 9, NULL);
        const char *att = "Toccata A-1 Bach absent 01.02.1900 20 1705 vrai\n"
                          "page Titre Cote Compositeur Arrangeur Édition "
                          "!« x » n'est pas une date : écris jour.mois.année (21.09.2026). "
                          "Prix=20 Création Actif Édition";
        total++;
        if (strcmp(r, att) != 0) signaler(__LINE__, "formulaire en page", att, r);
        free(r);
        /* modification : valeurs actuelles, « vider » explicite, tout ou rien */
        static const char *const R2[] = { "", "Offrande musicale", "", "VIDER", "" };
        r = avec_page(FM "Saisir à nouveau p.\n" FMA, R2, 5, NULL);
        att = "P-1 Offrande musicale Bach absent absent\n"
              "page Cote=P-1 Titre=Offrande Compositeur=Bach Arrangeur=Webern(videable) Édition";
        total++;
        if (strcmp(r, att) != 0) signaler(__LINE__, "modification en page", att, r);
        free(r);
        static const char *const R3[] = { "P-9", "Nouveau", "ANNULER" };
        r = avec_page(FM ESS("    Saisir à nouveau p.\n", "    Afficher le motif de l'échec.\n") FMA, R3, 3, NULL);
        att = "Saisie annulée.\nP-1 Offrande Bach un compositeur absent\n"
              "page Cote=P-1 Titre=Offrande Compositeur=Bach";
        total++;
        if (strcmp(r, att) != 0) signaler(__LINE__, "annulation en page", att, r);
        free(r);
        /* « la réponse à » est un formulaire d'un champ ; « Effacer l'écran » passe par l'interface */
        static const char *const R4[] = { "douze", "12" };
        int eff = 0;
        r = avec_page("Le x vaut la réponse en nombre à « Âge ? ».\nEffacer l'écran.\nAfficher x + 1.", R4, 2, &eff);
        att = "13\npage Âge ? !« douze » n'est pas un nombre. Âge ?";
        total++;
        if (strcmp(r, att) != 0 || eff != 1) signaler(__LINE__, "question en page", att, r);
        free(r);
        r = avec_page("Le x vaut la réponse à « ? ».", R4, 0, NULL);
        total++;
        if (!strstr(r, "Plus rien à lire : la réponse à « ? » manque.")) signaler(__LINE__, "fin de page", "fin", r);
        free(r);
    }

    /* --- La fiche d'un objet (§ 20) --- */
#define FF "Un genre, conservé, a : un nom (texte), unique.\n" \
           "Un compositeur, conservé, a : un nom (texte), unique, une naissance (date), facultative.\n" \
           "Une œuvre, conservée, a : un catalogue (texte), unique, un titre (texte), un compositeur (compositeur), " \
           "une année d'édition (année), facultative, des genres (genre).\n" \
           "Pour préparer :\n    Le b vaut un nouveau compositeur :\n        Le nom vaut « Bach ».\n    Conserver b.\n" \
           "    Le g vaut un nouveau genre :\n        Le nom vaut « canon ».\n    Conserver g.\n" \
           "    L'o vaut une nouvelle œuvre :\n        Le catalogue vaut « BWV 1079 ».\n        Le titre vaut « Offrande ».\n" \
           "        Le compositeur vaut b.\n    Conserver o.\n    Les genres de l'o gagnent g.\nPréparer.\n" \
           "L'o vaut l'œuvre conservée dont le catalogue est « BWV 1079 ».\n"
    PROG(FF "Afficher la fiche de l'o.",
         "Œuvre BWV 1079\n  Catalogue        BWV 1079\n  Titre            Offrande\n  Compositeur      Bach\n"
         "  Année d'édition  absent\n  Genres           canon");
    PROG(FF "Afficher la fiche du compositeur de l'o.", "Compositeur Bach\n  Nom        Bach\n  Naissance  absent");
    /* un objet pas encore conservé : ses multiples sont vides ; une classe ordinaire a sa fiche aussi */
    PROG(FF "La n vaut une nouvelle œuvre :\n    Le titre vaut « T ».\nAfficher la fiche de n.",
         "Œuvre\n  Catalogue        absent\n  Titre            T\n  Compositeur      absent\n  Année d'édition  absent\n  Genres           aucun");
    PROG("Un point a : un x, un y.\nLe p vaut un nouveau point :\n    Le x vaut 1.\nAfficher la fiche de p.", "Point\n  X  1\n  Y  absent");
    PROG("Afficher la fiche de 3.", "~Une fiche montre un objet : la valeur est un nombre.");
    PROG("Un point a : un x, un y, facultatif.\nLe p vaut un nouveau point.\nAfficher la fiche du y de p.",
         "~Le champ « y » est absent");
    /* « fiche » déclaré garde son sens ordinaire */
    PROG("Un dossier a : une fiche.\nLe d vaut un nouveau dossier :\n    La fiche vaut « F-1 ».\nAfficher la fiche de d.", "F-1");
    {   /* une image dans une fiche : sa description en console */
        creer_fichier("_essai_fiche.png", "\x89PNG\r\n\x1a\nimage", 13);
        PROG("Un membre, conservé, a : un nom (texte), une photo (image).\nLe m vaut un nouveau membre :\n"
             "    Le nom vaut « Ana ».\n    La photo vaut le fichier « _essai_fiche.png ».\nAfficher la fiche de m.",
             "Membre\n  Nom    Ana\n  Photo  une image PNG de 13 octets");
        remove("_essai_fiche.png");
    }

    essais_utiliser();
    /* La section paiement : dans un document seulement (2.28) */
    PROG("La charge vaut « SPC ».\nL'écran x montre :\n    la section paiement de la charge.",
         "~La section paiement d'une QR-facture va dans un document, pas dans un écran.");
    /* Le code QR, le saut de ligne, le format technique (2.27) */
    PROG("Le q vaut le code QR de « https://nicolas-seydoux.ch ».\nAfficher le format du q.", "PNG");
    /* Les lignes d'un Swiss QR Code, vérifiées (2.29) : juste, sans débiteur, clé fausse, QR-IBAN sans QRR, monnaie, adresse */
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « NON » suivi du s suivi de « » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.\nAfficher le format du q.",
         "PNG");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « NON » suivi du s suivi de « » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.\nAfficher le format du q.",
         "PNG");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5304835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « NON » suivi du s suivi de « » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.",
         "~n'est pas un IBAN suisse ou liechtensteinois valable");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH4431999123000889012 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « NON » suivi du s suivi de « » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.",
         "~est un QR-IBAN ; il exige une référence QR (QRR)");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « USD » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « NON » suivi du s suivi de « » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.",
         "~la monnaie est CHF ou EUR");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « NON » suivi du s suivi de « » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.",
         "~l'adresse du débiteur n'a pas de numéro postal");
    /* 2.84 : la référence du créancier (SCOR, ISO 11649) : juste, contrôle faux, minuscules ; NON sans référence */
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « SCOR » suivi du s suivi de « RF12F20260001 » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.\nAfficher le format du q.",
         "PNG");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « SCOR » suivi du s suivi de « RF13F20260001 » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.\nAfficher le format du q.",
         "~n'est pas une référence du créancier valable");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « SCOR » suivi du s suivi de « RF12f20260001 » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.\nAfficher le format du q.",
         "~n'est pas une référence du créancier valable");
    PROG("Le s vaut un saut de ligne.\nLe d vaut « SPC » suivi du s suivi de « 0200 » suivi du s suivi de « 1 » suivi du s suivi de « CH5204835012345671000 » suivi du s suivi de « S » suivi du s suivi de « Cabinet » suivi du s suivi de « Rue » suivi du s suivi de « 1 » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « » suivi du s suivi de « 130.00 » suivi du s suivi de « CHF » suivi du s suivi de « S » suivi du s suivi de « Anne Rochat » suivi du s suivi de « Route » suivi du s suivi de « 12a » suivi du s suivi de « 1630 » suivi du s suivi de « Bulle » suivi du s suivi de « CH » suivi du s suivi de « NON » suivi du s suivi de « RF12F20260001 » suivi du s suivi de « Facture » suivi du s suivi de « EPD ».\nLe q vaut le code QR suisse du d.\nAfficher le format du q.",
         "~sans référence (NON), la ligne de la référence reste vide");
    /* 2.85 : la dernière sauvegarde d'un préfixe, absente sans copie ; vérifier une sauvegarde qui n'en est pas une, une absente */
    PROG("Afficher la dernière sauvegarde de « _essai_aucune/Praxis » est absente.", "vrai");
    {
        FILE *f = fopen("_essai_pas_une_base.grymd", "wb");
        if (f) { fputs("pas une base", f); fclose(f); }
    }
    PROG("Essayer :\n    Vérifier la sauvegarde « _essai_pas_une_base.grymd ».\nEn cas d'échec :\n    Afficher le motif de l'échec.",
         "Ce fichier n'est pas une base GrymoiR.");
    remove("_essai_pas_une_base.grymd");
    PROG("Vérifier la sauvegarde (la dernière sauvegarde de « _essai_aucune/Praxis »).", "~Aucune sauvegarde à vérifier.");
    PROG("Le double d'un x :\n    Vérifier la sauvegarde x.\n    Rendre x.", "~Un calcul ne lit pas le disque : vérifie la sauvegarde dans une action.");
    /* 2.85 : le journal d'une entité journalisée : la création, un champ changé (une réécriture identique ne compte pas),
       un mot de passe caché, un élément gagné ; l'historique de la base ; les refus */
    PROG("Un genre, conservé, a :\n    un nom (texte), unique.\n"
         "Un patient, conservé, journalisé, a :\n    un nom (texte), unique,\n    un téléphone (texte), facultatif,\n"
         "    un code (mot de passe), facultatif,\n    des genres (genre).\n"
         "Le g vaut un nouveau genre :\n    Le nom vaut « Jazz ».\nConserver le g.\n"
         "Le p vaut un nouveau patient :\n    Le nom vaut « Anne ».\nConserver le p.\n"
         "Le téléphone du p devient « 079 ».\nLe téléphone du p devient « 078 ».\nLe téléphone du p devient « 078 ».\n"
         "Le code du p devient « secret ».\nLes genres du p gagnent le g.\n"
         "Afficher l'historique du p contient « téléphone : 079 → 078 » puis l'historique du p contient « code : (vide) → (caché) ».\n"
         "Afficher l'historique du p contient « genres : + Jazz » puis l'historique de la base contient « patient » puis l'historique de la base contient « · créé ».\n"
         "Essayer :\n    Afficher l'historique du g.\nEn cas d'échec :\n    Afficher le motif de l'échec.",
         "vrai vrai\nvrai vrai vrai\nUn genre n'a pas d'historique : écris « , journalisé, » dans la déclaration de son entité.");
    PROG("Un patient, conservé, journalisé, a :\n    un nom (texte), unique,\n    un téléphone (texte), facultatif.\n"
         "Le p vaut un nouveau patient :\n    Le nom vaut « Anne ».\nConserver le p.\n"
         "Le téléphone du p devient « 079 ».\nLe téléphone du p devient « 078 ».\nLe téléphone du p devient « 078 ».\n"
         "Essayer :\n    Le téléphone du p devient « 000 ».\n    Refuser « non ».\nEn cas d'échec :\n    Afficher le motif de l'échec.\n"
         "Afficher l'historique du p contient « 000 ».\n"
         "Afficher l'historique du p contient « téléphone : 079 → 078 » puis l'historique du p contient « créé ».",
         "non\nfaux\nvrai vrai");
    PROG("Une note, conservée, journalisé, a :\n    un texte (texte).", "~Accord : « journalisée ».");
    PROG("Une note, journalisée, a :\n    un texte (texte).", "~Seule une entité tient un journal");
    PROG("Le récit d'un x :\n    Rendre l'historique de x.", "~Un calcul ne lit pas l'historique");
    /* 2.86 : la langue reconnue d'un texte, par ses mots outils ; indécise, absente ; un nombre, refusé ; dans un calcul ;
       « Amorcer … , en toute langue » sans transcripteur ne fait rien */
    PROG("Afficher la langue reconnue de « Bonjour, je suis à Bulle et il fait beau ».\n"
         "Afficher la langue reconnue de « This is HB9XYZ, how do you copy, over ».\n"
         "Afficher la langue reconnue de « Hier ist DL1ABC, ich höre dich gut, bitte kommen ».\n"
         "Afficher la langue reconnue de « CQ CQ HB9 » est absente.\n"
         "La l d'un texte :\n    Rendre la langue reconnue du texte.\n"
         "Afficher la l de « Ciao, sono a Milano, grazie per il contatto ».\n"
         "Amorcer la transcription avec « HB9 », en toute langue.\nAfficher « ok ».",
         "fr\nen\nde\nvrai\nit\nok");
    PROG("Afficher la langue reconnue de 3.", "~« la langue reconnue de » attend un texte.");
    /* 2.87 : le journal signé : la ligne écrite après « Signer le journal avec », jusqu'à « avec absent » ; dans un calcul, refusé */
    PROG("Un patient, conservé, journalisé, a :\n    un nom (texte), unique,\n    un téléphone (texte), facultatif.\n"
         "Le p vaut un nouveau patient :\n    Le nom vaut « Anne ».\nConserver le p.\n"
         "Signer le journal avec « Équipe ».\nLe téléphone du p devient « 079 ».\n"
         "Signer le journal avec absent.\nLe téléphone du p devient « 078 ».\n"
         "Afficher l'historique du p contient « (Équipe) · téléphone : (vide) → 079 ».\n"
         "Afficher l'historique du p contient « (Équipe) · téléphone : 079 → 078 » puis l'historique du p contient « (Équipe) · créé ».",
         "vrai\nfaux faux");
    PROG("Le s d'un x :\n    Signer le journal avec x.\n    Rendre x.", "~Un calcul ne signe rien");
    /* 2.88 : un datagramme de WSJT-X lu : Status puis Decode, le mode et la fréquence du Status ; un Decode rejoué (pas
       nouveau), rien ; autre chose qu'un message WSJT-X, rien */
    {
        Datagramme st = dg_status(14074000ULL, "FT8"), de = dg_decode(1, 52215000u, -12, 0.2, 1234, "~", "CQ HB9ABC JN36");
        char *x = wsjtx_lire_datagramme(st.d, st.n);
        VRAI(x == NULL, "datagramme WSJT-X");
        x = wsjtx_lire_datagramme(de.d, de.n);
        VRAI(x && !strcmp(x, "{\"heure\":\"14:30:15\",\"mode\":\"FT8\",\"fréquence\":14074000,\"rapport\":-12,\"décalage\":1234,"
                                 "\"écart\":0.2,\"message\":\"CQ HB9ABC JN36\",\"douteux\":false}"), "datagramme WSJT-X");
        free(x);
        Datagramme vieux = dg_decode(0, 1000, -5, 0.1, 500, "~", "CQ DL1XYZ JO40");
        VRAI(wsjtx_lire_datagramme(vieux.d, vieux.n) == NULL, "datagramme WSJT-X");
        VRAI(wsjtx_lire_datagramme((const unsigned char *)"bonjour", 7) == NULL, "datagramme WSJT-X");
    }
    /* 2.88 : « les décodages WSJT du port p » : la prise s'ouvre au premier appel (rien encore), puis ce qui arrive se lit,
       une fois ; un port hors bornes ; dans un calcul ; « WSJT-X » écrit avec son trait d'union */
    PROG("Pour chaque d parmi les décodages WSJT du port 52237 :\n    Afficher d.\nAfficher « rien ».", "rien");
#ifndef _WIN32
    {
        int s = socket(AF_INET, SOCK_DGRAM, 0);
        struct sockaddr_in a;
        memset(&a, 0, sizeof a);
        a.sin_family = AF_INET;
        a.sin_port = htons(52237);
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        Datagramme st = dg_status(7074000ULL, "FT8"), de = dg_decode(1, 3600000u, 3, -0.4, 800, "~", "HB9ABC DL1XYZ -05");
        sendto(s, (const char *)st.d, st.n, 0, (struct sockaddr *)&a, sizeof a);
        sendto(s, (const char *)de.d, de.n, 0, (struct sockaddr *)&a, sizeof a);
        close(s);
        /* 11 novembre 2026 : un échec isolé sur macOS (intégration continue), les deux datagrammes pas encore lus ;
         * cause probable, non prouvée : la remise par le système, plus lente qu'une lecture qui suit aussitôt.
         * Un cinquième de seconde avant de les lire. */
        const clock_t depart = clock();
        while (clock() - depart < CLOCKS_PER_SEC / 5) { }
    }
    PROG("Pour chaque d parmi les décodages WSJT du port 52237 :\n"
         "    Afficher le champ « heure » de d puis le champ « mode » de d puis le champ « fréquence » de d puis le champ « message » de d.\n"
         "Pour chaque d parmi les décodages WSJT du port 52237 :\n    Afficher d.\nAfficher « une fois ».",
         "01:00:00 FT8 7074000 HB9ABC DL1XYZ -05\nune fois");
#endif
    PROG("Afficher les décodages WSJT du port 70000.", "~Le port de WSJT-X est un nombre entier de 1 à 65535");
    PROG("Le d d'un x :\n    Rendre les décodages WSJT.", "~Un calcul n'écoute pas le réseau");
    PROG("Afficher les décodages WSJT-X.", "~s'écrit sans « -X »");
    PROG("Le q vaut le code QR suisse de « SPC ».", "~QR-facture : 1 ligne au lieu de 31 au moins");
    /* « Sauvegarder la base dans … » (2.29) : sans base, refusé ; deux copies, la seconde « (2) » ; pas dans un calcul */
    PROG("Sauvegarder la base dans « _essai_copie.grymd ».", "~Ce programme n'a pas de base : il ne conserve aucune entité.");
    remove("_essai_copie.grymd");
    remove("_essai_copie (2).grymd");
    PROG("Un livre, conservé, a :\n    un titre (texte).\nLe l vaut un nouveau livre :\n    Le titre vaut « Candide ».\n"
         "Conserver le l.\nSauvegarder la base dans « _essai_copie.grymd ».\nSauvegarder la base dans « _essai_copie.grymd ».\n"
         "Afficher le nombre de livres conservés.", "1");
    {
        FILE *a = fopen("_essai_copie.grymd", "rb"), *b2 = fopen("_essai_copie (2).grymd", "rb");
        char tete[16] = "";
        if (a && fread(tete, 1, 16, a) != 16) tete[0] = 0;
        total++;
        if (!(a && b2 && memcmp(tete, "SQLite format 3", 15) == 0))
            signaler(__LINE__, "Sauvegarder la base", "deux sauvegardes, des bases SQLite", a ? "une seule" : "aucune");
        if (a) fclose(a);
        if (b2) fclose(b2);
        remove("_essai_copie.grymd");
        remove("_essai_copie (2).grymd");
    }
    PROG("Le double d'un nombre :\n    Sauvegarder la base dans « x.grymd ».\n    Rendre nombre × 2.\nAfficher le double de 2.",
         "~Un calcul n'écrit pas sur le disque : sauvegarde la base dans une action.");
    /* Le coffre et la restauration (2.30) : une sauvegarde chiffrée dans un dossier créé ; le mauvais mot de passe, pas de
       mot de passe, un fichier qui n'est pas une base : refusés ; la bonne restauration attend la prochaine ouverture */
    remove("_essai_coffre/copie.coffre");
    remove("_essai_coffre");
    PROG("Un livre, conservé, a :\n    un titre (texte).\nLe l vaut un nouveau livre :\n    Le titre vaut « Candide ».\n"
         "Conserver le l.\nSauvegarder la base dans « _essai_coffre/copie.coffre » avec le mot de passe « tilleul ».\nAfficher 1.", "1");
    {
        FILE *a = fopen("_essai_coffre/copie.coffre", "rb");
        char tete[12] = "";
        if (a && fread(tete, 1, 12, a) != 12) tete[0] = 0;
        total++;
        if (!(a && memcmp(tete, "GRYMCOFFRE1\n", 12) == 0)) signaler(__LINE__, "Sauvegarder … avec le mot de passe", "un coffre", "rien");
        if (a) fclose(a);
    }
    PROG("Un livre, conservé, a :\n    un titre (texte).\nRestaurer la base depuis « _essai_coffre/copie.coffre » avec le mot de passe « faux ».",
         "~Mot de passe faux, ou sauvegarde abîmée : elle ne s'ouvre pas.");
    PROG("Un livre, conservé, a :\n    un titre (texte).\nRestaurer la base depuis « _essai_coffre/copie.coffre ».",
         "~Cette sauvegarde est chiffrée : il faut son mot de passe.");
    PROG("Restaurer la base depuis « _essai_coffre/copie.coffre ».", "~Ce programme n'a pas de base : rien à restaurer.");
    PROG("Le pas d'un nombre :\n    Restaurer la base depuis « x ».\n    Rendre nombre.\nAfficher le pas de 2.",
         "~Un calcul ne restaure pas la base : restaure-la dans une action.");
    remove("_essai_coffre/copie.coffre");
    remove("_essai_coffre");
    /* Deux défauts corrigés (2.31) : une parenthèse qui contient un « dont » est un calcul, pas un groupe logique ;
       une action dont le nom finit par « d'un » s'appelle avec « de », « du », « des », « d' » */
    PROG("Une note, conservée, a :\n    une date (date).\nLe n vaut une nouvelle note :\n    La date vaut 01.02.2026.\nConserver le n.\n"
         "Le r vaut (le nombre de notes conservées dont la date ≥ 01.01.2026) + (le nombre de notes supprimées dont la date ≥ 01.01.2026) + 1.\n"
         "Afficher le r.\nSi (le nombre de notes conservées dont la date ≥ 01.01.2026 et la date < 01.01.2027) = 1, afficher « un ».", "2\nun");
    PROG("Pour acquitter le solde d'un relevé :\n    Afficher « solde » puis relevé.\nLe relevé vaut 3.\nL'anne vaut 5.\n"
         "Les notes valent 1 et 2.\nAcquitter le solde du relevé.\nAcquitter le solde de 4.\nAcquitter le solde d'anne.\n"
         "Acquitter le solde des notes.", "solde 3\nsolde 4\nsolde 5\nsolde 1, 2");
    /* Un mot de passe : « est présent », « est absent » ne le lisent pas (2.31) ; le lire reste refusé */
    PROG("Un membre, conservé, a :\n    un nom (texte),\n    un code (mot de passe), facultatif.\nLe m vaut un nouveau membre :\n"
         "    Le nom vaut « A ».\nConserver le m.\nSi le code du m est absent, afficher « sans ».\nLe code du m devient « secret-1 ».\n"
         "Si le code du m est présent, afficher « avec ».\nPour chaque membre conservé :\n    Si le code du membre est présent, afficher « relu ».",
         "sans\navec\nrelu");
    PROG("Un membre, conservé, a :\n    un code (mot de passe).\nLe m vaut un nouveau membre :\n    Le code vaut « secret-1 ».\nAfficher le code du m.",
         "~« code » est un mot de passe : il ne se lit pas, il se vérifie");
    /* Un secret (§ 22.17, 2.40) : dans une base en clair, refusé à l'écriture du champ comme à « Conserver » ; un objet
       qui n'est pas conservé le garde en mémoire */
    PROG("Un cabinet, conservé, a :\n    un nom (texte),\n    une clé (secret), facultative.\nLe c vaut un nouveau cabinet :\n"
         "    Le nom vaut « A ».\n    La clé vaut « k ».\nConserver le c.",
         "~« clé » est un secret : il se range dans une base chiffrée. Écris « La base est chiffrée. » dans le programme.");
    PROG("Un cabinet, conservé, a :\n    un nom (texte),\n    une clé (secret), facultative.\nLe c vaut un nouveau cabinet :\n"
         "    Le nom vaut « A ».\nConserver le c.\nLa clé du c devient « k ».",
         "~« clé » est un secret : il se range dans une base chiffrée.");
    PROG("Un cabinet, conservé, a :\n    une clé (secret), facultative.\nLe c vaut un nouveau cabinet :\n    La clé vaut « k ».\n"
         "Si la clé du c est présente, afficher « en mémoire ».", "en mémoire");
    PROG("L'écran x montre :\n    une clé (secret).", "");   /* une zone (secret) se déclare */
    PROG("L'écran x montre :\n    un n (nombre), avec le choix d'un dossier.", "~Seule une zone (texte) se remplit par le choix d'un dossier.");   /* 2.32 */
    PROG("L'écran x, (\"A\" suivi de « B ») montre :\n    un bouton « OK ».", "~« , » attendu après le titre");   /* 2.33 */
    PROG("L'écran x montre :\n    un code (texte), large de 0 caractères.", "~Une largeur en caractères va de 1 à 200");   /* 2.34 */
    /* « en IBAN » (2.29) : sans espaces, en capitales, vérifié ; trois refus */
    PROG("Afficher « ch52 0483 5012 3456 7100 0 » en IBAN.\nAfficher « GB82 WEST 1234 5698 7654 32 » en IBAN.",
         "CH5204835012345671000\nGB82WEST12345698765432");
    PROG("Afficher « CH53 0483 5012 3456 7100 0 » en IBAN.", "~sa clé de contrôle ne correspond pas");
    PROG("Afficher « 1234 » en IBAN.", "~de 15 à 34 lettres et chiffres");
    PROG("Afficher « 1234 5678 9012 3456 » en IBAN.", "~les deux lettres du pays");
    PROG("Afficher 3 en IBAN.", "~« en IBAN » s'applique à un texte, pas à un nombre.");
    PROG("Le t vaut « a » suivi d'un saut de ligne suivi de « b ».\nAfficher la longueur du t.", "3");
    PROG("Afficher 1590 en format technique.\nAfficher 260,00 en format technique.\nAfficher (0 − 12,30) en format technique.",
         "1590\n260.00\n-12.30");
    PROG("Afficher 20.10.2026 en format technique.\nAfficher « CH52 0483 5012 3456 7100 0 » en format technique.",
         "2026-10-20\nCH5204835012345671000");
    PROG("Le n vaut absent.\nAfficher le code QR de n.", "~Un code QR se fait d'un texte : celui-ci est absent.");
    /* « Ouvrir » un fichier (2.26) : rien d'autre ; un fichier absent ; la console ne montre rien */
    PROG("Ouvrir 3.", "~« Ouvrir » montre un fichier : « Ouvrir le justificatif du frais. »");
    PROG("Le n vaut 3.\nOuvrir le n.", "~« Ouvrir » montre un fichier ou une adresse web.");
    /* l'envoi à un service web (2.42) : https:// seulement (ou la machine elle-même) ; la console refuse ; la réponse JSON se
       lit champ par champ, objets par leur clé, tableaux par leur rang ; un champ qui manque est absent */
    PROG("La r vaut l'envoi à « http://exemple.ch » de :\n    « a » : 1.", "~Un envoi passe par https:// : « http://exemple.ch » enverrait en clair.");
    PROG("La r vaut la lecture de « https://exemple.ch/x » avec :\n    « a » : 1,\n    « b » : « z ».",
         "~Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée.");
    PROG("La r vaut « {\"a\": {\"b\": 3.5, \"t\": [10, 20]}, \"d\": true, \"n\": null} ».\n"
         "Afficher le champ « a.b » de la r puis le champ « a.t.1 » de la r puis le champ « d » de la r.\n"
         "Si le champ « n » de la r est absent et le champ « z.y » de la r est absent, afficher « absents ».",
         "3.5 20 vrai\nabsents");
    PROG("La r vaut « pas du JSON ».\nAfficher le champ « a » de la r.", "~La réponse n'est pas du JSON");
    PROG("La r vaut l'envoi à « https://exemple.ch » de :\n    « a » : 1,\n    « a » : 2.", "~La clé « a » est déjà envoyée.");
    /* le XML déclaré (2.46) : éléments, attributs, contenus, boucle, échappement ; les refus */
    PROG("Une séance, conservée, a :\n    une date (date),\n    un code (texte),\n    un prix (nombre).\n"
         "La a vaut une nouvelle séance :\n    La date vaut 01.10.2026.\n    Le code vaut « 7601 ».\n    Le prix vaut 105,6.\nConserver la a.\n"
         "La b vaut une nouvelle séance :\n    La date vaut 02.10.2026.\n    Le code vaut « A&B <x> \"y\" ».\n    Le prix vaut 26,4.\nConserver la b.\n"
         "Le XML de facture, « invoice:request », montre :\n    l'attribut « language » : « fr »,\n"
         "    l'élément « invoice:body » :\n        Pour chaque séance conservée, par date :\n"
         "            l'élément « invoice:service » :\n                l'attribut « code » : le code de la séance,\n"
         "                l'attribut « date » : la date de la séance,\n                l'attribut « vide » : absent,\n"
         "                le contenu : le prix de la séance,\n    l'élément « fin ».\n"
         "Le f vaut le XML de facture.\nAfficher le nom de fichier du f.\nAfficher la taille du f > 100.",
         "request.xml\nvrai");
    PROG("Le XML de a, « r », montre :\n    l'élément « x » :\n        le contenu : « t »,\n        l'attribut « k » : 1.\nLe f vaut le XML de a.",
         "~L'attribut « k » vient avant le contenu et les éléments de « x ».");
    PROG("Le XML de a, « 1r », montre :\n    le contenu : 1.", "~La racine d'un XML est un nom XML");
    PROG("Le f vaut le XML de b.", "~XML inconnu : déclare-le avant");
    PROG("Le XML de a, « r », montre :\n    l'élément « x y ».", "~Un nom XML entre guillemets");
    /* 2.49 : une adresse donnée par un nom, sans parenthèses : « au service », « du service », « à le service » */
    PROG("Le service vaut « https://exemple.ch ».\nLa r vaut l'envoi au service de :\n    « a » : 1.",
         "~Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée.");
    PROG("Le service vaut « https://exemple.ch ».\nLa r vaut la lecture du service avec :\n    « a » : 1.",
         "~Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée.");
    PROG("Le service vaut « http://exemple.ch ».\nLa r vaut l'envoi à le service avec :\n    « a » : 1,\net du tableau :\n    2.",
         "~Un envoi passe par https://");
    /* 2.43 : des valeurs d'adresse, puis un objet ou un tableau ; une lecture n'a pas de corps */
    PROG("La r vaut l'envoi à « https://exemple.ch » avec :\n    « k » : 1,\net du tableau :\n    « a »,\n    2.",
         "~Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée.");
    PROG("La r vaut l'envoi à « https://exemple.ch » avec :\n    « k » : 1,\net de :\n    « a » : 2.",
         "~Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée.");
    PROG("La r vaut la lecture de « https://exemple.ch » avec :\n    « k » : 1,\net de :\n    « a » : 2.",
         "~Une lecture n'a que des valeurs d'adresse");
    PROG("La r vaut l'envoi à « https://exemple.ch » avec :\n    « k » : 1,\net puis :\n    « a » : 2.",
         "~Après « et », « de : » (un objet) ou « du tableau : » (une liste).");
    /* une adresse web (2.41) : refusée en console, qui n'a pas de navigateur ; un texte qui n'en est pas une, refusé */
    PROG("Un cabinet, conservé, a :\n    un site (adresse web).\nLe c vaut un nouveau cabinet :\n    Le site vaut « https://onedoc.ch ».\n"
         "Ouvrir le site du c.", "~Une adresse web s'ouvre depuis l'atelier ou une application fabriquée.");
    PROG("Ouvrir « onedoc.ch ».", "~« Ouvrir » montre une adresse web qui commence par https:// : « onedoc.ch » n'en est pas une.");
    PROG("Un dossier, conservé, a :\n    un scan (fichier), facultatif.\nLe d vaut un nouveau dossier.\nOuvrir le scan du d.",
         "~Rien à ouvrir : ce fichier est absent.");
    /* Documents (2.25) : refus de l'analyse */
    PROG("Le document de reçu montre :\n    un bouton « OK ».", "~Un document se lit sur papier : des textes, des images et des listes, ni bouton ni zone.");
    PROG("Ouvrir le document de rien.", "~Document inconnu");
    PROG("Le document de reçu montre :\n    le texte « A », à 3 de la gauche et 4 du haut.", "~« à … de la gauche » ne vaut que dans un bloc");
    /* « tarif de suivi » sujet d'une modification : « suivi » après « de » est un mot de nom (19 octobre 2026) */
    PROG("Un soin a : un tarif de suivi.\nLe s vaut un nouveau soin :\n    Le tarif de suivi vaut 70.\n"
         "Le tarif de suivi du s devient 80.\nAfficher le tarif de suivi du s.", "80");
    /* « anciennement » : les refus de l'analyse (§ 16.7, 2.23) */
    PROG("Un client, conservé, a : un nom (texte), anciennement « nom ».", "~« nom » est déjà le nom de ce champ.");
    PROG("Un client, conservé, a : un nom (texte), un titre (texte), anciennement « nom ».",
         "~« nom » est encore un champ de « client » : un renommage suppose que l'ancien nom a disparu.");
    PROG("Un client, conservé, a : un nom (texte), anciennement « x », un titre (texte), anciennement « x ».",
         "~Deux champs de « client » s'appelaient « x »");
    PROG("Un client a : un nom, anciennement « x ».", "~Seul un champ d'entité se renomme");
    PROG("Un client, conservé, a : un nom (texte), anciennement 3.", "~Le nom d'avant s'écrit entre guillemets");
    PROG("Un client, conservé, a : un nom (texte).\nUn patient, conservé, anciennement « client », a : un nom (texte).",
         "~« client » est encore déclarée : un renommage suppose que l'ancien nom a disparu du programme.");
    PROG("Un patient, anciennement « client », a : un nom.", "~Seule une entité se renomme");
    PROG("Un patient, conservé, anciennement « patient », a : un nom (texte).", "~« patient » est déjà le nom de cette entité.");
    essais_migration();
    essais_base_chiffree();
    essais_secours();
    essais_ecrans();
    essais_signaler();
    essais_amorcer();
    essais_copier();
    essais_ecran_son();
    essais_chemins_maison();
    essais_mots();
    essais_ports();
    essais_second_tri();
    essais_agenda();
    essais_minuterie();
    essais_echeances();
    essais_echeances_jouees();
    essais_echeances_base();
    essais_dossier_surveille();   /* 3.54 */
    essais_morse();
    essais_etats_ecran();
    essais_libelles_deduits();
    essais_valeurs_permises_traduites();
    essais_messages_de_la_machine();
    essais_portee_langue();   /* 3.158 */
    essais_gabarits();        /* 3.163 */
    essais_bloc_langue();     /* 3.163 */
    essais_ecoute();
    essai_case_vide();
    essai_image();

    effacer_copies_de_mise_a_jour();
    essai_textes_visibles();
    essai_liens_de_zones_en_francais();
    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
