/* GrymoiR : le site (3.55, grammaire § 24). « Le site montre l'écran des œuvres. » désigne l'écran d'accueil d'un site publié.
 * Rien ne se publie encore : ce module ne fait que lire l'arbre d'un programme analysé et dire, pour chaque élément ou
 * événement d'un écran atteint depuis l'accueil, ce qu'une page fixe ne saurait pas montrer. Il ne touche ni la base, ni la
 * machine, ni un fichier. Plan : conceptions/3-web-public.md, § 3.3. */
#ifndef GRYM_SITE_H
#define GRYM_SITE_H

#include "analyseur.h"

typedef struct {
    const char *fichier;   /* le fichier utilisé où se trouve l'élément (emprunté au programme), NULL : le fichier analysé */
    int ligne, colonne;
    char *message;         /* « L'écran de saisie ne se publie pas : … » ; à libérer par site_liberer */
} AvertissementSite;

/* L'écran que « Le site montre l'écran … » désigne, tel que P_ECRAN le nomme (« des œuvres »), ou NULL sans la phrase. */
const char *site_ecran(const Programme *p);

/* Ce qu'une page fixe ne sait pas montrer, dans l'écran du site et dans ceux qu'on atteint par un bouton dont l'événement
 * est exactement « Ouvrir l'écran X. », triés par position. Sans la phrase : aucun. Une fonction pure : le programme n'est
 * pas modifié, rien ne s'exécute. Rend le nombre d'avertissements ; *sortie est à libérer par site_liberer. */
size_t site_impubliable(const Programme *p, AvertissementSite **sortie);
void site_liberer(AvertissementSite *a, size_t n);

#endif
