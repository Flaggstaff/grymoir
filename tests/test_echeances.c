/* Le calendrier des échéances (3.51, grammaire § 23) : src/echeances.c doit rendre, pour chaque sorte d'échéance, la
 * dernière occurrence due et la prochaine ; en heure murale d'abord (du calcul pur, le même partout), puis selon
 * l'horloge du système, sous TZ=Europe/Zurich, aux deux changements d'heure de 2026. Une propriété est vérifiée en boucle
 * sur des milliers d'instants tirés d'un générateur à graine fixe : dernière ≤ instant < prochaine, et la prochaine de la
 * dernière est la prochaine de l'instant.
 *
 * Sous Windows, ni setenv ni la base des fuseaux : les essais à l'heure exacte du système sont sautés, la propriété est
 * vérifiée dans le fuseau de la machine. Sans /usr/share/zoneinfo/Europe/Zurich, la partie suisse est sautée et le dit. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200112L
#endif
#include "echeances.h"
#include "arbre.h"
#include "date.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int total, echecs;

static Moment M(int a, int mo, int j, int h, int mi) {
    Moment m = { 0, 0 };
    m.jour = date_jours(a, mo, j);
    m.minute = h * 60 + mi;
    return m;
}

/* « 15.03.2027 07:00 » */
static void ecrire(Moment m, char *s, size_t n) {
    int a, mo, j;
    date_civile(m.jour, &a, &mo, &j);
    snprintf(s, n, "%02d.%02d.%04d %02d:%02d", j, mo, a, m.minute / 60, m.minute % 60);
}

static void egal(int ligne, const char *quoi, int ok, Moment obtenu, const char *attendu) {
    char s[40] = "(rien)";
    if (ok) ecrire(obtenu, s, sizeof s);
    total++;
    if (!ok || strcmp(s, attendu) != 0) {
        echecs++;
        printf("ÉCHEC (ligne %d) : %s : attendu « %s », obtenu « %s »\n", ligne, quoi, attendu, s);
    }
}

static void vrai(int ligne, const char *quoi, int ok) {
    total++;
    if (!ok) {
        echecs++;
        printf("ÉCHEC (ligne %d) : %s\n", ligne, quoi);
    }
}

static Echeance E(int sorte, int minute, int valeur) {
    Echeance e;
    e.sorte = sorte;
    e.minute = minute;
    e.valeur = valeur;
    return e;
}

/* En heure murale : la dernière et la prochaine à t. */
static void murale(int ligne, Echeance e, Moment t, const char *derniere, const char *prochaine) {
    Moment r = { 0, 0 };
    int ok = echeance_derniere_murale(&e, t, &r);
    egal(ligne, "dernière", ok, r, derniere);
    ok = echeance_prochaine_murale(&e, t, &r);
    egal(ligne, "prochaine", ok, r, prochaine);
}

static void cle(int ligne, const char *texte, int sorte, int minute, int valeur) {
    Echeance e = E(0, 0, 0);
    const int ok = echeance_lire_cle(texte, &e);
    total++;
    if (!ok || e.sorte != sorte || e.minute != minute || e.valeur != valeur) {
        echecs++;
        printf("ÉCHEC (ligne %d) : la clé « %s » : attendu %d, %d, %d ; obtenu %s %d, %d, %d\n", ligne, texte, sorte, minute,
               valeur, ok ? "" : "(refusée)", e.sorte, e.minute, e.valeur);
    }
}

static void cle_refusee(int ligne, const char *texte) {
    Echeance e;
    vrai(ligne, texte, !echeance_lire_cle(texte, &e));
}

/* Un générateur à graine fixe (congruentiel, constantes de Knuth) : les mêmes tirages partout. */
static unsigned long long graine = 20261128ULL;
static unsigned long tirer(unsigned long n) {
    graine = graine * 6364136223846793005ULL + 1442695040888963407ULL;
    return (unsigned long)((graine >> 33) % n);
}

static Echeance au_hasard(void) {
    static const int MIN[] = { 1, 2, 3, 4, 5, 6, 10, 12, 15, 20, 30 }, HEU[] = { 2, 3, 4, 6, 8, 12 };
    const int sorte = (int)tirer(7) + 1;
    /* des heures rondes (et 2:30, au cœur des changements d'heure) plus souvent que les autres */
    const int minute = tirer(3) == 0 ? (int)tirer(1440) : tirer(2) ? (int)tirer(24) * 60 : 150;
    switch (sorte) {
    case ECHEANCE_JOUR: case ECHEANCE_OUVRABLE: return E(sorte, minute, 0);
    case ECHEANCE_SEMAINE: return E(sorte, minute, (int)tirer(7) + 1);
    case ECHEANCE_HEURE: return E(sorte, -1, 0);
    case ECHEANCE_MINUTES: return E(sorte, -1, MIN[tirer(11)]);
    case ECHEANCE_HEURES: return E(sorte, -1, HEU[tirer(6)]);
    default: return E(sorte, minute, (int)tirer(31) + 1);
    }
}

