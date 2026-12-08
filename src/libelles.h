/* GrymoiR : les mots que GrymoiR écrit lui-même dans une interface (« Total », « Supprimer », « … : aucun »), traduits
 * dans les langues de l'application (grammaire 3.138, conception 7, étape 3). La table est livrée avec GrymoiR ; le
 * catalogue du développeur passe avant elle (la machine cherche d'abord le sien, voir libelle_affiche dans vm.c). */
#ifndef GRYM_LIBELLES_H
#define GRYM_LIBELLES_H

#include "langues.h"

/* La traduction livrée du mot français dans la langue l ; NULL hors de la table, en français, ou pour une langue inconnue.
 * Un gabarit garde « {1} » à la place du libellé qu'il entoure : « {1} : aucun » → « {1}: keine ». */
const char *libelle_livre(Langue l, const char *francais);

/* Les libellés que GrymoiR déduit des noms, en français : la clé du catalogue (3.138). La machine les affiche, « grym
 * textes » les liste ; l'un et l'autre les calculent ici, pour qu'ils ne divergent jamais. Alloués. */
char *libelle_capitale(const char *nom);                          /* « numéro rcc » → « Numéro RCC » (les sigles, § 2.4) */
char *libelle_pluriel(const char *nom, const char *declare);      /* « séance » → « séances » ; declare : le pluriel écrit */
char *libelle_de_creation(const char *nom, int feminin);          /* « Nouvelle séance », « Nouvel achat », « Nouveau client » */

#endif
