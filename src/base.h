/* GrymoiR : base de données des entités, sur SQLite embarqué
 * Spécification : docs/grammaire.md (révision 1.37), § 16 ; docs/vm.md (révision 1.32), § 8.
 *
 * Schéma : une table « e <entité> » par entité, qui porte ses champs propres et ceux de ses
 * aptitudes ; son identifiant désigne la ligne de sa classe parente, ou de « grym_objet »
 * pour une entité sans parent. Un objet conservé a donc une ligne dans chaque table de sa
 * lignée, et un lien vers « client » accepte un membre. « grym_objet » distribue les
 * identifiants (AUTOINCREMENT : jamais réattribués) ; « grym_schema » garde la définition
 * de chaque entité.
 */
#ifndef GRYM_BASE_H
#define GRYM_BASE_H

#include "texte.h"
#include "vm_interne.h"

typedef struct Base Base;

/* chemin NULL : base en mémoire. NULL et *erreur si la base ne s'ouvre pas. */
Base *base_ouvrir(const char *chemin, char **erreur);
/* Les messages de l'enregistrement (unicité, lien, champ sans valeur) dans la langue de session (grammaire 3.148) :
 * *langue est lue au moment de chaque message (la machine y garde sa langue de session) ; nommer rend, alloué, le nom
 * affiché d'un champ cité (grym_nom), appelé seulement hors du français. Sans cet appel : le français, octet pour octet. */
void base_parler(Base *b, const Langue *langue, char *(*nommer)(const void *contexte, const char *champ), const void *contexte);

/* La base chiffrée (grammaire, § 16.18) : ouverte avec son mot de passe, qui sort sa clé du fichier « chemin.clés » ;
 * sans ce fichier, une clé neuve naît, enveloppée sous `mdp`, et une base en clair se chiffre sur place. Une
 * restauration en attente de format 2 s'ouvre avec le mot de passe de sa copie. */
Base *base_ouvrir_chiffree(const char *chemin, const char *mdp, const unsigned char *publique, char **erreur);
/* La clé publique de secours du développeur, lue dans « dossier/clé-de-secours.pub » (64 chiffres hexadécimaux) ; 0 sans
 * elle. Donnée à base_ouvrir_chiffree, elle reçoit une enveloppe de la clé de la base, dès la première ouverture. */
int base_lire_cle_publique(const char *dossier, unsigned char publique[32]);
/* Le secours (étape 3) : la clé secrète du développeur ouvre l'enveloppe de secours, et le mot de passe de la base
 * devient `nouveau` ; l'ancien fichier des clés est gardé (« .clés avant secours »). D'un coffre de format 2, une base
 * neuve à `destination` (jamais par-dessus un fichier), avec ses clés sous `nouveau`. */
int base_secourir(const char *chemin, const unsigned char secrete[32], const char *nouveau, char **erreur);
int base_secourir_coffre(const char *coffre, const unsigned char secrete[32], const char *nouveau, const char *destination,
                         char **erreur);
/* Vrai si le fichier des clés existe (ou base en mémoire) : sinon, le mot de passe demandé sera un nouveau. */
int base_cles_existent(const char *chemin);
int base_est_chiffree(const Base *b);
/* Refait l'enveloppe du mot de passe ; 0 et *erreur (« Le mot de passe actuel est faux. ») sinon. */
int base_changer_mot_de_passe(Base *b, const char *ancien, const char *nouveau, char **erreur);
/* Le coffre de format 2 de la base telle qu'elle est (ou d'une copie claire donnée), avec ses clés. */
unsigned char *base_coffre(Base *b, size_t *taille, char **erreur);
unsigned char *base_coffre_depuis(Base *b, const unsigned char *clair, size_t n, size_t *taille, char **erreur);
void base_fermer(Base *b);

