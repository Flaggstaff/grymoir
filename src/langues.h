/* GrymoiR : les langues de l'interface (conception 7). Une table des mois, des jours et de quelques mots
 * pour quatre langues ; le français est celle du langage lui-même. */
#ifndef GRYM_LANGUES_H
#define GRYM_LANGUES_H

typedef enum { LANGUE_FRANCAIS = 0, LANGUE_ALLEMAND = 1, LANGUE_ITALIEN = 2, LANGUE_ANGLAIS = 3, LANGUE_AUCUNE = -1 } Langue;

Langue langue_par_nom(const char *nom);           /* « allemand » ou « de », insensible à la casse ; LANGUE_AUCUNE sinon */
const char *langue_nom(Langue l);                 /* « allemand » */
const char *langue_code(Langue l);                /* « de » */
const char *langue_autonyme(Langue l);            /* « Deutsch » : son nom dans sa propre langue, pour le choix de langue (3.143) */
const char *langue_mois(Langue l, int mois);      /* 1 à 12 ; NULL hors de cet intervalle */
const char *langue_jour(Langue l, int jour);      /* 0 = lundi … 6 = dimanche, comme jour_semaine() ; NULL sinon */

/* « vendredi 16 octobre 2026 » ; alloué, à libérer. Le premier du mois prend la forme de la langue (« 1er »). */
char *langue_date_en_lettres(Langue l, int jour_sem, int jour, int mois, int annee);

const char *langue_vrai(Langue l);
const char *langue_faux(Langue l);
const char *langue_absent(Langue l);

#endif
