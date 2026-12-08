/* GrymoiR : les langues de l'interface (conception 7). Voir langues.h. */
#include "langues.h"

#include "texte.h"

#include <ctype.h>
#include <stddef.h>
#include <string.h>

#define NB_LANGUES 4

static const char *const NOMS[NB_LANGUES] = { "français", "allemand", "italien", "anglais" };
static const char *const CODES[NB_LANGUES] = { "fr", "de", "it", "en" };

static const char *const MOIS[NB_LANGUES][12] = {
    { "janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août",
      "septembre", "octobre", "novembre", "décembre" },
    /* non relu par un locuteur (conception 7, § 9.7) */
    { "Januar", "Februar", "März", "April", "Mai", "Juni", "Juli", "August",
      "September", "Oktober", "November", "Dezember" },
    /* non relu par un locuteur (conception 7, § 9.7) */
    { "gennaio", "febbraio", "marzo", "aprile", "maggio", "giugno", "luglio", "agosto",
      "settembre", "ottobre", "novembre", "dicembre" },
    /* non relu par un locuteur (conception 7, § 9.7) */
    { "January", "February", "March", "April", "May", "June", "July", "August",
      "September", "October", "November", "December" },
};

static const char *const JOURS[NB_LANGUES][7] = {
    { "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi", "dimanche" },
    /* non relu par un locuteur (conception 7, § 9.7) */
    { "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag" },
    /* non relu par un locuteur (conception 7, § 9.7) */
    { "lunedì", "martedì", "mercoledì", "giovedì", "venerdì", "sabato", "domenica" },
    /* non relu par un locuteur (conception 7, § 9.7) */
    { "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday" },
};

/* non relu par un locuteur (conception 7, § 9.7) */
static const char *const VRAI[NB_LANGUES]   = { "vrai", "wahr", "vero", "true" };
static const char *const FAUX[NB_LANGUES]   = { "faux", "falsch", "falso", "false" };
static const char *const ABSENT[NB_LANGUES] = { "absent", "fehlt", "assente", "absent" };

static int valide(Langue l) { return l >= 0 && l < NB_LANGUES; }

/* Minuscule d'un octet, et d'un octet qui suit 0xC3 (lettres accentuées latines, U+00C0 à U+00DE : « Ç » devient « ç »). */
static int plie(int c, int apres_c3) {
    if (apres_c3) return c >= 0x80 && c <= 0x9E && c != 0x97 ? c + 0x20 : c;
    return tolower(c);
}

static int egal_sans_casse(const char *a, const char *b) {
    int ca3 = 0, cb3 = 0;
    for (; *a && *b; a++, b++) {
        if (plie((unsigned char)*a, ca3) != plie((unsigned char)*b, cb3)) return 0;
        ca3 = (unsigned char)*a == 0xC3;
        cb3 = (unsigned char)*b == 0xC3;
    }
    return *a == *b;
}

Langue langue_par_nom(const char *nom) {
    if (!nom) return LANGUE_AUCUNE;
    for (int k = 0; k < NB_LANGUES; k++)
        if (egal_sans_casse(nom, CODES[k]) || egal_sans_casse(nom, NOMS[k])) return (Langue)k;
    /* « français » sans cédille, tel qu'on le tape au clavier */
    if (egal_sans_casse(nom, "francais")) return LANGUE_FRANCAIS;
    return LANGUE_AUCUNE;
}

const char *langue_nom(Langue l) { return valide(l) ? NOMS[l] : NULL; }
const char *langue_code(Langue l) { return valide(l) ? CODES[l] : NULL; }

/* 3.143 : chacune écrite dans sa langue, pour qu'on retrouve la sienne sans la lire dans une autre (conception 7, § 9.2). */
static const char *const AUTONYMES[4] = { "Français", "Deutsch", "Italiano", "English" };
const char *langue_autonyme(Langue l) { return valide(l) ? AUTONYMES[l] : NULL; }

const char *langue_mois(Langue l, int mois) {
    return valide(l) && mois >= 1 && mois <= 12 ? MOIS[l][mois - 1] : NULL;
}

const char *langue_jour(Langue l, int jour) {
    return valide(l) && jour >= 0 && jour <= 6 ? JOURS[l][jour] : NULL;
}

char *langue_date_en_lettres(Langue l, int jour_sem, int jour, int mois, int annee) {
    const char *js = langue_jour(l, jour_sem), *m = langue_mois(l, mois);
    if (!js || !m) return NULL;
    switch (l) {
    case LANGUE_ALLEMAND:
        return grym_formater("%s, %d. %s %d", js, jour, m, annee);
    case LANGUE_ITALIEN:
        return jour == 1 ? grym_formater("%s 1º %s %d", js, m, annee) : grym_formater("%s %d %s %d", js, jour, m, annee);
    case LANGUE_ANGLAIS:
        return grym_formater("%s %d %s %d", js, jour, m, annee);
    default:
        return jour == 1 ? grym_formater("%s 1er %s %d", js, m, annee) : grym_formater("%s %d %s %d", js, jour, m, annee);
    }
}

const char *langue_vrai(Langue l) { return VRAI[valide(l) ? l : 0]; }
const char *langue_faux(Langue l) { return FAUX[valide(l) ? l : 0]; }
const char *langue_absent(Langue l) { return ABSENT[valide(l) ? l : 0]; }