/* La publication (3.56, grammaire § 24) : la base ouverte en LECTURE SEULE (SQLITE_OPEN_READONLY), qui ne peut rien
 * écrire. Rien ne naît : ni la base, ni ses clés, ni table, ni journal ; aucune restauration en attente ne prend sa place,
 * aucune migration ne se fait, aucun format ne change. mdp : son mot de passe si le programme dit « La base est
 * chiffrée. », NULL sinon. Refusée, avec un message qui dit quoi faire : une base absente, une base dont le format ou les
 * tables demandent une mise à jour (« lance d'abord l'application »), une restauration en attente, une base plus récente
 * que ce grym, une base chiffrée sans son mot de passe ou avec un faux. Ses transactions sont des lectures (BEGIN sans
 * IMMEDIATE : rien n'est réservé en écriture) ; chaque écriture demandée échoue, avec un message en français. */
Base *base_ouvrir_lecture(const char *chemin, const char *mdp, char **erreur);
/* Pour les outils d'essai (tests/essai_echeance, 3.65) : chaque ligne d'une requête, ses colonnes séparées par « | », une
 * valeur absente « ∅ », chaque ligne finie par « \n » ; dans *texte (à libérer). 1, ou 0 et *erreur. */
int base_lignes(Base *b, const char *sql, char **texte, char **erreur);
int base_lecture_seule(const Base *b);
/* Le message d'une base qui n'est pas à jour pour le programme (à libérer) : la publication le donne quand la préparation
 * des tables voudrait écrire. */
char *base_message_pas_a_jour(const Base *b);

/* Transaction d'une exécution (§ 16.6). */
int base_commencer(Base *b, char **erreur);
int base_valider(Base *b, char **erreur);
/* Vrai si la transaction en cours a écrit dans la base : les règles (grammaire, § 16.14) ne se revérifient que là. */
int base_modifiee(Base *b);
/* Vrai si, au début de la transaction en cours, un autre programme avait écrit dans la base depuis la précédente. */
int base_changee_ailleurs(Base *b);
void base_annuler(Base *b);

/* Points de reprise des blocs « Essayer » (grammaire, § 18), numérotés à partir de 1 dans l'ordre
 * d'ouverture : SAVEPOINT, RELEASE (garder), ROLLBACK TO puis RELEASE (annuler). Sans transaction
 * ouverte, rien à faire. */
int base_point(Base *b, size_t n, char **erreur);

/* Les gestes qu'on défait (3.67, § 22.30). base_geste_commencer ouvre le relevé de tout ce que cette connexion écrira
 * dans les entités, d'une transaction à l'autre ; NULL si la base ne s'y prête pas. base_geste_clore le ferme et rend ce
 * qui est resté écrit (*taille 0 : rien, un geste refusé ne laisse rien) ; base_geste_abandonner le ferme sans rien
 * rendre. base_geste_appliquer rejoue un geste dans la transaction en cours, ou le défait (a_l_envers) ; si la base ne
 * contient plus ce que le geste avait laissé, rien n'est écrit : 0 et *erreur. */
void *base_geste_commencer(Base *b);
int base_geste_clore(Base *b, void *geste, unsigned char **octets, int *taille);
void base_geste_abandonner(void *geste);
void base_geste_liberer(unsigned char *octets);
int base_geste_appliquer(Base *b, const unsigned char *octets, int taille, int a_l_envers, char **erreur);

/* Valeurs d'un champ texte des objets conservés d'une entité (hors corbeille), dans l'ordre du dictionnaire,
 * au plus max : les suggestions d'un lien (docs/v2.md, § 10). table : l'entité qui porte le champ (elle-même
 * ou un parent). *valeurs, à libérer avec ses éléments ; 0 et *erreur en cas d'échec. */
int base_valeurs(Base *b, const char *entite, const char *table, const char *champ, size_t max,
                 char ***valeurs, size_t *n, char **erreur);

/* Objets conservés (hors corbeille) d'un champ multiple k de l'objet id : identifiants et classes réelles, dans
 * l'ordre où ils ont été gagnés (grammaire, § 20). À libérer ; 0 et *erreur en cas d'échec. */
int base_membres(Base *b, const ClasseVM *c, size_t k, long id, long **ids, char ***classes, size_t *n,
                 char **erreur);

/* Format des bases (charte, art. 13), gravé dans PRAGMA user_version. Une base d'un format plus récent se
 * refuse avant toute écriture ; 0 : base d'avant ce numéro, lue comme le format 1. Format 2 : les octets des
 * fichiers vivent dans grym_fichier, la table de l'entité n'en garde que le numéro (docs/vm.md, § 8). */
