/* Les mesures d'une vidéo (grammaire 3.68, § 15.11) : voir video.h. Tout ce qui vient du fichier est tenu pour faux
 * tant qu'il n'est pas borné : chaque taille est comparée à ce qui reste, chaque lecture passe par `lire`, qui ne rend
 * que ce que la source a ; les boucles ont un plafond. Un fichier abîmé donne « ce n'est pas une vidéo », ou des mesures
 * partielles, jamais un abandon. */
#define _POSIX_C_SOURCE 200809L   /* fseeko */
#define _FILE_OFFSET_BITS 64

#include "video.h"

#include "chemins.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ENTETE_MAX (256L * 1024 * 1024)   /* un « moov » plus gros n'est pas lu (dix heures à 60 images : 9 Mo) */
#define BOITES_MAX 2000000L               /* boîtes de premier niveau parcourues, fragments compris */
#define PROFONDEUR_MAX 12

typedef struct {
    VideoLire lire;
    void *contexte;
    long long taille;
} Source;

static size_t lire_a(const Source *s, long long ou, unsigned char *t, size_t n) {
    if (ou < 0 || ou >= s->taille) return 0;
    if ((long long)n > s->taille - ou) n = (size_t)(s->taille - ou);
    return s->lire(s->contexte, ou, t, n);
}

