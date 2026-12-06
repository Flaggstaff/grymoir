/* GrymoiR : lexeur de la forme littéraire, v0.1
 * Spécification : docs/grammaire.md (révision 1.37), § 1.
 */
#ifndef GRYM_LEXEUR_H
#define GRYM_LEXEUR_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
    J_FIN,
    J_MOT,          /* mot en minuscules : « le », « total », « prix » */
    J_ELISION,      /* mot suivi d'une apostrophe : « l' » donne « l » */
    J_NOMBRE,       /* valeur canonique : chiffres, point décimal, sans séparateur */
    J_TEXTE,        /* contenu entre guillemets */
    J_PLUS,
    J_MOINS,
    J_FOIS,
    J_DIVISE,
    J_PUISSANCE,
    J_PAR_OUV,
    J_PAR_FERM,
    J_POINT,
    J_VIRGULE,
    J_DEUX_POINTS,
    J_REMARQUE,     /* contenu d'une ligne « Remarque : … » */
    J_EGAL,         /* =  */
    J_DIFFERENT,    /* ≠  <> */
    J_INFERIEUR,    /* <  */
    J_SUPERIEUR,    /* >  */
    J_INF_EGAL,     /* ≤  <= */
    J_SUP_EGAL,     /* ≥  >= */
    J_CROCHETS,     /* nom entre crochets ; valeur : clé du nom, « frais de port et d'emballage » */
    J_DATE,         /* « 21.09.2026 » ; valeur : forme ISO « 2026-09-21 » (grammaire, § 14) */
    J_HEURE,        /* « 14:30 » ; valeur : « 14:30 », heures et minutes sur deux chiffres (grammaire, § 14.7) */
    J_ARTICLE_IMPLICITE, /* forme compacte : phrase de modification sans article (« total << 1 ») */
    J_MOT_CLE,      /* forme compacte : « _si » ; valeur : « si » */
    J_AFFECTE,      /* forme compacte : << */
    J_POINT_VIRGULE,/* forme compacte : ; */
    J_ORDINAL,      /* « 3e », « 1er », « 1re » (§ 13.10) ; valeur : le nombre puis l'abréviation, en minuscules */
    J_GABARIT_DEBUT,/* le bloc de « le texte suivant : » commence (§ 4.7) */
    J_GABARIT,      /* un morceau de texte brut du bloc ; valeur : le texte, retours à la ligne compris */
    J_ACC_OUV,      /* « { » dans le bloc : une expression suit */
    J_ACC_FERM,     /* « } » qui la ferme */
    J_GABARIT_FIN,  /* le bloc finit ; en forme littéraire, un point synthétique suit */
    J_ERREUR        /* valeur : message en français */
} TypeJeton;

typedef struct {
    TypeJeton type;
    size_t debut;     /* index du premier point de code (source normalisée) */
    size_t longueur;  /* en points de code */
    int ligne;        /* à partir de 1 */
    int colonne;      /* en points de code, à partir de 1 */
    char *valeur;     /* UTF-8, appartient au jeton, NULL si sans objet */
    int retrait;      /* colonne qui compte pour les blocs (§ 5.4) ; la forme compacte la calcule */
    int synthetique;  /* jeton produit par la lecture de la forme compacte, sans équivalent écrit */
    int ligne_fin;    /* dernière ligne occupée par la construction qu'il termine (« _fin » compris) */
    int groupe;       /* nombre écrit avec un séparateur de milliers (« 1'000 ») : choix d'écriture (§ 12) */
} Jeton;

typedef struct Lexeur Lexeur;

/* Renvoie NULL si la source n'est pas de l'UTF-8 valide ;
 * *erreur reçoit alors un message à libérer avec free(). */
Lexeur *lexeur_creer(const char *source, size_t taille, char **erreur);

/* Lecture de la forme compacte (grammaire, § 11.1) : mots-clés « _si », noms à soulignés
 * (rendus comme des jetons CROCHETS synthétiques, « prix_unitaire » → « prix unitaire »),
 * « << », « ; » et remarques « # ». */
Lexeur *lexeur_creer_compact(const char *source, size_t taille, char **erreur);

/* Renvoie le jeton suivant. Après J_FIN ou J_ERREUR, renvoie toujours J_FIN. */
Jeton lexeur_suivant(Lexeur *lx);

/* Le texte en NFC, comme le lexeur le lit (lettres françaises seulement : base + accent combinant → lettre précomposée) ;
 * pour les textes lus hors d'une source, ceux du catalogue des traductions (3.133). Alloué ; NULL si l'UTF-8 est invalide. */
char *texte_nfc(const char *s);

void jeton_liberer(Jeton *j);
void lexeur_detruire(Lexeur *lx);
const char *type_jeton_nom(TypeJeton t);

/* Les avertissements (grammaire 3.20, § 1.5) : ce qui s'analyse, mais trahit sans doute l'intention. Aujourd'hui un seul :
 * un texte entre guillemets français qui commence par « : », « ; », « ! » ou « ? » suivi d'un mot (« : Configuration. »)
 * perd l'espace qui devait précéder ce signe. Rien n'est refusé. Forme littéraire seulement ; une source illisible n'en
 * donne aucun (l'analyse le dira). */
typedef struct {
    int ligne, colonne;   /* du guillemet ouvrant */
    char *message;
} Avertissement;
size_t avertissements_source(const char *source, size_t taille, Avertissement **sortie);
void avertissements_liberer(Avertissement *a, size_t n);

#endif
