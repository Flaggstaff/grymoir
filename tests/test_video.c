/* Les mesures d'une vidéo (grammaire 3.68, § 15.11) : de vrais fichiers, fabriqués par ffmpeg 6.1.1 le 1er décembre 2026
 * (tests/videos/LISEZMOI.md), dont les mesures attendues sont celles que ffprobe en lit, pas un calcul de tête. Puis
 * chaque fichier tronqué à toute longueur et abîmé octet par octet : jamais d'abandon, jamais de lecture hors du tampon
 * (à jouer sous ASan). */
#include "video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int total, echecs;

static void entier(int ligne, long long obtenu, long long attendu) {
    total++;
    if (obtenu != attendu) {
        echecs++;
        printf("ÉCHEC (ligne %d) : attendu %lld, obtenu %lld\n", ligne, attendu, obtenu);
    }
}

static void texte(int ligne, const char *obtenu, const char *attendu) {
    total++;
    if (!obtenu || strcmp(obtenu, attendu)) {
        echecs++;
        printf("ÉCHEC (ligne %d) : attendu « %s », obtenu « %s »\n", ligne, attendu, obtenu ? obtenu : "(rien)");
    }
}

#define ENTIER(o, a) entier(__LINE__, (o), (a))
#define TEXTE(o, a) texte(__LINE__, (o), (a))

static unsigned char *lire_tout(const char *dossier, const char *nom, size_t *n) {
    char chemin[1024];
    snprintf(chemin, sizeof chemin, "%s/%s", dossier, nom);
    FILE *f = fopen(chemin, "rb");
    if (!f) { printf("ÉCHEC : « %s » ne s'ouvre pas\n", chemin); echecs++; total++; *n = 0; return NULL; }
    unsigned char *o = malloc(1 << 20);
    *n = o ? fread(o, 1, 1 << 20, f) : 0;
    fclose(f);
    return o;
}

static void mesures(int ligne, const char *dossier, const char *nom, const char *format, long long images, int largeur,
                    int hauteur, long num, long den, int pistes_son) {
    char chemin[1024];
    snprintf(chemin, sizeof chemin, "%s/%s", dossier, nom);
    MesuresVideo m;
    int introuvable = 0;
    entier(ligne, video_mesurer_fichier(chemin, &m, &introuvable), 1);
    entier(ligne, introuvable, 0);
    texte(ligne, m.format, format);
    entier(ligne, m.images, images);
    entier(ligne, m.largeur, largeur);
    entier(ligne, m.hauteur, hauteur);
    entier(ligne, m.cadence_num, num);
    entier(ligne, m.cadence_den, den);
    entier(ligne, m.pistes_son, pistes_son);
    /* en mémoire : les mêmes mesures */
    size_t n;
    unsigned char *o = lire_tout(dossier, nom, &n);
    MesuresVideo q;
    entier(ligne, video_mesurer_octets(o, n, &q), 1);
    entier(ligne, q.images, images);
    entier(ligne, q.taille, (long long)n);
    entier(ligne, m.taille, (long long)n);
    /* tronqué à toute longueur, puis chaque octet abîmé de trois façons : aucune lecture hors du tampon, aucun abandon */
    for (size_t k = 0; o && k < n; k++) {
        unsigned char *t = malloc(k ? k : 1);   /* un tampon à la taille juste : ASan voit le premier octet de trop */
        memcpy(t, o, k);
        MesuresVideo x;
        video_mesurer_octets(t, k, &x);
        free(t);
    }
    for (size_t k = 0; o && k < n; k++) {
        static const unsigned char MASQUES[] = { 0xFF, 0x80, 0x01 };
        for (size_t q2 = 0; q2 < sizeof MASQUES; q2++) {
            const unsigned char garde = o[k];
            o[k] ^= MASQUES[q2];
            MesuresVideo x;
            video_mesurer_octets(o, n, &x);
            o[k] = garde;
        }
    }
    free(o);
}

static void refuse(int ligne, const char *dossier, const char *nom) {
    char chemin[1024];
    snprintf(chemin, sizeof chemin, "%s/%s", dossier, nom);
    MesuresVideo m;
    int introuvable = 0;
    entier(ligne, video_mesurer_fichier(chemin, &m, &introuvable), 0);
    entier(ligne, introuvable, 0);
}

int main(int argc, char **argv) {
    const char *d = argc > 1 ? argv[1] : "tests/videos";
    /*                                 format  images  l   h   cadence      pistes son */
    mesures(__LINE__, d, "a25.mp4",           "MP4",  50, 32, 18, 25, 1,       1);
    mesures(__LINE__, d, "b2997.mov",         "MOV",  30, 32, 18, 30000, 1001, 0);
    mesures(__LINE__, d, "c60.mkv",           "MKV",  60, 32, 18, 60, 1,       2);
    mesures(__LINE__, d, "d24.webm",          "WebM", 12, 48, 32, 24, 1,       0);
    mesures(__LINE__, d, "e50-fragments.mp4", "MP4",  25, 32, 18, 50, 1,       0);   /* les images se comptent dans les fragments */
    mesures(__LINE__, d, "f-debut.mp4",       "MP4",  10, 32, 18, 25, 1,       0);   /* « moov » avant les images */
    /* une capture qui saute des images (75 images pour 1,98 seconde) : la durée se compte au temps, à la cadence la
     * plus fréquente, 50 images par seconde */
    mesures(__LINE__, d, "i-saute.mp4",       "MP4",  99, 32, 18, 50, 1,       0);
    {   /* un enregistrement en fragments coupé net (une panne) : les images des fragments entiers, pas davantage.
         * Les fragments de e50-fragments.mp4 (5 images chacun) finissent aux octets 1562, 1746, 1930, 2114 et 2298. */
        size_t n;
        unsigned char *o = lire_tout(d, "e50-fragments.mp4", &n);
        MesuresVideo m;
        ENTIER(n, 2441);
        if (o && n == 2441) {
            ENTIER(video_mesurer_octets(o, 2100, &m), 1);
            ENTIER(m.images, 15);
            ENTIER(m.cadence_num, 50);
            ENTIER(video_mesurer_octets(o, 1500, &m), 1);
            ENTIER(m.images, 0);   /* le premier fragment n'est pas entier : la durée n'est pas connue */
            ENTIER(m.largeur, 32);
            ENTIER(video_mesurer_octets(o, 2298, &m), 1);
            ENTIER(m.images, 25);
        }
        free(o);
    }
    refuse(__LINE__, d, "g-son-seul.m4a");    /* un conteneur MP4 sans piste vidéo */
    refuse(__LINE__, d, "h-son-seul.webm");
    {   /* ni l'un ni l'autre : un texte, rien, un fichier absent */
        MesuresVideo m;
        ENTIER(video_mesurer_octets((const unsigned char *)"Bonjour, je ne suis pas une vidéo.", 34, &m), 0);
        ENTIER(video_mesurer_octets((const unsigned char *)"", 0, &m), 0);
        int introuvable = 0;
        ENTIER(video_mesurer_fichier("tests/videos/nulle-part.mp4", &m, &introuvable), 0);
        ENTIER(introuvable, 1);
    }
    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
