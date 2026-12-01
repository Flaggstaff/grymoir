/* GrymoiR : un courriel reçu, décodé (grammaire 3.65, § 25.3) ; voir mime.h.
 *
 * Références, citées de mémoire, relues contre les messages d'essai (tests/test_mime.c) : RFC 5322 (en-têtes, pliage,
 * date), RFC 2045 (Content-Type, Content-Transfer-Encoding, base64, quoted-printable), RFC 2046 (multipart, frontières),
 * RFC 2047 (mots encodés des en-têtes), RFC 2231 (paramètres encodés et coupés), RFC 2183 (Content-Disposition). */
#include "mime.h"
#include "texte.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PROFONDEUR_MAX = 16, SEGMENTS_MAX = 64 };

/* ---------- Un tampon d'octets ---------- */

typedef struct { unsigned char *d; size_t n, cap; } Tampon;

static void t_ajouter(Tampon *t, const void *p, size_t n) {
    if (!n) return;
    if (t->n + n + 1 > t->cap) {
        size_t cap = t->cap ? t->cap : 64;
        while (cap < t->n + n + 1) cap *= 2;
        unsigned char *d = realloc(t->d, cap);
        if (!d) { fputs("GrymoiR : mémoire épuisée\n", stderr); exit(EXIT_FAILURE); }
        t->d = d;
        t->cap = cap;
    }
    memcpy(t->d + t->n, p, n);
    t->n += n;
}

static void t_octet(Tampon *t, unsigned char o) { t_ajouter(t, &o, 1); }

