/* GrymoiR : le calendrier des échéances (3.51, grammaire § 23). Voir echeances.h.
 *
 * L'heure murale se compte sur des entiers, avec src/date.c (jours depuis 1970, mois ajoutés selon le § 14.2). L'horloge
 * du système n'est touchée que par localtime(), dans moment_local() : tout le reste en découle. Pour savoir quand un
 * moment local se joue, on essaie les décalages UTC en vigueur la veille, le jour et le lendemain, et l'on garde le plus
 * tôt qui redonne exactement ce moment ; s'il n'y en a aucun, l'heure n'existe pas ce jour-là, et l'on avance minute par
 * minute jusqu'à la première qui existe. Ni mktime(), dont la conduite devant une heure absente ou double varie d'un
 * système à l'autre, ni localtime_r(), absent sous Windows (MinGW).
 */
#include "echeances.h"
#include "arbre.h"
#include "date.h"
#include "texte.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int echeance_valide(const Echeance *e) {
    const int heure = e->minute >= 0 && e->minute < 1440;
    switch (e->sorte) {
    case ECHEANCE_JOUR: case ECHEANCE_OUVRABLE: return heure && e->valeur == 0;
    case ECHEANCE_SEMAINE: return heure && e->valeur >= 1 && e->valeur <= 7;
    case ECHEANCE_HEURE: return e->minute == -1 && e->valeur == 0;
    case ECHEANCE_MINUTES: return e->minute == -1 && e->valeur >= 1 && e->valeur < 60 && 60 % e->valeur == 0;
    case ECHEANCE_HEURES: return e->minute == -1 && e->valeur >= 2 && e->valeur < 24 && 24 % e->valeur == 0;
    case ECHEANCE_MOIS: return heure && e->valeur >= 1 && e->valeur <= 31;
    default: return 0;
    }
}

/* La clé se lit en essayant les formes : on en tire les nombres, puis la clé refaite par echeance_phrase (celle du
 * compilateur) doit redonner le texte exact. Rien d'autre n'est accepté. */
static int cle_confirmee(const char *cle, Echeance *e, int sorte, int minute, int valeur) {
    Echeance r;
    r.sorte = sorte;
    r.minute = minute;
    r.valeur = valeur;
    if (!echeance_valide(&r)) return 0;
    char *refaite = echeance_phrase(sorte, minute, valeur, 1);
    const int juste = strcmp(refaite, cle) == 0;
    free(refaite);
    if (juste) *e = r;
    return juste;
}

int echeance_lire_cle(const char *cle, Echeance *e) {
    char *dossier = echeance_dossier_de_cle(cle);   /* 3.54 : un dossier surveillé */
    char *messagerie = dossier ? NULL : echeance_messagerie_de_cle(cle);   /* 3.65 : une relève */
    if (dossier || messagerie) {
        free(dossier);
        free(messagerie);
        e->sorte = dossier ? ECHEANCE_ARRIVEE : ECHEANCE_COURRIEL;
        e->minute = -1;
        e->valeur = 0;
        return 1;
    }
    int h = -1, mi = -1, v = 0;
    const char *a = strrchr(cle, ' ');
    if (a && strlen(a + 1) == 5 && sscanf(a + 1, "%2d:%2d", &h, &mi) == 2 && h >= 0 && h < 24 && mi >= 0 && mi < 60) {
        const int minute = h * 60 + mi;
        if (cle_confirmee(cle, e, ECHEANCE_JOUR, minute, 0) || cle_confirmee(cle, e, ECHEANCE_OUVRABLE, minute, 0)) return 1;
        for (int k = 1; k <= 7; k++)
            if (cle_confirmee(cle, e, ECHEANCE_SEMAINE, minute, k)) return 1;
        if (sscanf(cle, "le %d", &v) == 1 && cle_confirmee(cle, e, ECHEANCE_MOIS, minute, v)) return 1;
        return 0;
    }
    if (cle_confirmee(cle, e, ECHEANCE_HEURE, -1, 0) || cle_confirmee(cle, e, ECHEANCE_MINUTES, -1, 1)) return 1;
    if (sscanf(cle, "toutes les %d", &v) == 1)
        return cle_confirmee(cle, e, ECHEANCE_MINUTES, -1, v) || cle_confirmee(cle, e, ECHEANCE_HEURES, -1, v);
    return 0;
}

int moment_comparer(Moment a, Moment b) {
    if (a.jour != b.jour) return a.jour < b.jour ? -1 : 1;
    return a.minute < b.minute ? -1 : a.minute > b.minute;
}

/* ---- L'heure murale : du calcul pur ---- */