#define BASE_FORMAT 2
int base_lacher(Base *b, size_t n, char **erreur);
int base_revenir(Base *b, size_t n, char **erreur);

/* Rapport des migrations (docs/atelier.md, A2-c) : si rapport n'est pas NULL, base_preparer y écrit, une
 * ligne par changement, ce qu'il fait à la base (table créée, champ ajouté, et combien d'objets le reçoivent). */
void base_rapport(Base *b, Chaine *rapport);

/* Crée la table d'une entité, ou vérifie que la base la connaît sous la même définition. */
int base_preparer(Base *b, const ClasseVM *c, char **erreur);
/* La mise à jour d'un programme (25 octobre 2026) : vrai si la base a des données et que ses tables ne sont plus celles
 * du programme (une migration va suivre) ; puis une copie du fichier (et de ses clés), « … avant mise à jour AAAA-MM-JJ
 * HHMM.grymd », à côté, avant tout changement : son chemin (malloc), ou NULL avec *erreur. */
int base_schema_change(Base *b, ClasseVM *const *classes, size_t n);
char *base_copie_avant_mise_a_jour(Base *b, char **erreur);
/* Les entités renommées (« Un patient, conservé, anciennement « client », a : », grammaire, § 16.7) : leur table,
 * leurs liaisons, leurs index, leurs objets et les définitions qui les désignent prennent le nouveau nom. Avant
 * base_preparer, pour toutes les classes : une entité peut en désigner une autre, déclarée plus loin. */
int base_renommer_entites(Base *b, ClasseVM *const *classes, size_t nb, char **erreur);

/* Range un objet complet ; *id reçoit son identifiant. */
int base_conserver(Base *b, const Objet *o, long *id, char **erreur);

/* Écrit dans la base le champ k d'un objet conservé. */
int base_ecrire_champ(Base *b, const Objet *o, size_t k, char **erreur);

/* Ajoute v à l'ensemble du champ multiple k d'un objet conservé, ou l'en retire (grammaire, § 16.13).
 * Gagner deux fois ne compte qu'une fois ; perdre un élément absent n'est pas une erreur. */
int base_gagner(Base *b, const Objet *o, size_t k, const Valeur *v, int perdre, char **erreur);

struct Machine;

/* Lit les champs d'un objet retrouvé ; ses liens deviennent des objets à charger à leur tour. */
int base_charger(Base *b, struct Machine *m, Objet *o, char **erreur);

/* Recherche décrite par le compilateur (grammaire, § 16.4 ; docs/vm.md, § 8) :
 * « entité ␟ mode ␟ champ du tri ␟ décroissant ␟ condition ». *resultat reçoit une liste (mode 0),
 * un objet (mode 1) ou un nombre (mode 2). */
int base_chercher(Base *b, struct Machine *m, const char *descripteur, const Valeur *params, size_t nb_params,
                  Valeur *resultat, char **erreur);

/* Retire un objet ; refusé si un lien le désigne encore. classes : toutes les classes connues,
 * pour dire lequel. */
int base_supprimer(Base *b, struct Machine *m, const Objet *o, ClasseVM *const *classes, size_t nb_classes,
                   int definitif, char **erreur);
/* Rétablit un objet supprimé, et ceux qui ont disparu avec lui (grammaire, § 16.12). */
int base_retablir(Base *b, const Objet *o, ClasseVM *const *classes, size_t nb_classes, char **erreur);
/* Lit les octets d'un fichier resté en base (f->base) ; 1 s'ils sont là. 0 et *erreur sinon. */
int base_fichier_lire(Fichier *f, char **erreur);

/* Règles ciblées (docs/vm.md, § 3.3). base_regle_utile : vrai si la règle de clé cle doit se revérifier (jamais
 * vérifiée, ou une entité qu'elle a lue a été écrite depuis) ; la base note alors tout ce qu'elle lit, jusqu'à
 * base_regle_faite, et ces lectures valent quand la transaction est validée. base_noter_lecture : un champ lu en
 * mémoire, d'un objet conservé de la classe c. */