/* La référence, écrite autrement : « ce moment est-il une occurrence ? », puis une recherche pas à pas. */
static int jour_semaine(long jour) {   /* 0 lundi … 6 dimanche ; le 1er janvier 1970 était un jeudi */
    const long r = (jour + 3) % 7;
    return (int)(r < 0 ? r + 7 : r);
}
static int dernier_jour_du_mois(long jour) {
    int a, mo, j;
    date_civile(jour, &a, &mo, &j);
    return (int)(date_jours(mo == 12 ? a + 1 : a, mo == 12 ? 1 : mo + 1, 1) - date_jours(a, mo, 1));
}
static int est_occurrence(const Echeance *e, Moment m) {
    int a, mo, j;
    switch (e->sorte) {
    case ECHEANCE_JOUR: return m.minute == e->minute;
    case ECHEANCE_OUVRABLE: return m.minute == e->minute && jour_semaine(m.jour) < 5;
    case ECHEANCE_SEMAINE: return m.minute == e->minute && jour_semaine(m.jour) == e->valeur - 1;
    case ECHEANCE_HEURE: return m.minute % 60 == 0;
    case ECHEANCE_MINUTES: return m.minute % e->valeur == 0;
    case ECHEANCE_HEURES: return m.minute % (60 * e->valeur) == 0;
    default:
        date_civile(m.jour, &a, &mo, &j);
        return m.minute == e->minute && j == (e->valeur < dernier_jour_du_mois(m.jour) ? e->valeur : dernier_jour_du_mois(m.jour));
    }
}
static Moment reference_derniere(const Echeance *e, Moment t) {
    if (e->sorte >= ECHEANCE_HEURE && e->sorte <= ECHEANCE_HEURES) {
        while (!est_occurrence(e, t)) {
            if (--t.minute < 0) { t.minute = 1439; t.jour--; }
        }
        return t;
    }
    if (t.minute < e->minute) t.jour--;
    t.minute = e->minute;
    while (!est_occurrence(e, t)) t.jour--;
    return t;
}

#ifndef _WIN32   /* utc() et systeme() ne servent qu'aux heures exactes du système, sautées sous Windows */
/* L'instant d'un moment UTC, à la seconde (time_t compte les secondes depuis 1970 sur les systèmes visés). */
static time_t utc(int a, int mo, int j, int h, int mi) {
    return (time_t)((date_jours(a, mo, j) * 1440LL + h * 60 + mi) * 60);
}

/* Selon l'horloge du système : l'occurrence et l'heure locale où elle se joue. */
static void systeme(int ligne, Echeance e, time_t t, int prochaine, const char *occurrence, const char *jouee) {
    Moment o = { 0, 0 }, l = { 0, 0 };
    time_t joue = 0;
    const int ok = prochaine ? echeance_prochaine(&e, t, &o, &joue) : echeance_derniere(&e, t, &o, &joue);
    egal(ligne, prochaine ? "prochaine (occurrence)" : "dernière (occurrence)", ok, o, occurrence);
    const int ok2 = ok && moment_local(joue, &l);
    egal(ligne, prochaine ? "prochaine (jouée à)" : "dernière (jouée à)", ok2, l, jouee);
}
#endif

/* La propriété, selon l'horloge du système, sur n instants autour de centre (± etendue secondes). */
static void propriete_systeme(int n, time_t centre, long etendue, const char *fuseau) {
    int rates = 0;
    for (int k = 0; k < n; k++) {
        Echeance e = au_hasard();
        const time_t t = centre + (time_t)((long)tirer((unsigned long)(2 * etendue)) - etendue);
        Moment d, p, p2, d2;
        time_t jd = 0, jp = 0, jp2 = 0, jd2 = 0;
        int ok = echeance_derniere(&e, t, &d, &jd) && echeance_prochaine(&e, t, &p, &jp);
        ok = ok && jd <= t && t < jp;
        ok = ok && echeance_prochaine(&e, jd, &p2, &jp2) && moment_comparer(p, p2) == 0 && jp == jp2;
        ok = ok && echeance_derniere(&e, jp, &d2, &jd2) && moment_comparer(d2, p) == 0;
        if (!ok && rates++ < 5) {
            char s[40];
            Moment l = { 0, 0 };
            if (moment_local(t, &l)) ecrire(l, s, sizeof s); else strcpy(s, "?");
            printf("ÉCHEC : propriété (%s) : échéance %d, %d, %d à %s (instant %lld)\n", fuseau, e.sorte, e.minute, e.valeur, s,
                   (long long)t);
        }
    }
    total++;
    if (rates) {
        echecs++;
        printf("ÉCHEC : propriété (%s) : %d instants sur %d\n", fuseau, rates, n);
    }
}