/* 0 lundi … 6 dimanche ; le 1er janvier 1970 était un jeudi */
static int jour_semaine(long jour) {
    const long r = (jour + 3) % 7;
    return (int)(r < 0 ? r + 7 : r);
}

/* Le jour de l'occurrence mensuelle dans le mois de `jour` : le jour voulu, ou le dernier du mois s'il est plus court. Le
 * 31 janvier existe toujours ; y ajouter des mois applique la règle du § 14.2 (date_ajouter_mois). 0 hors du calendrier. */
static int jour_du_mois(long jour, int voulu, long decalage_mois, long *r) {
    int a, mo, j;
    date_civile(jour, &a, &mo, &j);
    return date_ajouter_mois(date_jours(a, 1, voulu), (long)(mo - 1) + decalage_mois, r);
}

static int dans_le_calendrier(Moment m) {
    return m.jour >= DATE_MIN && m.jour <= DATE_MAX;
}

/* La sorte a-t-elle une occurrence ce jour-là (pour les sortes à heure fixe) ? */
static int jour_retenu(const Echeance *e, long jour) {
    if (e->sorte == ECHEANCE_OUVRABLE) return jour_semaine(jour) < 5;
    if (e->sorte == ECHEANCE_SEMAINE) return jour_semaine(jour) == e->valeur - 1;
    return 1;
}

/* Le pas des sortes à intervalle, en minutes ; 0 pour les autres. */
static int pas(const Echeance *e) {
    if (e->sorte == ECHEANCE_HEURE) return 60;
    if (e->sorte == ECHEANCE_MINUTES) return e->valeur;
    if (e->sorte == ECHEANCE_HEURES) return 60 * e->valeur;
    return 0;
}

int echeance_derniere_murale(const Echeance *e, Moment t, Moment *r) {
    if (!echeance_valide(e) || !dans_le_calendrier(t)) return 0;
    Moment c = t;
    const int p = pas(e);
    if (p) {   /* le pas divise le jour : l'occurrence du jour au plus tard à t */
        c.minute = t.minute - t.minute % p;
    } else if (e->sorte == ECHEANCE_MOIS) {
        long ce_mois;
        if (!jour_du_mois(t.jour, e->valeur, 0, &ce_mois)) return 0;
        c.jour = ce_mois;
        c.minute = e->minute;
        if (moment_comparer(c, t) > 0 && !jour_du_mois(t.jour, e->valeur, -1, &c.jour)) return 0;
    } else {
        if (t.minute < e->minute) c.jour--;
        c.minute = e->minute;
        while (!jour_retenu(e, c.jour)) c.jour--;
    }
    if (!dans_le_calendrier(c)) return 0;
    *r = c;
    return 1;
}

int echeance_prochaine_murale(const Echeance *e, Moment t, Moment *r) {
    if (!echeance_valide(e) || !dans_le_calendrier(t)) return 0;
    Moment c = t;
    const int p = pas(e);
    if (p) {
        c.minute = t.minute - t.minute % p + p;
        if (c.minute >= 1440) { c.jour++; c.minute = 0; }   /* le pas divise 1440 : minuit pile */
    } else if (e->sorte == ECHEANCE_MOIS) {
        long ce_mois;
        if (!jour_du_mois(t.jour, e->valeur, 0, &ce_mois)) return 0;
        c.jour = ce_mois;
        c.minute = e->minute;
        if (moment_comparer(c, t) <= 0 && !jour_du_mois(t.jour, e->valeur, 1, &c.jour)) return 0;
    } else {
        if (t.minute >= e->minute) c.jour++;
        c.minute = e->minute;
        while (!jour_retenu(e, c.jour)) c.jour++;
    }
    if (!dans_le_calendrier(c)) return 0;
    *r = c;
    return 1;
}

/* ---- L'horloge du système ---- */

/* Les secondes « murales » d'un moment, comme s'il était en UTC. */
static long long secondes_murales(long jour, int seconde_du_jour) {
    return (long long)jour * 86400 + seconde_du_jour;
}

/* L'heure locale d'un instant, à la seconde ; 0 si localtime() échoue (avant 1970 sous Windows, par exemple). */
static int local_seconde(time_t t, long long *murale) {
    const struct tm *l = localtime(&t);
    if (!l) return 0;
    const int annee = l->tm_year + 1900;
    if (annee < 1 || annee > 9999) return 0;
    *murale = secondes_murales(date_jours(annee, l->tm_mon + 1, l->tm_mday), l->tm_hour * 3600 + l->tm_min * 60 + l->tm_sec);
    return 1;
}

