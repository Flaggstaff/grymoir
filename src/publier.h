/* GrymoiR : « grym publier » (3.57, grammaire § 24.5 à 24.8 ; plan : conceptions/3-web-public.md, patch 3). Un programme à
 * écrans et sa base deviennent un dossier de pages fixes : l'écran du site (index.html), les écrans qu'on atteint par ses
 * boutons (ecran/…), la page de chaque objet qu'une liste mène à sa fiche (<entité>/<identifiant>.html), la feuille de style,
 * la marque « .grym-site ». La base s'ouvre en lecture seule ; rien d'autre ne s'exécute que ce que les pages montrent. */
#ifndef GRYM_PUBLIER_H
#define GRYM_PUBLIER_H

#include "analyseur.h"

#include <stddef.h>

/* La limite haute de pages d'un site : au-delà, rien n'est écrit (GRYM_PAGES_AU_PLUS la change, pour les essais). */
#define PUBLICATION_PAGES_AU_PLUS 10000L

/* Publie le programme p (analysé, déjà vérifié publiable par site_impubliable, site_champs_sans_phrase et site_collisions)
 * depuis la base `base` (lecture seule ; mdp : son mot de passe si elle est chiffrée, ou NULL) dans `dossier`, qui doit être
 * absent ou vide. Tout s'écrit d'abord dans « dossier.provisoire », renommé à la fin ; un échec ne laisse rien. chemin : le
 * chemin du programme (son dossier est celui des fichiers qu'il lit). 1 et *pages, ou 0 et *erreur (à libérer). */
int publier_site(const Programme *p, const char *chemin, const char *base, const char *dossier, const char *mdp, size_t *pages,
                 char **erreur);

#endif
