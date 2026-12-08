/* GrymoiR : les messages de la machine qui atteignent l'utilisateur, dans la langue de session (conception 7, § 4.4 ;
 * grammaire 3.148). grym_dire et grym_echec_dire (déclarées dans texte.h, écrites ici) cherchent le fmt français exact
 * dans une table livrée avec GrymoiR ; un fmt absent rend le français nu ; l'affichage l'enveloppe (message_pour_affichage). */
#ifndef GRYM_MESSAGES_H
#define GRYM_MESSAGES_H

#include <stddef.h>

#include "langues.h"

/* La traduction livrée du fmt français exact dans la langue l ; NULL hors de la table, en français, ou pour une langue
 * inconnue. « {1} », « {2} » y désignent les arguments du fmt, dans l'ordre du français. */
const char *message_traduit(Langue l, const char *francais);

/* Ce que la couche d'affichage montre d'un motif (page servie, fenêtre Qt, console) : le motif tel quel s'il est traduit
 * ou si la langue est le français ; sinon le français sous l'enveloppe de la langue (« Fehler im Programm (Meldung für
 * den Entwickler): … »). traduit vient de grym_est_traduit(motif), lu là où l'échec se produit et gardé avec lui (la
 * machine, la colonne « traduit » d'un échec d'échéance). Alloué. */
char *message_pour_affichage(Langue l, const char *motif, int traduit);

/* Un texte cité dans un message, entre les guillemets de la langue : « texte » en français (exactement comme les fmt
 * français l'écrivent), „texte“ en allemand, «texte» en italien, “texte” en anglais. Alloué. */
char *message_citer(Langue l, const char *texte);

/* Remplit une traduction avec les arguments d'un fmt français (le fmt donne le type de chaque argument : %s %d %i %u %ld
 * %lu %zu %c %.*s, %% ne consomme rien). Le remplissage ne relit jamais ce qu'il a inséré. Alloué ; NULL si le fmt
 * porte une conversion que le remplissage ne connaît pas. Sert à grym_dire ; exposé pour les essais. */
char *message_composer(const char *francais, const char *traduction, ...);

/* 3.163 : les gabarits à trous du développeur (« la traduction de « , en {1}. » avec … », le texte suivant d'un courriel).
 * Un trou est « { », des chiffres, « } » ({0} compris, qu'aucune valeur ne remplit). message_remplir : le gabarit, où « {n} »
 * (1 ≤ n ≤ nb) devient valeurs[n − 1] ; tout autre « { » reste tel quel ; ce qui est inséré n'est jamais relu. Alloué.
 * message_trous : les numéros distincts des trous du gabarit, en ordre croissant, dans *numeros (alloué, à libérer ; NULL
 * accepté pour ne compter que) ; rend leur nombre. */
char *message_remplir(const char *gabarit, char *const *valeurs, int nb);
size_t message_trous(const char *gabarit, long **numeros);

#endif