int moment_local(time_t t, Moment *m) {
    long long s;
    if (!local_seconde(t, &s)) return 0;
    long long jour = s / 86400, reste = s % 86400;
    if (reste < 0) { reste += 86400; jour--; }
    m->jour = (long)jour;
    m->minute = (int)(reste / 60);
    return 1;
}

/* Le décalage de l'heure locale sur UTC à l'instant t, en secondes. */
static int decalage(time_t t, long long *d) {
    long long s;
    if (!local_seconde(t, &s)) return 0;
    *d = s - (long long)t;
    return 1;
}

/* Le premier instant dont l'heure locale est exactement m (à la seconde 0), s'il existe. */
static int instant_exact(Moment m, time_t *t) {
    const long long u = secondes_murales(m.jour, m.minute * 60);
    int trouve = 0;
    for (int k = -1; k <= 1; k++) {   /* les décalages de la veille, du jour, du lendemain */
        long long d, s;
        if (!decalage((time_t)(u + k * 86400LL), &d)) continue;
        const time_t essai = (time_t)(u - d);
        if (!local_seconde(essai, &s) || s != u) continue;
        if (!trouve || essai < *t) *t = essai;
        trouve = 1;
    }
    return trouve;
}

int moment_instant(Moment m, time_t *t) {
    if (!dans_le_calendrier(m) || m.minute < 0 || m.minute >= 1440) return 0;
    for (int k = 0; k <= 24 * 60; k++) {   /* une heure absente : la première minute qui existe ensuite */
        if (instant_exact(m, t)) return 1;
        if (++m.minute == 1440) { m.minute = 0; m.jour++; }
    }
    return 0;
}

/* Le plus grand écart entre les décalages autour de t, en minutes (arrondi au-dessus) : la marge à prendre en heure murale
 * pour ne manquer aucune occurrence près d'un changement d'heure. 0 loin de tout changement. */
static long marge(time_t t) {
    long long dmin = 0, dmax = 0;
    int premier = 1;
    for (int k = -1; k <= 1; k++) {
        long long d;
        if (!decalage((time_t)((long long)t + k * 86400LL), &d)) continue;
        if (premier || d < dmin) dmin = d;
        if (premier || d > dmax) dmax = d;
        premier = 0;
    }
    return (long)((dmax - dmin + 59) / 60);
}

static Moment decaler(Moment m, long minutes) {
    long long total = (long long)m.jour * 1440 + m.minute + minutes;
    long long jour = total / 1440, reste = total % 1440;
    if (reste < 0) { reste += 1440; jour--; }
    m.jour = (long)jour;
    m.minute = (int)reste;
    return m;
}

/* L'instant joué d'une occurrence ne décroît jamais quand l'occurrence avance (une heure absente se joue à sa fin, une
 * heure double à son premier passage) : on part un peu au-delà de t en heure murale, et l'on recule jusqu'à la première
 * occurrence jouée au plus tard à t. */
int echeance_derniere(const Echeance *e, time_t t, Moment *occurrence, time_t *joue) {
    Moment w, c;
    time_t j;
    if (!moment_local(t, &w)) return 0;
    if (!echeance_derniere_murale(e, decaler(w, marge(t)), &c)) return 0;
    for (;;) {
        if (!moment_instant(c, &j)) return 0;
        if (j <= t) break;
        if (!echeance_derniere_murale(e, decaler(c, -1), &c)) return 0;
    }
    *occurrence = c;
    if (joue) *joue = j;
    return 1;
}

/* On part un peu avant t, on avance jusqu'à la première occurrence jouée après t ; puis celles qui se jouent au même
 * instant (une heure absente) se fondent en la dernière d'entre elles. */
int echeance_prochaine(const Echeance *e, time_t t, Moment *occurrence, time_t *joue) {
    Moment w, c, suivante;
    time_t j, js;
    if (!moment_local(t, &w)) return 0;
    if (!echeance_prochaine_murale(e, decaler(w, -marge(t)), &c)) return 0;
    for (;;) {
        if (!moment_instant(c, &j)) return 0;
        if (j > t) break;
        if (!echeance_prochaine_murale(e, c, &c)) return 0;
    }
    while (echeance_prochaine_murale(e, c, &suivante) && moment_instant(suivante, &js) && js == j) c = suivante;
    *occurrence = c;
    if (joue) *joue = j;
    return 1;
}

/* ---- L'horloge faussée des essais ---- */

