/* GrymoiR : l'interface par le navigateur, servie en local (v2.0-a).
 * Spécification : docs/v2.md (révision 0.7), § 4, § 5 et § 9 ; docs/vm.md, § 13 ; docs/web.md, § 3 et § 5.
 *
 * Le serveur n'écoute que pendant une question, et à la fin du programme pour servir la page finale.
 * Tout le traitement HTTP passe par un transport : des prises réseau pour `grym servir`, une liste de
 * requêtes pour les tests.
 */
#ifndef GRYM_SERVEUR_H
#define GRYM_SERVEUR_H

#include "interface.h"
#include "texte.h"

#include <stddef.h>

/* Une requête brute (en-têtes et corps), ou NULL : plus rien ; *interrompu : Ctrl+C pendant l'attente. */
typedef struct {
    void *contexte;
    char *(*recevoir)(void *contexte, size_t *taille, int *interrompu);
    void (*envoyer)(void *contexte, const char *donnees, size_t taille);
} Transport;

typedef struct Serveur Serveur;

/* Serveur de test : port et jeton fixés, requêtes fournies par le transport. */
Serveur *serveur_creer(int port, const char *jeton, const char *titre, Transport t);
/* 3.66 : l'adresse d'accueil de la session (« /?jeton=… », ou « / » derrière --public), que l'aiguilleur lui donne par
 * GRYM_ACCUEIL ; avec elle, chaque page annonce un manifeste (/manifeste), pour l'écran d'accueil d'un téléphone. */
void serveur_accueil(Serveur *s, const char *adresse);

/* Serveur réel : écoute sur 127.0.0.1 (port 0 : choisi par le système), jeton tiré au hasard.
 * NULL et *erreur en cas d'échec. */
Serveur *serveur_ouvrir(int port, const char *titre, char **erreur);

void serveur_fermer(Serveur *s);

/* « La base est chiffrée. » (2.37) : le mot de passe, demandé par une page (nouveau : choisi puis confirmé) ; une copie
 * à libérer, ou NULL. Pour machine_demande_mot_de_passe, le serveur en contexte. */
char *serveur_demander_mot_de_passe(void *serveur, int nouveau);

/* Les échecs d'échéances que la base n'a pas encore montrés (3.64, grammaire § 23.9) : à donner à machine_montrer_echecs,
 * le serveur en contexte. Chacun s'écrit en tête de la première page servie ensuite, une fois. */
void serveur_montrer_echec(void *serveur, const char *texte);

/* « http://127.0.0.1:PORT/?jeton=… » : l'adresse à ouvrir. */
const char *serveur_adresse(const Serveur *s);

/* L'interface à donner à la machine (machine_interface). */
Interface serveur_interface(Serveur *s);
/* La machine que sert le serveur (3.138) : ses pages cherchent « Affichage » comme elle (catalogue du développeur, table
 * livrée, français ; machine_libelle_affiche). Elle doit vivre jusqu'à serveur_terminer compris. Sans elle : la table livrée. */
struct Machine;
void serveur_machine(Serveur *s, const struct Machine *m);

/* Fin du programme : ce qui reste à afficher, puis l'erreur éventuelle et ce qui a été annulé (NULL si
 * tout s'est bien passé). Sert la page finale une fois, puis rend la main. */
void serveur_terminer(Serveur *s, Chaine *sortie, const char *erreur, const char *annulation);

/* La publication (3.56, grammaire § 24) : la page FIXE d'un écran, rendue comme celle de `grym servir` mais sans formulaire,
 * sans champ caché, sans jeton, sans script, sans bouton qui poste, sans fil ni affichage. Les adresses viennent de
 * l'appelant ; chaque rappel rend une adresse à libérer, ou NULL :
 * - adresse_fichier : « style.css » (la feuille commune, sans octets), « places » (la feuille des positions libres de
 *   l'écran : ses octets, type « text/css »), « logo », « signature », « image » (le fichier de l'élément `element` : une
 *   image, un son, ou tout autre fichier d'une fiche, type NULL), « police » (la police du thème, pour la feuille commune,
 *   serveur_feuille) ; octets et taille : son contenu (3.58), type : son type MIME, ou NULL s'il n'est ni image, ni son,
 *   ni feuille, ni police ; nom : le nom du fichier, s'il en a un (sinon NULL). NULL : rien n'est lié.
 * - adresse_bouton : le lien d'un bouton ; NULL : le bouton est omis de la page (« Fermer l'écran. », un bouton qui
 *   ferait autre chose qu'ouvrir une page).
 * - adresse_ligne : le lien d'une ligne de liste vers la page de son objet (id, entité) ; NULL : la ligne reste du texte.
 * - pied (3.58, facultatif) : le texte du pied de la page (« Publié le 29.11.2026 »), demandé au moment de la rendre, une
 *   fois ce que la page montre calculé ; NULL : pas de pied. */
typedef struct {
    void *contexte;
    char *(*adresse_fichier)(void *contexte, const char *quoi, size_t element, const unsigned char *octets, size_t taille,
                             const char *type, const char *nom);
    char *(*adresse_bouton)(void *contexte, size_t element, const ElementEcran *bouton);
    char *(*adresse_ligne)(void *contexte, size_t element, size_t ligne, long id, const char *entite);
    char *(*pied)(void *contexte);
} OptionsPage;

/* L'interface de la machine en mode publication (machine_mode_publication) : celle du navigateur, sauf qu'aucune question ne
 * se pose et que l'attente d'un écran rend la main aussitôt, sans événement, après avoir rendu sa page fixe avec `o` (qui
 * doit vivre jusque-là). Les objets des lignes arrivent par serveur_identifiants, que l'appelant branche sur la machine. */
Interface serveur_interface_publication(Serveur *s, const OptionsPage *o);
/* La page fixe du dernier écran photographié (à libérer), ou NULL si aucun écran n'a attendu. */
char *serveur_page_publiee(Serveur *s);
/* La feuille de style telle que « /style.css » la sert, le thème du programme appliqué (3.57 : « style.css » du site) ; la
 * police du thème à l'adresse que donne o (« police », 3.58), au lieu de « /police ». */
char *serveur_feuille(const Serveur *s, const OptionsPage *o);
/* Les objets des lignes d'une liste, pour leurs liens : à donner à machine_identifiants (le contexte est le serveur). */
void serveur_identifiants(void *serveur, size_t element, const long *ids, const char *const *entites, size_t n);

/* Thème (docs/web.md, § 2.2) : la couleur d'un jeton (« fond », « accent »…) en mode clair ou sombre, pour un
 * rang de la palette ; NULL si le jeton est inconnu. Le nom d'une couleur de la palette (« bleue »), ou NULL. */
const char *serveur_jeton(int sombre, int accent, const char *nom);
const char *serveur_palette(int accent);

#endif