static void t_utf8(Tampon *t, unsigned long cp) {
    unsigned char u[4];
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) { t_octet(t, (unsigned char)cp); return; }
    if (cp < 0x800) {
        u[0] = (unsigned char)(0xC0 | (cp >> 6));
        u[1] = (unsigned char)(0x80 | (cp & 0x3F));
        t_ajouter(t, u, 2);
    } else if (cp < 0x10000) {
        u[0] = (unsigned char)(0xE0 | (cp >> 12));
        u[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        u[2] = (unsigned char)(0x80 | (cp & 0x3F));
        t_ajouter(t, u, 3);
    } else {
        u[0] = (unsigned char)(0xF0 | (cp >> 18));
        u[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
        u[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        u[3] = (unsigned char)(0x80 | (cp & 0x3F));
        t_ajouter(t, u, 4);
    }
}

/* Le contenu, fini par un zéro ; le tampon est vidé. Jamais NULL. */
static char *t_rendre(Tampon *t) {
    if (!t->d) return grym_dupliquer("");
    t->d[t->n] = 0;
    char *r = (char *)t->d;
    t->d = NULL;
    t->n = t->cap = 0;
    return r;
}

static int blanc(int c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
static int minuscule(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int egal_sans_casse(const char *a, const char *b) {
    for (; *a && *b; a++, b++) if (minuscule((unsigned char)*a) != minuscule((unsigned char)*b)) return 0;
    return !*a && !*b;
}

static char *en_minuscules(const char *s, size_t n) {
    char *r = grym_allouer(n + 1);
    for (size_t k = 0; k < n; k++) r[k] = (char)minuscule((unsigned char)s[k]);
    r[n] = 0;
    return r;
}

static char *rogner(const char *s, size_t n) {   /* sans blancs autour */
    while (n && blanc((unsigned char)*s)) { s++; n--; }
    while (n && blanc((unsigned char)s[n - 1])) n--;
    return grym_formater("%.*s", (int)n, s);
}

static int hex(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    c = minuscule(c);
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/* ---------- Les jeux de caractères ---------- */

static const unsigned short CP1252[32] = {   /* 0x80 à 0x9F ; 0 : non défini */
    0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
    0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178
};

static unsigned long latin9(unsigned char o) {   /* ISO-8859-15 : huit places changent par rapport à ISO-8859-1 */
    switch (o) {
    case 0xA4: return 0x20AC;
    case 0xA6: return 0x0160;
    case 0xA8: return 0x0161;
    case 0xB4: return 0x017D;
    case 0xB8: return 0x017E;
    case 0xBC: return 0x0152;
    case 0xBD: return 0x0153;
    case 0xBE: return 0x0178;
    default: return o;
    }
}

/* De l'UTF-8 vérifié : chaque octet qui ne commence pas un caractère valide devient U+FFFD. */
static void utf8_verifie(Tampon *t, const unsigned char *s, size_t n) {
    for (size_t k = 0; k < n; ) {
        const unsigned char o = s[k];
        size_t l = o < 0x80 ? 1 : (o & 0xE0) == 0xC0 ? 2 : (o & 0xF0) == 0xE0 ? 3 : (o & 0xF8) == 0xF0 ? 4 : 0;
        unsigned long cp = l == 1 ? o : l == 2 ? o & 0x1Fu : l == 3 ? o & 0x0Fu : o & 0x07u;
        int bon = l != 0 && k + l <= n;
        for (size_t q = 1; bon && q < l; q++) {
            if ((s[k + q] & 0xC0) != 0x80) bon = 0;
            else cp = (cp << 6) | (s[k + q] & 0x3Fu);
        }
        if (bon && ((l == 2 && cp < 0x80) || (l == 3 && cp < 0x800) || (l == 4 && cp < 0x10000) || cp > 0x10FFFF
                    || (cp >= 0xD800 && cp <= 0xDFFF))) bon = 0;   /* trop long, hors d'Unicode, demi-paire */
        if (!bon) { t_utf8(t, 0xFFFD); k++; continue; }
        t_ajouter(t, s + k, l);
        k += l;
    }
}

static void vers_utf8(Tampon *t, const unsigned char *s, size_t n, const char *jeu) {
    const char *j = jeu ? jeu : "";
    if (!*j || egal_sans_casse(j, "utf-8") || egal_sans_casse(j, "utf8") || egal_sans_casse(j, "us-ascii")
        || egal_sans_casse(j, "ascii")) {
        /* sans jeu déclaré, ou en US-ASCII : de l'UTF-8 vérifié, ce que les messageries envoient sans le dire */
        utf8_verifie(t, s, n);
        return;
    }
    const int l1 = egal_sans_casse(j, "iso-8859-1") || egal_sans_casse(j, "iso8859-1") || egal_sans_casse(j, "latin1")
                   || egal_sans_casse(j, "latin-1") || egal_sans_casse(j, "l1");
    const int l9 = egal_sans_casse(j, "iso-8859-15") || egal_sans_casse(j, "iso8859-15") || egal_sans_casse(j, "latin9");
    const int w = egal_sans_casse(j, "windows-1252") || egal_sans_casse(j, "cp1252") || egal_sans_casse(j, "x-cp1252");
    for (size_t k = 0; k < n; k++) {
        const unsigned char o = s[k];
        if (o < 0x80) t_octet(t, o);
        else if (l1) t_utf8(t, o);
        else if (l9) t_utf8(t, latin9(o));
        else if (w) t_utf8(t, o < 0xA0 ? (CP1252[o - 0x80] ? CP1252[o - 0x80] : 0xFFFD) : o);
        else t_utf8(t, 0xFFFD);   /* un jeu que GrymoiR ne lit pas */
    }
}

/* ---------- Les codages de transfert ---------- */

static int b64(int c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

static void base64(Tampon *t, const char *s, size_t n) {
    unsigned long acc = 0;
    int bits = 0;
    for (size_t k = 0; k < n && s[k] != '='; k++) {
        const int v = b64((unsigned char)s[k]);
        if (v < 0) continue;   /* fins de ligne, blancs */
        acc = (acc << 6) | (unsigned long)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            t_octet(t, (unsigned char)((acc >> bits) & 0xFF));
        }
    }
}

/* entete : le « Q » des mots encodés (RFC 2047, § 4.2) : « _ » vaut une espace, pas de coupure douce. */
static void quoted_printable(Tampon *t, const char *s, size_t n, int entete) {
    for (size_t k = 0; k < n; k++) {
        const char c = s[k];
        if (entete && c == '_') { t_octet(t, ' '); continue; }
        if (c != '=') { t_octet(t, (unsigned char)c); continue; }
        if (k + 1 < n && s[k + 1] == '\n') { k++; continue; }                          /* coupure douce */
        if (k + 2 < n && s[k + 1] == '\r' && s[k + 2] == '\n') { k += 2; continue; }
        const int h = k + 2 < n ? hex((unsigned char)s[k + 1]) : -1, b = k + 2 < n ? hex((unsigned char)s[k + 2]) : -1;
        if (h >= 0 && b >= 0) { t_octet(t, (unsigned char)(h * 16 + b)); k += 2; }
        else t_octet(t, '=');
    }
}

/* ---------- Les en-têtes ---------- */

typedef struct { char *nom, *valeur; } Entete;
typedef struct { Entete *e; size_t n; } Entetes;

static void entetes_liberer(Entetes *h) {
    for (size_t k = 0; k < h->n; k++) { free(h->e[k].nom); free(h->e[k].valeur); }
    free(h->e);
    h->e = NULL;
    h->n = 0;
}

/* La fin de la ligne qui commence en d (sur le « \n », ou fin) ; *suivante : le début de la ligne d'après. */
static const char *fin_ligne(const char *d, const char *fin, const char **suivante) {
    const char *p = memchr(d, '\n', (size_t)(fin - d));
    if (!p) { *suivante = fin; return fin; }
    *suivante = p + 1;
    return p > d && p[-1] == '\r' ? p - 1 : p;
}

/* Les en-têtes, de d jusqu'à la ligne vide ; rend le début du corps (fin s'il n'y a pas de ligne vide). Les lignes
 * pliées se déplient ; une ligne sans « : » est ignorée. */
static const char *lire_entetes(const char *d, const char *fin, Entetes *h) {
    Tampon v = {0};
    char *nom = NULL;
    size_t cap = 0;
    h->e = NULL;
    h->n = 0;
    const char *p = d;
    for (;;) {
        const char *suivante = fin;
        const char *f = p < fin ? fin_ligne(p, fin, &suivante) : fin;
        const int vide = p >= fin || f == p;
        const int suite = !vide && (*p == ' ' || *p == '\t');
        if (nom && !suite) {   /* l'en-tête en cours est complet */
            if (h->n == cap) {
                cap = cap ? 2 * cap : 16;
                Entete *e = realloc(h->e, cap * sizeof *e);
                if (!e) { fputs("GrymoiR : mémoire épuisée\n", stderr); exit(EXIT_FAILURE); }
                h->e = e;
            }
            h->e[h->n].nom = nom;
            h->e[h->n].valeur = t_rendre(&v);
            h->n++;
            nom = NULL;
        }
        if (vide) {
            free(t_rendre(&v));
            return p >= fin ? fin : suivante;
        }
        if (suite) {
            if (nom) t_ajouter(&v, p, (size_t)(f - p));
        } else {
            const char *dp = memchr(p, ':', (size_t)(f - p));
            if (dp) {
                nom = rogner(p, (size_t)(dp - p));
                const char *x = dp + 1;
                t_ajouter(&v, x, (size_t)(f - x));
            }
        }
        p = suivante;
    }
}

static const char *entete(const Entetes *h, const char *nom) {
    for (size_t k = 0; k < h->n; k++) if (egal_sans_casse(h->e[k].nom, nom)) return h->e[k].valeur;
    return NULL;
}

/* Le texte d'un en-tête : les mots encodés (« =?jeu?B?…?= », « =?jeu?Q?…?= ») décodés ; les blancs entre deux mots
 * encodés voisins disparaissent ; le reste, de l'UTF-8 vérifié ; sur une ligne, sans blancs autour. */
static char *decoder_entete(const char *v) {
    Tampon t = {0};
    const char *p = v;
    int apres_mot = 0;
    while (*p) {
        if (p[0] == '=' && p[1] == '?') {
            const char *q1 = strchr(p + 2, '?');
            const char *q2 = q1 && q1[1] && q1[2] == '?' ? q1 + 2 : NULL;
            const char *f = q2 ? strstr(q2 + 1, "?=") : NULL;
            if (f && f - p < 2000) {
                char *jeu = grym_formater("%.*s", (int)(q1 - (p + 2)), p + 2);
                char *etoile = strchr(jeu, '*');   /* « utf-8*fr » : la langue (RFC 2231) ne compte pas */
                if (etoile) *etoile = 0;
                const char code = (char)minuscule((unsigned char)q1[1]);
                Tampon brut = {0};
                if (code == 'b') base64(&brut, q2 + 1, (size_t)(f - (q2 + 1)));
                else quoted_printable(&brut, q2 + 1, (size_t)(f - (q2 + 1)), 1);
                vers_utf8(&t, brut.d ? brut.d : (const unsigned char *)"", brut.n, jeu);
                free(brut.d);
                free(jeu);
                p = f + 2;
                apres_mot = 1;
                continue;
            }
        }
        if (apres_mot && blanc((unsigned char)*p)) {   /* des blancs : gardés seulement si un mot encodé ne suit pas */
            const char *b = p;
            while (blanc((unsigned char)*b)) b++;
            if (b[0] == '=' && b[1] == '?') { p = b; continue; }
        }
        const char *d = p;
        while (*p && !(p[0] == '=' && p[1] == '?')) p++;
        if (p == d) { t_octet(&t, (unsigned char)*p++); apres_mot = 0; continue; }
        utf8_verifie(&t, (const unsigned char *)d, (size_t)(p - d));
        apres_mot = 0;
    }
    char *brut = t_rendre(&t);
    for (char *x = brut; *x; x++) if (*x == '\r' || *x == '\n' || *x == '\t') *x = ' ';
    char *r = rogner(brut, strlen(brut));
    free(brut);
    return r;
}

/* ---------- Les paramètres (Content-Type, Content-Disposition) ---------- */

/* Le type principal, en minuscules : « text/plain » ; « » s'il manque. */
static char *type_de(const char *v) {
    if (!v) return grym_dupliquer("");
    const char *f = strchr(v, ';');
    char *r = rogner(v, f ? (size_t)(f - v) : strlen(v));
    char *m = en_minuscules(r, strlen(r));
    free(r);
    return m;
}

/* La valeur décodée du paramètre « nom » : « nom=valeur », « nom="valeur" » (avec, par usage, des mots encodés), ou la
 * forme de la RFC 2231 : « nom*=jeu'langue'%C3%A9… », « nom*0=…; nom*1*=… » (morceaux numérotés, « * » s'ils sont
 * encodés en %XX, le jeu dans le premier). NULL s'il manque. */
static char *parametre(const char *v, const char *nom) {
    if (!v) return NULL;
    char *simple = NULL, *etendu = NULL;
    char *morceaux[SEGMENTS_MAX] = {0};
    int encode[SEGMENTS_MAX] = {0};
    const size_t ln = strlen(nom);
    const char *p = strchr(v, ';');
    while (p) {
        p++;
        while (blanc((unsigned char)*p)) p++;
        const char *eg = p;
        while (*eg && *eg != '=' && *eg != ';') eg++;
        if (*eg != '=') { p = *eg ? eg : NULL; continue; }
        char *cle = rogner(p, (size_t)(eg - p));
        const char *x = eg + 1;
        while (*x == ' ' || *x == '\t') x++;
        Tampon val = {0};
        if (*x == '"') {
            for (x++; *x && *x != '"'; x++) {
                if (*x == '\\' && x[1]) x++;
                t_octet(&val, (unsigned char)*x);
            }
            if (*x == '"') x++;
            while (*x && *x != ';') x++;
        } else {
            const char *d = x;
            while (*x && *x != ';') x++;
            char *r = rogner(d, (size_t)(x - d));
            t_ajouter(&val, r, strlen(r));
            free(r);
        }
        char *valeur = t_rendre(&val);
        size_t lc = strlen(cle);
        if (lc >= ln) {
            char *cm = en_minuscules(cle, lc);
            if (!strcmp(cm, nom)) { free(simple); simple = valeur; valeur = NULL; }
            else if (!strncmp(cm, nom, ln) && cm[ln] == '*') {
                const char *s = cm + ln + 1;
                if (!*s) { free(etendu); etendu = valeur; valeur = NULL; }
                else {
                    char *fin_num = NULL;
                    const long rang = strtol(s, &fin_num, 10);
                    if (fin_num != s && rang >= 0 && rang < SEGMENTS_MAX && (!*fin_num || !strcmp(fin_num, "*"))) {
                        free(morceaux[rang]);
                        morceaux[rang] = valeur;
                        encode[rang] = *fin_num == '*';
                        valeur = NULL;
                    }
                }
            }
            free(cm);
        }
        free(valeur);
        free(cle);
        p = *x ? x : NULL;
    }
    char *r = NULL;
    if (etendu || morceaux[0]) {
        /* RFC 2231 : le jeu et la langue en tête (« jeu'langue' »), puis les octets en %XX */
        Tampon brut = {0};
        char *jeu = NULL;
        for (int k = -1; k < SEGMENTS_MAX; k++) {
            const char *m = k < 0 ? etendu : morceaux[k];
            const int pct = k < 0 ? 1 : encode[k];
            if (k >= 0 && !m) break;
            if (!m) continue;
            if (k <= 0 && pct) {
                const char *a1 = strchr(m, '\''), *a2 = a1 ? strchr(a1 + 1, '\'') : NULL;
                if (a2) { free(jeu); jeu = grym_formater("%.*s", (int)(a1 - m), m); m = a2 + 1; }
            }
            for (; *m; m++) {
                const int h = pct && m[0] == '%' ? hex((unsigned char)m[1]) : -1, b = h >= 0 ? hex((unsigned char)m[2]) : -1;
                if (h >= 0 && b >= 0) { t_octet(&brut, (unsigned char)(h * 16 + b)); m += 2; }
                else t_octet(&brut, (unsigned char)*m);
            }
            if (k < 0) break;   /* « nom*= » seul : pas de morceaux */
        }
        Tampon t = {0};
        vers_utf8(&t, brut.d ? brut.d : (const unsigned char *)"", brut.n, jeu);
        free(brut.d);
        free(jeu);
        r = t_rendre(&t);
    } else if (simple) {
        r = decoder_entete(simple);
    }
    free(simple);
    free(etendu);
    for (int k = 0; k < SEGMENTS_MAX; k++) free(morceaux[k]);
    return r;
}

/* ---------- L'expéditeur ---------- */

static void lire_expediteur(const char *v, char **adresse, char **nom) {
    *adresse = grym_dupliquer("");
    *nom = grym_dupliquer("");
    if (!v) return;
    /* la première adresse seulement : une virgule hors guillemets et hors chevrons arrête */
    const char *f = v;
    int guill = 0, chev = 0;
    for (; *f; f++) {
        if (*f == '"' && (f == v || f[-1] != '\\')) guill = !guill;
        else if (!guill && *f == '<') chev = 1;
        else if (!guill && *f == '>') chev = 0;
        else if (!guill && !chev && *f == ',') break;
    }
    char *un = rogner(v, (size_t)(f - v));
    char *inf = strchr(un, '<'), *sup = inf ? strchr(inf, '>') : NULL;
    char *adr = NULL, *affiche = NULL;
    if (inf && sup) {
        adr = rogner(inf + 1, (size_t)(sup - inf - 1));
        affiche = rogner(un, (size_t)(inf - un));
    } else {
        /* « bob@exemple.ch (Bob) » : l'adresse, et le commentaire pour nom */
        char *par = strchr(un, '('), *fpar = par ? strchr(par, ')') : NULL;
        adr = rogner(un, par ? (size_t)(par - un) : strlen(un));
        affiche = par && fpar ? rogner(par + 1, (size_t)(fpar - par - 1)) : grym_dupliquer("");
    }
    size_t la = strlen(affiche);
    if (la >= 2 && affiche[0] == '"' && affiche[la - 1] == '"') {   /* les guillemets, et leurs « \" » */
        Tampon t = {0};
        for (size_t k = 1; k + 1 < la; k++) {
            if (affiche[k] == '\\' && k + 2 < la) k++;
            t_octet(&t, (unsigned char)affiche[k]);
        }
        free(affiche);
        affiche = t_rendre(&t);
    }
    if (strchr(adr, '@') && !strpbrk(adr, " \t\"<>")) {
        for (char *a = strrchr(adr, '@'); *a; a++) *a = (char)minuscule((unsigned char)*a);
        free(*adresse);
        *adresse = adr;
        adr = NULL;
    }
    free(*nom);
    *nom = decoder_entete(affiche);
    free(adr);
    free(affiche);
    free(un);
}

/* ---------- La date ---------- */

/* Jours depuis le 1er janvier 1970 d'une date du calendrier grégorien (H. Hinnant, « chrono-Compatible Low-Level Date
 * Algorithms », de mémoire). */
static long long jours_civils(long long a, int m, int j) {
    a -= m <= 2;
    const long long ere = (a >= 0 ? a : a - 399) / 400;
    const long long ae = a - ere * 400;
    const long long aj = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + j - 1;
    const long long ej = ae * 365 + ae / 4 - ae / 100 + aj;
    return ere * 146097 + ej - 719468;
}

/* « Mon, 30 Nov 2026 10:23:00 +0100 », avec ou sans jour de la semaine, secondes, commentaire final ; un fuseau en
 * chiffres ou en lettres (UT, GMT, Z, EST… ; un autre : temps universel). 1 et *instant ; 0 si illisible. */
static int lire_date(const char *v, long long *instant) {
    static const char *const MOIS[] = { "jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec" };
    char net[256];
    size_t n = 0;
    int par = 0;
    for (const char *p = v; *p && n + 1 < sizeof net; p++) {   /* sans commentaires, sans virgules */
        if (*p == '(') { par++; continue; }
        if (*p == ')') { if (par) par--; continue; }
        if (!par) net[n++] = *p == ',' ? ' ' : *p;
    }
    net[n] = 0;
    char *mots[8];   /* découpés à la main : strtok garde un état commun à tous les fils */
    int nb = 0;
    for (char *t = net; *t && nb < 8; ) {
        while (*t && blanc((unsigned char)*t)) t++;
        if (!*t) break;
        mots[nb++] = t;
        while (*t && !blanc((unsigned char)*t)) t++;
        if (*t) *t++ = 0;
    }
    int k = 0;
    if (nb && !(mots[0][0] >= '0' && mots[0][0] <= '9')) k = 1;   /* le jour de la semaine */
    if (nb - k < 4) return 0;
    char *fin = NULL;
    const long jour = strtol(mots[k], &fin, 10);
    if (*fin || jour < 1 || jour > 31) return 0;
    int mois = -1;
    if (strlen(mots[k + 1]) >= 3) {   /* « Nov », ou « November » : les trois premières lettres */
        char *m3 = en_minuscules(mots[k + 1], 3);
        for (int q = 0; q < 12; q++) if (!strcmp(m3, MOIS[q])) mois = q + 1;
        free(m3);
    }
    if (mois < 0) return 0;
    long an = strtol(mots[k + 2], &fin, 10);
    if (*fin || an < 0) return 0;
    const size_t chiffres = strlen(mots[k + 2]);
    if (chiffres == 2) an += an < 50 ? 2000 : 1900;
    else if (chiffres == 3) an += 1900;
    int h = 0, mi = 0, s = 0;
    char reste = 0;
    const int lus = sscanf(mots[k + 3], "%d:%d:%d%c", &h, &mi, &s, &reste);
    if (lus < 2 || lus > 3 || h > 23 || mi > 59 || s > 60 || h < 0 || mi < 0 || s < 0) return 0;
    long decalage = 0;   /* en minutes, à l'est de Greenwich */
    if (nb - k >= 5) {
        const char *z = mots[k + 4];
        if ((z[0] == '+' || z[0] == '-') && strlen(z) == 5) {
            int ok = 1;
            for (int q = 1; q < 5; q++) if (z[q] < '0' || z[q] > '9') ok = 0;
            if (!ok) return 0;
            decalage = ((z[1] - '0') * 10 + (z[2] - '0')) * 60 + (z[3] - '0') * 10 + (z[4] - '0');
            if (z[0] == '-') decalage = -decalage;
        } else {
            static const struct { const char *nom; int heures; } FUSEAUX[] = {
                { "est", -5 }, { "edt", -4 }, { "cst", -6 }, { "cdt", -5 }, { "mst", -7 }, { "mdt", -6 }, { "pst", -8 }, { "pdt", -7 }
            };
            char *zm = en_minuscules(z, strlen(z));
            for (size_t q = 0; q < sizeof FUSEAUX / sizeof FUSEAUX[0]; q++) if (!strcmp(zm, FUSEAUX[q].nom)) decalage = FUSEAUX[q].heures * 60L;
            free(zm);
        }
    }
    *instant = jours_civils(an, mois, (int)jour) * 86400LL + h * 3600LL + mi * 60LL + s - decalage * 60LL;
    return 1;
}

/* ---------- Le HTML, en texte ---------- */

static int nom_de_bloc(const char *n) {
    static const char *const BLOCS[] = { "p", "div", "br", "li", "tr", "h1", "h2", "h3", "h4", "h5", "h6", "table", "ul", "ol",
                                         "blockquote", "hr", "title", "section", "article", "header", "footer" };
    for (size_t k = 0; k < sizeof BLOCS / sizeof BLOCS[0]; k++) if (!strcmp(n, BLOCS[k])) return 1;
    return 0;
}

static unsigned long entite_nommee(const char *n) {
    static const struct { const char *nom; unsigned long cp; } E[] = {
        { "amp", '&' }, { "lt", '<' }, { "gt", '>' }, { "quot", '"' }, { "apos", '\'' }, { "nbsp", 0xA0 },
        { "eacute", 0xE9 }, { "egrave", 0xE8 }, { "ecirc", 0xEA }, { "euml", 0xEB }, { "agrave", 0xE0 }, { "acirc", 0xE2 },
        { "auml", 0xE4 }, { "ccedil", 0xE7 }, { "ocirc", 0xF4 }, { "ouml", 0xF6 }, { "ugrave", 0xF9 }, { "ucirc", 0xFB },
        { "uuml", 0xFC }, { "icirc", 0xEE }, { "iuml", 0xEF }, { "Eacute", 0xC9 }, { "Egrave", 0xC8 }, { "Ecirc", 0xCA },
        { "Agrave", 0xC0 }, { "Ccedil", 0xC7 }, { "laquo", 0xAB }, { "raquo", 0xBB }, { "euro", 0x20AC },
        { "hellip", 0x2026 }, { "rsquo", 0x2019 }, { "lsquo", 0x2018 }, { "ldquo", 0x201C }, { "rdquo", 0x201D },
        { "ndash", 0x2013 }, { "mdash", 0x2014 }, { "copy", 0xA9 }, { "reg", 0xAE }, { "deg", 0xB0 }
    };
    for (size_t k = 0; k < sizeof E / sizeof E[0]; k++) if (!strcmp(n, E[k].nom)) return E[k].cp;
    return 0;
}

/* Le texte d'un HTML (déjà en UTF-8) : sans balises, sans « style » ni « script » ni commentaires ; les blancs du
 * HTML réduits à une espace ; une ligne par bloc ; les entités décodées (une inconnue reste telle quelle). */
static char *html_en_texte(const char *s) {
    Tampon t = {0};
    int espace = 0, ligne = 1;   /* une espace en attente ; au début d'une ligne */
    for (const char *p = s; *p; ) {
        if (*p == '<') {
            if (!strncmp(p, "<!--", 4)) {
                const char *f = strstr(p + 4, "-->");
                p = f ? f + 3 : p + strlen(p);
                continue;
            }
            const char *f = strchr(p, '>');
            if (!f) break;
            const char *n = p + 1;
            const int ferme = *n == '/';
            if (ferme) n++;
            size_t l = 0;
            while (n[l] && ((n[l] >= 'a' && n[l] <= 'z') || (n[l] >= 'A' && n[l] <= 'Z') || (n[l] >= '0' && n[l] <= '9'))) l++;
            char *nom = en_minuscules(n, l);
            p = f + 1;
            if (!ferme && (!strcmp(nom, "style") || !strcmp(nom, "script"))) {   /* jusqu'à sa balise fermante */
                char *x = grym_formater("</%s", nom);
                const char *q = p;
                for (; *q; q++) {
                    size_t k = 0;
                    while (x[k] && minuscule((unsigned char)q[k]) == x[k]) k++;
                    if (!x[k]) break;
                }
                free(x);
                const char *g = *q ? strchr(q, '>') : NULL;
                p = g ? g + 1 : q;
            } else if (nom_de_bloc(nom)) {
                if (!ligne) t_octet(&t, '\n');
                ligne = 1;
                espace = 0;
            }
            free(nom);
            continue;
        }
        if (blanc((unsigned char)*p)) { espace = 1; p++; continue; }
        if (espace && !ligne) t_octet(&t, ' ');
        espace = 0;
        ligne = 0;
        if (*p == '&') {
            const char *f = strchr(p, ';');
            if (f && f - p <= 10) {
                unsigned long cp = 0;
                if (p[1] == '#') cp = p[2] == 'x' || p[2] == 'X' ? strtoul(p + 3, NULL, 16) : strtoul(p + 2, NULL, 10);
                else {
                    char *n = grym_formater("%.*s", (int)(f - p - 1), p + 1);
                    cp = entite_nommee(n);
                    free(n);
                }
                if (cp) { t_utf8(&t, cp); p = f + 1; continue; }
            }
        }
        t_octet(&t, (unsigned char)*p++);
    }
    char *r = t_rendre(&t);
    char *x = rogner(r, strlen(r));
    free(r);
    return x;
}

/* ---------- Les parties ---------- */

typedef struct {
    MimeCourriel *c;
    char *plain, *html;   /* la première partie texte et la première HTML, en UTF-8 */
    size_t cap_pieces;
} Lecture;

/* Le texte d'une partie : décodé, en UTF-8, fins de ligne « \n », sans blancs ni lignes vides à la fin. */
static char *texte_de(const unsigned char *o, size_t n, const char *jeu) {
    Tampon t = {0};
    vers_utf8(&t, o ? o : (const unsigned char *)"", n, jeu);
    char *brut = t_rendre(&t);
    Tampon u = {0};
    for (const char *p = brut; *p; p++) {
        if (*p == '\r') { t_octet(&u, '\n'); if (p[1] == '\n') p++; }
        else t_octet(&u, (unsigned char)*p);
    }
    free(brut);
    char *r = t_rendre(&u);
    size_t l = strlen(r);
    while (l && blanc((unsigned char)r[l - 1])) r[--l] = 0;
    return r;
}

static void ajouter_piece(Lecture *L, char *nom, char *type, Tampon *o) {
    MimeCourriel *c = L->c;
    if (c->nb_pieces == L->cap_pieces) {
        L->cap_pieces = L->cap_pieces ? 2 * L->cap_pieces : 4;
        MimePiece *p = realloc(c->pieces, L->cap_pieces * sizeof *p);
        if (!p) { fputs("GrymoiR : mémoire épuisée\n", stderr); exit(EXIT_FAILURE); }
        c->pieces = p;
    }
    MimePiece *p = &c->pieces[c->nb_pieces++];
    p->nom = nom && *nom ? nom : (free(nom), grym_dupliquer("pièce"));
    p->type = type;
    p->taille = o->n;
    p->octets = o->d ? o->d : grym_allouer(1);
    o->d = NULL;
    o->n = o->cap = 0;
}

static void lire_partie(Lecture *L, const Entetes *h, const char *d, const char *fin, int profondeur);

/* Les parties d'un multipart, entre ses frontières « --frontière » ; sans frontière fermante, la dernière va jusqu'au
 * bout. Le préambule et l'épilogue sont ignorés. */
static void lire_multipart(Lecture *L, const char *frontiere, const char *d, const char *fin, int profondeur) {
    char *marque = grym_formater("--%s", frontiere);
    const size_t lm = strlen(marque);
    const char *debut_partie = NULL;
    for (const char *p = d; p < fin; ) {
        const char *suivante;
        const char *f = fin_ligne(p, fin, &suivante);
        const size_t l = (size_t)(f - p);
        if (l >= lm && !memcmp(p, marque, lm)) {
            const char *x = p + lm;
            const int derniere = (size_t)(f - x) >= 2 && x[0] == '-' && x[1] == '-';
            if (derniere) x += 2;
            while (x < f && (*x == ' ' || *x == '\t')) x++;
            if (x == f) {   /* une ligne de frontière */
                if (debut_partie) {
                    const char *fp = p;   /* la fin de ligne avant la frontière lui appartient */
                    if (fp > debut_partie && fp[-1] == '\n') fp--;
                    if (fp > debut_partie && fp[-1] == '\r') fp--;
                    Entetes h = {0};
                    const char *corps = lire_entetes(debut_partie, fp, &h);
                    lire_partie(L, &h, corps, fp, profondeur + 1);
                    entetes_liberer(&h);
                }
                debut_partie = derniere ? NULL : suivante;
                if (derniere) break;
            }
        }
        p = suivante;
    }
    if (debut_partie && debut_partie < fin) {
        Entetes h = {0};
        const char *corps = lire_entetes(debut_partie, fin, &h);
        lire_partie(L, &h, corps, fin, profondeur + 1);
        entetes_liberer(&h);
    }
    free(marque);
}

static void lire_partie(Lecture *L, const Entetes *h, const char *d, const char *fin, int profondeur) {
    if (profondeur > PROFONDEUR_MAX) return;
    const char *ct = entete(h, "Content-Type"), *cd = entete(h, "Content-Disposition");
    const char *cte = entete(h, "Content-Transfer-Encoding");
    char *type = type_de(ct);
    if (!*type) { free(type); type = grym_dupliquer("text/plain"); }
    if (!strncmp(type, "multipart/", 10)) {
        char *frontiere = parametre(ct, "boundary");
        if (frontiere && *frontiere) lire_multipart(L, frontiere, d, fin, profondeur);
        free(frontiere);
        free(type);
        return;
    }
    char *disposition = type_de(cd);
    char *nom = parametre(cd, "filename");
    if (!nom) nom = parametre(ct, "name");
    char *codage = type_de(cte);
    Tampon o = {0};
    if (!strcmp(codage, "base64")) base64(&o, d, (size_t)(fin - d));
    else if (!strcmp(codage, "quoted-printable")) quoted_printable(&o, d, (size_t)(fin - d), 0);
    else t_ajouter(&o, d, (size_t)(fin - d));
    const int texte = !strcmp(type, "text/plain") || !strcmp(type, "text/html");
    if (!strcmp(disposition, "attachment") || nom || !texte) {
        ajouter_piece(L, nom, type, &o);
        nom = NULL;
        type = NULL;
    } else {
        char *jeu = parametre(ct, "charset");
        char **ou = !strcmp(type, "text/plain") ? &L->plain : &L->html;
        if (!*ou) *ou = texte_de(o.d, o.n, jeu);
        free(jeu);
    }
    free(o.d);
    free(codage);
    free(nom);
    free(disposition);
    free(type);
}

/* ---------- Le message ---------- */

int mime_lire(const char *brut, size_t n, MimeCourriel *c, char **erreur) {
    memset(c, 0, sizeof *c);
    *erreur = NULL;
    size_t k = 0;
    while (k < n && blanc((unsigned char)brut[k])) k++;
    if (k == n) {
        *erreur = grym_dupliquer("Le courriel est vide.");
        return 0;
    }
    const char *fin = brut + n;
    Entetes h = {0};
    const char *corps = lire_entetes(brut, fin, &h);
    lire_expediteur(entete(&h, "From"), &c->expediteur, &c->nom_expediteur);
    const char *objet = entete(&h, "Subject");
    c->objet = decoder_entete(objet ? objet : "");
    const char *id = entete(&h, "Message-ID");
    if (id) {
        char *x = rogner(id, strlen(id));
        size_t l = strlen(x);
        c->identifiant = l >= 2 && x[0] == '<' && x[l - 1] == '>' ? grym_formater("%.*s", (int)(l - 2), x + 1) : grym_dupliquer(x);
        free(x);
    } else c->identifiant = grym_dupliquer("");
    const char *date = entete(&h, "Date");
    c->a_date = date && lire_date(date, &c->instant);
    if (!c->a_date) c->instant = 0;
    Lecture L = { c, NULL, NULL, 0 };
    lire_partie(&L, &h, corps, fin, 0);
    entetes_liberer(&h);
    if (L.plain) { c->texte = L.plain; free(L.html); }
    else if (L.html) { c->texte = html_en_texte(L.html); free(L.html); }
    else c->texte = grym_dupliquer("");
    return 1;
}

void mime_liberer(MimeCourriel *c) {
    free(c->expediteur);
    free(c->nom_expediteur);
    free(c->objet);
    free(c->texte);
    free(c->identifiant);
    for (size_t k = 0; k < c->nb_pieces; k++) {
        free(c->pieces[k].nom);
        free(c->pieces[k].type);
        free(c->pieces[k].octets);
    }
    free(c->pieces);
    memset(c, 0, sizeof *c);
}

char *mime_designation(const MimeCourriel *c, long long uid) {
    if (!c) return grym_formater("n° %lld", uid);
    const char *objet = c->objet ? c->objet : "";
    if (c->expediteur && *c->expediteur) return grym_formater("« %s », de %s", objet, c->expediteur);
    return grym_formater("« %s »", objet);
}
