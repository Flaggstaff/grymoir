/* GrymoiR : machine virtuelle, v0.2
 * Spécification : docs/vm.md (révision 1.32).
 */
#ifndef GRYM_VM_H
#define GRYM_VM_H

#include "analyseur.h"
#include "bytecode.h"
#include "interface.h"
#include "texte.h"

#include <signal.h>
#include <time.h>

/* Mis à 1 par un gestionnaire de Ctrl+C : l'exécution en cours s'arrête proprement
 * au prochain saut arrière ou appel, et le journal l'annule (docs/vm.md, § 6). */
extern volatile sig_atomic_t grym_interruption;

/* Une machine garde les valeurs des noms d'une exécution à l'autre
 * (boucle interactive, rechargement de blocs). */
typedef struct Machine Machine;

Machine *machine_creer(void);
void machine_detruire(Machine *m);
/* grym exemples (grammaire, § 9.6) : exemples vérifiés ; *rates reçoit ceux qui sont faux ou en erreur. */
size_t machine_exemples(const Machine *m, size_t *rates);

/* Vérifie un module, enregistre ses formules (la machine en prend possession :
 * les entrées correspondantes du module passent à NULL ; une formule du même nom
 * est remplacée), puis exécute le programme. Chaque AFFICHER ajoute une ligne à *sortie.
 * En cas d'échec, le journal d'annulation rend à chaque nom sa valeur d'avant,
 * la table des formules revient à son état d'avant (docs/vm.md, § 6), et *diag décrit l'erreur. */
int machine_executer(Machine *m, Module *module, Chaine *sortie, Diagnostic *diag);

/* Le titre de l'écran ouvert tel que le programme l'écrit, en français, même quand l'écran en montre la traduction
 * (3.133) ; NULL sans écran. L'atelier en fait la clé du rangement des boutons (3.118), la même dans toutes les langues. */
const char *machine_ecran_titre_source(const Machine *m);
char *ecran_titre_defaut(const char *nom);   /* le titre d'un écran sans titre dit, alloué (3.133) */
/* Un mot que GrymoiR écrit lui-même (« Affichage »), dans la langue de session (3.138, § 26.2) : le catalogue du
 * développeur, puis la table livrée (libelles.c), puis le français lui-même. Le texte rendu vit autant que la machine. */
const char *machine_libelle_affiche(const Machine *m, const char *francais);
/* Le motif d'un échec que le programme n'a pas rattrapé, tel que l'interface le montre (grammaire 3.148, § 26) : tel quel
 * en français ou s'il a été traduit (un message de la machine, grym_dire) ; sinon, dans la langue de session, sous
 * l'enveloppe « Fehler im Programm (Meldung für den Entwickler): … ». motif est le diag.message de la dernière exécution.
 * Alloué. */
char *machine_motif_affiche(const Machine *m, const char *motif);

/* Objets encore vivants après le dernier ramassage (pour les tests). */
size_t machine_objets_vivants(const Machine *m);
/* Vérifications complètes de règles depuis la création de la machine ; une règle sautée ne compte pas (docs/vm.md, § 3.3). */
size_t machine_regles_verifiees(const Machine *m);

/* Dossier du programme : les chemins relatifs des fichiers (§ 15.2) partent de là. */
void machine_dossier(Machine *m, const char *dossier);
/* Où s'écrivent les fichiers aux chemins relatifs (Enregistrer, Exporter), s'il diffère du dossier du programme. */
void machine_dossier_ecriture(Machine *m, const char *dossier);
/* Branche un transcripteur de sons sur l'interface en place (§ 15.8). */
void machine_transcripteur(Machine *m, char *(*transcrire)(void *, const unsigned char *, size_t, char **));
void machine_transcripteur_segments(Machine *m, char *(*segments)(void *, const unsigned char *, size_t, char **));   /* 3.39 */
void machine_separateur_voix(Machine *m, char *(*voix)(void *, const unsigned char *, size_t, long, char **));   /* 3.40 */
void machine_compresseur(Machine *m, int (*compresser)(void *, const unsigned char *, size_t, unsigned char **, size_t *, char **));   /* 3.43 */
void machine_joueur(Machine *m, void (*jouer)(void *, const unsigned char *, size_t, double, double));   /* 3.41 */

/* Fichier de la base des entités (§ 16.5) ; NULL : base en mémoire. Ouverte au premier besoin. */
void machine_base(Machine *m, const char *chemin);

/* La base chiffrée (« La base est chiffrée. », 2.37) : son mot de passe, donné d'avance (NULL : l'oublier), ou un hôte
 * qui le demande au premier besoin (`nouveau` : il n'existe pas encore, à choisir et confirmer) et rend une copie à
 * libérer, ou NULL si l'utilisateur renonce. Le mot de passe reste en mémoire seulement. */