int moment_lire(const char *texte, Moment *m) {
    int h, mi;
    long jours;
    char date[11];
    if (strlen(texte) != 16 || texte[10] != 'T' || texte[13] != ':') return 0;
    for (int k = 11; k < 16; k++) if (k != 13 && (texte[k] < '0' || texte[k] > '9')) return 0;
    memcpy(date, texte, 10);
    date[10] = '\0';
    if (!date_lire_iso(date, &jours)) return 0;
    h = (texte[11] - '0') * 10 + (texte[12] - '0');
    mi = (texte[14] - '0') * 10 + (texte[15] - '0');
    if (h > 23 || mi > 59) return 0;
    m->jour = jours;
    m->minute = h * 60 + mi;
    return 1;
}

int echeances_maintenant(time_t *t, char **erreur) {
    static int fixee = 0;
    static time_t depart_horloge, depart_reel;
    *erreur = NULL;
    const char *h = getenv("GRYM_HORLOGE");
    if (!h || !*h) {
        *t = time(NULL);
        return 1;
    }
    Moment m;
    char minute[17];
    /* 3.53 : les secondes aussi (« 2027-03-15T06:59:57 »), pour placer le veilleur juste avant une occurrence */
    const size_t l = strlen(h);
    const int avec_secondes = l == 19 && h[16] == ':' && h[17] >= '0' && h[17] <= '5' && h[18] >= '0' && h[18] <= '9';
    const int secondes = avec_secondes ? (h[17] - '0') * 10 + (h[18] - '0') : 0;
    snprintf(minute, sizeof minute, "%.16s", h);
    if ((l != 16 && !avec_secondes) || !moment_lire(minute, &m) || !moment_instant(m, &depart_horloge)) {
        *erreur = grym_formater("GRYM_HORLOGE « %s » : une date et une heure locales, sous la forme « 2027-03-15T06:59 » "
                                "(ou « 2027-03-15T06:59:57 »).", h);
        return 0;
    }
    depart_horloge += secondes;
    if (!fixee) {   /* au premier appel : l'horloge part de ce moment, puis avance avec le temps réel */
        depart_reel = time(NULL);
        fixee = 1;
    }
    *t = depart_horloge + (time(NULL) - depart_reel);
    return 1;
}

/* ---- Le rattrapage et les textes des échecs (3.52, § 23.6) ---- */

void moment_iso(Moment m, char texte[17]) {
    int a, mo, j;
    date_civile(m.jour, &a, &mo, &j);
    /* bornés pour le compilateur : l'année tient sur quatre chiffres (DATE_MIN à DATE_MAX), la minute dans le jour */
    const unsigned an = (unsigned)a % 10000u, mi = (unsigned)(m.minute < 0 ? 0 : m.minute) % 1440u;
    snprintf(texte, 17, "%04u-%02u-%02uT%02u:%02u", an, (unsigned)mo % 100u, (unsigned)j % 100u, mi / 60u, mi % 60u);
}

int echeance_a_jouer(const Echeance *e, time_t maintenant, const Moment *faite, Moment *occurrence) {
    Moment derniere, ici;
    if (!echeance_derniere(e, maintenant, &derniere, NULL)) return ECHEANCE_RIEN;
    *occurrence = derniere;
    if (!faite) return ECHEANCE_NAISSANCE;
    /* plus d'un jour dans l'avenir : l'horloge a été réglée trop loin, puis corrigée ; sans cela, plus rien ne se
     * jouerait avant ce jour-là */
    if (moment_local(maintenant, &ici) && moment_comparer(*faite, decaler(ici, 1440)) > 0) return ECHEANCE_FAUSSEE;
    return moment_comparer(derniere, *faite) > 0 ? ECHEANCE_A_JOUER : ECHEANCE_RIEN;
}

char *moment_en_clair(Moment m) {
    int a, mo, j;
    date_civile(m.jour, &a, &mo, &j);
    return grym_formater("%02d.%02d.%04d à %d:%02d", j, mo, a, m.minute / 60, m.minute % 60);
}

char *echeance_phrase_de_cle(const char *cle) {
    Echeance e;
    if (!echeance_lire_cle(cle, &e) || e.sorte == ECHEANCE_ARRIVEE || e.sorte == ECHEANCE_COURRIEL) return grym_dupliquer(cle);
    char *p = echeance_phrase(e.sorte, e.minute, e.valeur, 0);
    if (p[0] >= 'A' && p[0] <= 'Z') p[0] = (char)(p[0] - 'A' + 'a');   /* « Chaque », « Toutes », « Le » : en ASCII */
    return p;
}

