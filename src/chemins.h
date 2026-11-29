/* GrymoiR : chemins et lecture des fichiers source utilisés (grammaire, § 21). */
#ifndef GRYM_CHEMINS_H
#define GRYM_CHEMINS_H

#include <stddef.h>
#include <stdio.h>

/* Ouvre un fichier dont le chemin est en UTF-8, comme fopen. Sous Windows, le chemin passe par l'API « large »
 * (_wfopen) : fopen y lirait le chemin dans le codage du système, et « C:\Users\Noé\données.grym » ne s'ouvrirait
 * pas. Ailleurs, c'est fopen. */
FILE *grym_fopen(const char *chemin, const char *mode);

/* Supprime un fichier dont le chemin est en UTF-8, comme remove. */
int grym_supprimer(const char *chemin);

/* Supprime un dossier VIDE (chemin en UTF-8), comme rmdir ; 0 si fait (3.57 : le dossier provisoire d'une publication). */
int grym_supprimer_dossier(const char *chemin);

/* Supprime le dossier `dossier` et tout ce qu'il contient (3.59) ; 0 si tout est parti. Sûre : un lien symbolique (sous
 * Windows, tout point d'analyse : lien, jonction) est supprimé lui-même, jamais suivi ; on ne sort jamais du dossier (POSIX :
 * descente par descripteurs, openat avec O_NOFOLLOW, jamais dans un autre système de fichiers monté dedans). `dossier`
 * lui-même doit être un vrai dossier, sinon -1 sans rien toucher. Une entrée qui résiste n'arrête pas les autres ; le
 * résultat est alors -1 et le dossier reste, avec ce qui a résisté. en_dernier (ou NULL) : un nom, à la racine du dossier,
 * supprimé seulement quand tout le reste est parti (la marque d'un site : un reste à moitié supprimé se reconnaît encore). */
int grym_supprimer_arbre(const char *dossier, const char *en_dernier);

/* Renomme un fichier (chemins en UTF-8), comme rename ; 0 si fait. */
int grym_renommer(const char *de, const char *vers);

/* Crée les dossiers qui manquent avant le dernier « / » de chemin (comme mkdir -p) ; 0 si tout existe ensuite. */
int grym_creer_dossiers(const char *chemin);

/* « ~/ » en tête : le dossier de l'utilisateur (HOME, ou USERPROFILE sous Windows). Rend une copie, à libérer. */
char *grym_chemin_utilisateur(const char *chemin);

/* Chemin absolu et normalisé d'un fichier existant (liens symboliques résolus), ou NULL. À libérer. */
char *chemin_absolu(const char *chemin);

/* Contenu entier d'un fichier, ou NULL s'il ne s'ouvre pas. À libérer. */
char *chemin_lire(const char *chemin, size_t *taille);

/* Vrai si le fichier existe et s'ouvre en lecture. */
int chemin_existe(const char *chemin);

/* Ce qu'on sait d'un fichier sans l'ouvrir (le dossier surveillé, 3.54) : sa sorte, sa taille en octets, sa date de
 * modification en secondes depuis le 1er janvier 1970 (UTC), et s'il est caché pour le système (Windows : l'attribut
 * caché ou système ; ailleurs, jamais : c'est le nom qui le dit). */
enum { ENTREE_AUTRE = 0, ENTREE_FICHIER = 1, ENTREE_DOSSIER = 2, ENTREE_LIEN = 3 };
typedef struct {
    char *nom;            /* en UTF-8, sans le dossier */
    int sorte;            /* ENTREE_… : un lien n'est jamais suivi */
    long long taille;
    long long modifie;
    int cache;
} EntreeDossier;

/* Les entrées d'un dossier (ni « . » ni « .. »), dans l'ordre du système : 1, *liste (à libérer par
 * grym_liberer_dossier) et *n ; 0 si le dossier ne s'ouvre pas (absent, illisible, ou ce n'est pas un dossier). POSIX :
 * opendir et lstat ; Windows : FindFirstFileW, les noms en UTF-8. Ne descend pas dans les sous-dossiers ; ne touche à
 * rien. */
int grym_lister_dossier(const char *dossier, EntreeDossier **liste, size_t *n);
void grym_liberer_dossier(EntreeDossier *liste, size_t n);

/* La sorte, la taille et la date de modification d'un fichier (comme une entrée de grym_lister_dossier, son nom en
 * moins) : 1 et *e ; 0 s'il n'existe pas. */
int grym_etat_fichier(const char *chemin, EntreeDossier *e);

/* Le nom du fuseau horaire de l'ordinateur, à la manière d'IANA (« Europe/Zurich ») : la variable TZ si elle en porte un,
 * sinon le lien /etc/localtime (macOS, Linux). NULL quand il ne se connaît pas ainsi (Windows, un TZ en règle POSIX, un
 * /etc/localtime qui est une copie). À libérer. (3.62 : lire un calendrier.) */
char *grym_fuseau_local(void);

#endif