void machine_mot_de_passe_base(Machine *m, const char *mdp);
void machine_demande_mot_de_passe(Machine *m, char *(*demander)(void *contexte, int nouveau), void *contexte);
/* Plus de 1 : un mot de passe faux se redemande jusqu'à ce nombre de fois ; « nouveau » porte alors le bit 2 (6 novembre 2026). */
void machine_essais_mot_de_passe(Machine *m, int essais);

/* La sortie est un terminal : « Effacer l'écran. » n'écrit sa séquence que dans ce cas (§ 4.3). */
void machine_terminal(Machine *m, int terminal);

/* Lecteur des réponses de l'utilisateur (grammaire, § 17) : la machine écrit d'abord ce qui attend
 * dans `sortie` et la vide, affiche la question, puis rend la ligne tapée, sans son saut de ligne
 * (NULL en fin d'entrée). Sans lecteur, poser une question est une erreur d'exécution. */
/* La lecture sans écho d'un champ « mot de passe » (la connexion, 3.17) ; sans elle, la lecture ordinaire. */
void machine_lecteur_masque(Machine *m, char *(*lire)(void *contexte, Chaine *sortie, const char *question));
void machine_lecteur(Machine *m, char *(*lire)(void *contexte, Chaine *sortie, const char *question),
                     void *contexte);

/* Remplace l'interface d'entrée et de sortie (docs/vm.md, § 13) ; NULL : la console. L'interface est
 * copiée ; son contexte doit vivre aussi longtemps que la machine. */
void machine_interface(Machine *m, const Interface *i);

/* Essai de migration (docs/atelier.md, A2-c) : la prochaine machine_executer prépare la base comme pour une
 * exécution, écrit dans *rapport ce que la migration ferait (une ligne par changement), annule tout, et
 * s'arrête sans exécuter le programme. Une migration refusée est une erreur, dans *diag, comme au lancement.
 * Une base qui n'existe pas encore n'est pas créée : le rapport le dit. */
void machine_essai_migration(Machine *m, Chaine *rapport);
/* grym scenarios (§ 9.7) : un programme qui contient des écrans tourne quand même ; ouvrir un écran, une fiche ou un
 * document y échoue, à sa ligne. */
void machine_mode_scenario(Machine *m, int actif);
/* La publication (3.56, grammaire § 24) : la machine photographie un écran, avec un module de compilateur_mode_publication
 * et une interface dont l'attente rend la main sans événement (serveur_interface_publication). La base (machine_base) s'ouvre
 * en lecture seule (base_ouvrir_lecture), jamais créée ni migrée : une base qui n'est pas à jour est refusée. Ce qui ne
 * donnerait pas toujours la même page, ou toucherait le monde, échoue à sa ligne, sans rattrapage par « Essayer » : le
 * hasard, « maintenant », une question, un envoi, un courriel, une commande, une fonction C, un port, l'écriture d'un
 * fichier ou d'une copie de la base, toute écriture dans la base. « aujourd'hui » se lit. */
void machine_mode_publication(Machine *m, int actif);
/* La publication (3.56) : juste après chaque ecran_lignes d'une liste d'objets (ni graphique, ni document), l'identifiant et
 * l'entité de l'objet de chaque ligne envoyée, dans l'ordre, rendus à `identifiants` avec le contexte de l'interface en place.
 * Ce rappel est à part de l'Interface (interface.h, partagée avec l'atelier) : la console, le navigateur et l'atelier n'ont
 * rien à changer. NULL (l'état de départ) : rien n'est appelé. */
void machine_identifiants(Machine *m, void (*identifiants)(void *contexte, size_t element, const long *ids,
                                                           const char *const *entites, size_t n));
/* La publication (3.57, grammaire § 24.5) : ce que le site fait des champs, « Le site ne montre pas le courriel du membre. »
 * (montres[k] = 0) ou « Le site montre … » (1). Dès cet appel, en mode publication : un champ caché, un mot de passe ou un
 * secret est omis des colonnes des listes (titre compris) et des fiches, sa clé ne nomme pas l'objet, et le lire refuse la
 * page ; un courriel, un téléphone, un fichier, une image ou un son sans sa phrase refuse la page. Sans cet appel (patch 2,
 * essais de la photographie) : rien de cela. */
void machine_champs_du_site(Machine *m, const char *const *entites, const char *const *champs, const unsigned char *montres,
                            size_t n);