char *echeance_texte_echec(const char *cle, const char *prevue, const char *motif, const char *fichier, long ligne) {
    char *dossier = echeance_dossier_de_cle(cle);
    char *messagerie = dossier ? NULL : echeance_messagerie_de_cle(cle);
    char *phrase = dossier ? NULL : echeance_phrase_de_cle(cle);
    Moment m;
    char *quand = prevue && moment_lire(prevue, &m) ? moment_en_clair(m) : grym_dupliquer(prevue ? prevue : "?");
    const char *t = motif && *motif ? motif : "raison inconnue";
    size_t l = strlen(t);
    /* 3.64 : la marque \x1f en fin de motif : l'échéance avait déjà validé ce qui précédait un envoi (§ 22.18) */
    const int partiel = l > 1 && t[l - 1] == '\x1f';
    if (partiel) l--;
    const char *suite = partiel ? "Ce qu'elle avait écrit avant son envoi est resté écrit, et l'envoi n'est pas refait."
                                : "Rien n'a été écrit.";
    if (l > 1 && t[l - 1] == '.') l--;   /* le point du motif : la parenthèse vient avant */
    char *ou = ligne > 0 ? (fichier ? grym_formater(" (%s, ligne %ld)", fichier, ligne) : grym_formater(" (ligne %ld)", ligne))
                         : grym_dupliquer("");
    /* une arrivée (3.54) : « prevue » est le nom du fichier arrivé (grym_echec range une arrivée ainsi) */
    /* un courriel reçu (3.65) : « prevue » le désigne (« « Rendez-vous », de a@b.ch », ou « n° 12 ») */
    char *r = messagerie ? grym_formater("Le courriel %s, reçu dans la messagerie %s, a échoué : %.*s%s. %s", prevue ? prevue : "?",
                                         messagerie, (int)l, t, ou, suite)
            : dossier ? grym_formater("L'arrivée de « %s » dans « %s » a échoué : %.*s%s. %s", prevue ? prevue : "?",
                                      dossier, (int)l, t, ou, suite)
                      : grym_formater("L'échéance « %s » du %s a échoué : %.*s%s. %s", phrase, quand, (int)l, t, ou, suite);
    free(dossier);
    free(messagerie);
    free(ou);
    free(quand);
    free(phrase);
    return r;
}

/* ---- Le dossier surveillé (3.54, grammaire § 23.8) ---- */

static const char DEBUT_ARRIVEE[] = "quand un fichier arrive dans « ";
static const char FIN_ARRIVEE[] = " »";

char *echeance_dossier_de_cle(const char *cle) {
    const size_t ld = sizeof DEBUT_ARRIVEE - 1, lf = sizeof FIN_ARRIVEE - 1, l = strlen(cle);
    if (l <= ld + lf || strncmp(cle, DEBUT_ARRIVEE, ld) != 0 || strcmp(cle + l - lf, FIN_ARRIVEE) != 0) return NULL;
    return grym_formater("%.*s", (int)(l - ld - lf), cle + ld);
}

static const char DEBUT_COURRIEL[] = "quand un courriel arrive dans la messagerie ";

char *echeance_messagerie_de_cle(const char *cle) {
    const size_t ld = sizeof DEBUT_COURRIEL - 1;
    if (strlen(cle) <= ld || strncmp(cle, DEBUT_COURRIEL, ld) != 0) return NULL;
    return grym_dupliquer(cle + ld);
}

static int finit_par(const char *nom, const char *fin) {
    const size_t l = strlen(nom), lf = strlen(fin);
    if (l <= lf) return 0;
    for (size_t k = 0; k < lf; k++) {   /* sans casse, en ASCII : « .PART » est encore un téléchargement */
        char a = nom[l - lf + k], b = fin[k];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        if (a != b) return 0;
    }
    return 1;
}

int arrivee_nom_ignore(const char *nom) {
    if (nom[0] == '.' || (nom[0] == '~' && nom[1] == '$')) return 1;
    if (!strcmp(nom, "Thumbs.db") || !strcmp(nom, "desktop.ini")) return 1;
    return finit_par(nom, ".part") || finit_par(nom, ".crdownload") || finit_par(nom, ".download") || finit_par(nom, ".tmp");
}

void instant_iso_utc(long long secondes, char texte[21]) {
    /* du calcul sur des entiers (src/date.c), sans gmtime : le même partout, sans état partagé */
    long long jours = secondes / 86400, reste = secondes % 86400;
    if (reste < 0) { reste += 86400; jours--; }
    int a, mo, j;
    date_civile((long)jours, &a, &mo, &j);
    const unsigned an = (unsigned)a % 10000u, s = (unsigned)reste;
    snprintf(texte, 21, "%04u-%02u-%02uT%02u:%02u:%02uZ", an, (unsigned)mo % 100u, (unsigned)j % 100u, s / 3600u, s / 60u % 60u,
             s % 60u);
}
