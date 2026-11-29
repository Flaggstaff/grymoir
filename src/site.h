/* GrymoiR : le site (3.55, grammaire § 24). « Le site montre l'écran des œuvres. » désigne l'écran d'accueil d'un site publié.
 * Ce module ne fait que lire l'arbre d'un programme analysé et dire, pour chaque élément ou événement d'un écran atteint
 * depuis l'accueil, ce qu'une page fixe ne saurait pas montrer ; et (3.57) les adresses et les refus que `grym publier`
 * (src/publier.c) applique. Il ne touche ni la base, ni la machine, ni un fichier. Plan : conceptions/3-web-public.md, § 3.3. */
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

/* --- La publication (3.57, § 24.5 à 24.8) : des fonctions pures, que `grym publier` (src/publier.c) appelle. --- */

/* Le nom de fichier d'un écran (ecran : 1, sans la préposition de tête : « des compositeurs d'ici » donne
 * « compositeurs-d-ici ») ou d'une entité (« œuvre » donne « oeuvre ») : ASCII, minuscules, chiffres, tirets ; jamais vide,
 * jamais « . » ni « / ». À libérer. */
char *site_nom_de_fichier(const char *nom, int ecran);
/* L'écran qu'ouvre le bouton « bouton » de l'écran « ecran », si son événement est exactement « Ouvrir l'écran X. » : X
 * (emprunté au programme) ; NULL sinon (« Fermer l'écran. », pas d'événement). */
const char *site_cible_bouton(const Programme *p, const char *ecran, const char *bouton);
/* Une ligne de l'entité `entite` (ou d'une héritière) choisie dans l'écran mène-t-elle à la fiche de son objet (« Quand on
 * choisit … : Ouvrir la fiche de … ») ? */
int site_ouvre_fiche(const Programme *p, const char *ecran, const char *entite);
/* Les phrases « Le site (ne) montre (pas) le … du … » : entités, champs (empruntés au programme) et montres (1 : montré, 0 :
 * caché), à libérer par free ; rend leur nombre. */
size_t site_phrases(const Programme *p, const char ***entites, const char ***champs, unsigned char **montres);
/* Les champs courriel, téléphone, fichier, image ou son, sans leur phrase, d'une entité dont un objet se montre (une liste d'un
 * écran atteint, une fiche) : un refus par champ, qui donne les deux phrases. À libérer par site_liberer. */
size_t site_champs_sans_phrase(const Programme *p, AvertissementSite **sortie);
/* Deux écrans, ou deux entités, qui auraient la même adresse ; une entité dont le dossier serait « ecran/ ». */
size_t site_collisions(const Programme *p, AvertissementSite **sortie);

#endif
