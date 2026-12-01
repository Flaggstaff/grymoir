/* GrymoiR : un courriel reçu, décodé (grammaire 3.65, § 25.3)
 *
 * Un message brut, tel qu'un serveur IMAP le rend (RFC 5322 ; MIME : RFC 2045, 2046, 2047 ; noms de fichiers : RFC 2231),
 * devient ce que le langage en lit : l'expéditeur annoncé, l'objet, le texte, la date, l'identifiant, les pièces jointes.
 * Tout ressort en UTF-8. Jeux de caractères lus : UTF-8, US-ASCII, ISO-8859-1, ISO-8859-15, Windows-1252 ; un autre :
 * les octets hors ASCII deviennent U+FFFD. Du décodage seulement : ni réseau, ni base. Lit de travers ce que les
 * messageries écrivent de travers (une frontière jamais fermée, de l'UTF-8 brut dans un en-tête) plutôt que de refuser.
 */
#ifndef GRYM_MIME_H
#define GRYM_MIME_H

#include <stddef.h>

typedef struct {
    char *nom;                /* le nom de fichier, décodé ; « pièce » s'il n'en a pas */
    char *type;               /* « application/pdf », en minuscules */
    unsigned char *octets;
    size_t taille;
} MimePiece;

typedef struct {
    char *expediteur;         /* l'adresse de « From: », le domaine en minuscules ; « » sans adresse lisible */
    char *nom_expediteur;     /* le nom affiché, décodé ; « » sans nom */
    char *objet;              /* décodé, sur une ligne */
    char *texte;              /* la partie texte, décodée, fins de ligne « \n », sans ligne vide finale ; à défaut, le HTML
                                 sans ses balises */
    char *identifiant;        /* « Message-ID », sans « < > » ; « » sans lui */
    int a_date;               /* « Date: » lisible */
    long long instant;        /* … en secondes depuis le 1er janvier 1970, UTC */
    MimePiece *pieces;
    size_t nb_pieces;
} MimeCourriel;

/* 1 et *c (à rendre par mime_liberer) ; 0 et *erreur (à libérer) pour un message vide. */
int mime_lire(const char *brut, size_t n, MimeCourriel *c, char **erreur);
void mime_liberer(MimeCourriel *c);
/* Ce qu'un journal ou un échec dit d'un courriel (3.65) : « « Rendez-vous », de a@b.ch », « « Rendez-vous » » sans
 * expéditeur lisible, « n° 12 » s'il ne se lit pas. À libérer. */
char *mime_designation(const MimeCourriel *c, long long uid);

#endif