/* « aujourd'hui » fixé pour toute la publication (le jour, compté comme date_jours) ; 0 : l'horloge. */
void machine_jour_fixe(Machine *m, long jour);
/* La publication (3.58, § 24.9) : combien de fois le jour a été lu depuis la création de la machine (« aujourd'hui », la date
 * prévue hors d'une échéance, une heure seule en format universel). Une page dont la photographie l'a lu dit « Publié le … ». */
unsigned long machine_aujourdhui_lus(const Machine *m);
/* La publication (3.57, § 24.6) : la page fixe de l'objet (entite, id), sa fiche, rendue par l'interface de publication
 * (serveur_interface_publication) après qu'un module de compilateur_mode_publication("") a déclaré le programme et ouvert la
 * base en lecture seule. publie dit si un objet lié a sa page (un bouton vers elle, sinon du texte) ; cibles reçoit, avant
 * l'ouverture, l'objet de chaque élément (identifiant 0 : aucun). 1, ou 0 et *erreur (à libérer). */
int machine_publier_fiche(Machine *m, const char *entite, long id, int (*publie)(void *contexte, const char *entite, long id),
                          void (*cibles)(void *contexte, const long *ids, const char *const *entites, size_t n), void *contexte,
                          Chaine *sortie, char **erreur);
/* Les gestes d'un scénario restés sans écran (3.08) : leur nombre ; *texte (alloué) dit le premier. */
size_t machine_gestes_restants(const Machine *m, char **texte);

/* Les échéances (3.52, grammaire § 23.6). machine_executer_echeance joue UNE occurrence (« 2027-03-15T07:00 », heure
 * locale) d'UNE échéance, avec un module compilé par compilateur_mode_echeance(cle) : comme un scénario, les déclarations,
 * l'état de départ, puis le bloc, dans une transaction (BEGIN IMMEDIATE) où la marque « faite » se prend d'abord ; un
 * second exécutant sur la même base attend, puis trouve la marque. « la date prévue » et « l'heure prévue » valent
 * l'occurrence ; « aujourd'hui » et « maintenant », l'horloge. Rend 1 jouée ; 0 rien (la base l'avait déjà faite, ou une
 * plus récente) ; −1 échouée : tout est annulé, puis une seconde transaction écrit l'échec et la marque (l'occurrence ne
 * se retente pas), *diag dit le motif ; −2 pas commencée (la base occupée, une migration refusée) : rien n'est écrit,
 * *diag dit pourquoi, l'occurrence reste à jouer. */
int machine_executer_echeance(Machine *m, Module *module, const char *cle, const char *occurrence, Chaine *sortie,
                              Diagnostic *diag);
/* Le dossier surveillé (3.54, grammaire § 23.8) : joue UNE arrivée, celle du fichier `chemin` (son nom, sa taille et sa
 * date de modification, « 2027-03-15T06:00:12Z », tels que le veilleur les a vus : ce qui l'identifie), pour l'échéance
 * `cle` (« quand un fichier arrive dans « à traiter » »), avec un module compilé par compilateur_mode_echeance(cle) :
 * comme une occurrence, les déclarations, l'état de départ, puis le bloc, dans une transaction ouverte en écriture dès le
 * début, où la marque « ce fichier est traité » se prend d'abord (grym_arrivee). Rend 1 traité ; 0 rien (la base le
 * connaissait déjà) ; −1 échoué : tout est annulé, puis une seconde transaction écrit l'échec et note le fichier échoué
 * (il ne sera pas repris) ; −2 pas commencé (la base occupée, une migration refusée) : rien n'est écrit. Le fichier n'est
 * jamais touché : ni déplacé, ni renommé, ni effacé. */
int machine_executer_arrivee(Machine *m, Module *module, const char *cle, const char *chemin, const char *nom,
                             long long taille, const char *modifie, Chaine *sortie, Diagnostic *diag);
/* Le tour d'un dossier surveillé (3.54), avant de jouer : dans une transaction, la naissance de l'échéance (la base ne la
 * connaît pas : chaque fichier listé est noté « connu », sans être traité, et l'échéance « née » au moment `maintenant`)
 * ou, pour chacun des n fichiers listés (son nom, sa taille, sa date de modification), s'il est déjà noté : connus[k].
 * Rend ECHEANCE_NAISSANCE, ECHEANCE_RIEN, −2 la base occupée par un autre programme, −1 et *erreur (à libérer). La marque
 * prise en jouant (machine_executer_arrivee) reste seule juge : ceci n'évite que des exécutions inutiles. */
int machine_arrivees_connues(Machine *m, const Module *module, const char *cle, time_t maintenant, size_t n,
                             const char *const *noms, const long long *tailles, const char *const *modifies,
                             unsigned char *connus, char **erreur);
