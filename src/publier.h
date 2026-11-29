/* GrymoiR : « grym publier » (3.57, grammaire § 24.5 à 24.8 ; republier : 3.59, § 24.10 ; plan : conceptions/3-web-public.md, patch 3). Un programme à
 * écrans et sa base deviennent un dossier de pages fixes : l'écran du site (index.html), les écrans qu'on atteint par ses
 * boutons (ecran/…), la page de chaque objet qu'une liste mène à sa fiche (<entité>/<identifiant>.html), la feuille de style,
 * la marque « .grym-site ». La base s'ouvre en lecture seule ; rien d'autre ne s'exécute que ce que les pages montrent. */
#ifndef GRYM_PUBLIER_H
#define GRYM_PUBLIER_H

#include "analyseur.h"

#include <stddef.h>

/* La limite haute de pages d'un site : au-delà, rien n'est écrit (GRYM_PAGES_AU_PLUS la change, pour les essais). */
#define PUBLICATION_PAGES_AU_PLUS 10000L

/* Ce que rend publier_site (3.59). */
enum {
    PUBLIER_ECHEC = 0,            /* rien n'est changé (*erreur dit pourquoi) */
    PUBLIER_NEUF = 1,             /* un site neuf, dans un dossier absent ou vide */
    PUBLIER_REPUBLIE = 2,         /* un site publié par grym (marqué), remplacé en entier */
    PUBLIER_REPUBLIE_RESTE = 3    /* remplacé, mais « dossier.ancien » ne s'est pas supprimé (*erreur : l'avertissement) */
};

/* Publie le programme p (analysé, déjà vérifié publiable par site_impubliable, site_champs_sans_phrase et site_collisions)
 * depuis la base `base` (lecture seule ; mdp : son mot de passe si elle est chiffrée, ou NULL) dans `dossier` : absent, vide,
 * ou un site déjà publié par grym (il porte la marque « .grym-site »), qui est alors remplacé (3.59). Tout s'écrit d'abord
 * dans « dossier.provisoire » ; puis l'ancien site devient « dossier.ancien », le provisoire prend sa place, l'ancien est
 * supprimé ; un échec ne laisse rien et l'ancien site reste en place. chemin : le chemin du programme (son dossier est celui
 * des fichiers qu'il lit). Rend PUBLIER_… et *pages ; *erreur (à libérer) : la raison d'un échec, ou l'avertissement de
 * PUBLIER_REPUBLIE_RESTE ; *avis (à libérer, ou NULL) : les restes d'une publication interrompue réglés avant de commencer,
 * une ligne chacun. */
int publier_site(const Programme *p, const char *chemin, const char *base, const char *dossier, const char *mdp, size_t *pages,
                 char **avis, char **erreur);

#endif