int main(void) {
    char s[64];

    /* La clé, que le compilateur met après « \x01échéance » (src/arbre.c, echeance_phrase) */
    cle(__LINE__, "chaque jour à 07:00", ECHEANCE_JOUR, 420, 0);
    cle(__LINE__, "chaque jour ouvrable à 07:00", ECHEANCE_OUVRABLE, 420, 0);
    cle(__LINE__, "chaque mardi à 08:00", ECHEANCE_SEMAINE, 480, 2);
    cle(__LINE__, "chaque dimanche à 23:59", ECHEANCE_SEMAINE, 1439, 7);
    cle(__LINE__, "chaque heure", ECHEANCE_HEURE, -1, 0);
    cle(__LINE__, "toutes les minutes", ECHEANCE_MINUTES, -1, 1);
    cle(__LINE__, "toutes les 15 minutes", ECHEANCE_MINUTES, -1, 15);
    cle(__LINE__, "toutes les 2 heures", ECHEANCE_HEURES, -1, 2);
    cle(__LINE__, "le 1er de chaque mois à 06:00", ECHEANCE_MOIS, 360, 1);
    cle(__LINE__, "le 31 de chaque mois à 00:00", ECHEANCE_MOIS, 0, 31);
    cle_refusee(__LINE__, "chaque jour à 7:00");
    cle_refusee(__LINE__, "Chaque jour à 07:00");
    cle_refusee(__LINE__, "chaque jour à 24:00");
    cle_refusee(__LINE__, "chaque jour à 07:60");
    cle_refusee(__LINE__, "chaque jour à 07:00 ");
    cle_refusee(__LINE__, "toutes les 7 minutes");
    cle_refusee(__LINE__, "toutes les 1 minutes");
    cle_refusee(__LINE__, "toutes les 60 minutes");
    cle_refusee(__LINE__, "toutes les 5 heures");
    cle_refusee(__LINE__, "le 32 de chaque mois à 06:00");
    cle_refusee(__LINE__, "le 1 de chaque mois à 06:00");
    cle_refusee(__LINE__, "le 0 de chaque mois à 06:00");
    cle_refusee(__LINE__, "");
    {   /* le dossier surveillé (3.54) : sa clé se lit, sorte 8, sans calendrier ; avant la 3.54, elle était refusée */
        Echeance e;
        Moment o;
        vrai(__LINE__, "clé d'arrivée lue", echeance_lire_cle("quand un fichier arrive dans « à traiter »", &e) && e.sorte == ECHEANCE_ARRIVEE);
        vrai(__LINE__, "aucune occurrence au calendrier", !echeance_valide(&e) && !echeance_derniere(&e, 0, &o, NULL)
                                                         && !echeance_prochaine(&e, 0, &o, NULL));
        char *d = echeance_dossier_de_cle("quand un fichier arrive dans « ~/Documents/à traiter »");
        vrai(__LINE__, "le dossier de la clé", d && !strcmp(d, "~/Documents/à traiter"));
        free(d);
        vrai(__LINE__, "une clé au temps n'a pas de dossier", echeance_dossier_de_cle("chaque jour à 07:00") == NULL);
        cle_refusee(__LINE__, "quand un fichier arrive dans « »");
        cle_refusee(__LINE__, "quand un fichier arrive dans « a");
        char t[21];
        instant_iso_utc(0, t);
        vrai(__LINE__, "1970 en UTC", !strcmp(t, "1970-01-01T00:00:00Z"));
        instant_iso_utc(1805094012LL, t);
        vrai(__LINE__, "une date de modification en UTC", !strcmp(t, "2027-03-15T07:00:12Z"));
        vrai(__LINE__, "caché", arrivee_nom_ignore(".DS_Store") && arrivee_nom_ignore(".x") && arrivee_nom_ignore("~$lettre.docx"));
        vrai(__LINE__, "en cours", arrivee_nom_ignore("film.part") && arrivee_nom_ignore("a.CRDOWNLOAD") && arrivee_nom_ignore("b.tmp")
                                   && arrivee_nom_ignore("Thumbs.db") && arrivee_nom_ignore("desktop.ini"));
        vrai(__LINE__, "ordinaire", !arrivee_nom_ignore("entretien.wav") && !arrivee_nom_ignore("a.partition") && !arrivee_nom_ignore("~a.txt"));
    }
    {   /* la relève d'une messagerie (3.65) : sa clé se lit, sorte 9, sans calendrier ; son échec se dit */
        Echeance e;
        Moment o;
        const char *k = "quand un courriel arrive dans la messagerie du cabinet conservé";
        vrai(__LINE__, "clé de relève lue", echeance_lire_cle(k, &e) && e.sorte == ECHEANCE_COURRIEL);
        vrai(__LINE__, "aucune occurrence au calendrier", !echeance_valide(&e) && !echeance_derniere(&e, 0, &o, NULL));
        char *m = echeance_messagerie_de_cle(k);
        vrai(__LINE__, "la messagerie de la clé", m && !strcmp(m, "du cabinet conservé"));
        free(m);
        vrai(__LINE__, "une clé au temps n'a pas de messagerie", echeance_messagerie_de_cle("chaque jour à 07:00") == NULL);
        cle_refusee(__LINE__, "quand un courriel arrive dans la messagerie ");
        char *p = echeance_phrase_de_cle(k);
        vrai(__LINE__, "sa phrase est sa clé", !strcmp(p, k));
        free(p);
        char *t = echeance_texte_echec(k, "« rate », de a@b.ch", "Division par zéro.", NULL, 32);
        vrai(__LINE__, "son échec", !strcmp(t, "Le courriel « rate », de a@b.ch, reçu dans la messagerie du cabinet conservé, a "
                                               "échoué : Division par zéro (ligne 32). Rien n'a été écrit."));
        free(t);
    }
    {   /* chaque échéance que l'analyseur accepte : sa clé se relit, et redonne les mêmes paramètres */
        int rates = 0, n = 0;
        for (int sorte = 1; sorte <= 7; sorte++)
            for (int v = 0; v <= 31; v++)
                for (int minute = -1; minute < 1440; minute += (minute < 0 ? 1 : 7)) {
                    Echeance e = E(sorte, minute, v);
                    int juste;
                    switch (sorte) {
                    case 1: case 2: juste = minute >= 0 && v == 0; break;
                    case 3: juste = minute >= 0 && v >= 1 && v <= 7; break;
                    case 4: juste = minute < 0 && v == 0; break;
                    case 5: juste = minute < 0 && v > 0 && v < 60 && 60 % v == 0; break;
                    case 6: juste = minute < 0 && v > 1 && v < 24 && 24 % v == 0; break;
                    default: juste = minute >= 0 && v >= 1 && v <= 31;
                    }
                    if (echeance_valide(&e) != juste) { if (rates++ < 5) printf("ÉCHEC : valide(%d, %d, %d)\n", sorte, minute, v); continue; }
                    if (!juste) continue;
                    n++;
                    char *k = echeance_phrase(sorte, minute, v, 1);
                    Echeance r = E(0, 0, 0);
                    if (!echeance_lire_cle(k, &r) || r.sorte != sorte || r.minute != minute || r.valeur != v)
                        if (rates++ < 5) printf("ÉCHEC : la clé « %s » ne se relit pas\n", k);
                    free(k);
                }
        total++;
        if (rates || n < 1000) { echecs++; printf("ÉCHEC : relecture des clés : %d ratées, %d relues\n", rates, n); }
    }

    /* En heure murale, chaque sorte. Le 28.11.2026 est un samedi ; le 01.01.2027 un vendredi. */
    Echeance jour = E(ECHEANCE_JOUR, 7 * 60, 0);
    murale(__LINE__, jour, M(2027, 3, 15, 6, 59), "14.03.2027 07:00", "15.03.2027 07:00");
    murale(__LINE__, jour, M(2027, 3, 15, 7, 0), "15.03.2027 07:00", "16.03.2027 07:00");
    murale(__LINE__, jour, M(2027, 1, 1, 6, 0), "31.12.2026 07:00", "01.01.2027 07:00");
    murale(__LINE__, E(ECHEANCE_JOUR, 23 * 60 + 30, 0), M(2026, 12, 31, 23, 45), "31.12.2026 23:30", "01.01.2027 23:30");
    murale(__LINE__, E(ECHEANCE_JOUR, 0, 0), M(2026, 12, 31, 23, 59), "31.12.2026 00:00", "01.01.2027 00:00");
    murale(__LINE__, E(ECHEANCE_JOUR, 0, 0), M(2027, 1, 1, 0, 0), "01.01.2027 00:00", "02.01.2027 00:00");
    murale(__LINE__, E(ECHEANCE_JOUR, 7 * 60, 0), M(2028, 2, 28, 8, 0), "28.02.2028 07:00", "29.02.2028 07:00");

    Echeance ouvrable = E(ECHEANCE_OUVRABLE, 7 * 60, 0);
    murale(__LINE__, ouvrable, M(2026, 11, 28, 10, 0), "27.11.2026 07:00", "30.11.2026 07:00");   /* samedi */
    murale(__LINE__, ouvrable, M(2026, 11, 29, 23, 59), "27.11.2026 07:00", "30.11.2026 07:00");  /* dimanche */
    murale(__LINE__, ouvrable, M(2026, 11, 30, 6, 59), "27.11.2026 07:00", "30.11.2026 07:00");   /* lundi, avant */
    murale(__LINE__, ouvrable, M(2026, 11, 30, 7, 0), "30.11.2026 07:00", "01.12.2026 07:00");    /* lundi, à l'heure */
    murale(__LINE__, ouvrable, M(2026, 11, 27, 8, 0), "27.11.2026 07:00", "30.11.2026 07:00");    /* vendredi, après */
    murale(__LINE__, ouvrable, M(2027, 1, 2, 9, 0), "01.01.2027 07:00", "04.01.2027 07:00");      /* fériés non retirés */
    murale(__LINE__, ouvrable, M(2026, 12, 31, 9, 0), "31.12.2026 07:00", "01.01.2027 07:00");

    Echeance lundi = E(ECHEANCE_SEMAINE, 8 * 60, 1), dimanche = E(ECHEANCE_SEMAINE, 20 * 60, 7);
    murale(__LINE__, lundi, M(2026, 11, 28, 12, 0), "23.11.2026 08:00", "30.11.2026 08:00");
    murale(__LINE__, lundi, M(2026, 11, 30, 8, 0), "30.11.2026 08:00", "07.12.2026 08:00");
    murale(__LINE__, lundi, M(2026, 11, 30, 7, 59), "23.11.2026 08:00", "30.11.2026 08:00");
    murale(__LINE__, dimanche, M(2026, 11, 29, 19, 0), "22.11.2026 20:00", "29.11.2026 20:00");
    murale(__LINE__, E(ECHEANCE_SEMAINE, 9 * 60, 4), M(2026, 12, 30, 0, 0), "24.12.2026 09:00", "31.12.2026 09:00");
    murale(__LINE__, E(ECHEANCE_SEMAINE, 9 * 60, 5), M(2026, 12, 30, 0, 0), "25.12.2026 09:00", "01.01.2027 09:00");

    Echeance heure = E(ECHEANCE_HEURE, -1, 0);
    murale(__LINE__, heure, M(2027, 3, 15, 7, 7), "15.03.2027 07:00", "15.03.2027 08:00");
    murale(__LINE__, heure, M(2026, 12, 31, 23, 30), "31.12.2026 23:00", "01.01.2027 00:00");
    murale(__LINE__, heure, M(2027, 1, 1, 0, 0), "01.01.2027 00:00", "01.01.2027 01:00");

    Echeance quart = E(ECHEANCE_MINUTES, -1, 15);
    murale(__LINE__, quart, M(2027, 3, 15, 7, 7), "15.03.2027 07:00", "15.03.2027 07:15");
    murale(__LINE__, quart, M(2027, 3, 15, 7, 15), "15.03.2027 07:15", "15.03.2027 07:30");
    murale(__LINE__, quart, M(2027, 3, 15, 23, 50), "15.03.2027 23:45", "16.03.2027 00:00");
    murale(__LINE__, quart, M(2027, 3, 16, 0, 0), "16.03.2027 00:00", "16.03.2027 00:15");
    murale(__LINE__, quart, M(2026, 12, 31, 23, 59), "31.12.2026 23:45", "01.01.2027 00:00");
    murale(__LINE__, E(ECHEANCE_MINUTES, -1, 1), M(2027, 3, 15, 7, 7), "15.03.2027 07:07", "15.03.2027 07:08");
    murale(__LINE__, E(ECHEANCE_MINUTES, -1, 1), M(2027, 3, 15, 23, 59), "15.03.2027 23:59", "16.03.2027 00:00");
    murale(__LINE__, E(ECHEANCE_MINUTES, -1, 20), M(2027, 3, 15, 7, 59), "15.03.2027 07:40", "15.03.2027 08:00");

    murale(__LINE__, E(ECHEANCE_HEURES, -1, 2), M(2027, 3, 15, 7, 7), "15.03.2027 06:00", "15.03.2027 08:00");
    murale(__LINE__, E(ECHEANCE_HEURES, -1, 2), M(2027, 3, 15, 23, 0), "15.03.2027 22:00", "16.03.2027 00:00");
    murale(__LINE__, E(ECHEANCE_HEURES, -1, 12), M(2027, 3, 15, 12, 0), "15.03.2027 12:00", "16.03.2027 00:00");
    murale(__LINE__, E(ECHEANCE_HEURES, -1, 8), M(2027, 3, 15, 0, 0), "15.03.2027 00:00", "15.03.2027 08:00");

    /* Le jour du mois : 29, 30, 31 ramenés au dernier jour d'un mois plus court (§ 14.2) ; 2028 est bissextile, 2100 non */
    Echeance trente_et_un = E(ECHEANCE_MOIS, 6 * 60, 31);
    murale(__LINE__, trente_et_un, M(2028, 2, 15, 12, 0), "31.01.2028 06:00", "29.02.2028 06:00");
    murale(__LINE__, trente_et_un, M(2028, 2, 29, 7, 0), "29.02.2028 06:00", "31.03.2028 06:00");
    murale(__LINE__, trente_et_un, M(2027, 2, 15, 12, 0), "31.01.2027 06:00", "28.02.2027 06:00");
    murale(__LINE__, trente_et_un, M(2026, 4, 30, 5, 59), "31.03.2026 06:00", "30.04.2026 06:00");
    murale(__LINE__, trente_et_un, M(2026, 12, 31, 7, 0), "31.12.2026 06:00", "31.01.2027 06:00");
    murale(__LINE__, E(ECHEANCE_MOIS, 6 * 60, 30), M(2026, 3, 1, 0, 0), "28.02.2026 06:00", "30.03.2026 06:00");
    murale(__LINE__, E(ECHEANCE_MOIS, 6 * 60, 29), M(2100, 2, 15, 0, 0), "29.01.2100 06:00", "28.02.2100 06:00");
    murale(__LINE__, E(ECHEANCE_MOIS, 6 * 60, 29), M(2000, 2, 15, 0, 0), "29.01.2000 06:00", "29.02.2000 06:00");
    murale(__LINE__, E(ECHEANCE_MOIS, 6 * 60, 1), M(2027, 1, 1, 5, 0), "01.12.2026 06:00", "01.01.2027 06:00");
    murale(__LINE__, E(ECHEANCE_MOIS, 6 * 60, 1), M(2027, 1, 1, 6, 0), "01.01.2027 06:00", "01.02.2027 06:00");
    murale(__LINE__, E(ECHEANCE_MOIS, 6 * 60, 15), M(2026, 11, 28, 0, 0), "15.11.2026 06:00", "15.12.2026 06:00");

    /* Une échéance que l'analyseur refuse n'a pas d'occurrence */
    {
        Moment r = { 0, 0 };
        Echeance sept = E(ECHEANCE_MINUTES, -1, 7);
        vrai(__LINE__, "toutes les 7 minutes n'a pas d'occurrence", !echeance_derniere_murale(&sept, M(2027, 1, 1, 0, 0), &r));
        vrai(__LINE__, "ni de prochaine", !echeance_prochaine_murale(&sept, M(2027, 1, 1, 0, 0), &r));
        vrai(__LINE__, "pas de dernière avant le 01.01.0001",
             !echeance_derniere_murale(&jour, M(1, 1, 1, 6, 0), &r));
        vrai(__LINE__, "pas de prochaine après le 31.12.9999",
             !echeance_prochaine_murale(&jour, M(9999, 12, 31, 8, 0), &r));
    }

    /* moment_lire : la forme de GRYM_HORLOGE */
    {
        Moment m = { 0, 0 };
        int ok = moment_lire("2027-03-15T06:59", &m);
        egal(__LINE__, "moment_lire", ok, m, "15.03.2027 06:59");
        ok = moment_lire("2028-02-29T00:00", &m);
        egal(__LINE__, "moment_lire", ok, m, "29.02.2028 00:00");
        vrai(__LINE__, "le 30 février n'existe pas", !moment_lire("2027-02-30T06:00", &m));
        vrai(__LINE__, "24:00 n'est pas une heure", !moment_lire("2027-03-15T24:00", &m));
        vrai(__LINE__, "l'heure sur deux chiffres", !moment_lire("2027-03-15T6:59", &m));
        vrai(__LINE__, "le T entre la date et l'heure", !moment_lire("2027-03-15 06:59", &m));
        vrai(__LINE__, "rien après", !moment_lire("2027-03-15T06:59x", &m));
        vrai(__LINE__, "un texte vide", !moment_lire("", &m));
    }

    /* La propriété, en heure murale, contre la référence pas à pas */
    {
        int rates = 0;
        const int n = 20000;
        for (int k = 0; k < n; k++) {
            Echeance e = au_hasard();
            Moment t;
            t.jour = date_jours(1990, 1, 1) + (long)tirer(365L * 50);
            t.minute = (int)tirer(1440);
            Moment d, p, p2, d2;
            int ok = echeance_derniere_murale(&e, t, &d) && echeance_prochaine_murale(&e, t, &p);
            ok = ok && moment_comparer(d, t) <= 0 && moment_comparer(t, p) < 0;
            ok = ok && echeance_prochaine_murale(&e, d, &p2) && moment_comparer(p, p2) == 0;
            ok = ok && echeance_derniere_murale(&e, p, &d2) && moment_comparer(d2, p) == 0;
            ok = ok && moment_comparer(d, reference_derniere(&e, t)) == 0 && est_occurrence(&e, p);
            if (!ok && rates++ < 5) {
                ecrire(t, s, sizeof s);
                printf("ÉCHEC : propriété murale : échéance %d, %d, %d à %s\n", e.sorte, e.minute, e.valeur, s);
            }
        }
        total++;
        if (rates) { echecs++; printf("ÉCHEC : propriété murale : %d instants sur %d\n", rates, n); }
    }

    /* Selon l'horloge du système, dans le fuseau de la machine : la propriété seulement */
    propriete_systeme(3000, (time_t)time(NULL), 400L * 86400, "fuseau de la machine");

#ifdef _WIN32
    printf("test_echeances : heures exactes du système sautées sous Windows (ni setenv ni base des fuseaux)\n");
#else
    /* En temps universel : l'heure locale est l'heure UTC */
    setenv("TZ", "UTC0", 1);
    tzset();
    {
        Moment l = { 0, 0 };
        int ok = moment_local(utc(2026, 3, 29, 1, 30) + 59, &l);
        egal(__LINE__, "moment_local (UTC)", ok, l, "29.03.2026 01:30");
        time_t t = 0;
        ok = moment_instant(M(2026, 3, 29, 2, 30), &t);
        vrai(__LINE__, "moment_instant (UTC)", ok && t == utc(2026, 3, 29, 2, 30));
        systeme(__LINE__, jour, utc(2027, 3, 15, 6, 59), 0, "14.03.2027 07:00", "14.03.2027 07:00");
        systeme(__LINE__, jour, utc(2027, 3, 15, 6, 59), 1, "15.03.2027 07:00", "15.03.2027 07:00");
        systeme(__LINE__, quart, utc(2027, 3, 15, 7, 7) + 30, 0, "15.03.2027 07:00", "15.03.2027 07:00");
        systeme(__LINE__, quart, utc(2027, 3, 15, 7, 7), 1, "15.03.2027 07:15", "15.03.2027 07:15");
        propriete_systeme(2000, utc(2026, 6, 1, 0, 0), 400L * 86400, "UTC");
    }

    /* GRYM_HORLOGE : l'heure locale de départ, qui avance avec l'horloge */
    {
        char *err = NULL;
        time_t t = 0;
        setenv("GRYM_HORLOGE", "2027-03-15T06:59", 1);
        int ok = echeances_maintenant(&t, &err);
        vrai(__LINE__, "GRYM_HORLOGE : 2027-03-15T06:59 en UTC", ok && t >= utc(2027, 3, 15, 6, 59) && t < utc(2027, 3, 15, 7, 1));
        free(err);
        err = NULL;
        setenv("GRYM_HORLOGE", "demain", 1);
        ok = echeances_maintenant(&t, &err);
        vrai(__LINE__, "GRYM_HORLOGE mal écrite : refusée, avec la forme juste",
             !ok && err && strstr(err, "GRYM_HORLOGE") && strstr(err, "2027-03-15T06:59"));
        free(err);
        unsetenv("GRYM_HORLOGE");
    }

    /* En Suisse : le 29.03.2026, 2:00 devient 3:00 (à 1:00 UTC) ; le 25.10.2026, 3:00 redevient 2:00 (à 1:00 UTC) */
    FILE *zone = fopen("/usr/share/zoneinfo/Europe/Zurich", "rb");
    int suisse = zone != NULL;
    if (zone) fclose(zone);
    if (suisse) {   /* la zone est là : elle doit se lire, sinon c'est un échec, pas un saut */
        setenv("TZ", "Europe/Zurich", 1);
        tzset();
        Moment l = { 0, 0 };
        const int lue = moment_local(utc(2026, 7, 1, 10, 0), &l);
        egal(__LINE__, "Europe/Zurich en été : UTC+2", lue, l, "01.07.2026 12:00");
    }
    if (!suisse) {
        printf("test_echeances : la zone Europe/Zurich manque (/usr/share/zoneinfo) : les changements d'heure sont sautés\n");
    } else {
        Moment l = { 0, 0 };
        time_t t = 0;
        /* le printemps : 2:30 n'existe pas, il se joue à 3:00 */
        vrai(__LINE__, "1:59 existe", moment_instant(M(2026, 3, 29, 1, 59), &t) && t == utc(2026, 3, 29, 0, 59));
        vrai(__LINE__, "2:30 se joue à la première minute qui existe : 3:00", moment_instant(M(2026, 3, 29, 2, 30), &t)
             && t == utc(2026, 3, 29, 1, 0));
        vrai(__LINE__, "2:00 aussi", moment_instant(M(2026, 3, 29, 2, 0), &t) && t == utc(2026, 3, 29, 1, 0));
        vrai(__LINE__, "3:00 existe", moment_instant(M(2026, 3, 29, 3, 0), &t) && t == utc(2026, 3, 29, 1, 0));
        egal(__LINE__, "moment_local, juste après le passage", moment_local(utc(2026, 3, 29, 1, 0), &l), l, "29.03.2026 03:00");
        Echeance deux_trente = E(ECHEANCE_JOUR, 150, 0);
        systeme(__LINE__, deux_trente, utc(2026, 3, 29, 0, 59), 0, "28.03.2026 02:30", "28.03.2026 02:30");
        systeme(__LINE__, deux_trente, utc(2026, 3, 29, 0, 59), 1, "29.03.2026 02:30", "29.03.2026 03:00");
        systeme(__LINE__, deux_trente, utc(2026, 3, 29, 1, 0), 0, "29.03.2026 02:30", "29.03.2026 03:00");
        systeme(__LINE__, deux_trente, utc(2026, 3, 29, 1, 0), 1, "30.03.2026 02:30", "30.03.2026 02:30");
        /* les quarts d'heure absents se jouent ensemble, une fois, avec 3:00 */
        systeme(__LINE__, quart, utc(2026, 3, 29, 0, 50), 0, "29.03.2026 01:45", "29.03.2026 01:45");
        systeme(__LINE__, quart, utc(2026, 3, 29, 0, 50), 1, "29.03.2026 03:00", "29.03.2026 03:00");
        systeme(__LINE__, quart, utc(2026, 3, 29, 1, 5), 0, "29.03.2026 03:00", "29.03.2026 03:00");
        systeme(__LINE__, quart, utc(2026, 3, 29, 1, 5), 1, "29.03.2026 03:15", "29.03.2026 03:15");
        systeme(__LINE__, heure, utc(2026, 3, 29, 0, 30), 1, "29.03.2026 03:00", "29.03.2026 03:00");
        systeme(__LINE__, E(ECHEANCE_HEURES, -1, 2), utc(2026, 3, 29, 0, 30), 1, "29.03.2026 02:00", "29.03.2026 03:00");
        systeme(__LINE__, E(ECHEANCE_HEURES, -1, 2), utc(2026, 3, 29, 1, 30), 1, "29.03.2026 04:00", "29.03.2026 04:00");
        /* le 29.03.2026 est un dimanche */
        systeme(__LINE__, E(ECHEANCE_SEMAINE, 150, 7), utc(2026, 3, 28, 12, 0), 1, "29.03.2026 02:30", "29.03.2026 03:00");

        /* l'automne : 2:00 à 2:59 passent deux fois ; une occurrence se joue au premier passage, une seule fois */
        vrai(__LINE__, "2:30 se joue au premier passage", moment_instant(M(2026, 10, 25, 2, 30), &t) && t == utc(2026, 10, 25, 0, 30));
        egal(__LINE__, "moment_local, premier passage", moment_local(utc(2026, 10, 25, 0, 30), &l), l, "25.10.2026 02:30");
        egal(__LINE__, "moment_local, second passage", moment_local(utc(2026, 10, 25, 1, 30), &l), l, "25.10.2026 02:30");
        vrai(__LINE__, "3:00 vient après le second passage", moment_instant(M(2026, 10, 25, 3, 0), &t) && t == utc(2026, 10, 25, 2, 0));
        systeme(__LINE__, deux_trente, utc(2026, 10, 25, 0, 29), 1, "25.10.2026 02:30", "25.10.2026 02:30");
        systeme(__LINE__, deux_trente, utc(2026, 10, 25, 0, 30), 0, "25.10.2026 02:30", "25.10.2026 02:30");
        systeme(__LINE__, deux_trente, utc(2026, 10, 25, 0, 30), 1, "26.10.2026 02:30", "26.10.2026 02:30");
        systeme(__LINE__, deux_trente, utc(2026, 10, 25, 1, 30), 0, "25.10.2026 02:30", "25.10.2026 02:30");
        systeme(__LINE__, deux_trente, utc(2026, 10, 25, 1, 40), 1, "26.10.2026 02:30", "26.10.2026 02:30");
        systeme(__LINE__, quart, utc(2026, 10, 25, 1, 10), 0, "25.10.2026 02:45", "25.10.2026 02:45");
        systeme(__LINE__, quart, utc(2026, 10, 25, 1, 10), 1, "25.10.2026 03:00", "25.10.2026 03:00");
        systeme(__LINE__, heure, utc(2026, 10, 25, 1, 30), 0, "25.10.2026 02:00", "25.10.2026 02:00");
        systeme(__LINE__, heure, utc(2026, 10, 25, 1, 30), 1, "25.10.2026 03:00", "25.10.2026 03:00");
        {   /* à l'heure qui passe deux fois, la dernière occurrence reste la même d'un passage à l'autre */
            Moment o1, o2;
            const int ok = echeance_derniere(&quart, utc(2026, 10, 25, 0, 59), &o1, NULL)
                           && echeance_derniere(&quart, utc(2026, 10, 25, 1, 59), &o2, NULL);
            vrai(__LINE__, "2:45 au premier passage, 2:45 encore à la fin du second", ok && moment_comparer(o1, o2) == 0);
        }
        /* GRYM_HORLOGE dans une heure absente : la première minute qui existe */
        {
            char *err = NULL;
            setenv("GRYM_HORLOGE", "2026-03-29T02:30", 1);
            const int ok = echeances_maintenant(&t, &err);
            vrai(__LINE__, "GRYM_HORLOGE à 2:30 le 29.03.2026 : 3:00", ok && t >= utc(2026, 3, 29, 1, 0) && t < utc(2026, 3, 29, 1, 2));
            free(err);
            unsetenv("GRYM_HORLOGE");
        }
        /* la propriété, autour des deux changements d'heure, puis sur l'année */
        propriete_systeme(2000, utc(2026, 3, 29, 1, 0), 2L * 86400, "Europe/Zurich, printemps");
        propriete_systeme(2000, utc(2026, 10, 25, 1, 0), 2L * 86400, "Europe/Zurich, automne");
        propriete_systeme(2000, utc(2026, 6, 1, 0, 0), 200L * 86400, "Europe/Zurich, l'année");
    }
#endif

    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
