/* Tests du noyau des langues (conception 7). */
#include "langues.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int total = 0, echecs = 0;

#define EGAL(a, b) do { total++; long va_ = (long)(a), vb_ = (long)(b); \
    if (va_ != vb_) { echecs++; printf("ECHEC ligne %d : %s = %ld, attendu %ld\n", __LINE__, #a, va_, vb_); } } while (0)

static void texte_egal(int ligne, const char *obtenu, const char *attendu, int liberer) {
    total++;
    if (!obtenu || strcmp(obtenu, attendu) != 0) {
        echecs++;
        printf("ECHEC ligne %d : « %s », attendu « %s »\n", ligne, obtenu ? obtenu : "(null)", attendu);
    }
    if (liberer) free((char *)obtenu);
}
#define TEXTE(a, b) texte_egal(__LINE__, (a), (b), 0)
#define TEXTE_ALLOUE(a, b) texte_egal(__LINE__, (a), (b), 1)

int main(void) {
    EGAL(langue_par_nom("Allemand"), LANGUE_ALLEMAND);
    EGAL(langue_par_nom("it"), LANGUE_ITALIEN);
    EGAL(langue_par_nom("ANGLAIS"), LANGUE_ANGLAIS);
    EGAL(langue_par_nom("fr"), LANGUE_FRANCAIS);
    EGAL(langue_par_nom("FRAN\xC3\x87" "AIS"), LANGUE_FRANCAIS);   /* « FRANÇAIS » */
    EGAL(langue_par_nom("fran\xC3\xA7" "ais"), LANGUE_FRANCAIS);
    EGAL(langue_par_nom("romanche"), LANGUE_AUCUNE);
    EGAL(langue_par_nom(NULL), LANGUE_AUCUNE);
    TEXTE(langue_nom(LANGUE_ALLEMAND), "allemand");
    TEXTE(langue_code(LANGUE_ALLEMAND), "de");
    /* 16.10.2026 est un vendredi (jour_sem 4) ; 1.10.2026 un jeudi (3) */
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_FRANCAIS, 4, 16, 10, 2026), "vendredi 16 octobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_FRANCAIS, 3, 1, 10, 2026), "jeudi 1er octobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ALLEMAND, 4, 16, 10, 2026), "Freitag, 16. Oktober 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ALLEMAND, 3, 1, 10, 2026), "Donnerstag, 1. Oktober 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ITALIEN, 4, 16, 10, 2026), "venerdì 16 ottobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ITALIEN, 3, 1, 10, 2026), "giovedì 1º ottobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ANGLAIS, 4, 16, 10, 2026), "Friday 16 October 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ANGLAIS, 3, 1, 10, 2026), "Thursday 1 October 2026");
    TEXTE(langue_mois(LANGUE_ALLEMAND, 3), "März");
    TEXTE(langue_jour(LANGUE_ITALIEN, 0), "lunedì");
    TEXTE(langue_jour(LANGUE_FRANCAIS, 6), "dimanche");
    TEXTE(langue_mois(LANGUE_FRANCAIS, 12), "décembre");
    EGAL(langue_mois(LANGUE_FRANCAIS, 0) == NULL, 1);
    EGAL(langue_jour(LANGUE_FRANCAIS, 7) == NULL, 1);
    TEXTE(langue_vrai(LANGUE_ALLEMAND), "wahr");
    TEXTE(langue_faux(LANGUE_ITALIEN), "falso");
    TEXTE(langue_absent(LANGUE_ANGLAIS), "absent");
    TEXTE(langue_absent(LANGUE_ALLEMAND), "fehlt");
    TEXTE(langue_absent(LANGUE_ITALIEN), "assente");
    TEXTE(langue_vrai(LANGUE_FRANCAIS), "vrai");

    printf("%d essais, %d échec(s)\n", total, echecs);
    return echecs ? 1 : 0;
}