/* La relève d'une messagerie (3.65, grammaire § 25.3). machine_messagerie : avec un module compilé par
 * compilateur_mode_echeance(cle) et compilateur_mode_messagerie(1), les déclarations, l'état de départ, puis l'expression
 * de la messagerie, relue à chaque relève : 1 et champs (le serveur, le compte, la clé de courriel ; à effacer puis libérer
 * par l'appelant) ; 0 et *diag (un champ absent ou vide, une base illisible). */
int machine_messagerie(Machine *m, Module *module, char *champs[3], Diagnostic *diag);
/* Avant de jouer, ce que la boîte contient (les n UID de cette UIDVALIDITY) : comme machine_arrivees_connues. Rend
 * ECHEANCE_NAISSANCE (la relève est neuve : chaque UID noté « connu »), ECHEANCE_FAUSSEE (la boîte a une autre UIDVALIDITY
 * que celle de la naissance : de même, une nouvelle naissance), ECHEANCE_RIEN et connus[k], −2 la base occupée, −1 et
 * *erreur (à libérer). */
int machine_courriels_connus(Machine *m, const Module *module, const char *cle, long long uidvalidite, size_t n,
                             const long long *uids, unsigned char *connus, char **erreur);
/* Joue UN courriel, ses octets tels que le serveur les rend, avec un module compilé par compilateur_mode_echeance(cle) :
 * comme une arrivée, la marque (grym_courriel) prise d'abord dans la transaction. Rend 1 traité ; 0 rien (déjà noté) ; −1
 * échoué : tout est annulé, puis l'échec s'écrit et le courriel est noté échoué (il ne sera pas repris), *diag dit le motif ;
 * un courriel qui ne se lit pas (vide) est noté échoué sans jouer le bloc ; −2 pas commencé (la base occupée). Rien n'est
 * écrit dans la boîte : le courriel y reste. */
int machine_executer_courriel(Machine *m, Module *module, const char *cle, long long uidvalidite, long long uid,
                              const char *octets, size_t taille, Chaine *sortie, Diagnostic *diag);
/* Ce qu'il y a à jouer à l'instant `maintenant` pour cette échéance (le rattrapage, echeance_a_jouer) : 1 et *occurrence,
 * la dernière due, une seule ; 0 rien (une échéance neuve, ou une marque faussée dans l'avenir, note sa dernière
 * occurrence passée comme faite, sans la jouer) ; −1 et *erreur (à libérer). */
int machine_echeance_due(Machine *m, const Module *module, const char *cle, time_t maintenant, char occurrence[17],
                         char **erreur);
/* Le veilleur (3.53, grammaire § 23.7) : comme machine_echeance_due, mais rend ce qui se passe, pour son journal :
 * ECHEANCE_A_JOUER et *occurrence ; ECHEANCE_NAISSANCE ou ECHEANCE_FAUSSEE et *occurrence, notée faite sans être jouée ;
 * ECHEANCE_RIEN ; −2 la base occupée par un autre programme (à redemander plus tard) ; −1 et *erreur (à libérer). */
int machine_echeance_a_faire(Machine *m, const Module *module, const char *cle, time_t maintenant, char occurrence[17],
                             char **erreur);
/* Après une exécution : 1 si elle n'a pas pu commencer parce qu'un autre programme tenait la base (3.53). */
int machine_base_occupee(const Machine *m);
/* Ce que le code accessible depuis le bloc depart (une échéance : son bloc, ou le bloc 0 de son module compilé en mode
 * échéance) demande et que l'interface de la machine ne sait pas faire : « elle envoie un courriel », « elle envoie sur
 * internet », « elle transcrit un son », « elle sépare les voix d'un son » ; NULL si rien ne manque. Lu dans le bytecode,
 * avant de jouer : la console (grym veiller) n'envoie ni courriel ni requête, et ne transcrit pas. */
const char *machine_echeance_manque(const Machine *m, const Module *module, size_t depart);
/* À l'ouverture (grym lancer) : les échecs d'échéances que la base n'a pas encore montrés passent à montrer, un texte
 * chacun, avant que le programme s'exécute ; ils sont alors notés montrés, dans sa transaction. */
void machine_montrer_echecs(Machine *m, void (*montrer)(void *contexte, const char *texte), void *contexte);

/* Le journal de l'hôte (3.143) : ce qui rate en arrière-plan sans arrêter le programme (le choix de langue qui ne se range
 * pas dans la base) y est dit, une ligne ; NULL : rien n'est dit. */
void machine_journal(Machine *m, void (*noter)(void *contexte, const char *texte), void *contexte);

/* Après une exécution ratée : ce qui a été annulé, à dire à l'utilisateur (§ 3.3), ou NULL
 * s'il n'y a rien à dire. À libérer. */
char *machine_annulation(const Machine *m, int interactif);

#endif