static uint32_t be32(const unsigned char *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint64_t be64(const unsigned char *p) { return ((uint64_t)be32(p) << 32) | be32(p + 4); }

static long pgcd(long a, long b) {
    while (b) { long r = a % b; a = b; b = r; }
    return a ? a : 1;
}

static void cadence(MesuresVideo *m, uint64_t num, uint64_t den) {
    if (!num || !den || num > 2000000000UL || den > 2000000000UL) return;
    const long g = pgcd((long)num, (long)den);
    m->cadence_num = (long)num / g;
    m->cadence_den = (long)den / g;
}

/* Une cadence mesurée (images par seconde, à peu près) ramenée à une cadence courante si elle en est proche, à
 * `tolerance` près ; sinon gardée telle quelle, au millième. */
static void cadence_proche(MesuresVideo *m, double ips, double tolerance) {
    static const long COURANTES[][2] = { { 24000, 1001 }, { 24, 1 }, { 25, 1 }, { 30000, 1001 }, { 30, 1 }, { 48, 1 }, { 50, 1 },
                                         { 60000, 1001 }, { 60, 1 }, { 90, 1 }, { 100, 1 }, { 120000, 1001 }, { 120, 1 },
                                         { 144, 1 }, { 240, 1 }, { 15, 1 }, { 12, 1 }, { 10, 1 } };
    if (!(ips > 0.01 && ips < 100000.0)) return;
    long meilleur = -1;
    double ecart = tolerance;
    for (size_t k = 0; k < sizeof COURANTES / sizeof *COURANTES; k++) {
        const double c = (double)COURANTES[k][0] / (double)COURANTES[k][1];
        const double e = (ips > c ? ips - c : c - ips) / c;
        if (e < ecart) { ecart = e; meilleur = (long)k; }
    }
    if (meilleur >= 0) cadence(m, (uint64_t)COURANTES[meilleur][0], (uint64_t)COURANTES[meilleur][1]);
    else cadence(m, (uint64_t)(ips * 1000.0 + 0.5), 1000);
}

/* ---------------------------------------------------------------- */
/* MP4 et MOV : des boîtes (taille, nom, contenu)                   */
/* ---------------------------------------------------------------- */

typedef struct {
    const unsigned char *o;   /* le contenu, après l'en-tête de la boîte */
    size_t n;
    char nom[4];
} Boite;

/* La boîte qui commence en *p dans (o, n) ; avance *p. 0 quand il n'y en a plus, ou qu'elle ment sur sa taille. */
static int boite_suivante(const unsigned char *o, size_t n, size_t *p, Boite *b) {
    if (*p > n || n - *p < 8) return 0;
    uint64_t t = be32(o + *p);
    size_t entete = 8;
    memcpy(b->nom, o + *p + 4, 4);
    if (t == 1) {
        if (n - *p < 16) return 0;
        t = be64(o + *p + 8);
        entete = 16;
    } else if (t == 0) t = n - *p;
    if (t < entete || t > n - *p) return 0;
    b->o = o + *p + entete;
    b->n = (size_t)t - entete;
    *p += (size_t)t;
    return 1;
}

static int nom_est(const Boite *b, const char *nom) { return memcmp(b->nom, nom, 4) == 0; }

typedef struct {
    int video, son;
    uint32_t id;
    uint32_t echelle;          /* unités par seconde de la piste (mdhd) */
    uint64_t duree;            /* dans cette échelle */
    uint64_t echantillons;     /* stsz, ou la somme de stts */
    uint64_t battements;       /* la somme des durées d'images (stts), dans l'échelle de la piste */
    uint32_t pas;              /* la durée d'image la plus fréquente (stts) */
    int largeur, hauteur;
} Piste;

static void lire_stbl(const unsigned char *o, size_t n, Piste *t) {
    size_t p = 0;
    Boite b;
    uint64_t somme = 0, compte_stsz = 0;
    int a_stsz = 0;
    while (boite_suivante(o, n, &p, &b)) {
        if (nom_est(&b, "stsd") && b.n >= 16 + 8 + 16 + 4) {
            /* version et drapeaux (4), nombre (4) ; l'entrée : taille (4), codec (4), réservé (6), référence (2),
             * puis, pour une image : 16 octets, largeur (2), hauteur (2) */
            const unsigned char *e = b.o + 8;
            t->largeur = (e[32] << 8) | e[33];
            t->hauteur = (e[34] << 8) | e[35];
        } else if (nom_est(&b, "stts") && b.n >= 8) {
            uint64_t entrees = be32(b.o + 4);
            if (entrees > (b.n - 8) / 8) entrees = (b.n - 8) / 8;
            uint64_t plus = 0;
            for (uint64_t k = 0; k < entrees; k++) {
                const uint32_t combien = be32(b.o + 8 + k * 8), pas = be32(b.o + 12 + k * 8);
                somme += combien;
                t->battements += (uint64_t)combien * pas;
                if (combien > plus && pas) { plus = combien; t->pas = pas; }
            }
        } else if (nom_est(&b, "stsz") && b.n >= 12) { compte_stsz = be32(b.o + 8); a_stsz = 1; }
        else if (nom_est(&b, "stz2") && b.n >= 12) { compte_stsz = be32(b.o + 8); a_stsz = 1; }
    }
    t->echantillons = a_stsz && compte_stsz ? compte_stsz : somme;
}

static void lire_piste(const unsigned char *o, size_t n, Piste *t, int niveau) {
    if (niveau > PROFONDEUR_MAX) return;
    size_t p = 0;
    Boite b;
    while (boite_suivante(o, n, &p, &b)) {
        if (nom_est(&b, "tkhd") && b.n >= 4) {
            const int v1 = b.o[0] == 1;
            if (b.n >= (size_t)(v1 ? 24 : 16)) t->id = be32(b.o + (v1 ? 20 : 12));
        } else if (nom_est(&b, "mdhd") && b.n >= 4) {
            const int v1 = b.o[0] == 1;
            if (v1 && b.n >= 32) { t->echelle = be32(b.o + 20); t->duree = be64(b.o + 24); }
            else if (!v1 && b.n >= 20) { t->echelle = be32(b.o + 12); t->duree = be32(b.o + 16); }
        } else if (nom_est(&b, "hdlr") && b.n >= 12) {
            t->video |= memcmp(b.o + 8, "vide", 4) == 0;
            t->son |= memcmp(b.o + 8, "soun", 4) == 0;
        } else if (nom_est(&b, "stbl")) lire_stbl(b.o, b.n, t);
        else if (nom_est(&b, "mdia") || nom_est(&b, "minf")) lire_piste(b.o, b.n, t, niveau + 1);
    }
}

/* Les images de la piste `id` dans un fragment (« moof ») : leur nombre, la somme de leurs durées (celle de « trex »,
 * `pas_defaut`, quand le fragment ne la dit pas) et la durée d'une image si elle y est dite. */
static void lire_fragment(const unsigned char *o, size_t n, uint32_t id, uint32_t pas_defaut, uint64_t *images,
                          uint64_t *battements, uint32_t *pas) {
    size_t p = 0;
    Boite traf;
    while (boite_suivante(o, n, &p, &traf)) {
        if (!nom_est(&traf, "traf")) continue;
        size_t q = 0;
        Boite b;
        int la_piste = 0;
        uint32_t pas_ici = 0;
        while (boite_suivante(traf.o, traf.n, &q, &b)) {
            if (nom_est(&b, "tfhd") && b.n >= 8) {
                const uint32_t drapeaux = be32(b.o) & 0xFFFFFF;
                la_piste = be32(b.o + 4) == id;
                size_t ou = 8;
                if (drapeaux & 0x1) ou += 8;
                if (drapeaux & 0x2) ou += 4;
                if ((drapeaux & 0x8) && b.n >= ou + 4) pas_ici = be32(b.o + ou);
            } else if (nom_est(&b, "trun") && b.n >= 8 && la_piste) {
                const uint32_t drapeaux = be32(b.o) & 0xFFFFFF;
                uint64_t combien = be32(b.o + 4);
                size_t ou = 8;
                if (drapeaux & 0x1) ou += 4;
                if (drapeaux & 0x4) ou += 4;
                /* chaque image : durée (0x100), taille (0x200), drapeaux (0x400), décalage (0x800), 4 octets chacun */
                const size_t par_image = ((drapeaux & 0x100) ? 4 : 0) + ((drapeaux & 0x200) ? 4 : 0)
                                       + ((drapeaux & 0x400) ? 4 : 0) + ((drapeaux & 0x800) ? 4 : 0);
                if (par_image && (b.n < ou || combien > (b.n - ou) / par_image)) combien = b.n < ou ? 0 : (b.n - ou) / par_image;
                *images += combien;
                if (drapeaux & 0x100) {
                    for (uint64_t k = 0; k < combien; k++) *battements += be32(b.o + ou + k * par_image);
                    if (combien && !pas_ici) pas_ici = be32(b.o + ou);
                } else *battements += combien * (uint64_t)(pas_ici ? pas_ici : pas_defaut);
            }
        }
        if (la_piste && pas_ici && !*pas) *pas = pas_ici;
    }
}

static unsigned char *charger(const Source *s, long long ou, uint64_t n) {
    if (n == 0 || n > (uint64_t)ENTETE_MAX) return NULL;
    unsigned char *t = malloc((size_t)n);
    if (!t) return NULL;
    if (lire_a(s, ou, t, (size_t)n) != (size_t)n) { free(t); return NULL; }
    return t;
}

static int mesurer_mp4(const Source *s, MesuresVideo *m) {
    unsigned char e[16];
    long long ou = 0;
    long long ou_moov = -1, premier_moof = -1;
    uint64_t taille_moov = 0;
    int a_ftyp = 0, quicktime = 0, connue = 0;
    for (long k = 0; k < BOITES_MAX && ou_moov < 0; k++) {
        if (lire_a(s, ou, e, 8) != 8) break;
        uint64_t t = be32(e);
        long long entete = 8;
        if (t == 1) {
            if (lire_a(s, ou + 8, e + 8, 8) != 8) break;
            t = be64(e + 8);
            entete = 16;
        } else if (t == 0) t = (uint64_t)(s->taille - ou);
        if (t < (uint64_t)entete || t > (uint64_t)(s->taille - ou)) {
            /* la dernière boîte d'un enregistrement coupé net dépasse le fichier : ce qui précède reste lisible */
            break;
        }
        if (memcmp(e + 4, "ftyp", 4) == 0) {
            unsigned char marque[4];
            a_ftyp = 1;
            if (t >= (uint64_t)entete + 4 && lire_a(s, ou + entete, marque, 4) == 4) quicktime = memcmp(marque, "qt  ", 4) == 0;
        } else if (memcmp(e + 4, "moov", 4) == 0) { ou_moov = ou + entete; taille_moov = t - (uint64_t)entete; }
        else if (memcmp(e + 4, "moof", 4) == 0 && premier_moof < 0) premier_moof = ou;
        if (k == 0) {
            static const char *const DEBUTS[] = { "ftyp", "moov", "mdat", "wide", "free", "skip", "pnot" };
            for (size_t q = 0; q < sizeof DEBUTS / sizeof *DEBUTS; q++) connue |= memcmp(e + 4, DEBUTS[q], 4) == 0;
            if (!connue) return 0;
        }
        ou += (long long)t;
    }
    if (ou_moov < 0) return 0;
    unsigned char *moov = charger(s, ou_moov, taille_moov);
    if (!moov) return 0;
    Piste video;
    memset(&video, 0, sizeof video);
    int a_video = 0, sons = 0, fragments = 0;
    uint32_t echelle_film = 0, pas_trex = 0;
    uint64_t duree_film = 0, duree_fragments = 0;
    size_t p = 0;
    Boite b;
    while (boite_suivante(moov, (size_t)taille_moov, &p, &b)) {
        if (nom_est(&b, "trak")) {
            Piste t;
            memset(&t, 0, sizeof t);
            lire_piste(b.o, b.n, &t, 0);
            if (t.video && !a_video) { video = t; a_video = 1; }
            else if (t.son) sons++;
        } else if (nom_est(&b, "mvhd") && b.n >= 4) {
            const int v1 = b.o[0] == 1;
            if (v1 && b.n >= 32) { echelle_film = be32(b.o + 20); duree_film = be64(b.o + 24); }
            else if (!v1 && b.n >= 20) { echelle_film = be32(b.o + 12); duree_film = be32(b.o + 16); }
        }
    }
    /* « mvex » vient après les pistes ou avant : relu une fois la piste vidéo connue */
    p = 0;
    while (a_video && boite_suivante(moov, (size_t)taille_moov, &p, &b)) {
        if (!nom_est(&b, "mvex")) continue;
        fragments = 1;
        size_t q = 0;
        Boite x;
        while (boite_suivante(b.o, b.n, &q, &x)) {
            if (nom_est(&x, "mehd") && x.n >= 8) duree_fragments = x.o[0] == 1 && x.n >= 12 ? be64(x.o + 4) : be32(x.o + 4);
            else if (nom_est(&x, "trex") && x.n >= 24 && be32(x.o + 4) == video.id) pas_trex = be32(x.o + 12);
        }
    }
    free(moov);
    if (!a_video) return 0;
    m->format = a_ftyp && !quicktime ? "MP4" : "MOV";
    m->largeur = video.largeur;
    m->hauteur = video.hauteur;
    m->pistes_son = sons;
    uint64_t images = video.echantillons, battements = video.battements;
    uint32_t pas = video.pas;
    if (!images && (fragments || premier_moof >= 0)) {
        /* un fichier en fragments : ses images se comptent de fragment en fragment (un enregistrement coupé net par
         * une panne se lit ainsi jusqu'au dernier fragment entier) */
        uint32_t pas_fragment = 0;
        uint64_t images_en_attente = 0, battements_en_attente = 0;
        ou = premier_moof >= 0 ? premier_moof : ou;
        for (long k = 0; k < BOITES_MAX; k++) {
            if (lire_a(s, ou, e, 8) != 8) break;
            uint64_t t = be32(e);
            long long entete = 8;
            if (t == 1) {
                if (lire_a(s, ou + 8, e + 8, 8) != 8) break;
                t = be64(e + 8);
                entete = 16;
            } else if (t == 0) t = (uint64_t)(s->taille - ou);
            if (t < (uint64_t)entete || t > (uint64_t)(s->taille - ou)) break;
            /* un fragment ne compte qu'une fois ses images (« mdat », la boîte suivante) entières dans le fichier */
            images += images_en_attente;
            battements += battements_en_attente;
            images_en_attente = battements_en_attente = 0;
            if (memcmp(e + 4, "moof", 4) == 0) {
                unsigned char *f = charger(s, ou + entete, t - (uint64_t)entete);
                if (f) lire_fragment(f, (size_t)(t - (uint64_t)entete), video.id, pas_trex, &images_en_attente,
                                     &battements_en_attente, &pas_fragment);
                free(f);
            }
            ou += (long long)t;
        }
        if (ou >= s->taille) { images += images_en_attente; battements += battements_en_attente; }
        if (!pas) pas = pas_trex ? pas_trex : pas_fragment;
        if (!images && pas && video.echelle) {   /* aucun fragment lisible : la durée annoncée, s'il y en a une */
            const double secondes = duree_fragments && echelle_film ? (double)duree_fragments / echelle_film
                                  : video.duree ? (double)video.duree / video.echelle
                                  : duree_film && echelle_film ? (double)duree_film / echelle_film : 0.0;
            images = (uint64_t)(secondes * video.echelle / pas + 0.5);
        }
    }
    if (pas && video.echelle) cadence(m, video.echelle, pas);
    else if (images && video.duree && video.echelle)
        cadence_proche(m, (double)images * video.echelle / (double)video.duree, 0.002);
    /* la durée, en images à la cadence du fichier : pour une cadence constante, le nombre d'images ; pour une cadence
     * variable (une capture d'écran qui saute des images), le temps du film compté à sa cadence la plus fréquente */
    if (pas && battements && battements / pas < (uint64_t)1 << 62) {
        const uint64_t au_temps = (battements + pas / 2) / pas;
        const uint64_t ecart = au_temps > images ? au_temps - images : images - au_temps;
        if (ecart > 1 && ecart > images / 50) images = au_temps;   /* à 2 % près, c'est une cadence constante */
    }
    m->images = images > (uint64_t)1 << 62 ? 0 : (long long)images;
    return 1;
}

/* ---------------------------------------------------------------- */
/* MKV et WebM : des éléments EBML (identifiant, taille, contenu)   */
/* ---------------------------------------------------------------- */

#define TAILLE_INCONNUE UINT64_MAX

/* Un identifiant EBML (1 à 4 octets, marque de longueur gardée) ; 0 s'il est faux. */
static size_t ebml_id(const unsigned char *o, size_t n, uint32_t *id) {
    if (!n) return 0;
    size_t l = o[0] & 0x80 ? 1 : o[0] & 0x40 ? 2 : o[0] & 0x20 ? 3 : o[0] & 0x10 ? 4 : 0;
    if (!l || l > n) return 0;
    *id = 0;
    for (size_t k = 0; k < l; k++) *id = (*id << 8) | o[k];
    return l;
}

/* Une taille EBML (1 à 8 octets, marque de longueur retirée) ; tous les bits à 1 : taille inconnue. */
static size_t ebml_taille(const unsigned char *o, size_t n, uint64_t *t) {
    if (!n || !o[0]) return 0;
    size_t l = 1;
    unsigned char marque = 0x80;
    while (!(o[0] & marque)) { marque >>= 1; l++; }
    if (l > n) return 0;
    uint64_t v = o[0] & (marque - 1);
    int pleins = v == (uint64_t)(marque - 1);
    for (size_t k = 1; k < l; k++) { v = (v << 8) | o[k]; pleins &= o[k] == 0xFF; }
    *t = pleins ? TAILLE_INCONNUE : v;
    return l;
}

typedef struct {
    uint32_t id;
    const unsigned char *o;
    size_t n;
} Element;

static int element_suivant(const unsigned char *o, size_t n, size_t *p, Element *e) {
    if (*p >= n) return 0;
    const size_t li = ebml_id(o + *p, n - *p, &e->id);
    if (!li) return 0;
    uint64_t t;
    const size_t lt = ebml_taille(o + *p + li, n - *p - li, &t);
    if (!lt) return 0;
    const size_t reste = n - *p - li - lt;
    if (t == TAILLE_INCONNUE) t = reste;
    if (t > reste) return 0;
    e->o = o + *p + li + lt;
    e->n = (size_t)t;
    *p += li + lt + (size_t)t;
    return 1;
}

static uint64_t ebml_entier(const Element *e) {
    uint64_t v = 0;
    for (size_t k = 0; k < e->n && k < 8; k++) v = (v << 8) | e->o[k];
    return v;
}

static double ebml_flottant(const Element *e) {
    if (e->n == 4) { float f; uint32_t b = be32(e->o); memcpy(&f, &b, 4); return f; }
    if (e->n == 8) { double d; uint64_t b = be64(e->o); memcpy(&d, &b, 8); return d; }
    return 0.0;
}

/* Les images de la piste `piste` dans un amas (« Cluster ») : leurs instants, pour estimer la cadence quand l'en-tête
 * ne la donne pas. */
static void instants_d_amas(const unsigned char *o, size_t n, uint64_t piste, long long *instants, size_t *nb, size_t max) {
    size_t p = 0;
    Element e;
    long long base = 0;
    while (*nb < max && element_suivant(o, n, &p, &e)) {
        if (e.id == 0xE7) base = (long long)ebml_entier(&e);
        else if (e.id == 0xA3 || e.id == 0xA0) {   /* SimpleBlock, ou BlockGroup qui porte un Block (0xA1) */
            const unsigned char *bo = e.o;
            size_t bn = e.n;
            if (e.id == 0xA0) {
                size_t q = 0;
                Element x;
                bn = 0;
                while (element_suivant(e.o, e.n, &q, &x)) if (x.id == 0xA1) { bo = x.o; bn = x.n; break; }
            }
            uint64_t num;
            const size_t l = ebml_taille(bo, bn, &num);
            if (!l || bn < l + 2 || num != piste) continue;
            const int rel = (int16_t)(uint16_t)((bo[l] << 8) | bo[l + 1]);
            instants[(*nb)++] = base + rel;
        }
    }
}

static int comparer_instants(const void *a, const void *b) {
    const long long x = *(const long long *)a, y = *(const long long *)b;
    return x < y ? -1 : x > y;
}

static int mesurer_matroska(const Source *s, MesuresVideo *m) {
    unsigned char e[64];
    size_t lu = lire_a(s, 0, e, sizeof e);
    uint32_t id;
    uint64_t t;
    size_t li = ebml_id(e, lu, &id);
    if (!li || id != 0x1A45DFA3) return 0;
    size_t lt = ebml_taille(e + li, lu - li, &t);
    if (!lt || t == TAILLE_INCONNUE || t > 4096) return 0;
    int webm = 0;
    {
        unsigned char *h = charger(s, (long long)(li + lt), t);
        if (!h) return 0;
        size_t p = 0;
        Element x;
        while (element_suivant(h, (size_t)t, &p, &x))
            if (x.id == 0x4282) webm = x.n == 4 && memcmp(x.o, "webm", 4) == 0;
        free(h);
    }
    long long ou = (long long)(li + lt + t);
    lu = lire_a(s, ou, e, 16);
    li = ebml_id(e, lu, &id);
    if (!li || id != 0x18538067) return 0;   /* Segment */
    lt = ebml_taille(e + li, lu - li, &t);
    if (!lt) return 0;
    ou += (long long)(li + lt);
    const long long fin = t == TAILLE_INCONNUE || (long long)t > s->taille - ou ? s->taille : ou + (long long)t;
    uint64_t echelle = 1000000, pas_ns = 0, piste_video = 0;
    double duree = 0.0;
    int a_video = 0, sons = 0;
    long long instants[96];
    size_t nb_instants = 0;
    int amas_lus = 0;
    for (long k = 0; k < BOITES_MAX && ou < fin; k++) {
        lu = lire_a(s, ou, e, 16);
        li = ebml_id(e, lu, &id);
        if (!li) break;
        lt = ebml_taille(e + li, lu - li, &t);
        if (!lt) break;
        const long long contenu = ou + (long long)(li + lt);
        const int inconnue = t == TAILLE_INCONNUE;
        if (inconnue) t = (uint64_t)(fin - contenu);
        if ((long long)t > fin - contenu) t = (uint64_t)(fin - contenu);   /* un fichier coupé net : ce qui reste */
        if (id == 0x1549A966 || id == 0x1654AE6B) {   /* Info, Tracks */
            unsigned char *c = charger(s, contenu, t);
            if (c) {
                size_t p = 0;
                Element x;
                while (element_suivant(c, (size_t)t, &p, &x)) {
                    if (id == 0x1549A966) {
                        if (x.id == 0x2AD7B1) echelle = ebml_entier(&x);
                        else if (x.id == 0x4489) duree = ebml_flottant(&x);
                    } else if (x.id == 0xAE) {   /* TrackEntry */
                        size_t q = 0;
                        Element y;
                        uint64_t type = 0, numero = 0, pas = 0;
                        int l = 0, h = 0;
                        while (element_suivant(x.o, x.n, &q, &y)) {
                            if (y.id == 0x83) type = ebml_entier(&y);
                            else if (y.id == 0xD7) numero = ebml_entier(&y);
                            else if (y.id == 0x23E383) pas = ebml_entier(&y);
                            else if (y.id == 0xE0) {   /* Video */
                                size_t r = 0;
                                Element z;
                                while (element_suivant(y.o, y.n, &r, &z)) {
                                    if (z.id == 0xB0) l = (int)(ebml_entier(&z) & 0x7FFFFFFF);
                                    else if (z.id == 0xBA) h = (int)(ebml_entier(&z) & 0x7FFFFFFF);
                                }
                            }
                        }
                        if (type == 1 && !a_video) { a_video = 1; piste_video = numero; pas_ns = pas; m->largeur = l; m->hauteur = h; }
                        else if (type == 2) sons++;
                    }
                }
                free(c);
            }
        } else if (id == 0x1F43B675) {   /* Cluster : les images. Lu seulement si la cadence manque, et peu. */
            if (!a_video || pas_ns || amas_lus >= 4 || nb_instants >= sizeof instants / sizeof *instants) break;
            unsigned char *c = charger(s, contenu, t > 4u * 1024 * 1024 ? 4u * 1024 * 1024 : t);
            if (c) instants_d_amas(c, (size_t)(t > 4u * 1024 * 1024 ? 4u * 1024 * 1024 : t), piste_video, instants, &nb_instants,
                                   sizeof instants / sizeof *instants);
            free(c);
            amas_lus++;
            if (inconnue) break;   /* un amas sans taille : on ne sait pas où est le suivant */
        }
        ou = contenu + (long long)t;
    }
    if (!a_video) return 0;
    m->format = webm ? "WebM" : "MKV";
    m->pistes_son = sons;
    if (!echelle || echelle > 1000000000UL) echelle = 1000000;
    if (pas_ns) cadence_proche(m, 1e9 / (double)pas_ns, 0.0005);
    else if (nb_instants >= 3) {
        /* la cadence n'est pas écrite : l'écart médian entre les premières images, ramené à une cadence courante */
        qsort(instants, nb_instants, sizeof *instants, comparer_instants);
        const double etendue = (double)(instants[nb_instants - 1] - instants[0]) * (double)echelle / 1e9;
        if (etendue > 0.0) {
            cadence_proche(m, (double)(nb_instants - 1) / etendue, 0.03);
            m->cadence_estimee = 1;
        }
    }
    if (duree > 0.0 && m->cadence_num) {
        const double secondes = duree * (double)echelle / 1e9;
        const double images = secondes * (double)m->cadence_num / (double)m->cadence_den;
        if (images < 9e15) m->images = (long long)(images + 0.5);
    }
    return 1;
}

/* ---------------------------------------------------------------- */

int video_mesurer_source(VideoLire lire, void *contexte, long long taille, MesuresVideo *m) {
    memset(m, 0, sizeof *m);
    if (taille < 12) return 0;
    Source s = { lire, contexte, taille };
    m->taille = taille;
    unsigned char e[4];
    if (lire_a(&s, 0, e, 4) != 4) return 0;
    const int ok = e[0] == 0x1A && e[1] == 0x45 && e[2] == 0xDF && e[3] == 0xA3 ? mesurer_matroska(&s, m) : mesurer_mp4(&s, m);
    if (!ok) { memset(m, 0, sizeof *m); return 0; }
    if (m->largeur < 0 || m->hauteur < 0) m->largeur = m->hauteur = 0;
    return 1;
}

typedef struct {
    const unsigned char *o;
    size_t n;
} Memoire;

static size_t lire_memoire(void *contexte, long long ou, unsigned char *t, size_t n) {
    const Memoire *x = contexte;
    if (ou < 0 || (unsigned long long)ou >= x->n) return 0;
    if (n > x->n - (size_t)ou) n = x->n - (size_t)ou;
    memcpy(t, x->o + ou, n);
    return n;
}

int video_mesurer_octets(const unsigned char *octets, size_t n, MesuresVideo *m) {
    Memoire x = { octets, n };
    return video_mesurer_source(lire_memoire, &x, (long long)n, m);
}

/* fseek ne va pas au-delà de 2 Go sous Windows (long de 32 bits) : la variante à 64 bits de chaque système. */
static int aller(FILE *f, long long ou) {
#if defined(__wasi__)   /* la page d'apprentissage n'a pas de disque : rien à lire au-delà de 2 Go */
    return ou > 0x7FFFFFFFL ? -1 : fseek(f, (long)ou, SEEK_SET);
#elif defined(_WIN32)
    return _fseeki64(f, ou, SEEK_SET);
#else
    return fseeko(f, (off_t)ou, SEEK_SET);
#endif
}

static long long taille_de(FILE *f) {
#if defined(__wasi__)
    if (fseek(f, 0, SEEK_END) != 0) return -1;
    return (long long)ftell(f);
#elif defined(_WIN32)
    if (_fseeki64(f, 0, SEEK_END) != 0) return -1;
    return _ftelli64(f);
#else
    if (fseeko(f, 0, SEEK_END) != 0) return -1;
    return (long long)ftello(f);
#endif
}

static size_t lire_disque(void *contexte, long long ou, unsigned char *t, size_t n) {
    FILE *f = contexte;
    if (aller(f, ou) != 0) return 0;
    return fread(t, 1, n, f);
}

int video_mesurer_fichier(const char *chemin, MesuresVideo *m, int *introuvable) {
    memset(m, 0, sizeof *m);
    FILE *f = grym_fopen(chemin, "rb");
    if (introuvable) *introuvable = !f;
    if (!f) return 0;
    const long long taille = taille_de(f);
    const int ok = taille > 0 ? video_mesurer_source(lire_disque, f, taille, m) : 0;
    fclose(f);
    return ok;
}
