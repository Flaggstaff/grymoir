/* Les mesures d'une vidéo (grammaire 3.68, § 15.11 ; plan docs/conceptions/9-hyperclap.md, étape H3). Le fichier reste
 * sur le disque : seul son en-tête est lu, jamais ses images. Conteneurs reconnus : MP4 et MOV (ISO/IEC 14496-12, les
 * boîtes « moov » ; les fichiers en fragments, « moof »), MKV et WebM (Matroska, EBML). Sans dépendance : du C99. */
#ifndef GRYM_VIDEO_H
#define GRYM_VIDEO_H

#include <stddef.h>

typedef struct {
    const char *format;      /* « MP4 », « MOV », « MKV », « WebM » */
    long long taille;        /* octets */
    long long images;        /* la durée de la première piste vidéo, en images à sa cadence ; 0 : l'en-tête ne la dit pas */
    int largeur, hauteur;    /* pixels codés */
    long cadence_num, cadence_den;   /* images par seconde, en fraction réduite (30000/1001) ; 0/0 : inconnue */
    int cadence_estimee;     /* 1 : tirée des premières images, l'en-tête ne la donnant pas (Matroska) */
    int pistes_son;
} MesuresVideo;

/* Une source d'octets : lit `n` octets à la position `ou`, rend le nombre lu. */
typedef size_t (*VideoLire)(void *contexte, long long ou, unsigned char *tampon, size_t n);

/* 1 et les mesures si la source est une vidéo (un conteneur reconnu, avec au moins une piste vidéo) ; 0 sinon. */
int video_mesurer_source(VideoLire lire, void *contexte, long long taille, MesuresVideo *m);
/* La même, sur des octets en mémoire (les essais). */
int video_mesurer_octets(const unsigned char *octets, size_t n, MesuresVideo *m);
/* La même, sur un fichier du disque. *introuvable reçoit 1 si le fichier ne s'ouvre pas. */
int video_mesurer_fichier(const char *chemin, MesuresVideo *m, int *introuvable);

#endif