int base_regle_utile(Base *b, const char *cle);
void base_regle_faite(Base *b, const char *cle);
void base_noter_lecture(Base *b, const ClasseVM *c);

/* Une copie complète de la base, telle que la transaction en cours la voit (sqlite3_serialize) : ses octets, à libérer
 * par free ; NULL et *erreur sinon (grammaire, 2.29). */
unsigned char *base_copie(Base *b, size_t *taille, char **erreur);

/* Une copie de base (ses octets) est-elle une base GrymoiR intacte (en-tête, table grym_schema, intégrité) ? 1, sinon 0
 * et *erreur (grammaire 2.30). */
int base_verifier_copie(const unsigned char *o, size_t n, char **erreur);

/* L'objet d'identifiant id est-il dans la corbeille ? */
/* L'objet est-il dans la base, corbeille comprise ? Un geste défait a pu l'en retirer (3.67). */
int base_objet_existe(Base *b, long id);
int base_est_supprime(Base *b, long id);
/* Combien d'objets de l'entité sont conservés, hors corbeille (3.60) ; 0 si sa table n'existe pas encore. Une lecture
 * seule : « grym servir --public » s'en sert pour refuser de démarrer sans utilisateur. */
long base_nombre_conserves(Base *b, const char *entite);
size_t base_lies(Base *b, const Objet *o, size_t k, long **ids);   /* les identifiants d'un champ multiple, triés (3.19) */

/* Le journal des changements des entités journalisées (2.85) : une ligne, dans la transaction ; les lignes d'un objet ou de
 * toute la base, les plus récentes d'abord (sept textes chacune : moment UTC, entité, désignation, champ, avant, après,
 * auteur, 2.87). */
int base_journaliser(Base *b, const char *entite, long objet, const char *designation, const char *champ, const char *avant,
                     const char *apres, const char *auteur, char **erreur);
int base_journal(Base *b, const char *entite, long objet, size_t max, char ****lignes, size_t *n, char **erreur);

/* Les échéances (3.52, grammaire § 23.6). Deux tables internes, nées au premier besoin dans la transaction en cours, comme
 * grym_journal, sans changer BASE_FORMAT : une base qui n'a jamais joué d'échéance ne les reçoit jamais, et un grym qui
 * ne les connaît pas les ignore (il ne lit que les tables « e … » et celles de grym qu'il connaît).
 *   grym_echeance (cle TEXT PRIMARY KEY, faite TEXT NOT NULL, poste TEXT, issue TEXT) : la dernière occurrence faite de
 *     chaque échéance (« 2027-03-15T07:00 », heure locale), et comment (« faite », « échouée », « née », « repartie ») ;
 *   grym_echec (id INTEGER PRIMARY KEY AUTOINCREMENT, moment TEXT NOT NULL, cle TEXT, prevue TEXT, motif TEXT, sorte TEXT,
 *     fichier TEXT, ligne INTEGER, montre INTEGER NOT NULL DEFAULT 0) : chaque échec, son moment réel en UTC (comme
 *     grym_journal), et s'il a été montré.
 * Les textes des occurrences se comparent comme des moments. */
/* La dernière occurrence faite de cle : *faite (à libérer), NULL si la base ne la connaît pas ; sans rien créer. */
int base_echeance_lire(Base *b, const char *cle, char **faite, char **erreur);
/* Dans la transaction en cours : si la base n'a pas déjà fait cette occurrence ou une plus récente, elle est notée faite
 * (*prise = 1) ; sinon rien (*prise = 0). La marque part ou s'annule avec ce que l'échéance écrit ensuite. */
int base_echeance_prendre(Base *b, const char *cle, const char *occurrence, const char *poste, int *prise, char **erreur);
/* Dans la transaction en cours : l'occurrence notée faite, sans condition (la naissance, l'horloge faussée). */
int base_echeance_noter(Base *b, const char *cle, const char *occurrence, const char *issue, char **erreur);
/* Dans la transaction en cours (la seconde, après l'annulation de celle de l'échéance) : seulement si la base n'a pas
 * fait cette occurrence ou une plus récente entre-temps, elle est notée faite (« échouée ») et l'échec s'écrit
 * (*ecrit = 1) ; sinon rien (*ecrit = 0). traduit (3.148), comme la sorte, voyage avec l'échec : son motif est un message
 * de la machine traduit, l'affichage ne l'enveloppera pas (colonne « traduit » de grym_echec, ajoutée par le premier échec
 * traduit ; sans elle, ou avant, un échec vaut 0). De même pour les arrivées et les courriels. */
int base_echeance_echec(Base *b, const char *cle, const char *occurrence, const char *motif, const char *sorte, int traduit,
                        const char *fichier, long ligne, const char *poste, int *ecrit, char **erreur);
/* Les échecs pas encore montrés, du plus ancien au plus récent : pour chacun, sept textes (identifiant, clé, occurrence,
 * motif, fichier, ligne ; NULL pour une valeur absente ; puis « 1 » si le motif est un message de la machine traduit, « 0 »
 * sinon, 3.148). Sans table, aucun ; rien ne se crée. */
int base_echecs_a_montrer(Base *b, char ****lignes, size_t *n, char **erreur);
/* Dans la transaction en cours : les échecs jusqu'à l'identifiant jusqua sont montrés. Ce changement ne compte pas comme
 * une écriture des entités (les règles ne se revérifient pas pour lui). */
int base_echecs_montres(Base *b, long jusqua, char **erreur);

/* Le dossier surveillé (3.54, grammaire § 23.8). Une table interne de plus, née au premier besoin dans la transaction en
 * cours, comme les deux autres :
 *   grym_arrivee (cle TEXT NOT NULL, nom TEXT NOT NULL, taille INTEGER NOT NULL, modifie TEXT NOT NULL, moment TEXT NOT
 *     NULL, issue TEXT NOT NULL, PRIMARY KEY (cle, nom, taille, modifie)) : chaque fichier qu'un dossier surveillé (la
 *     clé de son échéance) a vu, identifié par son nom, sa taille et sa date de modification (« 2027-03-15T06:00:12Z »,
 *     UTC) ; quand la base l'a noté (moment, UTC) ; et comment : « traité », « échoué », « connu » (présent à la
 *     naissance de l'échéance, jamais traité). Un fichier noté ne se traite plus.
 * Un échec d'arrivée s'écrit dans grym_echec, son nom de fichier dans la colonne prevue. */
/* Le fichier est-il déjà noté ? *connu ; sans rien créer. */
int base_arrivee_connue(Base *b, const char *cle, const char *nom, long long taille, const char *modifie, int *connu,
                        char **erreur);
/* Dans la transaction en cours : le fichier noté, s'il ne l'était pas déjà (*note = 1) ; sinon rien (*note = 0). La
 * marque part ou s'annule avec ce que l'arrivée écrit ensuite. */
int base_arrivee_noter(Base *b, const char *cle, const char *nom, long long taille, const char *modifie, const char *issue,
                       int *note, char **erreur);
/* Dans la transaction en cours (la seconde, après l'annulation de celle de l'arrivée) : seulement si le fichier n'est pas
 * déjà noté (un autre exécutant l'a traité entre-temps), il est noté « échoué » et l'échec s'écrit (*ecrit = 1). */
int base_arrivee_echec(Base *b, const char *cle, const char *nom, long long taille, const char *modifie, const char *motif,
                       const char *sorte, int traduit, const char *fichier, long ligne, int *ecrit, char **erreur);
/* La relève d'une messagerie (3.65, grammaire § 25.3). Une table interne de plus, née au premier besoin :
 *   grym_courriel (cle TEXT NOT NULL, uidvalidite INTEGER NOT NULL, uid INTEGER NOT NULL, moment TEXT NOT NULL, issue TEXT
 *     NOT NULL, PRIMARY KEY (cle, uidvalidite, uid)) : chaque courriel qu'une relève (la clé de son échéance) a vu dans la
 *     boîte, identifié par l'UIDVALIDITY de la boîte et son UID (IMAP, RFC 9051) ; quand la base l'a noté (moment, UTC) ;
 *     et comment : « traité », « échoué », « connu » (présent à la naissance, jamais traité). L'UID 0, qu'IMAP n'attribue
 *     jamais, est la naissance de la relève pour cette UIDVALIDITY (« née »). Un courriel noté ne se traite plus.
 * Un échec de courriel s'écrit dans grym_echec, sa désignation (« « Rendez-vous », de a@b.ch ») dans la colonne prevue. */
/* La relève est-elle née pour cette UIDVALIDITY ? *nee ; *autre : née pour une autre (la boîte a changé). Sans rien créer. */
int base_courriel_nee(Base *b, const char *cle, long long uidvalidite, int *nee, int *autre, char **erreur);
/* Le courriel est-il déjà noté ? *connu ; sans rien créer. */
int base_courriel_connu(Base *b, const char *cle, long long uidvalidite, long long uid, int *connu, char **erreur);
/* Dans la transaction en cours : le courriel noté, s'il ne l'était pas déjà (*note = 1) ; sinon rien (*note = 0). */
int base_courriel_noter(Base *b, const char *cle, long long uidvalidite, long long uid, const char *issue, int *note,
                        char **erreur);
/* Dans la transaction en cours, la seconde : seulement si le courriel n'est pas déjà noté, il est noté « échoué » et l'échec
 * s'écrit (*ecrit = 1), avec sa désignation. */
int base_courriel_echec(Base *b, const char *cle, long long uidvalidite, long long uid, const char *designation,
                        const char *motif, const char *sorte, int traduit,
                        const char *fichier, long ligne, int *ecrit, char **erreur);
/* Les réglages de l'application (3.143) : grym_reglage (cle TEXT PRIMARY KEY, valeur TEXT NOT NULL), hors du schéma. Lire : la
 * valeur de la clé (allouée), ou *valeur NULL si rien n'est rangé, sans rien créer. Écrire : la table naît au besoin ; ce
 * n'est pas une écriture des entités (base_modifiee ne la compte pas). */
int base_reglage_lire(Base *b, const char *cle, char **valeur, char **erreur);
int base_reglage_ecrire(Base *b, const char *cle, const char *valeur, char **erreur);
/* Comme base_arrivee_echec_apres_validation (3.64), pour un courriel. */
int base_courriel_echec_apres_validation(Base *b, const char *cle, long long uidvalidite, long long uid, const char *designation,
                                         const char *motif, const char *sorte, int traduit,
                                         const char *fichier, long ligne, char **erreur);

/* 3.64 : l'échéance ou l'arrivée qui échoue avait déjà validé sa marque à mi-chemin, avec ce qui précédait un envoi
 * (§ 22.18) : l'échec s'écrit sans condition, la marque devient « échouée » si elle est encore la sienne. Dans la
 * transaction en cours. */
int base_echeance_echec_apres_validation(Base *b, const char *cle, const char *occurrence, const char *motif, const char *sorte,
                                         int traduit, const char *fichier, long ligne, char **erreur);
int base_arrivee_echec_apres_validation(Base *b, const char *cle, const char *nom, long long taille, const char *modifie,
                                        const char *motif, const char *sorte, int traduit,
                                        const char *fichier, long ligne, char **erreur);

/* Le veilleur (3.53, grammaire § 23.7). base_occupee : la dernière base_commencer a échoué parce qu'un autre programme
 * tenait la base (SQLITE_BUSY), ce qui se réessaie plus tard. base_annoncer_echeance, base_retirer_annonce : pendant
 * qu'une échéance tient la base (sa transaction), le fichier « base.grymd-echeance » le dit ; un autre programme qui trouve
 * la base prise attend alors la fin de l'échéance, 30 s de plus au plus (GRYM_ATTENTE_ECHEANCE pour les essais), et son
 * message dit la vraie cause. Sans effet pour une base en mémoire (NULL, « :memory: »). */
int base_occupee(const Base *b);
void base_annoncer_echeance(const char *fichier, const char *cle, const char *occurrence);
void base_retirer_annonce(const char *fichier);

/* Deux textes dans l'ordre de la base, celui de « par nom » : le dictionnaire, sans accents ni casse, puis les octets
 * (collation GRYM_TEXTE) ; −1, 0, 1. Le tri des listes l'emploie (grammaire, § 13.12). */
int base_comparer_textes(const char *a, const char *b);

#endif
