/* GrymoiR : analyseur de la forme littéraire, v0.1
 * Spécification : docs/grammaire.md (révision 1.37), § 2 à 13.
 * Descente récursive écrite à la main, une fonction par règle de l'EBNF (§ 6).
 */
#include "analyseur.h"
#include "imprimeur.h"
#include "teinte.h"
#include "chemins.h"
#include "decimal.h"
#include "compact.h"
#include "lexeur.h"
#include "langues.h"
#include "messages.h"
#include "texte.h"
#include "types.h"

#include <stdint.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#define PROFONDEUR_MAX 500
/* Hauteur d'arbre au-delà de laquelle une chaîne « x + x + … » est refusée : le compilateur, l'imprimeur et la
 * forme compacte descendent l'arbre récursivement, et une pile de 1 Mo (Windows) cède vers 2000 niveaux. */
#define HAUTEUR_MAX 1000

/* ---------------------------------------------------------------- */
/* Portée : noms déclarés et leur genre (§ 2.3)                     */
/* ---------------------------------------------------------------- */

typedef enum { GENRE_LIBRE, GENRE_MASCULIN, GENRE_FEMININ } Genre;

typedef enum { S_VARIABLE, S_CALCUL, S_ACTION } Sorte;

typedef struct {
    char *nom;
    Genre genre;
    int ligne_decl;    /* ligne de la création */
    int ligne_genre;   /* ligne où le genre a été fixé */
    Sorte sorte;
    int lecture_seule; /* compteur d'une boucle Pour chaque */
    int nb_parametres; /* calculs et actions */
    int local;         /* case locale dans une formule, −1 pour un nom global */
    char *classe;      /* méthode : classe de son premier paramètre (§ 13.6), sinon NULL */
    int ensemble;      /* variable qui contient un ensemble, nommée au pluriel avec « les » (§ 13.9) */
    int liste;         /* cet ensemble est une liste, qui garde ses doublons (§ 13.10) */
    int table;         /* variable qui contient une table, nommée au pluriel avec « les » (§ 13.11) */
    char *permises;       /* variable d'un type nommé (§ 16.16) : « état␝à faire␞en cours␞fini », ou NULL ; possédé */
    int abstrait;         /* formule : une version exigée par un contrat d'aptitude, sans corps (§ 13.7 bis) */
    char *types_params;   /* formule : le type de chaque paramètre, séparés par U+001F (vide : sans type), ou NULL (3.00) */
    Noeud *facultatifs;   /* action : ses paramètres facultatifs (N_BLOC de N_NOM, chacun avec sa valeur de départ en
                             enfant), dans l'ordre ; NULL sans facultatif (2.98). Possédé, comme nom et classe. */
    int fichier;       /* fichier de la déclaration : 0 celui qu'on analyse, k le k-ième fichier utilisé (§ 21) */
    int rend;          /* une action qui rend une valeur (2.57) : « , qui donne … » à l'appel */
    char *type_deduit; /* 3.33 : le type que l'analyse déduit (sa création, son nom d'entité), ou NULL ; possédé */
    int rend_liste;    /* 3.72 : action dont un « Rendre » rend une liste ou un ensemble nommé ; variable qui en a reçu une */
} Symbole;

/* Classe déclarée (§ 11 de la charte, grammaire § 13) : son nom, son genre, ses champs. */
typedef struct {
    char *nom;         /* pour une aptitude : sa forme féminine (« horodatée ») */
    Genre genre;
    int aptitude;      /* 1 : aptitude (§ 13.7), pas une classe */
    char *masculin;    /* aptitude : forme masculine (« horodaté ») */
    char **aptitudes;  /* classe : aptitudes adoptées (formes féminines) */
    size_t nb_aptitudes;
    int ligne;         /* ligne de déclaration */
    int fichier;       /* comme pour un symbole (§ 21) */
    char *parent;      /* classe dont elle hérite, ou NULL */
    int conserve;      /* entité (§ 16) */
    int hors_fiches;   /* entité « , hors des fiches, » : absente des fiches des objets qu'elle désigne (§ 22.3) */
    char *pluriel;     /* entité : pluriel irrégulier déclaré, ou NULL */
    char **champs;     /* champs propres (les champs hérités restent dans la classe parente) */
    Genre *genres;     /* genre de chaque champ */
    char **types;      /* type de chaque champ, ou NULL (classe ordinaire) */
    int *uniques;      /* champ unique */
    int *facultatifs;  /* champ facultatif (§ 16.9) */
    char **valeurs;    /* valeurs permises d'un champ texte, séparées par U+001E, ou NULL (§ 16.15) */
    size_t nb;
    /* champs multiples (§ 16.13), à part : ils ne se lisent pas comme des valeurs */
    char **multiples;  /* nom au pluriel : « interprètes » */
    char **singuliers; /* « interprète » */
    char **types_multiples;
    size_t nb_multiples;
} Classe;

typedef struct { char *nom, *valeurs; int feminin; } TypeNomme;   /* « Un état est « a » ou « b ». » (§ 16.16) */

struct Portee {
    Symbole *s;
    size_t n, cap;
    Classe *classes;
    size_t nb_classes;
    TypeNomme *types;   /* les types nommés déclarés (§ 16.16), possédés */
    size_t nb_types;
    /* Fichiers utilisés (§ 21). */
    char *fichier;        /* chemin du fichier qu'on analyse, tel que donné ; NULL : dossier courant */
    int fichier_index;    /* 0 : le fichier principal ; k : le k-ième fichier utilisé, en cours d'analyse */
    char **fichiers;      /* chemins des fichiers utilisés, tels qu'on les montre (« exemples/données.grym ») */
    char **cles;          /* chemins absolus, pour ne lire chaque fichier qu'une fois */
    int *lus;             /* 1 : analysé ; 0 : en cours (une utilisation circulaire le retrouve ainsi) */
    size_t nb_fichiers;
    int *bib_de;          /* pour chaque fichier utilisé : 0, ou k s'il appartient à la k-ième bibliothèque (2.61) ;
                             −k pour un fichier interne de cette bibliothèque (2.62) */
    /* Bibliothèques (2.61, § 21.9) : cherchées dans « bibliothèques/ », à côté du programme principal. */
    char *racine;         /* dossier du programme principal, barre finale comprise ; NULL tant qu'aucune phrase
                             « Utiliser » ne l'a fixé */
    char **bib_noms;      /* nom de chaque bibliothèque utilisée, tel qu'écrit */
    char **bib_dossiers;  /* son dossier, en chemin absolu */
    char **bib_versions;  /* la version demandée, et vérifiée */
    size_t nb_bibs;
    int bib_principale;   /* k : le fichier principal est l'entrée de la k-ième bibliothèque, ouverte seule */
    /* Les XML déclarés (2.46) : « facture », leur racine ; dans la portée depuis la 2.63, pour qu'un fichier utilisé ou
     * une bibliothèque en déclare. */
    char **xml_noms;
    char **xml_racines;
    size_t nb_xml;
    /* Écrans déclarés (§ 22) : leurs boutons et les entités de leurs listes, pour vérifier les événements. */
    struct EcranConnu *ecrans;
    size_t nb_ecrans;
    /* Adjectifs définis (3.28) : « Une facture est impayée si … » ; la condition reste dans l'arbre (P_ADJECTIF). */
    struct AdjectifConnu *adjectifs;
    size_t nb_adjectifs;
};

typedef struct AdjectifConnu {
    char *entite;
    char *forme;     /* telle qu'écrite : « impayée », « en retard » */
    char *pluriel;   /* « impayées » ; plusieurs mots : la même */
    int ligne;
} AdjectifConnu;

typedef struct EcranConnu {
    char *nom;
    char **boutons;
    size_t nb_boutons;
    char **entites;
    size_t nb_entites;
    int ligne;
    char **zones;      /* zones de saisie (§ 22.1) */
    size_t nb_zones;
    char **ecoutes;    /* les écoutes, par leur nom (2.69) */
    size_t nb_ecoutes;
    char **postes;     /* les entités de « les écoutes des … conservés » (2.70) */
    size_t nb_postes;
    char *objet;       /* « , pour un salarié, » (3.25) : l'entité de l'objet que l'écran montre, ou NULL */
    int annulable;     /* « L'écran X permet d'annuler. » (3.67) : la ligne de la phrase, ou 0 */
    char **temps;      /* les entités montrées « en ligne de temps » (3.69) */
    size_t nb_temps;
    char **fondus;     /* parmi elles, celles dont la ligne de temps dit « , les fondus par … » (3.124) */
    size_t nb_fondus;
    char **cles;       /* et celles dont elle dit « , les images clés par … » (3.151) */
    size_t nb_cles;
    int choix_langue;  /* l'écran a « un choix de langue » (3.143) */
} EcranConnu;

static void ecran_liberer(EcranConnu *e) {
    free(e->nom);
    for (size_t k = 0; k < e->nb_boutons; k++) free(e->boutons[k]);
    for (size_t k = 0; k < e->nb_entites; k++) free(e->entites[k]);
    for (size_t k = 0; k < e->nb_zones; k++) free(e->zones[k]);
    for (size_t k = 0; k < e->nb_ecoutes; k++) free(e->ecoutes[k]);
    for (size_t k = 0; k < e->nb_postes; k++) free(e->postes[k]);
    for (size_t k = 0; k < e->nb_temps; k++) free(e->temps[k]);
    for (size_t k = 0; k < e->nb_fondus; k++) free(e->fondus[k]);
    free(e->fondus);
    for (size_t k = 0; k < e->nb_cles; k++) free(e->cles[k]);
    free(e->cles);
    free(e->temps);
    free(e->postes);
    free(e->objet);
    free(e->boutons);
    free(e->entites);
    free(e->zones);
    free(e->ecoutes);
}

static char **copier_noms(char *const *t, size_t n) {
    char **r = grym_allouer((n ? n : 1) * sizeof *r);
    for (size_t k = 0; k < n; k++) r[k] = grym_dupliquer(t[k]);
    return r;
}

Portee *portee_creer(void) {
    Portee *p = grym_allouer(sizeof *p);
    p->s = NULL;
    p->n = p->cap = 0;
    p->classes = NULL;
    p->nb_classes = 0;
    p->types = NULL;
    p->nb_types = 0;
    p->fichier = NULL;
    p->fichier_index = 0;
    p->fichiers = p->cles = NULL;
    p->lus = NULL;
    p->nb_fichiers = 0;
    p->bib_de = NULL;
    p->racine = NULL;
    p->bib_noms = p->bib_dossiers = p->bib_versions = NULL;
    p->nb_bibs = 0;
    p->bib_principale = 0;
    p->xml_noms = p->xml_racines = NULL;
    p->nb_xml = 0;
    p->ecrans = NULL;
    p->nb_ecrans = 0;
    p->adjectifs = NULL;
    p->nb_adjectifs = 0;
    return p;
}

void portee_fichier(Portee *p, const char *chemin) {
    free(p->fichier);
    p->fichier = chemin ? grym_dupliquer(chemin) : NULL;
}

/* Chemin d'un fichier du projet, pour les messages (§ 21) : le k-ième fichier utilisé, ou le fichier analysé. */
static const char *nom_court(const Portee *p, int k) {
    return k > 0 && (size_t)k <= p->nb_fichiers ? p->fichiers[k - 1] : p->fichier ? p->fichier : "ce fichier";
}


static void classe_champs_liberer(Classe *c) {
    for (size_t k = 0; k < c->nb; k++) {
        free(c->champs[k]);
        if (c->types) free(c->types[k]);
        if (c->valeurs) free(c->valeurs[k]);
    }
    free(c->valeurs);
    c->valeurs = NULL;
    free(c->champs);
    free(c->genres);
    free(c->types);
    free(c->uniques);
    free(c->facultatifs);
    c->facultatifs = NULL;
    for (size_t k = 0; k < c->nb_multiples; k++) {
        free(c->multiples[k]);
        free(c->singuliers[k]);
        free(c->types_multiples[k]);
    }
    free(c->multiples);
    free(c->singuliers);
    free(c->types_multiples);
    c->multiples = c->singuliers = c->types_multiples = NULL;
    c->nb_multiples = 0;
    c->champs = NULL;
    c->genres = NULL;
    c->types = NULL;
    c->uniques = NULL;
    c->nb = 0;
}

static void classe_liberer(Classe *c) {
    free(c->nom);
    free(c->pluriel);
    free(c->masculin);
    for (size_t k = 0; k < c->nb_aptitudes; k++) free(c->aptitudes[k]);
    free(c->aptitudes);
    free(c->parent);
    classe_champs_liberer(c);
}

static void portee_vider(Portee *p) {
    for (size_t i = 0; i < p->n; i++) { free(p->s[i].nom); free(p->s[i].classe); noeud_liberer(p->s[i].facultatifs); free(p->s[i].permises); free(p->s[i].types_params); free(p->s[i].type_deduit); }
    free(p->s);
    p->s = NULL;
    p->n = p->cap = 0;
    for (size_t i = 0; i < p->nb_types; i++) { free(p->types[i].nom); free(p->types[i].valeurs); }   /* § 16.16 */
    free(p->types);
    p->types = NULL;
    p->nb_types = 0;
    for (size_t i = 0; i < p->nb_classes; i++) classe_liberer(&p->classes[i]);
    free(p->classes);
    p->classes = NULL;
    p->nb_classes = 0;
    free(p->fichier);
    p->fichier = NULL;
    for (size_t i = 0; i < p->nb_fichiers; i++) { free(p->fichiers[i]); free(p->cles[i]); }
    free(p->fichiers);
    free(p->cles);
    free(p->lus);
    free(p->bib_de);
    p->fichiers = p->cles = NULL;
    p->lus = NULL;
    p->bib_de = NULL;
    p->nb_fichiers = 0;
    free(p->racine);
    p->racine = NULL;
    for (size_t i = 0; i < p->nb_bibs; i++) { free(p->bib_noms[i]); free(p->bib_dossiers[i]); free(p->bib_versions[i]); }
    free(p->bib_noms);
    free(p->bib_dossiers);
    free(p->bib_versions);
    p->bib_noms = p->bib_dossiers = p->bib_versions = NULL;
    p->nb_bibs = 0;
    p->bib_principale = 0;
    for (size_t i = 0; i < p->nb_xml; i++) { free(p->xml_noms[i]); free(p->xml_racines[i]); }
    free(p->xml_noms);
    free(p->xml_racines);
    p->xml_noms = p->xml_racines = NULL;
    p->nb_xml = 0;
    for (size_t i = 0; i < p->nb_ecrans; i++) ecran_liberer(&p->ecrans[i]);
    free(p->ecrans);
    p->ecrans = NULL;
    p->nb_ecrans = 0;
    for (size_t i = 0; i < p->nb_adjectifs; i++) {
        free(p->adjectifs[i].entite);
        free(p->adjectifs[i].forme);
        free(p->adjectifs[i].pluriel);
    }
    free(p->adjectifs);
    p->adjectifs = NULL;
    p->nb_adjectifs = 0;
}

void portee_detruire(Portee *p) {
    if (!p) return;
    portee_vider(p);
    free(p);
}

static void portee_copier(Portee *dst, const Portee *src);

Portee *portee_cloner(const Portee *p) {
    Portee *c = grym_allouer(sizeof *c);
    portee_copier(c, p);
    return c;
}

static void portee_copier(Portee *dst, const Portee *src) {
    dst->n = src->n;
    dst->cap = src->n;
    dst->s = src->n ? grym_allouer(src->n * sizeof *dst->s) : NULL;
    for (size_t i = 0; i < src->n; i++) {
        dst->s[i] = src->s[i];
        dst->s[i].nom = grym_dupliquer(src->s[i].nom);
        dst->s[i].classe = src->s[i].classe ? grym_dupliquer(src->s[i].classe) : NULL;
        dst->s[i].facultatifs = noeud_copier(src->s[i].facultatifs);   /* 2.98 */
        dst->s[i].permises = src->s[i].permises ? grym_dupliquer(src->s[i].permises) : NULL;   /* § 16.16 */
        dst->s[i].types_params = src->s[i].types_params ? grym_dupliquer(src->s[i].types_params) : NULL;   /* 3.00 */
        dst->s[i].type_deduit = src->s[i].type_deduit ? grym_dupliquer(src->s[i].type_deduit) : NULL;     /* 3.33 */
    }
    dst->fichier = src->fichier ? grym_dupliquer(src->fichier) : NULL;
    dst->fichier_index = src->fichier_index;
    dst->nb_fichiers = src->nb_fichiers;
    dst->fichiers = src->nb_fichiers ? grym_allouer(src->nb_fichiers * sizeof *dst->fichiers) : NULL;
    dst->cles = src->nb_fichiers ? grym_allouer(src->nb_fichiers * sizeof *dst->cles) : NULL;
    dst->lus = src->nb_fichiers ? grym_allouer(src->nb_fichiers * sizeof *dst->lus) : NULL;
    dst->bib_de = src->nb_fichiers ? grym_allouer(src->nb_fichiers * sizeof *dst->bib_de) : NULL;
    for (size_t i = 0; i < src->nb_fichiers; i++) {
        dst->fichiers[i] = grym_dupliquer(src->fichiers[i]);
        dst->cles[i] = grym_dupliquer(src->cles[i]);
        dst->lus[i] = src->lus[i];
        dst->bib_de[i] = src->bib_de[i];
    }
    dst->racine = src->racine ? grym_dupliquer(src->racine) : NULL;
    dst->nb_bibs = src->nb_bibs;
    dst->bib_noms = src->nb_bibs ? copier_noms(src->bib_noms, src->nb_bibs) : NULL;
    dst->bib_dossiers = src->nb_bibs ? copier_noms(src->bib_dossiers, src->nb_bibs) : NULL;
    dst->bib_versions = src->nb_bibs ? copier_noms(src->bib_versions, src->nb_bibs) : NULL;
    dst->bib_principale = src->bib_principale;
    dst->nb_xml = src->nb_xml;
    dst->xml_noms = src->nb_xml ? copier_noms(src->xml_noms, src->nb_xml) : NULL;
    dst->xml_racines = src->nb_xml ? copier_noms(src->xml_racines, src->nb_xml) : NULL;
    dst->nb_adjectifs = src->nb_adjectifs;   /* 3.28 */
    dst->adjectifs = src->nb_adjectifs ? grym_allouer(src->nb_adjectifs * sizeof *dst->adjectifs) : NULL;
    for (size_t i = 0; i < src->nb_adjectifs; i++)
        dst->adjectifs[i] = (AdjectifConnu){ grym_dupliquer(src->adjectifs[i].entite), grym_dupliquer(src->adjectifs[i].forme),
                                             grym_dupliquer(src->adjectifs[i].pluriel), src->adjectifs[i].ligne };
    dst->nb_ecrans = src->nb_ecrans;
    dst->ecrans = src->nb_ecrans ? grym_allouer(src->nb_ecrans * sizeof *dst->ecrans) : NULL;
    for (size_t i = 0; i < src->nb_ecrans; i++) {
        const EcranConnu *e = &src->ecrans[i];
        dst->ecrans[i] = (EcranConnu){ grym_dupliquer(e->nom), copier_noms(e->boutons, e->nb_boutons), e->nb_boutons,
                                       copier_noms(e->entites, e->nb_entites), e->nb_entites, e->ligne,
                                       copier_noms(e->zones, e->nb_zones), e->nb_zones,
                                       copier_noms(e->ecoutes, e->nb_ecoutes), e->nb_ecoutes,
                                       copier_noms(e->postes, e->nb_postes), e->nb_postes,
                                       e->objet ? grym_dupliquer(e->objet) : NULL, e->annulable,
                                       copier_noms(e->temps, e->nb_temps), e->nb_temps,
                                       copier_noms(e->fondus, e->nb_fondus), e->nb_fondus,
                                       copier_noms(e->cles, e->nb_cles), e->nb_cles, e->choix_langue };
    }
    dst->nb_types = src->nb_types;   /* § 16.16 */
    dst->types = src->nb_types ? grym_allouer(src->nb_types * sizeof *dst->types) : NULL;
    for (size_t i = 0; i < src->nb_types; i++)
        dst->types[i] = (TypeNomme){ grym_dupliquer(src->types[i].nom), grym_dupliquer(src->types[i].valeurs), src->types[i].feminin };
    dst->nb_classes = src->nb_classes;
    dst->classes = src->nb_classes ? grym_allouer(src->nb_classes * sizeof *dst->classes) : NULL;
    for (size_t i = 0; i < src->nb_classes; i++) {
        const Classe *c = &src->classes[i];
        Classe *d = &dst->classes[i];
        d->nom = grym_dupliquer(c->nom);
        d->genre = c->genre;
        d->aptitude = c->aptitude;
        d->ligne = c->ligne;
        d->fichier = c->fichier;
        d->masculin = c->masculin ? grym_dupliquer(c->masculin) : NULL;
        d->nb_aptitudes = c->nb_aptitudes;
        d->aptitudes = c->nb_aptitudes ? grym_allouer(c->nb_aptitudes * sizeof *d->aptitudes) : NULL;
        for (size_t k = 0; k < c->nb_aptitudes; k++) d->aptitudes[k] = grym_dupliquer(c->aptitudes[k]);
        d->parent = c->parent ? grym_dupliquer(c->parent) : NULL;
        d->conserve = c->conserve;
        d->hors_fiches = c->hors_fiches;
        d->pluriel = c->pluriel ? grym_dupliquer(c->pluriel) : NULL;
        d->types = c->types ? grym_allouer((c->nb ? c->nb : 1) * sizeof *d->types) : NULL;
        d->uniques = grym_allouer((c->nb ? c->nb : 1) * sizeof *d->uniques);
        d->facultatifs = grym_allouer((c->nb ? c->nb : 1) * sizeof *d->facultatifs);
        for (size_t k = 0; k < c->nb; k++) {
            if (d->types) d->types[k] = c->types[k] ? grym_dupliquer(c->types[k]) : NULL;
            d->uniques[k] = c->uniques ? c->uniques[k] : 0;
            d->facultatifs[k] = c->facultatifs ? c->facultatifs[k] : 0;
        }
        d->valeurs = NULL;
        if (c->valeurs) {
            d->valeurs = grym_allouer((c->nb ? c->nb : 1) * sizeof *d->valeurs);
            for (size_t k = 0; k < c->nb; k++) d->valeurs[k] = c->valeurs[k] ? grym_dupliquer(c->valeurs[k]) : NULL;
        }
        d->nb = c->nb;
        d->nb_multiples = c->nb_multiples;
        d->multiples = grym_allouer((c->nb_multiples ? c->nb_multiples : 1) * sizeof *d->multiples);
        d->singuliers = grym_allouer((c->nb_multiples ? c->nb_multiples : 1) * sizeof *d->singuliers);
        d->types_multiples = grym_allouer((c->nb_multiples ? c->nb_multiples : 1) * sizeof *d->types_multiples);
        for (size_t k = 0; k < c->nb_multiples; k++) {
            d->multiples[k] = grym_dupliquer(c->multiples[k]);
            d->singuliers[k] = grym_dupliquer(c->singuliers[k]);
            d->types_multiples[k] = grym_dupliquer(c->types_multiples[k]);
        }
        d->champs = grym_allouer((c->nb ? c->nb : 1) * sizeof *d->champs);
        d->genres = grym_allouer((c->nb ? c->nb : 1) * sizeof *d->genres);
        for (size_t k = 0; k < c->nb; k++) {
            d->champs[k] = grym_dupliquer(c->champs[k]);
            d->genres[k] = c->genres[k];
        }
    }
}

static Classe *classe_de(Portee *p, const char *nom) {
    for (size_t i = 0; i < p->nb_classes; i++)
        if (!p->classes[i].aptitude && strcmp(p->classes[i].nom, nom) == 0) return &p->classes[i];
    return NULL;
}

/* Aptitude désignée par l'une de ses formes ; *feminin reçoit 1 si c'est la forme féminine. */
static Classe *aptitude_de(Portee *p, const char *forme, int *feminin) {
    for (size_t i = 0; i < p->nb_classes; i++) {
        Classe *c = &p->classes[i];
        if (!c->aptitude) continue;
        if (strcmp(c->nom, forme) == 0) { if (feminin) *feminin = 1; return c; }
        if (strcmp(c->masculin, forme) == 0) { if (feminin) *feminin = 0; return c; }
    }
    return NULL;
}

static int champ_propre(const Classe *c, const char *nom, Genre *g) {
    for (size_t k = 0; k < c->nb; k++)
        if (strcmp(c->champs[k], nom) == 0) {
            if (g) *g = c->genres[k];
            return 1;
        }
    return 0;
}

/* Champ de la classe, de ses aptitudes ou de sa lignée ; *g reçoit son genre, *origine qui le déclare. */
static int classe_champ(Portee *p, const Classe *c, const char *nom, Genre *g, const Classe **origine) {
    while (c) {
        if (champ_propre(c, nom, g)) { if (origine) *origine = c; return 1; }
        for (size_t k = 0; k < c->nb_aptitudes; k++) {
            const Classe *ap = aptitude_de(p, c->aptitudes[k], NULL);
            if (ap && champ_propre(ap, nom, g)) { if (origine) *origine = ap; return 1; }
        }
        c = c->parent ? classe_de(p, c->parent) : NULL;
    }
    return 0;
}

/* Singulier régulier d'un champ multiple (§ 16.13) : « genres » → « genre », « pièces jointes » → « pièce jointe »,
 * « numéros de téléphone » → « numéro de téléphone » : chaque mot perd son « s » ou son « x » final, jusqu'au
 * premier complément. */
char *singulier_regulier(const char *pluriel) {
    Chaine c = {0};
    int complement = 0;
    const char *p = pluriel;
    while (*p) {
        const char *f = p;
        while (*f && *f != ' ' && *f != '\'') f++;
        size_t l = (size_t)(f - p);
        if (*f == '\'' || (l == 2 && (strncmp(p, "de", 2) == 0 || strncmp(p, "du", 2) == 0 || strncmp(p, "au", 2) == 0))
            || (l == 3 && (strncmp(p, "des", 3) == 0 || strncmp(p, "aux", 3) == 0)) || (l == 2 && strncmp(p, "à", 2) == 0))
            complement = 1;
        if (!complement && l > 1 && (p[l - 1] == 's' || p[l - 1] == 'x')) l--;
        char *mot = grym_formater("%.*s", (int)l, p);
        chaine_ajouter(&c, mot);
        free(mot);
        p += f - p;
        if (*p) {
            char sep[2] = { *p, 0 };
            chaine_ajouter(&c, sep);
            p++;
        }
    }
    return chaine_rendre(&c);
}

/* Champ multiple de la classe ou de sa lignée ; *type reçoit son type, *origine la classe qui le déclare. */
static int classe_multiple(Portee *p, const Classe *c, const char *nom, const char **type, const Classe **origine) {
    for (; c; c = c->parent ? classe_de(p, c->parent) : NULL)
        for (size_t k = 0; k < c->nb_multiples; k++)
            if (strcmp(c->multiples[k], nom) == 0) {
                if (type) *type = c->types_multiples[k];
                if (origine) *origine = c;
                return 1;
            }
    return 0;
}

/* Champ multiple déclaré dans au moins une classe, nommé au pluriel (singulier 0) ou au singulier (1) ;
 * *type reçoit son type, NULL si les déclarations ne s'accordent pas ; *pluriel son nom au pluriel. */
static int multiple_connu(Portee *p, const char *nom, int singulier, const char **type, const char **pluriel) {
    int trouve = 0;
    for (size_t i = 0; i < p->nb_classes; i++) {
        const Classe *c = &p->classes[i];
        for (size_t k = 0; k < c->nb_multiples; k++) {
            if (strcmp(singulier ? c->singuliers[k] : c->multiples[k], nom) != 0) continue;
            if (!trouve) {
                if (type) *type = c->types_multiples[k];
                if (pluriel) *pluriel = c->multiples[k];
            } else if (type && *type && strcmp(*type, c->types_multiples[k]) != 0) {
                *type = NULL;
            }
            trouve = 1;
        }
    }
    return trouve;
}

/* Champs de toute valeur fichier (§ 15.3) : ils ne réservent pas leur nom. */
static int champ_integre(const char *nom, Genre *g) {
    if (strcmp(nom, "taille") == 0 || strcmp(nom, "année") == 0     /* année : d'une date */
        || strcmp(nom, "transcription") == 0                          /* transcription : d'un son, sur demande (2.78) */
        || strcmp(nom, "longueur") == 0                               /* longueur : d'un texte (§ 4.5) */
        || strcmp(nom, "durée") == 0 || strcmp(nom, "largeur") == 0   /* d'une vidéo (§ 15.11, 3.68) */
        || strcmp(nom, "hauteur") == 0 || strcmp(nom, "cadence") == 0
        || strcmp(nom, "valeur absolue") == 0 || strcmp(nom, "partie entière") == 0) {   /* d'un nombre (§ 3.5) */
        if (g) *g = GENRE_FEMININ;
        return 1;
    }
    if (strcmp(nom, "format") == 0 || strcmp(nom, "nom de fichier") == 0 || strcmp(nom, "morse") == 0) {   /* morse : d'un son (2.78) */
        if (g) *g = GENRE_MASCULIN;
        return 1;
    }
    if (strcmp(nom, "mois") == 0 || strcmp(nom, "jour") == 0 || strcmp(nom, "jour de la semaine") == 0) {   /* d'une date (§ 14.8) */
        if (g) *g = GENRE_MASCULIN;
        return 1;
    }
    return 0;
}

/* Champ déclaré dans au moins une classe ; *g reçoit son genre. */
static int champ_connu(Portee *p, const char *nom, Genre *g) {
    for (size_t i = 0; i < p->nb_classes; i++)
        for (size_t k = 0; k < p->classes[i].nb; k++)
            if (strcmp(p->classes[i].champs[k], nom) == 0) {
                if (g) *g = p->classes[i].genres[k];
                return 1;
            }
    return 0;
}

/* Le champ « nom » existe-t-il hors des écrans (3.31) ? Une zone d'écran n'est un champ que de son écran. */
static int champ_hors_ecrans(Portee *p, const char *nom) {
    for (size_t i = 0; i < p->nb_classes; i++) {
        if (strncmp(p->classes[i].nom, "écran ", 7) == 0) continue;
        for (size_t k = 0; k < p->classes[i].nb; k++)
            if (strcmp(p->classes[i].champs[k], nom) == 0) return 1;
    }
    return 0;
}

static int type_de_base(const char *t);

static void portee_declarer(Portee *p, const char *nom, Genre g, int ligne) {
    if (p->n == p->cap) {
        size_t cap = p->cap ? p->cap * 2 : 16;
        Symbole *s = grym_allouer(cap * sizeof *s);
        if (p->n) memcpy(s, p->s, p->n * sizeof *s);
        free(p->s);
        p->s = s;
        p->cap = cap;
    }
    Symbole *s = &p->s[p->n++];
    s->nom = grym_dupliquer(nom);
    s->genre = g;
    s->ligne_decl = ligne;
    s->ligne_genre = ligne;
    s->fichier = p->fichier_index;
    s->sorte = S_VARIABLE;
    s->lecture_seule = 0;
    s->ensemble = 0;
    s->liste = 0;   /* oubli de la 2.89 : un ensemble pouvait se croire liste, selon la mémoire */
    s->rend_liste = 0;   /* 3.72 */
    s->facultatifs = NULL;   /* 2.98 */
    s->permises = NULL;      /* § 16.16 */
    s->types_params = NULL;  /* 3.00 */
    /* 3.33 : un nom d'entité (« la séance », « Pour régler une séance ») est de cette entité, jusqu'à preuve du contraire */
    s->type_deduit = classe_de(p, nom) || type_de_base(nom) ? grym_dupliquer(nom) : NULL;   /* « d'un nombre », 3.34 */
    s->abstrait = 0;         /* § 13.7 bis */
    s->table = 0;   /* § 13.11 */
    s->classe = NULL;
    s->rend = 0;
    s->nb_parametres = 0;
    s->local = -1;
}

/* Fin d'un bloc : les noms créés dans le bloc disparaissent (grammaire, § 5). */
static void portee_tronquer(Portee *p, size_t n) {
    while (p->n > n) {
        --p->n;
        free(p->s[p->n].nom);
        free(p->s[p->n].classe);
        noeud_liberer(p->s[p->n].facultatifs);
        free(p->s[p->n].permises);
        free(p->s[p->n].types_params);
        free(p->s[p->n].type_deduit);
    }
}

/* ---------------------------------------------------------------- */
/* État de l'analyse                                                */
/* ---------------------------------------------------------------- */

/* « Le site ne montre pas le courriel du membre. » (3.57, § 24.5) : la phrase lue, son nœud, et les découpes possibles de
 * « le numéro de suivi de la ligne de commande » en un champ et une entité, essayées une fois tout le programme lu. */
typedef struct SiteChamp {
    Noeud *n;
    char **champs, **entites;   /* les découpes, dans l'ordre de la phrase */
    size_t nb;
    int ligne, colonne;         /* l'article : là où l'entité ou le champ se disent inconnus */
} SiteChamp;

typedef struct {
    Jeton *j;
    size_t n;          /* le dernier jeton est toujours J_FIN */
    size_t i;
    Portee *portee;    /* copie de travail, validée seulement en cas de succès */
    int interactif;
    int style_declare;   /* « Les nombres s'affichent … » : une seule fois (§ 4.1) */
    int base_chiffree_vue;   /* « La base est chiffrée. » : une seule fois (2.37) */
    int connexion_vue;       /* « Les utilisateurs se connectent. » : une seule fois (3.17) */
    int bibliotheque_vue;    /* « Cette bibliothèque est … » : une seule fois (2.61) */
    int interne_vu;          /* « Ce fichier est interne à sa bibliothèque. » : une seule fois (2.62) */
    int apparence_declaree;   /* « Les écrans ont … » : une seule fois (§ 22.5) */
    int sombres_declares;     /* « Les écrans sont sombres. » (3.85) : une seule fois */
    int langues_declarees;    /* « L'application parle … » (conception 7) : une seule fois */
    Langue langues_parlees[4];   /* 3.133 : celles qu'elle déclare, pour « En allemand, … se dit … » */
    int nb_langues_parlees;
    int catalogue_vu;         /* « Les traductions se lisent dans … » (3.133) : une seule fois */
    int boutons_mobiles;      /* « Les boutons se déplacent. » (3.118) : une seule fois */
    char *couleur_a_mesurer;  /* 3.88 : la couleur libre sans fond, mesurée sur le fond clair à la fin, sauf écrans sombres */
    int couleur_l, couleur_c; /* où elle est écrite */
    int fond_declare;         /* « le fond « … » » est écrit : les écrans restent clairs, « sombres » ne va pas avec (3.85) */
    int site_vu;              /* « Le site montre l'écran … » : une seule fois (3.55, § 24) */
    int site_ligne;           /* sa ligne, pour dire « déjà » à la seconde */
    int site_l, site_c;       /* où l'écran est nommé, pour dire qu'il n'existe pas : l'écran se cherche une fois tout lu */
    int site_document;        /* « Le site montre le document … » : un document ne se publie pas, il s'imprime */
    char *site_nom;           /* l'écran désigné, tel que P_ECRAN le nomme ; à libérer à la fin de l'analyse */
    struct SiteChamp *site_champs;   /* 3.57 : « Le site (ne) montre (pas) le courriel du membre. », résolus une fois tout lu */
    size_t nb_site_champs;
    int ouvrir_vu;            /* un « Ouvrir » déjà lu : l'apparence se déclare avant (§ 22.5) */
    int affichage_vu;
    int profondeur;
    Article article_force;   /* article contenu dans « au » ou « du » (grammaire, § 5.2) */
    int formule;             /* 0 : hors formule ; 1 : dans un calcul ; 2 : dans une action (§ 9) */
    int scenario;            /* dans un scénario (§ 9.7) : les variables du programme y sont invisibles, comme dans un calcul */
    int echeance;            /* dans le bloc d'une échéance (3.50, § 23) : sa sorte ; les variables du programme y sont
                                invisibles, comme dans un scénario */
    size_t natif_debut;      /* le jeton qui suit le « vaut » d'un calcul : seule place d'une fonction C (3.14), ou 0 */
    const Noeud *natif_params;   /* ses paramètres */
    int natif_vu;            /* une fonction C vient d'être lue */
    const char **scenarios;  /* les titres déjà vus, pour les doublons */
    size_t nb_scenarios;
    size_t barriere;         /* dans un calcul, les variables d'index inférieur sont invisibles */
    int nb_locaux;           /* cases locales allouées dans la formule en cours */
    int niveau;              /* 0 : premier niveau du programme ; > 0 : dans un bloc */
    char *a_completer;       /* classe déclarée par « est » à la phrase précédente, sans champs encore */
    const char *dont;        /* entité dont une condition « dont » examine les champs (§ 16.4), ou NULL */
    int corbeille;           /* la dernière tournure « … conservé » lue était « … supprimé » (§ 16.12) */
    int phrase_vue;          /* une phrase autre qu'une remarque ou « Utiliser » a été lue (§ 21) */
    int evenement;           /* dans le corps d'un « Quand on … » (§ 22.2) */
    int essais;              /* blocs « Essayer » englobants (§ 18) */
    const char *ecran;       /* la classe de l'écran que « l'écran » désigne ici (§ 22.2), ou NULL */
    const char *ecran_objet; /* l'écran déclaré est « pour un salarié » (3.25) : « salarié », sinon NULL */
    int libre;               /* l'élément d'écran en cours est dans un bloc « en position libre : » (§ 22.9) */
    int menu;                /* … dans un menu (§ 22.12) : des boutons seulement */
    char *rendu_type;        /* 3.35 : le type des « Rendre » de la formule en cours, s'ils s'accordent ; possédé */
    int rendu_etat;          /* 0 : aucun « Rendre » ; 1 : rendu_type ; 2 : un « Rendre » de type inconnu, ou un désaccord */
    const char *nom_formule; /* 3.35 : le calcul ou l'action dont on lit les paramètres, pour leurs indices */
    int document;            /* … dans un document (2.25) : une taille se dit partout (« l'image « logo.png », large de 40 ») */
    int boucle;              /* boucles englobantes dans la formule ou le programme en cours (§ 10) */
    int dans_xml;            /* le corps d'un XML déclaré (2.46) : attributs, contenus, éléments */
    int dans_calendrier;     /* le corps d'un calendrier déclaré (3.63) : ses événements */
    int dans_evenement;      /* … dans « l'événement : » : ses lignes (identifiant, début, durée, fin, titre, lieu, description) */
    int action_rend;         /* l'action en cours a un « Rendre » (2.57) */
    int action_rend_liste;   /* 3.72 : … qui rend une liste ou un ensemble (« Rendre les autres. ») */
    int duree_permise;       /* « par pas de 1 mois » : une durée peut suivre la valeur lue (§ 14.2) */
    int motif;               /* case du motif du bloc « En cas d'échec » englobant, −1 hors d'un tel bloc (§ 18) */
    int sorte;               /* case de la sorte de l'échec, de même (§ 18.2) */
    char *valeurs_lues;      /* « (« à faire », « fini »)» : la liste lue par lire_type, séparée par U+001E (§ 16.15) */
    char *couleurs_lues;     /* « « payée » en vert » : une lettre par valeur (b v t p g r o, - sans), ou NULL */
    const char *arrets[3];   /* mots qui peuvent suivre un nom dans le contexte courant (« à », « fois »…) */
    int nb_arrets;
    char **noms_fin;         /* noms visibles au dernier passage à la fin de la source (§ 8) */
    int *sortes_fin;
    size_t nb_noms_fin;
    const Jeton *jeton_force;
    Diagnostic *diag;
    int echec;
    /* Suites attendues à la position la plus avancée atteinte (§ 8) */
    size_t att_pos;    /* index de jeton */
    unsigned att;      /* catégories A_… */
    char **att_mots;   /* mots qui prolongent un nom composé déclaré */
    size_t att_nb;
    size_t chemins_essayes;   /* les découpages d'un chemin de « dont » essayés (chemin_de), bornés */
} Analyse;

enum {
    A_DEBUT      = 1u << 0,  /* Le, La, L', Afficher, Remarque */
    A_VALEUR     = 1u << 1,  /* nombre, nom déclaré, parenthèse, négation */
    A_NOM        = 1u << 2,  /* nom déclaré seul (après un article) */
    A_NOUVEAU    = 1u << 3,  /* nom nouveau (création) */
    A_TEXTE      = 1u << 4,
    A_OP_PUISS   = 1u << 5,
    A_OP_MUL     = 1u << 6,
    A_OP_ADD     = 1u << 7,
    A_PAR_FERM   = 1u << 8,
    A_VERBE      = 1u << 9,  /* vaut, devient */
    A_PUIS       = 1u << 10,
    A_POINT      = 1u << 11,
    A_COMPARAISON= 1u << 12, /* est, n'est pas, =, ≠, <, >, ≤, ≥ */
    A_LOGIQUE    = 1u << 13, /* et, ou */
    A_SUITE_SI   = 1u << 14, /* « , » ou « : » après la condition */
    A_BOOLEEN    = 1u << 15, /* vrai, faux */
    A_BOUCLE     = 1u << 16  /* Sortir de la boucle, Passer au tour suivant */
};
#define A_OPERATEUR (A_OP_PUISS | A_OP_MUL | A_OP_ADD)

static Symbole *visible(Analyse *a, const char *nom);

static void liberer_noms_fin(Analyse *a) {
    for (size_t k = 0; k < a->nb_noms_fin; k++) free(a->noms_fin[k]);
    free(a->noms_fin);
    free(a->sortes_fin);
    a->noms_fin = NULL;
    a->sortes_fin = NULL;
    a->nb_noms_fin = 0;
}

/* À la fin de la source, les noms proposés sont ceux visibles à cet endroit :
 * dans un calcul, ses paramètres, pas les variables du programme. */
static void photographier_noms(Analyse *a) {
    liberer_noms_fin(a);
    size_t n = a->portee->n;
    a->noms_fin = grym_allouer((n ? n : 1) * sizeof *a->noms_fin);
    a->sortes_fin = grym_allouer((n ? n : 1) * sizeof *a->sortes_fin);
    for (size_t i = 0; i < n; i++) {
        Symbole *s = &a->portee->s[i];
        if (s->nom[0] == '\x01') continue;   /* un nom réservé (une échéance, 3.50) ne s'écrit dans aucune source */
        if (visible(a, s->nom) != s) continue;
        a->noms_fin[a->nb_noms_fin] = grym_dupliquer(s->nom);
        a->sortes_fin[a->nb_noms_fin++] = (int)s->sorte;
    }
}

static void attendre_en(Analyse *a, size_t pos, unsigned m) {
    if (pos == a->n - 1 && m) photographier_noms(a);
    if (pos > a->att_pos) {
        a->att_pos = pos;
        a->att = 0;
        for (size_t k = 0; k < a->att_nb; k++) free(a->att_mots[k]);
        a->att_nb = 0;
    }
    if (pos == a->att_pos) a->att |= m;
}

static void attendre(Analyse *a, unsigned m) { attendre_en(a, a->i, m); }

static void attendre_mot(Analyse *a, size_t pos, const char *mot, size_t longueur) {
    attendre_en(a, pos, 0);
    if (pos != a->att_pos) return;
    for (size_t k = 0; k < a->att_nb; k++)
        if (strlen(a->att_mots[k]) == longueur && strncmp(a->att_mots[k], mot, longueur) == 0) return;
    char **m = grym_allouer((a->att_nb + 1) * sizeof *m);
    if (a->att_nb) memcpy(m, a->att_mots, a->att_nb * sizeof *m);
    free(a->att_mots);
    a->att_mots = m;
    char *w = grym_allouer(longueur + 1);
    memcpy(w, mot, longueur);
    w[longueur] = '\0';
    a->att_mots[a->att_nb++] = w;
}

static Jeton *cour(Analyse *a) { return &a->j[a->i]; }

static Jeton *voir(Analyse *a, size_t k) {
    size_t p = a->i + k;
    return &a->j[p < a->n ? p : a->n - 1];
}

static void avancer(Analyse *a) {
    if (a->j[a->i].type != J_FIN) a->i++;
}

static size_t fin_jeton(const Jeton *t) { return t->debut + t->longueur; }

static int est_mot(const Jeton *t, const char *m) {
    return t->type == J_MOT && strcmp(t->valeur, m) == 0;
}

static int nom_a_crochets(const char *nom);

/* Mots qui structurent la phrase et ne peuvent pas entrer dans un nom
 * (sauf entre crochets, § 2.2). */
static const char *const RESERVES[] = {
    "vaut", "devient", "puis", "est", "et", "ou", "si", "sinon", "vrai", "faux", "rendre", "dont", "définitivement", "sur", "suivi"
};

static int est_mot_reserve(const char *m) {
    for (size_t k = 0; k < sizeof RESERVES / sizeof *RESERVES; k++)
        if (strcmp(m, RESERVES[k]) == 0) return 1;
    return 0;
}

static int est_reserve(const Jeton *t) {
    return t->type == J_MOT && est_mot_reserve(t->valeur);
}

/* Vrai si le nom contient un mot réservé : il s'écrit alors entre crochets. */
int nom_exige_crochets(const char *nom) {
    return nom_a_crochets(nom);
}

static int nom_a_crochets(const char *nom) {
    char mot[64], avant[64] = "";
    size_t k = 0;
    for (const char *p = nom;; p++) {
        if (*p == ' ' || *p == '\'' || *p == '\0') {
            mot[k] = '\0';
            /* « tarif de suivi » : « suivi » après « de », un mot de nom (voir mot_de_nom) */
            const int suivi_nom = strcmp(mot, "suivi") == 0
                                  && (strcmp(avant, "de") == 0 || strcmp(avant, "du") == 0 || strcmp(avant, "des") == 0
                                      || strcmp(avant, "d") == 0);
            if (!suivi_nom && est_mot_reserve(mot)) return 1;
            memcpy(avant, mot, k + 1);
            if (*p == '\'' && k == 1 && mot[0] == 'n' && strncmp(p + 1, "est", 3) == 0
                && (p[4] == ' ' || p[4] == '\0')) return 1;
            k = 0;
            if (!*p) return 0;
        } else if (k + 1 < sizeof mot) {
            mot[k++] = *p;
        }
    }
}

static Article article_de(const Jeton *t) {
    if (est_mot(t, "le")) return ART_LE;
    if (est_mot(t, "la")) return ART_LA;
    if (t->type == J_ELISION && strcmp(t->valeur, "l") == 0) return ART_L;
    if (t->type == J_ARTICLE_IMPLICITE) return ART_IMPLICITE;
    return ART_AUCUN;
}

/* Le jeton d'index k peut-il faire partie d'un nom écrit sans crochets ?
 * « n' » suivi de « est » ouvre une négation, pas un nom. */
static int unite_de(const Jeton *t);

static int mot_de_nom(const Analyse *a, size_t k) {
    const Jeton *t = &a->j[k];
    /* « suivi » réservé pour « … suivi de … » (§ 4.4), mais nom après « de » : « le tarif de suivi », « la fiche de
       suivi » ; aucune expression ne finit par « de », l'opérateur n'y est jamais possible */
    if (t->type == J_MOT && est_mot(t, "suivi") && k > 0
        && (est_mot(&a->j[k - 1], "de") || est_mot(&a->j[k - 1], "du") || est_mot(&a->j[k - 1], "des")
            || (a->j[k - 1].type == J_ELISION && strcmp(a->j[k - 1].valeur, "d") == 0)))
        return 1;
    /* « sans » suivi d'un texte, d'un nom entre crochets ou d'un article ouvre « … sans « . » » (2.64), hors du nom */
    if (t->type == J_MOT && est_mot(t, "sans") && k + 1 < a->n) {
        const Jeton *u = &a->j[k + 1];
        if (u->type == J_TEXTE || u->type == J_CROCHETS || est_mot(u, "le") || est_mot(u, "la") || est_mot(u, "les")
            || (u->type == J_ELISION && strcmp(u->valeur, "l") == 0))
            return 0;
    }
    /* « triés », « triées » ferment le nom d'une liste (« les notes triées. », « … triées par nom », § 13.12), sauf si un
     * autre mot du nom suit : « les dossiers triés manuellement » reste un nom */
    if (t->type == J_MOT && (est_mot(t, "triés") || est_mot(t, "triées"))
        && !(k + 1 < a->n && a->j[k + 1].type == J_MOT && !est_mot(&a->j[k + 1], "par") && mot_de_nom(a, k + 1)))
        return 0;
    /* « séparés par » ferme le texte de « les morceaux de t séparés par « ; » » (§ 4.6), hors du nom */
    if (t->type == J_MOT && est_mot(t, "séparés") && k + 1 < a->n && est_mot(&a->j[k + 1], "par")) return 0;
    /* « après », « avant » suivis d'un texte, d'un nom entre crochets ou d'un article singulier ouvrent « … après « FA » »
     * (§ 4.6), hors du nom */
    if (t->type == J_MOT && (est_mot(t, "après") || est_mot(t, "avant")) && k + 1 < a->n) {
        const Jeton *u = &a->j[k + 1];
        if (u->type == J_TEXTE || u->type == J_CROCHETS || est_mot(u, "le") || est_mot(u, "la")
            || (u->type == J_ELISION && strcmp(u->valeur, "l") == 0))
            return 0;
    }
    /* « en remplaçant » ouvre « … en remplaçant « a » par « b » » (2.81), hors du nom */
    if (t->type == J_MOT && est_mot(t, "en") && k + 1 < a->n && est_mot(&a->j[k + 1], "remplaçant")) return 0;
    if (t->type == J_MOT) return !est_reserve(t);
    if (t->type == J_ELISION)
        return !(strcmp(t->valeur, "n") == 0 && k + 1 < a->n && est_mot(&a->j[k + 1], "est"));
    return 0;
}

/* Début d'un nom : un mot, une élision ou un nom entre crochets. */
static int debut_de_nom(const Analyse *a, size_t k) {
    return a->j[k].type == J_CROCHETS || mot_de_nom(a, k);
}

static Genre genre_de(Article art) {
    return art == ART_LE ? GENRE_MASCULIN : art == ART_LA ? GENRE_FEMININ : GENRE_LIBRE;
}

/* « Le total », « La quantité », « L'addition » */
static char *ecrire_avec_article(Article art, const char *nom) {
    switch (art) {
    case ART_LA: return grym_formater("La %s", nom);
    case ART_L:  return grym_formater("L'%s", nom);
    default:     return grym_formater("Le %s", nom);
    }
}

/* Texte d'un jeton tel que l'utilisateur l'a écrit (à la casse près). */
static char *texte_jeton(const Jeton *t) {
    switch (t->type) {
    case J_MOT:       return grym_dupliquer(t->valeur);
    case J_ELISION:   return grym_formater("%s'", t->valeur);
    case J_NOMBRE: {
        char *s = grym_dupliquer(t->valeur);
        for (char *p = s; *p; p++) if (*p == '.') *p = ',';
        return s;
    }
    case J_TEXTE:     return grym_formater("« %s »", t->valeur);
    case J_PLUS:      return grym_dupliquer("+");
    case J_MOINS:     return grym_dupliquer("−");
    case J_FOIS:      return grym_dupliquer("×");
    case J_DIVISE:    return grym_dupliquer("÷");
    case J_PUISSANCE: return grym_dupliquer("^");
    case J_PAR_OUV:   return grym_dupliquer("(");
    case J_PAR_FERM:  return grym_dupliquer(")");
    case J_POINT:     return grym_dupliquer(".");
    case J_VIRGULE:   return grym_dupliquer(",");
    case J_DEUX_POINTS: return grym_dupliquer(":");
    case J_REMARQUE:  return grym_dupliquer("Remarque");
    case J_EGAL:      return grym_dupliquer("=");
    case J_DIFFERENT: return grym_dupliquer("≠");
    case J_INFERIEUR: return grym_dupliquer("<");
    case J_SUPERIEUR: return grym_dupliquer(">");
    case J_INF_EGAL:  return grym_dupliquer("≤");
    case J_SUP_EGAL:  return grym_dupliquer("≥");
    case J_CROCHETS:  return t->synthetique ? grym_dupliquer(t->valeur) : grym_formater("[%s]", t->valeur);
    case J_ARTICLE_IMPLICITE: return grym_dupliquer("");
    default:          return grym_dupliquer("fin du texte");
    }
}

/* Enregistre la première erreur ; renvoie NULL pour faciliter la propagation. */
static void *erreur_a(Analyse *a, int ligne, int colonne, char *message) {
    if (a->echec) {
        free(message);
        return NULL;
    }
    a->echec = 1;
    a->diag->message = message;
    a->diag->ligne = ligne;
    a->diag->colonne = colonne;
    return NULL;
}

static const char *const TYPES[] = { "texte", "nombre", "nombre entier", "vrai ou faux", "date", "fichier", "image", "son",
                                     "année", "heure", "courriel", "téléphone", "adresse web", "mot de passe",
                                     "secret", "vidéo" };   /* types.h */

/* ---------------------------------------------------------------- */
/* Typage strict des entités, à l'analyse (§ 16.2)                  */
/* ---------------------------------------------------------------- */

/* Type d'un champ de la classe (ou de sa lignée, de ses aptitudes) ; NULL si le champ n'a pas de type. */
static const char *type_du_champ(Portee *p, const Classe *c, const char *champ) {
    const Classe *o = NULL;
    if (!classe_champ(p, c, champ, NULL, &o) || !o->types) return NULL;
    for (size_t k = 0; k < o->nb; k++) if (strcmp(o->champs[k], champ) == 0) return o->types[k];
    return NULL;
}

/* Type d'un champ, quelle que soit la classe de l'objet : seulement si toutes les déclarations
 * de ce nom de champ lui donnent le même type. */
static const char *type_commun(Portee *p, const char *champ) {
    const char *t = NULL;
    for (size_t i = 0; i < p->nb_classes; i++) {
        const Classe *c = &p->classes[i];
        for (size_t k = 0; k < c->nb; k++) {
            if (strcmp(c->champs[k], champ) != 0) continue;
            if (!c->types || !c->types[k]) return NULL;
            if (t && strcmp(t, c->types[k]) != 0) return NULL;
            t = c->types[k];
        }
    }
    return t;
}

/* Type d'une valeur connu à l'analyse, ou NULL. */
static const char *type_statique(const Noeud *n) {
    switch (n->type) {
    case N_NOMBRE: {
        const char *p = strchr(n->texte, '.');
        if (p) for (p++; *p; p++) if (*p != '0') return "nombre";
        return "nombre entier";
    }
    case N_TEXTE: return "texte";
    case N_BOOLEEN: case N_COMPARAISON: case N_LOGIQUE: case N_ADJECTIF: return "vrai ou faux";
    case N_DATE: case N_AUJOURDHUI: return "date";
    case N_HEURE: case N_MAINTENANT: return "heure";
    case N_PREVUE: return n->forme == 2 ? "fichier" : n->forme ? "heure" : "date";   /* 3.50 ; le fichier arrivé : 3.54 */
    case N_FICHIER: case N_DOCUMENT: return "fichier";
    case N_CADRE: return "texte";
    case N_COLLAGE: case N_ELISION: case N_SANS: case N_REMPLACER: return "texte";   /* N_SANS : 2.64 ; N_REMPLACER : 2.81 */
    case N_EXTRAIRE: return n->forme == 9 ? "nombre entier" : n->forme == 10 ? NULL : "texte";   /* § 4.6 */
    case N_REPONSE: return n->texte2;
    case N_MOTIF: case N_SORTE: case N_GABARIT: case N_JSON_ECRIT: case N_COMMANDE: case N_TRADUCTION_DE: return "texte";
    case N_POSTES: return "vrai ou faux";   /* 3.18 */
    case N_COURRIEL_RECU:   /* 3.65 : les pièces jointes, une liste de fichiers */
        return n->forme == COURRIEL_DATE ? "date" : n->forme == COURRIEL_HEURE ? "heure" : n->forme == COURRIEL_PIECES ? NULL : "texte";
    case N_CONVERSION: return n->entier >= 16 ? NULL   /* une table, une liste (3.70) : pas un type simple */
                              : n->entier == 11 ? "date" : n->entier == 12 ? "heure" : n->entier == 14 ? "fichier" : n->entier == 15 ? "son"
                              : n->entier <= 1 || n->entier == 8 || n->entier >= 10 ? "texte" : n->texte2;
    case N_NOUVEAU: return n->texte;
    case N_ENVOI: case N_CHAMP_JSON: return "texte";   /* 2.42 */
    case N_XML: return "fichier";   /* 2.46 */
    case N_GROUPE: case N_NEGATION: return type_statique(n->enfants[0]);
    case N_PORTEE_LANGUE: return type_statique(n->enfants[0]);   /* 3.158 : le document dans une langue */
    default: return NULL;
    }
}

static int type_de_base(const char *t) {
    for (size_t q = 0; q < sizeof TYPES / sizeof *TYPES; q++) if (strcmp(t, TYPES[q]) == 0) return 1;
    return 0;
}

static char *nommer_type(Portee *p, const char *t) {
    if (strcmp(t, "vrai ou faux") == 0) return grym_dupliquer("vrai ou faux");
    if (strcmp(t, "date") == 0 || strcmp(t, "image") == 0 || strcmp(t, "année") == 0 || strcmp(t, "heure") == 0
        || type_video(t))
        return grym_formater("une %s", t);
    if (type_de_base(t)) return grym_formater("un %s", t);
    const Classe *c = classe_de(p, t);
    return grym_formater("%s %s", c && c->genre == GENRE_FEMININ ? "une" : "un", t);
}

/* « La date devient absente. » : « absent » s'accorde avec le champ qu'il remplit (§ 16.9). */
static int accorder_absent(Analyse *a, Noeud *v, Genre g) {
    if (v->type != N_ABSENT || g == GENRE_LIBRE) return 1;
    int forme = g == GENRE_FEMININ ? 2 : 1;
    if (!v->entier && v->forme != forme) {
        erreur_a(a, v->ligne, v->colonne, grym_formater("Accord : « %s ».", forme == 2 ? "absente" : "absent"));
        return 0;
    }
    v->forme = forme;
    return 1;
}

/* Vérifie qu'une valeur convient au type d'un champ ; sinon, erreur à la position de la valeur. */
/* « 2.5 » → « 2,5 », pour les messages */
static char *dec_formater_canonique(const char *canonique) {
    Decimal d = dec_depuis_canonique(canonique);
    char *r = dec_afficher(&d);
    dec_liberer(&d);
    return r;
}

/* Valeurs permises du champ (§ 16.15), si toutes les classes qui le déclarent s'accordent ; NULL sinon. */
static const char *valeurs_du_champ(Portee *p, const char *champ) {
    const char *r = NULL;
    for (size_t i = 0; i < p->nb_classes; i++)
        for (size_t k = 0; k < p->classes[i].nb; k++) {
            if (strcmp(p->classes[i].champs[k], champ) != 0) continue;
            const char *v = p->classes[i].valeurs ? p->classes[i].valeurs[k] : NULL;
            if (!v || (r && strcmp(r, v) != 0)) return NULL;
            r = v;
        }
    return r;
}

static int verifier_type(Analyse *a, const char *champ, const char *attendu, const Noeud *v) {
    if (attendu && strcmp(attendu, "texte") == 0) {   /* « L'état vaut « fermé ». » : vu dès l'analyse (§ 16.15) */
        const Noeud *x = v;
        while (x->type == N_GROUPE) x = x->enfants[0];
        const char *permises = x->type == N_TEXTE ? valeurs_du_champ(a->portee, champ) : NULL;
        if (permises) {
            int trouve = 0;
            for (const char *p = permises; p && !trouve; ) {
                const char *q = strchr(p, '\x1e');
                size_t n = q ? (size_t)(q - p) : strlen(p);
                trouve = strlen(x->texte) == n && strncmp(p, x->texte, n) == 0;
                p = q ? q + 1 : NULL;
            }
            if (!trouve) {
                Chaine c = {0};
                size_t nb = 1, k = 0;
                for (const char *p = permises; *p; p++) nb += *p == '\x1e';
                for (const char *p = permises; ; k++) {
                    const char *q = strchr(p, '\x1e');
                    if (k) chaine_ajouter(&c, k + 1 == nb ? " ou " : ", ");
                    char *y = q ? grym_formater("« %.*s »", (int)(q - p), p) : grym_formater("« %s »", p);
                    chaine_ajouter(&c, y);
                    free(y);
                    if (!q) break;
                    p = q + 1;
                }
                char *l = chaine_rendre(&c);
                erreur_a(a, v->ligne, v->colonne, grym_formater("« %s » n'est pas une valeur permise de « %s » : %s.",
                                                                 x->texte, champ, l));
                free(l);
                return 0;
            }
        }
    }
    const char *vu = attendu ? type_statique(v) : NULL;
    if (!vu || strcmp(attendu, vu) == 0) return 1;
    if (strcmp(attendu, "nombre") == 0 && strcmp(vu, "nombre entier") == 0) return 1;
    if ((strcmp(attendu, "image") == 0 || strcmp(attendu, "son") == 0) && strcmp(vu, "fichier") == 0) return 1;   /* vérifié à l'exécution */
    /* un texte va dans un courriel, un téléphone, une adresse web, et inversement ; la forme se vérifie à l'exécution,
     * quand la valeur entre dans un champ ou une zone : ici, ce peut être un morceau (« dont le courriel contient … ») */
    if (type_textuel(attendu) && type_textuel(vu)) return 1;
    if (strcmp(attendu, "année") == 0 && (strcmp(vu, "nombre entier") == 0 || strcmp(vu, "nombre") == 0)) {
        /* un nombre entier devient une année dans un champ (année), s'il est dans le calendrier (§ 14.5) */
        const Noeud *x = v;
        while (x->type == N_GROUPE) x = x->enfants[0];
        if (strcmp(vu, "nombre entier") == 0 && x->type != N_NEGATION && (x->type != N_NOMBRE || (strtol(x->texte, NULL, 10) >= 1 && strtol(x->texte, NULL, 10) <= 9999)))
            return 1;
        char *n = x->type == N_NEGATION ? grym_dupliquer("un nombre négatif")
                : x->type == N_NOMBRE ? dec_formater_canonique(x->texte) : grym_dupliquer("un nombre à virgule");
        erreur_a(a, v->ligne, v->colonne, grym_formater("Le champ « %s » attend une année (de 1 à 9999), pas %s.", champ, n));
        free(n);
        return 0;
    }
    if (!type_de_base(attendu) && !type_de_base(vu)) {
        for (const Classe *c = classe_de(a->portee, vu); c; c = c->parent ? classe_de(a->portee, c->parent) : NULL)
            if (strcmp(c->nom, attendu) == 0) return 1;
    }
    char *x = nommer_type(a->portee, attendu), *y = nommer_type(a->portee, vu);
    if (strcmp(attendu, "nombre entier") == 0 && strcmp(vu, "nombre") == 0) {
        free(y);
        y = grym_dupliquer("un nombre à virgule");
    } else if (strcmp(vu, "nombre entier") == 0) {
        free(y);
        y = grym_dupliquer("un nombre");
    }
    erreur_a(a, v->ligne, v->colonne, grym_formater("Le champ « %s » attend %s, pas %s.", champ, x, y));
    free(x);
    free(y);
    return 0;
}


static void *erreur(Analyse *a, const Jeton *t, char *message) {
    if (t && t->type == J_MOINS && t > a->j && t + 1 < a->j + a->n && t[-1].type == J_MOT && t[1].type == J_MOT
        && fin_jeton(&t[-1]) == t->debut && fin_jeton(t) == t[1].debut) {
        /* « rendez-vous » : un trait d'union collé entre deux mots, là où il ne peut pas être une soustraction (§ 1.4) */
        free(message);
        message = grym_formater("« %s-%s » : un nom ne prend pas de trait d'union, « - » est une soustraction (§ 1.4). "
                                "Écris « %s %s », en deux mots.", t[-1].valeur, t[1].valeur, t[-1].valeur, t[1].valeur);
    }
    return erreur_a(a, t->ligne, t->colonne, message);
}

static char *decrire_attendus(unsigned m, char **mots, size_t nb_mots);

/* « X » inattendu, attendu : … (liste calculée, § 8). */
static void *erreur_inattendu(Analyse *a, const Jeton *t) {
    if (t->type == J_REMARQUE)
        return erreur(a, t, grym_dupliquer(
            "Une remarque ne peut pas couper une phrase : termine la phrase avant « Remarque : »."));
    char *x = t->type == J_TEXTE ? grym_formater("Texte « %s »", t->valeur)
                                 : grym_formater("« %s »", "");
    if (t->type != J_TEXTE) {
        char *brut = texte_jeton(t);
        free(x);
        x = grym_formater("« %s »", brut);
        free(brut);
    }
    char *m;
    if ((size_t)(t - a->j) == a->att_pos && (a->att || a->att_nb)) {
        char *att = decrire_attendus(a->att, a->att_mots, a->att_nb);
        m = grym_formater("%s inattendu, attendu : %s.", x, att);
        free(att);
    } else {
        m = grym_formater("%s inattendu.", x);
    }
    free(x);
    return erreur(a, t, m);
}

/* Clé d'un nom composé : mots séparés par une espace, sauf après une élision. */
static char *cle(Analyse *a, size_t d, size_t f) {
    Chaine c = {0};
    for (size_t k = d; k < f; k++) {
        if (k > d && a->j[k - 1].type != J_ELISION) chaine_ajouter(&c, " ");
        if (a->j[k].valeur) chaine_ajouter(&c, a->j[k].valeur);
        else {   /* signe de ponctuation égaré dans un nom en cours d'écriture : on le montre tel quel */
            char *x = texte_jeton(&a->j[k]);
            chaine_ajouter(&c, x);
            free(x);
        }
        if (a->j[k].type == J_ELISION) chaine_ajouter(&c, "'");
    }
    return chaine_rendre(&c);
}

/* Les parties du courriel reçu, dans l'ordre de COURRIEL_EXPEDITEUR … COURRIEL_PIECES (3.65). */
static const char *const PARTIES_COURRIEL[COURRIEL_PARTIES] = { "expéditeur annoncé", "objet", "texte", "date", "heure",
                                                                "identifiant", "pièces jointes" };

/* Les mots de nom, un à un, en k ; la position qui suit, ou 0. */
static size_t mots_en(const Analyse *a, size_t k, const char *nom) {
    char tampon[64];
    const char *p = nom;
    while (*p) {
        size_t l = strcspn(p, " ");
        if (l >= sizeof tampon || k >= a->n) return 0;
        memcpy(tampon, p, l);
        tampon[l] = '\0';
        if (!est_mot(&a->j[k], tampon)) return 0;
        k++;
        p += l;
        while (*p == ' ') p++;
    }
    return k;
}

/* Nom visible depuis la position courante : dans un calcul, les variables du
 * programme sont invisibles (calculs purs, § 9.4) ; formules et paramètres restent visibles.
 * La recherche part de la fin : un nom local masque un nom global homonyme. */
static int bibliotheque_courante(const Portee *p);

/* Le nom de la bibliothèque qui cache ce symbole au fichier qu'on analyse, ou NULL : un fichier interne d'une
 * bibliothèque (2.62) ne montre ses formules qu'aux fichiers de cette bibliothèque. */
static const char *bibliotheque_cachante(const Portee *p, const Symbole *s) {
    if (s->fichier <= 0 || !p->bib_de || (size_t)s->fichier > p->nb_fichiers) return NULL;
    int b = p->bib_de[s->fichier - 1];
    if (b >= 0 || -b == bibliotheque_courante(p) || (size_t)-b > p->nb_bibs) return NULL;
    return p->bib_noms[-b - 1];
}

static Symbole *visible(Analyse *a, const char *nom) {
    for (size_t i = a->portee->n; i > 0; i--) {
        Symbole *s = &a->portee->s[i - 1];
        if (strcmp(s->nom, nom) != 0) continue;
        if ((a->formule == 1 || a->scenario || a->echeance) && i - 1 < a->barriere && s->sorte == S_VARIABLE) continue;
        if (bibliotheque_cachante(a->portee, s)) continue;
        return s;
    }
    return NULL;
}

/* Le nom est déclaré, mais caché dans une bibliothèque (2.62) : le message le dit, au lieu de « inconnu ». */
static char *message_interne(Analyse *a, const char *nom) {
    for (size_t i = 0; i < a->portee->n; i++) {
        const Symbole *s = &a->portee->s[i];
        size_t l = strlen(s->nom);   /* « centime suisse de » : le nom lu emporte le « de » qui suit */
        if (strncmp(s->nom, nom, l) != 0 || (nom[l] && nom[l] != ' ')) continue;
        const char *b = bibliotheque_cachante(a->portee, s);
        if (b) return grym_formater("« %s%s » est interne à la bibliothèque « %s » : elle ne le montre qu'à ses propres "
                                    "fichiers.", strncmp(s->nom, "xml de ", 7) ? "" : "le XML de ",
                                    strncmp(s->nom, "xml de ", 7) ? s->nom : s->nom + 7, b);   /* un XML (2.63) */
    }
    return NULL;
}

/* Mots qui prolongent `debut` vers un nom composé déclaré plus long :
 * après « prix », propose « unitaire » si « prix unitaire » existe. */
static void attendre_suites_nom(Analyse *a, size_t pos, const char *debut) {
    size_t ld = strlen(debut);
    for (size_t i = 0; i < a->portee->n; i++) {
        const char *nom = a->portee->s[i].nom;
        if (strncmp(nom, debut, ld) != 0) continue;
        const char *r = nom + ld;
        if (ld > 0 && debut[ld - 1] != '\'') {
            if (*r != ' ') continue;
            r++;
        }
        if (!*r) continue;
        size_t k = 0;
        while (r[k] && r[k] != ' ' && r[k] != '\'') k++;
        if (r[k] == '\'') k++;
        attendre_mot(a, pos, r, k);
    }
}

/* « un nombre, un nom ou une parenthèse » : forme française d'un ensemble attendu. */
static char *decrire_attendus(unsigned m, char **mots, size_t nb_mots) {
    const char *at[32];
    int n = 0;
    if (m & A_DEBUT)              at[n++] = "le début d'une phrase (Le, La, L', Afficher, Si, Pour)";
    if (m & A_VALEUR)             at[n++] = "un nombre";
    if (m & (A_VALEUR | A_NOM))   at[n++] = "un nom";
    if (m & A_NOUVEAU && !(m & (A_VALEUR | A_NOM))) at[n++] = "un nom";
    if (m & A_VALEUR)             at[n++] = "une parenthèse";
    if (m & A_TEXTE)              at[n++] = "un texte";
    if (m & A_BOOLEEN)          { at[n++] = "« vrai »"; at[n++] = "« faux »"; }
    if (m & A_OPERATEUR)          at[n++] = "un opérateur";
    if (m & A_COMPARAISON)        at[n++] = "une comparaison (est, =, <…)";
    if (m & A_LOGIQUE)          { at[n++] = "« et »"; at[n++] = "« ou »"; }
    if (m & A_PAR_FERM)           at[n++] = "« ) »";
    if (m & A_VERBE)            { at[n++] = "« vaut »"; at[n++] = "« devient »"; }
    if (m & A_SUITE_SI)         { at[n++] = "« , »"; at[n++] = "« : »"; }
    if (m & A_PUIS)               at[n++] = "« puis »";
    char *cites[16];
    size_t nc = 0;
    for (size_t k = 0; k < nb_mots && nc < 16 && n < 31; k++) {
        cites[nc] = grym_formater("« %s »", mots[k]);
        at[n++] = cites[nc++];
    }
    if (m & A_POINT)              at[n++] = "un point final";
    Chaine c = {0};
    for (int k = 0; k < n; k++) {
        if (k > 0) chaine_ajouter(&c, k == n - 1 ? " ou " : ", ");
        chaine_ajouter(&c, at[k]);
    }
    for (size_t k = 0; k < nc; k++) free(cites[k]);
    return chaine_rendre(&c);
}

/* Nom déclaré le plus proche, ou NULL (charte, art. 8). */
static const char *suggerer(Analyse *a, const char *nom) {
    const char *meilleur = NULL;
    size_t meilleure = (size_t)-1;
    size_t ln = longueur_utf8(nom);
    for (size_t i = 0; i < a->portee->n; i++) {
        const char *candidat = a->portee->s[i].nom;
        if (bibliotheque_cachante(a->portee, &a->portee->s[i])) continue;   /* 2.62 */
        size_t d = distance_edition(nom, candidat);
        size_t lc = longueur_utf8(candidat);
        size_t lmax = ln > lc ? ln : lc;
        if (d > 0 && d <= 2 && d * 3 <= lmax && d < meilleure) {
            meilleure = d;
            meilleur = candidat;
        }
    }
    return meilleur;
}

static void *erreur_inconnu(Analyse *a, const Jeton *t, const char *nom) {
    char *mi = message_interne(a, nom);
    if (mi) return erreur(a, t, mi);
    const char *s = suggerer(a, nom);
    if (s) return erreur(a, t, grym_formater("« %s » inconnu, voulais-tu « %s » ?", nom, s));
    return erreur(a, t, grym_formater("« %s » inconnu.", nom));
}

/* Accord de l'article avec le genre du nom (§ 2.3). */
static int verifier_genre(Analyse *a, Symbole *s, Article art, const Jeton *t) {
    Genre g = genre_de(art);
    if (g == GENRE_LIBRE) return 1;
    if (s->genre == GENRE_LIBRE) {
        s->genre = g;
        s->ligne_genre = t->ligne;
        return 1;
    }
    if (s->genre != g) {
        erreur(a, t, grym_formater("« %s » est %s (déclaré ligne %d).", s->nom,
                                   s->genre == GENRE_MASCULIN ? "masculin" : "féminin",
                                   s->ligne_genre));
        return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------- */
/* Expressions (§ 3.1, § 6)                                         */
/* ---------------------------------------------------------------- */

static Noeud *expression(Analyse *a);
static int courriel_recu(Analyse *a, const Jeton *t, Noeud **n);

static Noeud *feuille(TypeNoeud type, const Jeton *t) {
    Noeud *n = noeud_creer(type, t->ligne, t->colonne, t->debut);
    n->fin = fin_jeton(t);
    if (t->valeur) n->texte = grym_dupliquer(t->valeur);
    return n;
}

static Noeud *operation(char op, const Jeton *top, Noeud *g, Noeud *d) {
    Noeud *n = noeud_creer(N_OPERATION, g->ligne, g->colonne, g->debut);
    n->op = op;
    n->op_ligne = top->ligne;
    n->op_colonne = top->colonne;
    noeud_ajouter(n, g);
    noeud_ajouter(n, d);
    n->fin = d->fin;
    return n;
}

static Noeud *unaire(Analyse *a);

static char *pluriel(int n, const char *mot) {
    return grym_formater("%d %s%s", n, mot, n > 1 ? "s" : "");
}

static int comme_classe(Analyse *a, const Symbole *s, Noeud *n);

static int verifier_arguments(Analyse *a, const Symbole *s, const Noeud *appel);
static Noeud *definition_contrat(Analyse *a, size_t kdoit);
static Noeud *minuterie(Analyse *a, int colonne);
static Noeud *scenario(Analyse *a, const Jeton *t, int colonne);
static Noeud *geste(Analyse *a, const Jeton *t);

/* Appel d'un calcul : « le carré de 7 », « la moyenne de 4 et de 6 », « le carré du prix » (§ 9.1).
 * Un argument se lie plus fort que les opérateurs : « le carré de 3 + 1 » vaut 10. */
static int groupe_logique(Analyse *a);
static Noeud *element_logique(Analyse *a);
static Noeud *appel_calcul(Analyse *a, Symbole *s, const Jeton *premier) {
    Noeud *n = noeud_creer(N_APPEL, premier->ligne, premier->colonne, premier->debut);
    n->texte = grym_dupliquer(s->nom);
    int nb = 0;
    for (;;) {
        attendre_mot(a, a->i, "de", 2);
        attendre_mot(a, a->i, "du", 2);
        Jeton *t = cour(a);
        if (est_mot(t, "de") || (t->type == J_ELISION && strcmp(t->valeur, "d") == 0)) {
            avancer(a);
            if (est_mot(cour(a), "le")) {
                noeud_liberer(n);
                return erreur(a, t, grym_dupliquer("« de le » s'écrit « du »."));
            }
        } else if (est_mot(t, "du")) {
            avancer(a);
            a->article_force = ART_LE;
            a->jeton_force = t;
        } else if (nb == 0) {
            noeud_liberer(n);
            return erreur(a, t, grym_formater(
                "« %s » est un calcul : donne-lui sa valeur, par exemple « le %s de 7 ».", s->nom, s->nom));
        } else {
            break;
        }
        /* « l'inverse de vrai », « de (faux) », « de (x > 2) » (3.19) : un argument logique, comme pour une action
         * (§ 9.2) ; avant, unaire() refusait « vrai » et « faux » */
        Noeud *arg;
        if (est_mot(cour(a), "vrai") || est_mot(cour(a), "faux")) {
            arg = feuille(N_BOOLEEN, cour(a));
            avancer(a);
        } else arg = cour(a)->type == J_PAR_OUV && groupe_logique(a) ? element_logique(a) : unaire(a);
        a->article_force = ART_AUCUN;
        if (!arg) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, arg);
        n->fin = arg->fin;
        nb++;
        attendre_mot(a, a->i, "et de", 5);
        Jeton *suite = voir(a, 1);
        if (est_mot(cour(a), "et") && (est_mot(suite, "de") || est_mot(suite, "du")
                                        || (suite->type == J_ELISION && strcmp(suite->valeur, "d") == 0))) {
            avancer(a);
            continue;
        }
        break;
    }
    if (nb != s->nb_parametres) {
        char *att = pluriel(s->nb_parametres, "paramètre");
        if (strncmp(s->nom, "xml de ", 7) == 0)   /* un XML à valeurs (2.63) */
            erreur(a, premier, grym_formater("Le XML de %s attend %s, %d donnée%s.", s->nom + 7,
                                             s->nb_parametres > 1 ? "plusieurs valeurs" : "une valeur", nb, nb > 1 ? "s" : ""));
        else
            erreur(a, premier, grym_formater("« %s » attend %s, %d donné%s.", s->nom, att, nb, nb > 1 ? "s" : ""));
        free(att);
        noeud_liberer(n);
        return NULL;
    }
    if (!verifier_arguments(a, s, n) || !comme_classe(a, s, n)) { noeud_liberer(n); return NULL; }   /* 3.00 */
    return n;
}

static int voyelle_initiale(const char *s);
static Noeud *base(Analyse *a);
static int bloc_initialisation(Analyse *a, Noeud *nv, const Jeton *tphrase);

/* « de », « d' » ou « du » à l'index k : introduit l'objet dont on lit un champ. */
static int complement_de(const Analyse *a, size_t k) {
    const Jeton *t = &a->j[k];
    return est_mot(t, "de") || est_mot(t, "du") || (t->type == J_ELISION && strcmp(t->valeur, "d") == 0);
}

/* Chemin à travers les liens, dans une condition « dont » (§ 16.4) : « la comptabilisation de l'écriture »,
 * « le nom de la catégorie du membre ». Les segments se séparent par « de », « du », « d' », et l'article qui suit ;
 * le dernier est un lien de l'entité examinée, chacun des autres un champ de l'entité que désigne le suivant.
 * Rend le nombre de segments (au moins 2) et remplit seg[] du premier (le champ lu) au dernier ; *fin reçoit
 * la position après le chemin. 0 si ce n'est pas un chemin. */
enum { SEGMENTS_MAX = 8 };

static const Classe *classe_liee(Portee *p, const Classe *c, const char *lien) {
    const char *t = type_du_champ(p, c, lien);
    const Classe *x = t ? classe_de(p, t) : NULL;
    return x && x->conserve ? x : NULL;
}

static int chemin_valide(Portee *p, const Classe *e, char **seg, size_t n) {
    const Classe *c = e;
    for (size_t k = n; k-- > 1;) {   /* du lien de l'entité examinée vers le champ lu */
        c = classe_liee(p, c, seg[k]);
        if (!c) return 0;
    }
    return classe_champ(p, c, seg[0], NULL, NULL);
}

/* Chaque nom peut couvrir plusieurs mots, et chaque « de » peut ouvrir un maillon : les découpages croissent comme une
 * puissance du nombre de maillons. Au-delà d'une borne, le chemin est tenu pour introuvable et l'analyse le dit
 * (10 novembre 2026 : 24 maillons prenaient 1,6 s, chaque maillon de plus multipliait le temps par 1,5 ; un vrai
 * chemin, de quelques liens, en essaie quelques dizaines). */
#define CHEMINS_ESSAYES_MAX 20000

static size_t chemin_de(Analyse *a, const Classe *e, size_t pos, char **seg, size_t n, size_t *fin) {
    if (n == SEGMENTS_MAX || pos >= a->n || ++a->chemins_essayes > CHEMINS_ESSAYES_MAX) return 0;
    size_t f = pos;
    if (a->j[pos].type == J_CROCHETS) f = pos + 1;
    else while (f < a->n && mot_de_nom(a, f)) f++;
    for (size_t k = f; k > pos; k--) {
        seg[n] = a->j[pos].type == J_CROCHETS ? grym_dupliquer(a->j[pos].valeur) : cle(a, pos, k);
        /* la suite : « de » (puis « la », « l' »), « du », « d' » ; sinon le chemin s'arrête ici */
        if (k < a->n && complement_de(a, k)) {
            size_t q = k + 1;
            if (est_mot(&a->j[k], "de") && q < a->n && (est_mot(&a->j[q], "la") || (a->j[q].type == J_ELISION && strcmp(a->j[q].valeur, "l") == 0)))
                q++;
            size_t r = chemin_de(a, e, q, seg, n + 1, fin);
            if (r) return r;
        }
        if (n >= 1 && chemin_valide(a->portee, e, seg, n + 1)) { *fin = k; return n + 1; }
        free(seg[n]);
        seg[n] = NULL;
        if (a->j[pos].type == J_CROCHETS) break;
    }
    return 0;
}

/* Un chemin qui ne mène nulle part : l'étape qui n'est pas un lien, ou le champ qui manque au bout. Seulement si
 * le dernier nom est un champ de l'entité examinée (le lecteur voulait bien un chemin). NULL sinon. */
static char *chemin_mal_forme(Analyse *a, const Classe *e, size_t d) {
    char *seg[SEGMENTS_MAX];
    size_t n = 0, k = d;
    while (n < SEGMENTS_MAX && k < a->n) {   /* découpe simple, aux « de », « du », « d' » */
        size_t f = k;
        while (f < a->n && mot_de_nom(a, f) && !complement_de(a, f)) f++;
        if (f == k) break;
        seg[n++] = cle(a, k, f);
        if (f >= a->n || !complement_de(a, f)) break;
        k = f + 1;
        if (est_mot(&a->j[f], "de") && k < a->n && (est_mot(&a->j[k], "la") || (a->j[k].type == J_ELISION && strcmp(a->j[k].valeur, "l") == 0)))
            k++;
    }
    char *m = NULL;
    if (n >= 2 && classe_champ(a->portee, e, seg[n - 1], NULL, NULL)) {
        const Classe *c = e;
        for (size_t i = n; i-- > 1 && !m;) {
            const char *t = type_du_champ(a->portee, c, seg[i]);
            if (!classe_champ(a->portee, c, seg[i], NULL, NULL))
                m = grym_formater("« %s » n'est pas un champ %s%s.", seg[i], voyelle_initiale(c->nom) ? "de l'" : c->genre == GENRE_FEMININ ? "de la " : "du ", c->nom);
            else if (!t || !classe_liee(a->portee, c, seg[i]))
                m = grym_formater("« %s » n'est pas un lien vers une entité : « %s » ne se lit pas à travers lui.", seg[i], seg[i - 1]);
            else
                c = classe_liee(a->portee, c, seg[i]);
        }
        if (!m && !classe_champ(a->portee, c, seg[0], NULL, NULL))
            m = grym_formater("« %s » n'est pas un champ %s%s.", seg[0], voyelle_initiale(c->nom) ? "de l'" : c->genre == GENRE_FEMININ ? "de la " : "du ", c->nom);
    }
    for (size_t i = 0; i < n; i++) free(seg[i]);
    return m;
}

/* « le solde du client » : champ, puis l'objet après « de » / « du » (grammaire, § 13.3). */
/* ---------------------------------------------------------------- */
/* Types déduits et avertissements de l'analyse (3.33)               */
/* ---------------------------------------------------------------- */

/* Les avertissements de la dernière analyse, celle du fichier analysé, pas de ses fichiers utilisés : ils ne
 * refusent rien ; grym, l'aide à la saisie et l'atelier les montrent. */
/* 3.64 : l'état d'une analyse est à chaque fil (GRYM_PAR_FIL, texte.h) : l'éditeur et une exécution de l'atelier analysent
 * en même temps ; partagé, il se corrompait (plantage de test_atelier dans analyser_deux_fois, 30 novembre 2026). */
static GRYM_PAR_FIL Avertissement *avertis;
static GRYM_PAR_FIL size_t nb_avertis, cap_avertis;
static GRYM_PAR_FIL int profondeur_utilise;   /* > 0 : on analyse un fichier utilisé (§ 21), qui avertit quand il est analysé seul */

size_t analyse_avertissements(const Avertissement **sortie) {
    *sortie = avertis;
    return nb_avertis;
}

static void avertissements_vider(void) {
    for (size_t k = 0; k < nb_avertis; k++) free(avertis[k].message);
    nb_avertis = 0;
}

static void avertir(Analyse *a, int ligne, int colonne, char *message) {
    if (profondeur_utilise > 0 || a->echec) { free(message); return; }
    for (size_t k = 0; k < nb_avertis; k++)   /* une ligne relue (un retour arrière de l'analyse) n'avertit qu'une fois */
        if (avertis[k].ligne == ligne && avertis[k].colonne == colonne) { free(message); return; }
    if (nb_avertis == cap_avertis) {
        cap_avertis = cap_avertis ? 2 * cap_avertis : 8;
        avertis = realloc(avertis, cap_avertis * sizeof *avertis);
        if (!avertis) { fputs("GrymoiR : mémoire épuisée\n", stderr); exit(EXIT_FAILURE); }
    }
    avertis[nb_avertis].ligne = ligne;
    avertis[nb_avertis].colonne = colonne;
    avertis[nb_avertis].message = message;
    nb_avertis++;
}

/* 3.35 : les indices d'une première lecture. Une variable globale prend le type de toutes les valeurs qu'elle reçoit, où
 * qu'elles soient écrites ; un paramètre, celui de tous les arguments de ses appels, avant ou après sa définition. La
 * première lecture relève, la seconde applique ; un désaccord ou une valeur de type inconnu, et l'indice se tait. */
typedef struct { char *cle, *type; int conflit; } Indice;
typedef struct { Indice *v; size_t n, cap; } Indices;
static GRYM_PAR_FIL Indices releves, appliques;   /* ce que la lecture en cours relève ; ce que la précédente a relevé */
static GRYM_PAR_FIL int relever, appliquer;

static void indices_vider(Indices *t) {
    for (size_t k = 0; k < t->n; k++) { free(t->v[k].cle); free(t->v[k].type); }
    t->n = 0;
}

/* 3.64 : un fil qui finit rend ce que ses analyses gardaient (l'état est à chaque fil). */
void analyse_oublier_fil(void) {
    avertissements_vider();
    free(avertis);
    avertis = NULL;
    cap_avertis = 0;
    indices_vider(&releves);
    indices_vider(&appliques);
    free(releves.v);
    free(appliques.v);
    memset(&releves, 0, sizeof releves);
    memset(&appliques, 0, sizeof appliques);
    relever = appliquer = 0;
    sigles_oublier();
}

static Indice *indice_de(Indices *t, const char *cle) {
    for (size_t k = 0; k < t->n; k++) if (strcmp(t->v[k].cle, cle) == 0) return &t->v[k];
    return NULL;
}

/* Le premier ancêtre commun de deux entités (elles-mêmes comprises), ou NULL. */
static const char *ancetre_commun(Portee *p, const char *t1, const char *t2) {
    for (const Classe *x = classe_de(p, t1); x; x = x->parent ? classe_de(p, x->parent) : NULL)
        for (const Classe *y = classe_de(p, t2); y; y = y->parent ? classe_de(p, y->parent) : NULL)
            if (x == y) return x->nom;
    return NULL;
}

static const char *type_deduit(Analyse *a, const Noeud *n);

static void noter_indice(Analyse *a, char *cle, const Noeud *v) {
    while (v && v->type == N_GROUPE && v->nb_enfants) v = v->enfants[0];   /* 3.38 : « (absent) » est absent */
    if (!relever || !v || v->type == N_ABSENT) { free(cle); return; }
    const char *t = type_deduit(a, v);
    Indice *x = indice_de(&releves, cle);
    if (!x) {
        if (releves.n == releves.cap) {
            releves.cap = releves.cap ? 2 * releves.cap : 32;
            releves.v = realloc(releves.v, releves.cap * sizeof *releves.v);
            if (!releves.v) { fputs("GrymoiR : mémoire épuisée\n", stderr); exit(EXIT_FAILURE); }
        }
        x = &releves.v[releves.n++];
        x->cle = cle;
        x->type = t ? grym_dupliquer(t) : NULL;
        x->conflit = t == NULL;
        return;
    }
    free(cle);
    if (x->conflit) return;
    if (!t) { x->conflit = 1; return; }   /* le type connu jusque-là reste dans x->type */
    if (strcmp(x->type, t) == 0) return;
    const int n1 = strcmp(x->type, "nombre") == 0 || strcmp(x->type, "nombre entier") == 0;
    const int n2 = strcmp(t, "nombre") == 0 || strcmp(t, "nombre entier") == 0;
    const char *c = n1 && n2 ? "nombre" : ancetre_commun(a->portee, x->type, t);
    if (!c) { x->conflit = 2; return; }   /* 3.38 : deux types connus qui se contredisent */
    char *nc = grym_dupliquer(c);
    free(x->type);
    x->type = nc;
}

static const char *indice(const char *cle) {
    const Indice *x = appliquer ? indice_de(&appliques, cle) : NULL;
    return x && !x->conflit ? x->type : NULL;
}

/* Après une lecture : un paramètre d'une formule à plusieurs versions n'a pas d'indice (l'appel choisit sa version à
 * l'exécution) ; rend le nombre d'indices qui restent. */
static size_t indices_utiles(Indices *t, const Portee *p) {
    size_t utiles = 0;
    for (size_t k = 0; k < t->n; k++) {
        Indice *x = &t->v[k];
        if (x->conflit) continue;
        if (x->cle[0] == 'P') {
            const char *nom = x->cle + 2, *f = strrchr(x->cle, '\x1f');
            const size_t l = (size_t)(f - nom);
            int versions = 0;
            for (size_t q = 0; q < p->n; q++)
                versions += (p->s[q].sorte == S_CALCUL || p->s[q].sorte == S_ACTION) && strlen(p->s[q].nom) == l
                            && strncmp(p->s[q].nom, nom, l) == 0;
            if (versions != 1) { x->conflit = 3; continue; }   /* 3 : plusieurs versions, le nom de chacune garde son type */
        }
        utiles++;
    }
    return utiles;
}

/* Les deux relevés disent-ils la même chose ? */
static int indices_egaux(Indices *t1, Indices *t2) {
    size_t n1 = 0;
    for (size_t k = 0; k < t1->n; k++) {
        if (t1->v[k].conflit) continue;
        n1++;
        const Indice *y = indice_de(t2, t1->v[k].cle);
        if (!y || y->conflit || strcmp(y->type, t1->v[k].type) != 0) return 0;
    }
    size_t n2 = 0;
    for (size_t k = 0; k < t2->n; k++) n2 += !t2->v[k].conflit;
    return n1 == n2;
}

/* 3.35 : le type d'un champ intégré d'une valeur, tel que l'exécution le rend (vm.c, I_LIRE_CHAMP) ; NULL si la valeur n'a
 * pas ce champ, ou si l'analyse ne le dit pas. */
static const char *type_integre(const char *t, const char *champ) {
    if (type_video(t)) {   /* 3.68, § 15.11 : les parties d'une vidéo, pas la longueur de son chemin */
        const char p = partie_video(champ);
        return p == 'n' || strcmp(champ, "longueur") == 0 ? "nombre entier" : p == 't' ? "texte" : NULL;   /* la longueur : celle du chemin */
    }
    if (type_textuel(t)) return strcmp(champ, "longueur") == 0 ? "nombre entier" : NULL;
    if (strcmp(t, "nombre") == 0 || strcmp(t, "nombre entier") == 0)
        return strcmp(champ, "valeur absolue") == 0 || strcmp(champ, "partie entière") == 0 ? "nombre" : NULL;
    if (strcmp(t, "date") == 0)
        return strcmp(champ, "année") == 0 ? "année" : strcmp(champ, "mois") == 0 || strcmp(champ, "jour") == 0 ? "nombre entier"
             : strcmp(champ, "jour de la semaine") == 0 ? "texte" : NULL;
    if (type_fichier(t))   /* 3.36 */
        return strcmp(champ, "taille") == 0 || strcmp(champ, "durée") == 0 ? "nombre entier"   /* durée : d'un son, en ms (3.115) */
             : strcmp(champ, "format") == 0 || strcmp(champ, "nom de fichier") == 0 || strcmp(champ, "morse") == 0
               || strcmp(champ, "transcription") == 0 ? "texte" : NULL;
    return NULL;
}

/* 3.36 : les champs intégrés qu'une valeur de ce type a vraiment (vm.c, I_LIRE_CHAMP), pour le dire. */
static const char *champs_integres_de(const char *t) {
    if (type_video(t)) return "« durée », « largeur », « hauteur », « cadence », « taille », « format » ou « nom de fichier »";
    if (type_textuel(t)) return "seulement « longueur »";
    if (strcmp(t, "nombre") == 0 || strcmp(t, "nombre entier") == 0) return "seulement « valeur absolue » et « partie entière »";
    if (strcmp(t, "date") == 0) return "« année », « mois », « jour » ou « jour de la semaine »";
    if (type_fichier(t)) return "« taille », « format », « nom de fichier », « durée », « morse » ou « transcription »";
    return NULL;   /* vrai ou faux, heure, année : aucun */
}

/* Le type d'une expression tel que l'analyse peut le déduire : type_statique, plus les variables (par leur création ou
 * leur nom d'entité), les champs d'un objet de classe connue, les zones d'un écran, les recherches. NULL : inconnu. */
static const char *type_deduit(Analyse *a, const Noeud *n) {
    const char *t = type_statique(n);
    if (t || !n) return t;
    switch (n->type) {
    case N_NOM: {
        const Symbole *s = n->texte ? visible(a, n->texte) : NULL;
        return s && s->sorte == S_VARIABLE ? s->type_deduit : NULL;
    }
    case N_ECRAN: return n->texte;   /* la classe de l'écran */
    case N_CHAMP: {
        if (!n->nb_enfants) return NULL;
        const char *ts = type_deduit(a, n->enfants[0]);
        if (ts && type_de_base(ts)) return type_integre(ts, n->texte);   /* 3.35 : « la longueur du nom » */
        const Classe *c = ts ? classe_de(a->portee, ts) : NULL;
        return c ? type_du_champ(a->portee, c, n->texte) : NULL;
    }
    case N_CHAMP_DONT: {   /* 3.35 : « dont la date est … » : le champ de l'entité cherchée */
        const Classe *c = a->dont ? classe_de(a->portee, a->dont) : NULL;
        return c && n->texte ? type_du_champ(a->portee, c, n->texte) : NULL;
    }
    case N_CHERCHER:
        return n->forme == 1 ? n->texte : n->forme == 2 ? "nombre entier" : n->forme == 9 ? "vrai ou faux" : NULL;
    case N_ARRONDI: return "nombre";
    case N_GROUPE: return n->nb_enfants ? type_deduit(a, n->enfants[0]) : NULL;
    case N_OPERATION: {   /* 3.34 : des nombres donnent un nombre ; une date et un nombre, une date */
        if (n->nb_enfants != 2) return NULL;
        const char *t1 = type_deduit(a, n->enfants[0]);
        if (t1 && strcmp(t1, "date") == 0 && n->enfants[1]->type == N_DUREE) return "date";   /* « d + 3 mois » */
        const char *t2 = type_deduit(a, n->enfants[1]);
        if (!t1 || !t2) return NULL;
        const int n1 = strcmp(t1, "nombre") == 0 || strcmp(t1, "nombre entier") == 0;
        const int n2 = strcmp(t2, "nombre") == 0 || strcmp(t2, "nombre entier") == 0;
        if (n1 && n2) return "nombre";
        if (strcmp(t1, "date") == 0 && n2 && (n->op == '+' || n->op == '-')) return "date";
        return NULL;
    }
    case N_APPEL: {   /* 3.34 : le type que rendent toutes les versions du calcul, s'il est le même */
        if (!n->texte) return NULL;
        const char *t = NULL;
        for (size_t k = 0; k < a->portee->n; k++) {
            const Symbole *x = &a->portee->s[k];
            if ((x->sorte != S_CALCUL && x->sorte != S_ACTION) || strcmp(x->nom, n->texte) != 0) continue;   /* 3.35 : l'action qui rend */
            if (!x->type_deduit || (t && strcmp(t, x->type_deduit) != 0)) return NULL;
            t = x->type_deduit;
        }
        return t;
    }
    default: return NULL;
    }
}

/* 3.34 : le type que rend un corps de calcul : sa valeur, ou chacun de ses « Rendre », s'ils s'accordent (des nombres
 * entiers et décimaux font des nombres). 3.35 : chaque « Rendre » se type à sa lecture, ses variables locales encore
 * visibles (la fin d'un bloc les efface) ; le corps en bloc n'a plus qu'à lire le cumul. */
static void noter_rendu(Analyse *a, const Noeud *v) {
    if (a->rendu_etat == 2) return;
    const char *t = type_deduit(a, v);
    if (!t) { a->rendu_etat = 2; return; }
    if (a->rendu_etat == 1 && strcmp(a->rendu_type, t) != 0) {
        const int nt = strcmp(a->rendu_type, "nombre") == 0 || strcmp(a->rendu_type, "nombre entier") == 0;
        const int nx = strcmp(t, "nombre") == 0 || strcmp(t, "nombre entier") == 0;
        if (!(nt && nx)) { a->rendu_etat = 2; return; }
        t = "nombre";
    }
    char *c = grym_dupliquer(t);
    free(a->rendu_type);
    a->rendu_type = c;
    a->rendu_etat = 1;
}

static const char *type_rendu(Analyse *a, const Noeud *corps, int forme) {
    if (!corps) return NULL;
    if (forme == 0) return type_deduit(a, corps);
    return a->rendu_etat == 1 ? a->rendu_type : NULL;
}

/* Une classe, ses ancêtres et ses aptitudes, ou une de ses héritières, a-t-elle ce champ ? Un objet désigné comme
 * client peut être un membre : le champ d'une héritière n'est pas une faute. */
static int champ_de_la_famille(Portee *p, const Classe *c, const char *champ) {
    if (classe_champ(p, c, champ, NULL, NULL)) return 1;
    for (size_t i = 0; i < p->nb_classes; i++) {
        const Classe *h = &p->classes[i];
        for (const Classe *x = h->parent ? classe_de(p, h->parent) : NULL; x; x = x->parent ? classe_de(p, x->parent) : NULL)
            if (x == c) { if (classe_champ(p, h, champ, NULL, NULL)) return 1; break; }
    }
    return 0;
}

/* 3.33 : « le champ de x » quand le type de x est connu : une valeur n'a pas de champ (la faute de la 3.31, qui
 * échouait à l'exécution), et un objet n'a que les champs de sa famille. */

static void verifier_acces_champ(Analyse *a, const Noeud *n) {
    if (a->echec || n->type != N_CHAMP || !n->nb_enfants) return;
    const Noeud *sujet = n->enfants[0];
    const char *ts = type_deduit(a, sujet);
    if (!ts) return;
    if (type_de_base(ts)) {
        if (champ_integre(n->texte, NULL)) {   /* l'année d'une date, la longueur d'un texte… */
            if (!type_integre(ts, n->texte)) {   /* 3.36 : … mais pas la longueur d'un nombre */
                char *qui = nommer_type(a->portee, ts);
                const char *liste = champs_integres_de(ts);
                /* 3.68 : la partie d'une vidéo lue sur un autre texte n'échoue pas, elle est absente (§ 15.11) */
                if (type_textuel(ts) && partie_video(n->texte))
                    avertir(a, n->ligne, n->colonne, grym_formater(
                        "« %s » est la partie d'une vidéo, et se lit ici sur %s : son texte sera pris pour le chemin d'une "
                        "vidéo, et la lecture rendra absent s'il n'en désigne pas une. Un champ (vidéo) était-il voulu ?",
                        n->texte, qui));
                else avertir(a, n->ligne, n->colonne, liste
                    ? grym_formater("« %s » se lit ici sur %s, qui n'a pas ce champ (%s) : à l'exécution, cette lecture "
                                    "échouera.", n->texte, qui, liste)
                    : grym_formater("« %s » se lit ici sur %s, qui n'a aucun champ : à l'exécution, cette lecture échouera.",
                                    n->texte, qui));
                free(qui);
            }
            return;
        }
        avertir(a, n->ligne, n->colonne, grym_formater("« %s » se lit ici comme le champ d'une valeur (%s), qui n'a pas de champ : "
                                                       "à l'exécution, cette lecture échouera. Un calcul « %s » manque-t-il, "
                                                       "ou un autre objet était-il voulu ?", n->texte, ts, n->texte));
        return;
    }
    const Classe *c = classe_de(a->portee, ts);
    if (!c || c->aptitude || strncmp(c->nom, "écran ", 7) == 0) return;   /* les zones d'un écran : déjà vérifiées */
    if (!champ_de_la_famille(a->portee, c, n->texte) && !champ_integre(n->texte, NULL))
        avertir(a, n->ligne, n->colonne, grym_formater("« %s » n'est pas un champ %s %s, ni d'une entité qui en hérite : à "
                                                       "l'exécution, cette lecture échouera.", n->texte,
                                                       c->genre == GENRE_FEMININ ? "de la" : "du", c->nom));
}

/* 3.37 : une valeur au type déduit, rangée dans un champ, que l'exécution refuserait toujours (« Le champ « montant »
 * attend un nombre, pas un texte. ») ; une constante, verifier_type la refuse déjà. Ce qui pourrait passer se tait : un
 * nombre dans un nombre entier, un texte dans un courriel, une entité parente dans une héritière, une année. */
static void verifier_ecriture(Analyse *a, const char *champ, const char *attendu, const Noeud *v) {
    if (a->echec || !attendu || !v || type_statique(v) || v->type == N_ABSENT) return;
    const char *vu = type_deduit(a, v);
    if (!vu || strcmp(attendu, vu) == 0) return;
    const int na = strcmp(attendu, "nombre") == 0 || strcmp(attendu, "nombre entier") == 0 || strcmp(attendu, "année") == 0;
    const int nv = strcmp(vu, "nombre") == 0 || strcmp(vu, "nombre entier") == 0 || strcmp(vu, "année") == 0;
    if (na && nv) return;
    if (type_textuel(attendu) && type_textuel(vu)) return;
    if (type_fichier(attendu) && type_fichier(vu)) return;
    const int ba = type_de_base(attendu), bv = type_de_base(vu);
    if (!ba && !bv) {
        const Classe *ca = classe_de(a->portee, attendu), *cv = classe_de(a->portee, vu);
        if (!ca || !cv || ca->aptitude || cv->aptitude || strncmp(cv->nom, "écran ", 7) == 0) return;
        if (ancetre_commun(a->portee, attendu, vu) && (strcmp(ancetre_commun(a->portee, attendu, vu), attendu) == 0
                                                      || strcmp(ancetre_commun(a->portee, attendu, vu), vu) == 0)) return;
    } else if (!ba) {   /* un lien qui reçoit une valeur */
        const Classe *ca = classe_de(a->portee, attendu);
        if (!ca || ca->aptitude) return;
    } else if (!bv) {   /* un champ de base qui reçoit un objet */
        const Classe *cv = classe_de(a->portee, vu);
        if (!cv || cv->aptitude || strncmp(cv->nom, "écran ", 7) == 0) return;
    }
    char *x = nommer_type(a->portee, attendu), *y = nommer_type(a->portee, vu);
    avertir(a, v->ligne, v->colonne, grym_formater("Ici, le champ « %s » reçoit %s, alors qu'il attend %s : à l'exécution, "
                                                   "cette écriture échouera.", champ, y, x));
    free(x);
    free(y);
}

static Noeud *acces_champ(Analyse *a, char *champ, Genre g, const Jeton *tart, Article art,
                          const Jeton *premier, size_t k) {
    if (strcmp(champ, "jour") == 0 && k + 3 < a->n && est_mot(&a->j[k], "de") && est_mot(&a->j[k + 1], "la")
        && est_mot(&a->j[k + 2], "semaine") && (est_mot(&a->j[k + 3], "de") || est_mot(&a->j[k + 3], "du"))) {
        /* « le jour de la semaine de l'échéance » : un nom d'un tenant, pas « le jour de (la semaine de …) » (§ 14.8) */
        free(champ);
        champ = grym_dupliquer("jour de la semaine");
        k += 3;
    }
    if (tart && !tart->synthetique && (art == ART_LE || art == ART_LA) && g != GENRE_LIBRE && genre_de(art) != g) {
        erreur(a, tart, grym_formater("« %s » est un champ %s.", champ, g == GENRE_MASCULIN ? "masculin" : "féminin"));
        free(champ);
        return NULL;
    }
    a->i = k;
    Jeton *t = cour(a);
    avancer(a);
    if (est_mot(t, "du")) {
        a->article_force = ART_LE;
        a->jeton_force = t;
    } else if (est_mot(cour(a), "le")) {
        erreur(a, t, grym_dupliquer("« de le » s'écrit « du »."));
        free(champ);
        return NULL;
    }
    Noeud *objet = cour(a)->type == J_MOINS ? unaire(a) : base(a);   /* « la valeur absolue de −3 » (§ 3.5) */
    a->article_force = ART_AUCUN;
    if (!objet) { free(champ); return NULL; }
    Noeud *n = noeud_creer(N_CHAMP, premier->ligne, premier->colonne, premier->debut);
    n->texte = champ;
    n->article = art == ART_IMPLICITE ? ART_AUCUN : art;
    if (t->synthetique) {   /* « de » écrit par la lecture de `c.nom` (forme compacte) : l'article est à deviner */
        n->article_a_deviner = 1;
        if (objet->type == N_NOM && objet->article == ART_AUCUN) objet->article_a_deviner = 1;
    }
    n->op_ligne = premier->ligne;
    n->op_colonne = premier->colonne;
    noeud_ajouter(n, objet);
    n->fin = objet->fin;
    verifier_acces_champ(a, n);   /* 3.33 */
    return n;
}

/* [ article ] nom, résolu par plus longue correspondance (§ 2.2).
 * L'article peut venir d'une contraction : « au » (à le), « du » (de le). */
static Noeud *nom_expression(Analyse *a) {
    const Jeton *tart = NULL;
    Article art = ART_AUCUN;
    if (a->article_force != ART_AUCUN) {
        art = a->article_force;
        tart = a->jeton_force;
        a->article_force = ART_AUCUN;
        if (article_de(cour(a)) != ART_AUCUN) {
            char *x = texte_jeton(tart), *y = texte_jeton(cour(a));
            char *m = grym_formater("« %s %s » : l'article est déjà contenu dans « %s ».", x, y, x);
            free(x);
            free(y);
            return erreur(a, cour(a), m);
        }
    } else if (article_de(cour(a)) != ART_AUCUN) {
        art = article_de(cour(a));
        attendre_en(a, a->i + 1, A_NOM);
        if (!debut_de_nom(a, a->i + 1)) {
            char *x = texte_jeton(cour(a));
            char *m = grym_formater("Nom attendu après « %s ».", x);
            free(x);
            return erreur(a, cour(a), m);
        }
        tart = cour(a);
        avancer(a);
    }

    Symbole *s = NULL;
    size_t d = a->i, fin;
    const Jeton *premier_jeton = tart ? tart : &a->j[d];
    if (a->dont) {
        /* Dans « dont », un champ de l'entité examinée désigne celui de chaque objet (§ 16.4). */
        const Classe *e = classe_de(a->portee, a->dont);
        /* « la comptabilisation de l'écriture » : un champ lu à travers un ou plusieurs liens */
        char *seg[SEGMENTS_MAX] = { 0 };
        a->chemins_essayes = 0;
        size_t fin_chemin = 0, ns = e ? chemin_de(a, e, d, seg, 0, &fin_chemin) : 0;
        if (ns >= 2) {
            Genre g = GENRE_LIBRE;
            const Classe *c = e;
            for (size_t k = ns; k-- > 1;) c = classe_liee(a->portee, c, seg[k]);
            classe_champ(a->portee, c, seg[0], &g, NULL);
            if (tart && !tart->synthetique && (art == ART_LE || art == ART_LA) && genre_de(art) != g) {
                erreur(a, tart, grym_formater("« %s » est un champ %s.", seg[0], g == GENRE_MASCULIN ? "masculin" : "féminin"));
                for (size_t k = 0; k < ns; k++) free(seg[k]);
                return NULL;
            }
            Chaine chemin = { 0 };
            for (size_t k = ns; k-- > 1;) {   /* du lien de l'entité examinée vers le champ, séparés par U+001C */
                chaine_ajouter(&chemin, seg[k]);
                if (k > 1) chaine_ajouter(&chemin, "\x1c");
                free(seg[k]);
            }
            Noeud *n = noeud_creer(N_CHAMP_DONT, premier_jeton->ligne, premier_jeton->colonne, premier_jeton->debut);
            n->texte = seg[0];
            n->texte2 = chaine_rendre(&chemin);
            n->article = art == ART_IMPLICITE ? ART_AUCUN : art;
            a->i = fin_chemin;
            n->fin = fin_jeton(&a->j[fin_chemin - 1]);
            return n;
        }
        size_t f = d;
        if (a->j[d].type == J_CROCHETS) f = d + 1;
        else while (f < a->n && mot_de_nom(a, f)) f++;
        for (size_t k = f; e && k > d; k--) {
            char *c = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
            Genre g;
            const int de_l_ecran = k + 2 < a->n && est_mot(&a->j[k], "de") && a->j[k + 1].type == J_ELISION
                                && est_mot(&a->j[k + 2], "écran");   /* « le pays de l'écran » : la zone (§ 22.1) */
            if (!de_l_ecran && classe_champ(a->portee, e, c, &g, NULL)) {
                if (k < a->n && complement_de(a, k) && tart) {   /* « le débit de l'écriture » : un chemin qui ne mène nulle part */
                    char *m = chemin_mal_forme(a, e, d);
                    if (m) { free(c); return erreur(a, premier_jeton, m); }
                }
                if (tart && !tart->synthetique && (art == ART_LE || art == ART_LA) && genre_de(art) != g) {
                    erreur(a, tart, grym_formater("« %s » est un champ %s.", c, g == GENRE_MASCULIN ? "masculin" : "féminin"));
                    free(c);
                    return NULL;
                }
                Noeud *n = noeud_creer(N_CHAMP_DONT, premier_jeton->ligne, premier_jeton->colonne, premier_jeton->debut);
                n->texte = c;
                n->article = art == ART_IMPLICITE ? ART_AUCUN : art;
                a->i = k;
                n->fin = fin_jeton(&a->j[k - 1]);
                return n;
            }
            free(c);
            if (a->j[d].type == J_CROCHETS) break;
        }
        if (e && tart) {
            char *m = chemin_mal_forme(a, e, d);
            if (m) return erreur(a, premier_jeton, m);
        }
    }
    if (a->j[d].type == J_CROCHETS && complement_de(a, d + 1)) {
        Genre g;
        if (champ_connu(a->portee, a->j[d].valeur, &g)
            || (!visible(a, a->j[d].valeur) && champ_integre(a->j[d].valeur, &g)))
            return acces_champ(a, grym_dupliquer(a->j[d].valeur), g, tart, art, premier_jeton, d + 1);
    }
    if (a->j[d].type == J_CROCHETS) {
        /* Nom entre crochets : correspondance exacte. */
        s = visible(a, a->j[d].valeur);
        if (!s) {
            char *x = texte_jeton(&a->j[d]);
            const char *sug = suggerer(a, a->j[d].valeur);
            char *mi = message_interne(a, a->j[d].valeur);
            if (mi) erreur(a, &a->j[d], mi);
            else if (sug) erreur(a, &a->j[d], grym_formater("« %s » inconnu, voulais-tu « %s » ?", x, sug));
            else     erreur(a, &a->j[d], grym_formater("« %s » inconnu.", x));
            free(x);
            return NULL;
        }
        fin = d + 1;
    } else {
        size_t f = d;
        while (f < a->n && mot_de_nom(a, f)) f++;
        fin = d;
        for (size_t k = f; k > d; k--) {
            char *c = cle(a, d, k);
            s = visible(a, c);
            free(c);
            if (s) { fin = k; break; }
        }
        /* Un champ suivi de « de » l'emporte sur un nom au moins aussi court (§ 13.3). */
        for (size_t k = f; k > d; k--) {
            if (!complement_de(a, k) || (s && fin > k)) continue;
            char *c = cle(a, d, k);
            Genre g;
            /* 3.31 : une zone d'écran ne masque pas un calcul du même nom, sauf devant « l'écran » : « la période de
             * l'année des comptes » appelle le calcul, même si un écran a une zone « période ». Avant, l'accès au champ
             * l'emportait et échouait à l'exécution (« la valeur n'est pas un objet »). */
            const int devant_ecran = k + 2 < a->n && a->j[k + 1].type == J_ELISION && est_mot(&a->j[k + 2], "écran");
            if (s && s->sorte == S_CALCUL && fin == k && !devant_ecran && !champ_hors_ecrans(a->portee, c)) { free(c); continue; }
            if (champ_connu(a->portee, c, &g) || (!s && champ_integre(c, &g)))
                return acces_champ(a, c, g, tart, art, premier_jeton, k);
            free(c);
        }
        int arret = 0;
        for (int q = 0; q < a->nb_arrets && fin < f; q++) if (est_mot(&a->j[fin], a->arrets[q])) arret = 1;
        if (fin < f && unite_de(&a->j[fin]) >= 0) arret = 1;   /* « d + n mois » (§ 14.2) */
        if (fin < f) {                                          /* « nom contient … », « ne commence pas par » (§ 4.5) */
            size_t v = est_mot(&a->j[fin], "ne") ? fin + 1 : fin;
            if (v < a->n && (est_mot(&a->j[v], "contient")
                             || ((est_mot(&a->j[v], "commence") || est_mot(&a->j[v], "finit"))
                                 && v + 1 < a->n && (est_mot(&a->j[v + 1], "par") || est_mot(&a->j[v + 1], "pas")
                                                     || a->j[v + 1].type == J_TEXTE))))
                arret = 1;
        }
        if (fin + 1 < a->n && (est_mot(&a->j[fin], "jointes") || est_mot(&a->j[fin], "joints"))
            && est_mot(&a->j[fin + 1], "par")) arret = 1;   /* « les couleurs jointes par » (§ 13.9) */
        if (fin + 1 < a->n && est_mot(&a->j[fin], "comme")
            && (est_mot(&a->j[fin + 1], "un") || est_mot(&a->j[fin + 1], "une"))) arret = 1;   /* § 13.8 */
        /* « vrai » clôt la suite des mots du nom : il se regarde au-delà de f (« t en vrai ou faux ») */
        if (fin < f && fin + 1 < a->n && est_mot(&a->j[fin], "en")) {   /* « nom en majuscules » (§ 4.5) */
            static const char *const C[] = { "majuscules", "minuscules", "nombre", "date", "année", "vrai", "heure", "toutes", "format", "iban", "fichier", "mp3",
                                             "table", "liste" };   /* 3.70 */
            for (size_t q = 0; q < sizeof C / sizeof *C; q++) if (est_mot(&a->j[fin + 1], C[q])) arret = 1;
        }
        if (!s || (fin < f && s->sorte != S_CALCUL && !arret)) {
            char *tout = cle(a, d, f);
            if (!s && (a->formule == 1 || a->scenario || a->echeance)) {
                /* Le nom existe peut-être hors du calcul : les calculs sont purs (§ 9.4) ; hors du scénario, que « grym
                 * scenarios » joue sans exécuter le programme (§ 9.7) */
                int dehors = 0;
                for (size_t k = f; k > d && !dehors; k--) {
                    char *c = cle(a, d, k);
                    for (size_t i = 0; i < a->barriere; i++)
                        if (a->portee->s[i].sorte == S_VARIABLE && strcmp(a->portee->s[i].nom, c) == 0) dehors = 1;
                    if (dehors && a->scenario)
                        erreur(a, &a->j[d], grym_formater(
                            "« %s » est une variable du programme : un scénario ne la voit pas, le programme ne s'exécute pas "
                            "pendant les scénarios. Crée-la dans le scénario.", c));
                    else if (dehors && a->echeance)   /* 3.50 : une échéance est une exécution à part (§ 23) */
                        erreur(a, &a->j[d], grym_formater(
                            "« %s » est une variable du programme : une échéance ne la voit pas. Crée-la dans le bloc, ou lis "
                            "la base.", c));
                    else if (dehors) {
                        erreur(a, &a->j[d], grym_formater(
                            "« %s » n'est pas visible dans un calcul : un calcul ne voit que ses paramètres. "
                            "Passe la valeur en paramètre.", c));
                    }
                    free(c);
                }
                if (dehors) { free(tout); return NULL; }
            }
            if (a->j[f].type == J_FIN) attendre_suites_nom(a, f, tout); /* nom en cours de frappe */
            size_t dm = est_mot(&a->j[d], "les") ? d + 1 : d;   /* « les genres de o » comme « le genres de o » */
            for (size_t k = f; k > dm && !s; k--) {   /* « le genres de o » : un ensemble, pas une valeur (§ 16.13) */
                if (!complement_de(a, k)) continue;
                char *c = cle(a, dm, k);
                const char *type = NULL, *pl = NULL;
                if (multiple_connu(a->portee, c, 0, &type, &pl)) {
                    const char *sg = NULL;
                    for (size_t i = 0; i < a->portee->nb_classes && !sg; i++)
                        for (size_t q = 0; q < a->portee->classes[i].nb_multiples; q++)
                            if (strcmp(a->portee->classes[i].multiples[q], pl) == 0) sg = a->portee->classes[i].singuliers[q];
                    erreur(a, &a->j[d], grym_formater(
                        "« %s » est un champ multiple, pas une valeur : il se lit avec « Pour chaque %s de … » ou "
                        "« le nombre %s%s de … », et change avec « Les %s de … gagnent … ».", pl, sg,
                        voyelle_initiale(pl) ? "d'" : "de ", pl, pl));
                    free(c);
                    free(tout);
                    return NULL;
                }
                free(c);
            }
            erreur_inconnu(a, &a->j[d], tout);
            free(tout);
            return NULL;
        }
    }
    if (tart && !verifier_genre(a, s, art, tart)) return NULL;

    const Jeton *premier = tart ? tart : &a->j[d];
    if (s->sorte == S_CALCUL) {
        a->i = fin;
        Noeud *appel = appel_calcul(a, s, premier);
        if (appel) {
            appel->article = art;
            appel->genre_appel = s->genre == GENRE_MASCULIN ? 1 : s->genre == GENRE_FEMININ ? 2 : 3;   /* 3 : élidé, « l'étiquette » */
        }
        return appel;
    }
    if (s->sorte == S_ACTION)
        return erreur(a, &a->j[d], grym_formater(
            "« %s » est une action : elle s'emploie en début de phrase (« %c%s … »).",
            s->nom, s->nom[0] >= 'a' && s->nom[0] <= 'z' ? s->nom[0] - 32 : s->nom[0], s->nom + 1));
    Noeud *n = noeud_creer(N_NOM, premier->ligne, premier->colonne, premier->debut);
    n->texte = grym_dupliquer(s->nom);
    n->article = art;
    n->crochets = a->j[d].type == J_CROCHETS && !a->j[d].synthetique;
    if (a->j[d].type == J_CROCHETS && a->j[d].synthetique == 2 && art == ART_AUCUN) n->article_a_deviner = -1;   /* « _nu » (2.35) */
    n->local = s->local;
    n->fin = fin_jeton(&a->j[fin - 1]);
    a->i = fin;
    if (!n->crochets) attendre_suites_nom(a, a->i, s->nom);
    return n;
}

static Noeud *unaire(Analyse *a);

/* Les mots en « h » aspiré les plus courants, les mêmes que l'imprimeur : « le haut », « un nouveau hangar ». */
static int h_aspire(const char *s) {
    static const char *const H[] = { "haut", "hauteur", "hasard", "hâte", "hausse", "héros", "honte", "hors", "hall",
                                     "hameau", "hanche", "handicap", "hangar", "hareng", "haricot", "harpe", "hache",
                                     "haie", "haine", "hamac", "hamster", "harcèlement", "hiérarchie", "hibou", "hockey",
                                     "homard", "hongrois", "hollandais", "hublot", "huit", "hurlement", "hutte", "houx" };
    for (size_t k = 0; k < sizeof H / sizeof *H; k++) {
        const size_t l = strlen(H[k]);
        if (strncmp(s, H[k], l) == 0 && (s[l] == 0 || s[l] == ' ' || s[l] == 's')) return 1;
    }
    return 0;
}

/* Commence par une voyelle ou un « h » muet : « un nouvel employé », « un nouvel horaire », « l'addition » (1er novembre
 * 2026 : le « h » muet, comme l'imprimeur, qui écrivait « un nouvel horaire » que l'analyse refusait). */
static int voyelle_initiale(const char *s) {
    static const char *const V[] = { "a", "e", "i", "o", "u", "y", "à", "â", "ä", "é", "è", "ê", "ë",
                                     "î", "ï", "ô", "ö", "ù", "û", "ü", "œ" };
    for (size_t k = 0; k < sizeof V / sizeof *V; k++)
        if (strncmp(s, V[k], strlen(V[k])) == 0) return 1;
    return s[0] == 'h' && !h_aspire(s);
}

/* ---------------------------------------------------------------- */
/* Retrouver les objets conservés (§ 16.4)                          */
/* ---------------------------------------------------------------- */

static Noeud *valeur(Analyse *a);
static Noeud *base(Analyse *a);
static int de_ou_d(const Jeton *t);
static int lien_de_calendrier(const Jeton *t);
static int meme_nom_compact(const char *compact, const char *nom);
static void arrets(Analyse *a, const char *m1, const char *m2);
static Symbole *ensemble_en(Analyse *a, size_t k, size_t *fin);
static Noeud *expression_avant(Analyse *a, const char *m1, const char *m2);
static Noeud *nom_ensemble(Analyse *a);
static Noeud *mots_de(Analyse *a);
/* « (n) voix de » à partir de la parenthèse ouvrante k (3.40) : la parenthèse fermante est suivie de « voix ». */
static int voix_apres_parenthese(const Analyse *a, size_t k) {
    int prof = 0;
    for (; a->j[k].type != J_FIN; k++) {
        if (a->j[k].type == J_PAR_OUV) prof++;
        else if (a->j[k].type == J_PAR_FERM && --prof == 0) return est_mot(&a->j[k + 1], "voix") && !visible((Analyse *)a, "voix");
    }
    return 0;
}
static Symbole *table_en(Analyse *a, size_t k, size_t *fin);
static int liste_de_table_en(Analyse *a, size_t k);
static Noeud *phrase_dans(Analyse *a, const Jeton *t);
static Noeud *phrase_courriel(Analyse *a, const Jeton *t);
static Noeud *trier_apres(Analyse *a, Noeud *g);
static const TypeNomme *type_nomme(const Portee *p, const char *nom);
static int verifier_permise(Analyse *a, const char *permises, const Noeud *v);
static char *annotation(Analyse *a, size_t o, size_t f, const char *nom);
static char *types_des_parametres(const Noeud *params);

static int clause_dont_seule(Analyse *a, const Classe *e, Noeud **cond);

static int contient_champ_dont(const Noeud *n) {
    if (n->type == N_CHAMP_DONT) return 1;
    for (size_t k = 0; k < n->nb_enfants; k++) if (contient_champ_dont(n->enfants[k])) return 1;
    return 0;
}

static int est_supprime_mot(const Jeton *t) {
    return est_mot(t, "supprimé") || est_mot(t, "supprimée") || est_mot(t, "supprimés") || est_mot(t, "supprimées");
}

/* « conservé », ou « supprimé » pour la corbeille (§ 16.12) */
static int est_conserve_mot(const Jeton *t) {
    return est_mot(t, "conservé") || est_mot(t, "conservée") || est_mot(t, "conservés") || est_mot(t, "conservées")
        || est_supprime_mot(t);
}

static char *pluriel_de(const Classe *c) {
    return c->pluriel ? grym_dupliquer(c->pluriel) : grym_formater("%ss", c->nom);
}

/* À l'index k : « client conservé » (pluriel 0) ou « clients conservés » (pluriel 1).
 * Renvoie l'entité et *apres, l'index qui suit « conservé » ; NULL si la tournure n'y est pas.
 * Une faute d'accord est signalée (a->echec). */
static Classe *entite_conservee(Analyse *a, size_t k, int pluriel, size_t *apres) {
    if (k >= a->n) return NULL;
    size_t f = k;
    if (a->j[k].type == J_CROCHETS) f = k + 1;
    else while (f < a->n && mot_de_nom(a, f) && !est_conserve_mot(&a->j[f])) f++;
    if (f == k || f >= a->n || !est_conserve_mot(&a->j[f])) return NULL;
    char *nom = a->j[k].type == J_CROCHETS ? grym_dupliquer(a->j[k].valeur) : cle(a, k, f);
    Classe *e = NULL;
    for (size_t i = 0; i < a->portee->nb_classes && !e; i++) {
        Classe *c = &a->portee->classes[i];
        if (c->aptitude || !c->conserve) continue;
        char *pl = pluriel_de(c);
        if (strcmp(pluriel ? pl : c->nom, nom) == 0 || (a->j[k].synthetique && strcmp(c->nom, nom) == 0)) e = c;
        free(pl);
    }
    free(nom);
    if (!e) return NULL;
    const Jeton *tc = &a->j[f];
    a->corbeille = est_supprime_mot(tc);
    if (!tc->synthetique) {
        const char *radical = a->corbeille ? "supprimé" : "conservé";
        char juste[24];
        snprintf(juste, sizeof juste, "%s%s%s", radical, e->genre == GENRE_FEMININ ? "e" : "", pluriel ? "s" : "");
        if (!est_mot(tc, juste)) {
            erreur(a, tc, grym_formater("Accord : « %s ».", juste));
            return NULL;
        }
    }
    *apres = f + 1;
    return e;
}

/* Une condition « dont » compare un champ de l'objet examiné à une valeur (§ 16.4). */
/* Le type d'un champ de condition « dont », au bout de son chemin (« le nom de la catégorie du membre »), ou NULL. */
static const char *type_champ_dont(Analyse *a, const Classe *e, const Noeud *champ) {
    const Classe *ec = e;
    if (champ->texte2) {
        char *copie = grym_dupliquer(champ->texte2);
        for (char *s1 = copie, *s2; ec && s1; s1 = s2) {
            s2 = strchr(s1, '\x1c');
            if (s2) *s2++ = '\0';
            ec = classe_liee(a->portee, ec, s1);
        }
        free(copie);
    }
    return ec ? type_du_champ(a->portee, ec, champ->texte) : NULL;
}

/* « dont le payé < le montant » (3.26) : deux champs de l'objet examiné, de même type (un nombre entier se compare à un
 * nombre), par égalité ; et par ordre, des nombres, des dates, des heures, des années ou des textes. Rend 0 sur erreur. */
static int verifier_deux_champs(Analyse *a, const Classe *e, const Noeud *n) {
    const Noeud *g = n->enfants[0], *d = n->enfants[1];
    const char *t1 = type_champ_dont(a, e, g), *t2 = type_champ_dont(a, e, d);
    const int ordre = n->op == '<' || n->op == '>' || n->op == 'l' || n->op == 'g';
    if (n->op != '=' && n->op != '!' && !ordre) {
        erreur_a(a, n->op_ligne, n->op_colonne, grym_dupliquer("Deux champs se comparent par =, ≠, <, >, ≤ ou ≥."));
        return 0;
    }
    if (strcmp(g->texte, d->texte) == 0 && ((!g->texte2 && !d->texte2) || (g->texte2 && d->texte2 && strcmp(g->texte2, d->texte2) == 0))) {
        erreur_a(a, n->op_ligne, n->op_colonne, grym_formater("« %s » se compare à lui-même : écris un autre champ, ou une valeur.", g->texte));
        return 0;
    }
    if (!t1 || !t2) return 1;   /* un champ inconnu : déjà dit par la lecture */
    const int n1 = strcmp(t1, "nombre") == 0 || strcmp(t1, "nombre entier") == 0;
    const int n2 = strcmp(t2, "nombre") == 0 || strcmp(t2, "nombre entier") == 0;
    const int memes = strcmp(t1, t2) == 0 || (n1 && n2) || (type_textuel(t1) && type_textuel(t2));
    const char *refus = NULL;
    if (type_fichier(t1) || type_fichier(t2)) refus = "un fichier ne se compare pas";
    else if (!memes) refus = NULL;
    else if (ordre && (strcmp(t1, "vrai ou faux") == 0 || !type_de_base(t1))) refus = "ce champ ne se compare que par égalité";
    if (!refus && !memes) {
        erreur_a(a, n->op_ligne, n->op_colonne, grym_formater("« %s » (%s) et « %s » (%s) ne se comparent pas : deux champs de même type.",
                                                            g->texte, t1, d->texte, t2));
        return 0;
    }
    if (refus) {
        erreur_a(a, n->op_ligne, n->op_colonne, grym_formater("« %s » : %s.", g->texte, refus));
        return 0;
    }
    return 1;
}

static int verifier_dont(Analyse *a, const Classe *e, Noeud *n) {
    if (n->type == N_GROUPE) return verifier_dont(a, e, n->enfants[0]);
    if (n->type == N_LOGIQUE) return verifier_dont(a, e, n->enfants[0]) && verifier_dont(a, e, n->enfants[1]);
    if (n->type == N_COMPARAISON) {
        if (n->nb_enfants == 2 && n->enfants[1]->type == N_CHAMP_DONT && n->enfants[0]->type != N_CHAMP_DONT
            && n->forme == 1) {
            /* « 0 < solde » : le champ passe à gauche, l'opérateur se retourne */
            Noeud *x = n->enfants[0];
            n->enfants[0] = n->enfants[1];
            n->enfants[1] = x;
            n->op = n->op == '<' ? '>' : n->op == '>' ? '<' : n->op == 'l' ? 'g' : n->op == 'g' ? 'l' : n->op;
        }
        const Noeud *champ = n->enfants[0];
        /* deux champs face à face (3.26) ; « dont le nom est nom », une variable qui porte le nom d'un champ, reste refusé */
        if (n->op != 'p' && n->nb_enfants == 2 && champ->type == N_CHAMP_DONT && n->enfants[1]->type == N_CHAMP_DONT
            && !visible(a, n->enfants[1]->texte))
            return verifier_deux_champs(a, e, n);
        if (n->op == 'p') {   /* « dont baroque est parmi les genres » : déjà vérifié à la lecture (§ 16.13) */
            const char *t = NULL;
            classe_multiple(a->portee, e, champ->texte, &t, NULL);
            return verifier_type(a, champ->texte, t, n->enfants[1]);
        }
        if (champ->type == N_CHAMP_DONT && (n->nb_enfants == 1 || !contient_champ_dont(n->enfants[1]))) {
            const Classe *ec = e;   /* un chemin (« de l'écriture ») : l'entité au bout des liens */
            if (champ->texte2) {
                char *copie = grym_dupliquer(champ->texte2);
                for (char *s1 = copie, *s2; ec && s1; s1 = s2) {
                    s2 = strchr(s1, '\x1c');
                    if (s2) *s2++ = '\0';
                    ec = classe_liee(a->portee, ec, s1);
                }
                free(copie);
            }
            const char *t = ec ? type_du_champ(a->portee, ec, champ->texte) : NULL;
            char op = n->op;
            const char *refus = NULL;
            if (op == 'A' || op == 'R')
                refus = NULL;   /* « est absent », « est présent » : tout champ */
            else if (!t || type_fichier(t))
                refus = "un fichier ne se compare pas";
            else if ((op == 'c' || op == 'd' || op == 'f') && !type_textuel(t))
                refus = "contient, commence par et finit par s'appliquent à un texte";
            else if ((op == 'P' || op == 'N' || op == '0') && strcmp(t, "nombre") != 0 && strcmp(t, "nombre entier") != 0)
                refus = "positif, négatif et nul s'appliquent à un nombre";
            else if ((op == 'V' || op == 'F') && strcmp(t, "vrai ou faux") != 0)
                refus = "vrai et faux s'appliquent à un champ vrai ou faux";
            else if ((op == '<' || op == '>' || op == 'l' || op == 'g')
                     && (strcmp(t, "vrai ou faux") == 0 || !type_de_base(t)))
                refus = "ce champ ne se compare que par égalité";
            if (refus) {
                erreur_a(a, n->op_ligne, n->op_colonne, grym_formater("« %s » : %s.", champ->texte, refus));
                return 0;
            }
            if (n->nb_enfants == 1) return 1;
            const char *vu = type_statique(n->enfants[1]);
            if (vu && strcmp(t, "nombre entier") == 0 && strcmp(vu, "nombre") == 0) return 1;   /* « rang ≥ 2,5 » */
            return verifier_type(a, champ->texte, t, n->enfants[1]);
        }
    }
    if (n->type == N_COMPARAISON && n->nb_enfants == 2 && n->enfants[1]->type == N_CHAMP_DONT
        && visible(a, n->enfants[1]->texte)) {
        /* « dont le nom est nom » : la variable porte le nom d'un champ, qui l'emporte */
        const char *x = n->enfants[1]->texte;
        erreur_a(a, n->enfants[1]->ligne, n->enfants[1]->colonne, grym_formater(
            "« %s » est aussi un champ %s%s : dans une condition « dont », il désigne le champ de l'objet "
            "examiné, pas la variable « %s ». Renomme la variable.", x,
            voyelle_initiale(e->nom) ? "de l'" : e->genre == GENRE_FEMININ ? "de la " : "du ", e->nom, x));
        return 0;
    }
    erreur_a(a, n->ligne, n->colonne, grym_formater(
        "Une condition « dont » compare un champ %s%s à une valeur, « dont le solde est négatif », ou à un autre champ, "
        "« dont le payé < le montant » ; pas à un calcul qui lit un champ.",
        voyelle_initiale(e->nom) ? "de l'" : e->genre == GENRE_FEMININ ? "de la " : "du ", e->nom));
    return 0;
}

/* Un adjectif défini (3.28) de l'entité e (ou de ses ancêtres ; NULL : de n'importe quelle entité) à la position k :
 * ses mots, ou un nom entre crochets venu de la forme compacte. Rend l'adjectif, *apres l'index qui le suit, *pluriel 1
 * si la forme lue est le pluriel ; NULL s'il n'y en a pas. Le plus long l'emporte. */
static const AdjectifConnu *adjectif_en(Analyse *a, size_t k, const Classe *e, size_t *apres, int *pluriel) {
    const AdjectifConnu *trouve = NULL;
    size_t meilleur = 0;
    for (size_t i = 0; i < a->portee->nb_adjectifs; i++) {
        const AdjectifConnu *ad = &a->portee->adjectifs[i];
        if (e) {
            int lignee = 0;
            for (const Classe *c = e; c && !lignee; c = c->parent ? classe_de(a->portee, c->parent) : NULL)
                lignee = strcmp(c->nom, ad->entite) == 0;
            if (!lignee) continue;
        }
        for (int pl = 0; pl < 2; pl++) {
            const char *forme = pl ? ad->pluriel : ad->forme;
            size_t q = k, lu = 0;
            if (k < a->n && a->j[k].type == J_CROCHETS) {
                if (strcmp(a->j[k].valeur, forme) == 0) { q = k + 1; lu = strlen(forme); }
            } else {
                const char *f = forme;
                while (*f && q < a->n && a->j[q].type == J_MOT) {
                    const size_t n = strlen(a->j[q].valeur);
                    if (strncmp(f, a->j[q].valeur, n) != 0 || (f[n] != '\0' && f[n] != ' ')) break;
                    f += n;
                    if (*f == ' ') f++;
                    q++;
                }
                if (!*f && q > k) lu = strlen(forme);
            }
            if (lu > meilleur || (lu && lu == meilleur && !pl)) {
                meilleur = lu;
                trouve = ad;
                *apres = q;
                *pluriel = pl && strcmp(ad->pluriel, ad->forme) != 0;
            }
        }
    }
    return trouve;
}

/* « dont … » facultatif ; *cond reçoit la condition, ou NULL. Renvoie 0 en cas d'erreur. Un adjectif défini peut le
 * précéder (3.28) : « les factures conservées impayées dont … » ; il se combine alors à la condition. */
static int clause_dont(Analyse *a, const Classe *e, Noeud **cond) {
    *cond = NULL;
    size_t apres_adj;
    int pluriel_adj = 0;
    const AdjectifConnu *ad = adjectif_en(a, a->i, e, &apres_adj, &pluriel_adj);
    Noeud *adj = NULL;
    if (ad) {
        /* l'accord suit « conservé » quand il précède : « conservées impayées » */
        const Jeton *avant = a->i > 0 ? &a->j[a->i - 1] : NULL;
        if (avant && avant->type == J_MOT && est_conserve_mot(avant) && !a->j[a->i].synthetique && !avant->synthetique
            && strcmp(ad->pluriel, ad->forme) != 0) {
            const size_t l = strlen(avant->valeur);
            const int pluriel_attendu = l && avant->valeur[l - 1] == 's';
            if (pluriel_attendu != pluriel_adj) {
                erreur(a, cour(a), grym_formater("Accord : « %s %s ».", avant->valeur, pluriel_attendu ? ad->pluriel : ad->forme));
                return 0;
            }
        }
        adj = noeud_creer(N_ADJECTIF, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
        adj->texte = grym_dupliquer(ad->forme);
        adj->texte2 = grym_dupliquer(ad->entite);
        adj->entier = pluriel_adj;
        adj->fin = fin_jeton(&a->j[apres_adj - 1]);
        a->i = apres_adj;
    }
    if (!est_mot(cour(a), "dont")) { *cond = adj; return 1; }
    Noeud *suite = NULL;
    {
        Noeud *x;
        const int ok = clause_dont_seule(a, e, &x);
        if (!ok) { noeud_liberer(adj); return 0; }
        suite = x;
    }
    if (!adj) { *cond = suite; return 1; }
    Noeud *et = noeud_creer(N_LOGIQUE, adj->ligne, adj->colonne, adj->debut);
    et->op = 'e';
    et->forme = 9;   /* « impayées dont … » : l'adjectif, puis la condition ; réimprimé ainsi */
    noeud_ajouter(et, adj);
    noeud_ajouter(et, suite);
    et->fin = suite->fin;
    *cond = et;
    return 1;
}

static int clause_dont_seule(Analyse *a, const Classe *e, Noeud **cond) {
    *cond = NULL;
    if (!est_mot(cour(a), "dont")) return 1;
    avancer(a);
    const char *avant = a->dont;
    a->dont = e->nom;
    Noeud *c = valeur(a);
    a->dont = avant;
    if (!c) return 0;
    if (!verifier_dont(a, e, c)) { noeud_liberer(c); return 0; }
    *cond = c;
    return 1;
}

/* L'entité a-t-elle au moins un lien (champ dont le type est une entité), hérité ou apporté compris ? */
static int apparentees(Portee *p, const Classe *x, const Classe *y) {
    for (const Classe *c = x; c; c = c->parent ? classe_de(p, c->parent) : NULL) if (c == y) return 1;
    for (const Classe *c = y; c; c = c->parent ? classe_de(p, c->parent) : NULL) if (c == x) return 1;
    return 0;
}

static int a_un_lien(Portee *p, const Classe *c) {
    /* un champ multiple relie aussi, dans les deux sens (§ 16.13) */
    for (size_t i = 0; i < p->nb_classes; i++)
        for (size_t k = 0; k < p->classes[i].nb_multiples; k++) {
            const Classe *t = classe_de(p, p->classes[i].types_multiples[k]);
            if ((t && apparentees(p, t, c)) || apparentees(p, &p->classes[i], c)) return 1;
        }
    for (; c; c = c->parent ? classe_de(p, c->parent) : NULL) {
        for (size_t k = 0; k < c->nb; k++) if (c->types && c->types[k] && !type_de_base(c->types[k])) return 1;
        for (size_t q = 0; q < c->nb_aptitudes; q++) {
            const Classe *ap = aptitude_de(p, c->aptitudes[q], NULL);
            for (size_t k = 0; ap && k < ap->nb; k++) if (ap->types && ap->types[k] && !type_de_base(ap->types[k])) return 1;
        }
    }
    return 0;
}

/* À l'index k : « œuvre de », « œuvres du » : une entité (au pluriel si demandé) suivie de « de ».
 * Renvoie l'entité, et *de, l'index de « de » ; NULL si la tournure n'y est pas. */
static Classe *entite_de(Analyse *a, size_t k, int pluriel, size_t *de) {
    if (k >= a->n) return NULL;
    size_t f = k;
    if (a->j[k].type == J_CROCHETS) f = k + 1;
    else while (f < a->n && mot_de_nom(a, f)) f++;
    for (size_t q = f; q > k; q--) {
        if (!complement_de(a, q)) continue;
        char *nom = a->j[k].type == J_CROCHETS ? grym_dupliquer(a->j[k].valeur) : cle(a, k, q);
        Classe *e = NULL;
        for (size_t i = 0; i < a->portee->nb_classes && !e; i++) {
            Classe *c = &a->portee->classes[i];
            if (c->aptitude || !c->conserve) continue;
            char *pl = pluriel_de(c);
            if (strcmp(pluriel ? pl : c->nom, nom) == 0 || (a->j[k].synthetique && strcmp(c->nom, nom) == 0)) e = c;
            free(pl);
        }
        free(nom);
        if (e) { *de = q; return e; }
        if (a->j[k].type == J_CROCHETS) break;
    }
    return NULL;
}

/* L'objet après « de » : « de bach », « du compositeur », « de l'arrangeur de p » (§ 16.10) ;
 * e NULL : aucune vérification de lien (champ multiple nommé, § 16.13). */
static Noeud *objet_de(Analyse *a, const Classe *e, size_t de) {
    if (e && !a_un_lien(a->portee, e)) {
        char *pl = pluriel_de(e);
        erreur(a, &a->j[de], grym_formater("%s « %s » n'a aucun lien vers un autre objet : « les %s de … » ne désigne rien.",
                                           e->genre == GENRE_FEMININ ? "Une" : "Un", e->nom, pl));
        free(pl);
        return NULL;
    }
    Jeton *t = &a->j[de];
    a->i = de + 1;
    if (est_mot(t, "du")) { a->article_force = ART_LE; a->jeton_force = t; }
    Noeud *o = base(a);
    a->article_force = ART_AUCUN;
    return o;
}

/* À l'index k : « interprète de » (pluriel 0) ou « interprètes de » (pluriel 1), un champ multiple suivi de « de »
 * (§ 16.13). Renvoie l'entité de ses éléments ; *de reçoit l'index de « de », *champ son nom au pluriel,
 * *singulier le nom au singulier. NULL si la tournure n'y est pas, ou en cas d'erreur (a->echec). */
static Classe *multiple_de(Analyse *a, size_t k, int pluriel, size_t *de, const char **champ, const char **singulier) {
    if (k >= a->n) return NULL;
    size_t f = k;
    if (a->j[k].type == J_CROCHETS) f = k + 1;
    else while (f < a->n && mot_de_nom(a, f)) f++;
    for (size_t q = f; q > k; q--) {
        if (!complement_de(a, q)) continue;
        char *nom = a->j[k].type == J_CROCHETS ? grym_dupliquer(a->j[k].valeur) : cle(a, k, q);
        const char *type = NULL, *pl = NULL;
        int trouve = multiple_connu(a->portee, nom, !pluriel, &type, &pl)
                  || (a->j[k].synthetique && pluriel && multiple_connu(a->portee, nom, 1, &type, &pl));
        if (trouve) {
            if (!type) {
                erreur(a, &a->j[k], grym_formater("« %s » ne contient pas le même type d'objets dans toutes les classes : "
                                                  "renomme l'un des champs.", pl));
                free(nom);
                return NULL;
            }
            *de = q;
            *champ = pl;
            *singulier = NULL;
            for (size_t i = 0; i < a->portee->nb_classes && !*singulier; i++)
                for (size_t m = 0; m < a->portee->classes[i].nb_multiples; m++)
                    if (strcmp(a->portee->classes[i].multiples[m], pl) == 0) *singulier = a->portee->classes[i].singuliers[m];
            free(nom);
            return classe_de(a->portee, type);
        }
        free(nom);
        if (a->j[k].type == J_CROCHETS) break;
    }
    return NULL;
}

/* « le client conservé dont … », « le nombre de clients conservés dont … », « le nombre d'œuvres de bach » :
 * objet non NULL pour une relation inverse (§ 16.10), rangé en dernier enfant, op = 'I'. */
static Noeud *chercher(Analyse *a, const Jeton *t, const Classe *e, int mode, size_t apres, Noeud *objet) {
    int corbeille = !objet && a->corbeille;
    /* un calcul peut lire la base, jamais y écrire (§ 9.4, décidé le 28 septembre 2026) */
    if (!objet) a->i = apres;
    a->article_force = ART_AUCUN;
    /* « le client conservé au plus grand solde », « à la plus petite cotisation » (§ 16.4) : le premier selon ce champ */
    char *extreme = NULL;
    int decroissant = 0;
    if (mode == 1 && !objet) {
        size_t k = a->i;
        int au = est_mot(&a->j[k], "au"), ala = est_mot(&a->j[k], "à") && k + 1 < a->n && est_mot(&a->j[k + 1], "la");
        size_t p = au ? k + 1 : ala ? k + 2 : 0;
        if (p && p + 2 < a->n && est_mot(&a->j[p], "plus")) {
            const Jeton *adj = &a->j[p + 1];
            int grand = est_mot(adj, "grand") || est_mot(adj, "grande"), petit = est_mot(adj, "petit") || est_mot(adj, "petite");
            if (grand || petit) {
                size_t d = p + 2, f = d;
                if (a->j[d].type == J_CROCHETS) f = d + 1;
                else while (f < a->n && mot_de_nom(a, f) && !est_mot(&a->j[f], "dont")) f++;
                for (size_t q = f; q > d && !extreme; q--) {
                    char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, q);
                    if (type_du_champ(a->portee, e, nom)) { extreme = nom; f = q; }
                    else free(nom);
                }
                if (!extreme)
                    return erreur(a, &a->j[d < a->n ? d : p], grym_formater(
                        "Après « %s plus %s », un champ %s%s : « au plus grand solde ».", au ? "au" : "à la",
                        adj->valeur, voyelle_initiale(e->nom) ? "de l'" : e->genre == GENRE_FEMININ ? "de la " : "du ", e->nom));
                const char *type = type_du_champ(a->portee, e, extreme);
                if (strcmp(type, "nombre") != 0 && strcmp(type, "nombre entier") != 0 && strcmp(type, "date") != 0
                    && strcmp(type, "année") != 0 && strcmp(type, "heure") != 0) {
                    Noeud *x = erreur(a, adj, grym_formater("« %s » est un champ %s : « au plus grand » s'applique à un "
                                                            "nombre, une date ou une année.", extreme, type));
                    free(extreme);
                    return x;
                }
                Genre g = GENRE_LIBRE;
                champ_connu(a->portee, extreme, &g);
                if (!adj->synthetique && (g == GENRE_FEMININ) != (ala != 0)) {
                    Noeud *x = erreur(a, &a->j[k], grym_formater("Accord : « %s plus %s %s ».", g == GENRE_FEMININ ? "à la" : "au",
                        grand ? (g == GENRE_FEMININ ? "grande" : "grand") : (g == GENRE_FEMININ ? "petite" : "petit"), extreme));
                    free(extreme);
                    return x;
                }
                decroissant = grand;
                a->i = f;
            }
        }
    }
    Noeud *cond;
    if (!clause_dont(a, e, &cond)) { noeud_liberer(objet); free(extreme); return NULL; }
    Noeud *n = noeud_creer(N_CHERCHER, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(e->nom);
    n->forme = mode;
    if (extreme) { n->forme = 7; n->texte2 = extreme; n->entier = decroissant; }
    n->negation = corbeille;   /* dans la corbeille (§ 16.12) */
    if (cond) noeud_ajouter(n, cond);
    if (objet) { n->op = 'I'; noeud_ajouter(n, objet); }
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* Le pluriel d'un nom de champ : un s au premier mot (« débit » → « débits », « nombre de parties » → « nombres de
 * parties ») ; un mot qui finit par s, x ou z ne change pas. */
static char *pluriel_de_champ(const char *champ) {
    const char *esp = strchr(champ, ' ');
    size_t l = esp ? (size_t)(esp - champ) : strlen(champ);
    const char dernier = l ? champ[l - 1] : 0;
    if (dernier == 's' || dernier == 'x' || dernier == 'z') return grym_dupliquer(champ);
    return grym_formater("%.*ss%s", (int)l, champ, esp ? esp : "");
}

/* « la somme des montants des cotisations conservées dont … », « la somme des débits des lignes du compte »
 * (§ 16.4, § 16.10) : un champ nombre, additionné en décimal exact ; une somme sur rien vaut 0. */
/* Agrégats d'une recherche (§ 16.4) : forme 3 somme, 4 moyenne, 5 plus grand, 6 plus petit. d : l'index du champ,
 * au pluriel pour la somme et la moyenne (« la moyenne des soldes »), au singulier pour les deux autres (« le plus
 * grand solde ») ; en forme compacte, toujours au singulier. */
static const char *const NOMS_AGREGATS[] = { "la somme des", "la moyenne des", "le plus grand", "le plus petit" };

static Noeud *agregat(Analyse *a, const Jeton *t, int forme, size_t d) {
    int pluriel = forme <= 4;
    char *champ = NULL;
    size_t f = 0;
    if (d < a->n && a->j[d].type == J_CROCHETS && a->j[d].synthetique && d + 1 < a->n && est_mot(&a->j[d + 1], "des")) {
        champ = grym_dupliquer(a->j[d].valeur);
        f = d + 1;
    } else {
        size_t k = d;
        while (k < a->n && mot_de_nom(a, k)) k++;
        for (size_t q = k; q > d && !champ; q--) {
            if (q >= a->n || !est_mot(&a->j[q], "des")) continue;
            char *nom = cle(a, d, q);
            for (size_t i = 0; i < a->portee->nb_classes && !champ; i++) {
                const Classe *c = &a->portee->classes[i];
                for (size_t j = 0; j < c->nb && !champ; j++) {
                    char *pl = pluriel ? pluriel_de_champ(c->champs[j]) : grym_dupliquer(c->champs[j]);
                    if (strcmp(pl, nom) == 0) { champ = grym_dupliquer(c->champs[j]); f = q; }
                    free(pl);
                }
            }
            free(nom);
        }
    }
    if (!champ) return NULL;   /* pas un agrégat : « la somme » est peut-être un nom du programme */
    if (forme >= 5 && !t->synthetique) {   /* « la plus grande cotisation » : l'accord suit le champ */
        Genre g = GENRE_LIBRE;
        champ_connu(a->portee, champ, &g);
        int fem = est_mot(t, "la");
        if ((g == GENRE_FEMININ) != fem) {
            Noeud *x = erreur(a, t, grym_formater("Accord : « %s %s %s ».", g == GENRE_FEMININ ? "la plus" : "le plus",
                                                 forme == 5 ? (g == GENRE_FEMININ ? "grande" : "grand")
                                                            : (g == GENRE_FEMININ ? "petite" : "petit"), champ));
            free(champ);
            return x;
        }
    }
    size_t apres, de;
    Classe *e = entite_conservee(a, f + 1, 1, &apres);
    Noeud *n = NULL;
    if (e) {
        n = chercher(a, t, e, 2, apres, NULL);
    } else if ((e = entite_de(a, f + 1, 1, &de)) != NULL) {
        Noeud *objet = objet_de(a, e, de);
        if (objet) n = chercher(a, t, e, 2, 0, objet);
    } else {
        free(champ);
        return erreur(a, &a->j[f + 1 < a->n ? f + 1 : f], forme == 3 ? grym_dupliquer(
            "Après « la somme des … des », les objets à additionner : « des cotisations conservées », « des lignes du compte ».")
            : grym_formater("Après « %s … des », les objets parcourus : « des cotisations conservées », « des lignes du compte ».",
                            NOMS_AGREGATS[forme - 3]));
    }
    if (!n) { free(champ); return NULL; }
    const char *type = type_du_champ(a->portee, e, champ);
    if (!type) {
        Noeud *x = erreur(a, t, grym_formater("Un%s %s n'a pas de champ « %s ».", e->genre == GENRE_FEMININ ? "e" : "", e->nom, champ));
        free(champ);
        noeud_liberer(n);
        return x;
    }
    if (strcmp(type, "nombre") != 0 && strcmp(type, "nombre entier") != 0) {
        Noeud *x = erreur(a, t, forme == 3 ? grym_formater("« %s » est un champ %s : seul un nombre s'additionne.", champ, type)
                                           : grym_formater("« %s » est un champ %s : « %s » s'applique à un nombre.",
                                                           champ, type, NOMS_AGREGATS[forme - 3]));
        free(champ);
        noeud_liberer(n);
        return x;
    }
    n->forme = forme;
    n->texte2 = champ;
    return n;
}

static int est_nouveau(const Jeton *t) {
    return est_mot(t, "nouveau") || est_mot(t, "nouvel") || est_mot(t, "nouvelle");
}

/* « un nouveau client », « une nouvelle facture », « un nouvel employé » (§ 13.2). */
static Noeud *nouveau(Analyse *a) {
    Jeton *tun = cour(a);
    Genre ga = est_mot(tun, "une") ? GENRE_FEMININ : GENRE_MASCULIN;
    avancer(a);
    Jeton *tn = cour(a);
    avancer(a);
    size_t d = a->i, f = d;
    Classe *c = NULL;
    if (a->j[d].type == J_CROCHETS) {
        c = classe_de(a->portee, a->j[d].valeur);
        f = d + 1;
    } else {
        size_t k = d;
        while (k < a->n && mot_de_nom(a, k)) k++;
        for (f = k; f > d && !c; f--) {
            char *cl = cle(a, d, f);
            c = classe_de(a->portee, cl);
            free(cl);
            if (c) break;
        }
    }
    if (!c) {
        if (d == a->n - 1 || !debut_de_nom(a, d))
            return erreur(a, &a->j[d], grym_dupliquer("Nom de classe attendu : « un nouveau client »."));
        size_t k = d + 1;
        while (k < a->n && mot_de_nom(a, k)) k++;
        char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
        erreur(a, &a->j[d], grym_formater("Classe « %s » inconnue.", nom));
        free(nom);
        return NULL;
    }
    if (!tun->synthetique) {
        const char *juste = c->genre == GENRE_FEMININ ? "une nouvelle"
                          : voyelle_initiale(c->nom) ? "un nouvel" : "un nouveau";
        char *ecrit = grym_formater("%s %s", tun->valeur, tn->valeur);
        int ok = strcmp(ecrit, juste) == 0 || (c->genre == GENRE_MASCULIN && ga == GENRE_MASCULIN
                                               && est_mot(tn, "nouveau") && voyelle_initiale(c->nom));
        free(ecrit);
        if (!ok)
            return erreur(a, tun, grym_formater("« %s » est %s : écris « %s %s ».", c->nom,
                                               c->genre == GENRE_FEMININ ? "féminin" : "masculin", juste, c->nom));
    }
    Noeud *n = noeud_creer(N_NOUVEAU, tun->ligne, tun->colonne, tun->debut);
    n->texte = grym_dupliquer(c->nom);
    a->i = a->j[d].type == J_CROCHETS ? d + 1 : f;
    Jeton *ts = cour(a);
    if (est_mot(ts, "saisi") || est_mot(ts, "saisie")) {
        /* « un nouveau client saisi » : un formulaire le remplit (§ 19) */
        const char *juste = c->genre == GENRE_FEMININ ? "saisie" : "saisi";
        if (!ts->synthetique && !est_mot(ts, juste)) {
            noeud_liberer(n);
            return erreur(a, ts, grym_formater("Accord : « %s ».", juste));
        }
        if (!c->conserve) {
            noeud_liberer(n);
            return erreur(a, ts, grym_formater("« %s » n'est pas une entité : seul un objet conservable se saisit, "
                                               "car ses champs ont un type.", c->nom));
        }
        if (a->formule == 1) {
            noeud_liberer(n);
            return erreur(a, ts, grym_dupliquer("Un calcul ne pose pas de question : demande dans une action."));
        }
        if (a->echeance) { noeud_liberer(n); return erreur(a, ts, grym_dupliquer("Une échéance ne pose pas de question : personne n'est devant l'écran.")); }   /* 3.50 */
        if (a->interactif) {
            noeud_liberer(n);
            return erreur(a, ts, grym_dupliquer("La question se pose dans un programme lancé, "
                                                "pas dans la boucle interactive."));
        }
        n->op = 'S';
        avancer(a);
    }
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

static EcranConnu *document_nomme(Analyse *a, size_t d, size_t *f, char **nom);

/* « , en allemand », « , dans la langue de x » lus (3.158) : voir portee_lire. */
typedef struct {
    int forme;      /* 0 « en allemand », 1 « dans la langue de x » */
    Langue langue;  /* forme 0 */
    Noeud *x;       /* forme 1 : le texte qui nomme la langue, ou l'objet qui a un champ « langue » */
    size_t fin;     /* la fin de la portée écrite */
} PorteeLue;
static int portee_lire(Analyse *a, PorteeLue *pl);
static Noeud *portee_envelopper(Noeud *n, PorteeLue *pl);
static Noeud *bloc_langue(Analyse *a, int colonne);

static int premier_de_ligne(const Analyse *a, size_t k);

/* Un bloc d'un envoi (2.42, 2.43), une ligne par élément, alignées, séparées par des virgules : des paires « « clé » :
 * valeur » (paires 1), ou des valeurs seules (un tableau, paires 0). Rend 0 sur une erreur, 1 au bout du bloc (le point
 * reste à la phrase), 2 si une virgule annonce « et de : » ou « et du tableau : » à la ligne suivante. */
static int bloc_envoi(Analyse *a, Noeud *n, const Jeton *tdeb, int paires) {
    Jeton *dp = cour(a);
    if (dp->type != J_DEUX_POINTS) {
        erreur(a, dp, grym_dupliquer("« : » attendu, puis les valeurs, une par ligne."));
        return 0;
    }
    avancer(a);
    Jeton *premier = cour(a);
    if (premier->type == J_FIN || premier->ligne == dp->ligne || premier->retrait <= tdeb->retrait) {
        erreur(a, premier->type == J_FIN || premier->ligne == dp->ligne ? dp : premier, grym_dupliquer(paires
            ? "Après « : », les valeurs envoyées, une par ligne, indentées : « « clé » : valeur, »."
            : "Après « du tableau : », les valeurs, une par ligne, indentées."));
        return 0;
    }
    const int col = premier->retrait;
    const size_t avant = n->nb_enfants;
    for (;;) {
        Jeton *k = cour(a);
        /* « l'en-tête « Authorization » : … » (2.60) : une paire de l'adresse qui part dans les en-têtes de la requête ;
         * sa clé porte la marque \x01 */
        int entete = 0;
        if (paires == 3 && k->type == J_ELISION && strcmp(k->valeur, "l") == 0 && est_mot(voir(a, 1), "en")
            && voir(a, 2)->type == J_MOINS && est_mot(voir(a, 3), "tête") && voir(a, 4)->type == J_TEXTE
            && premier_de_ligne(a, a->i) && k->retrait == col) {
            entete = 1;
            for (int s = 0; s < 4; s++) avancer(a);
            k = cour(a);
        }
        if (!entete && (!premier_de_ligne(a, a->i) || k->retrait != col || (paires && k->type != J_TEXTE))) {
            erreur(a, k, grym_dupliquer(paires ? "Une valeur envoyée s'écrit « « clé » : valeur », une par ligne, alignées."
                                               : "Une valeur du tableau par ligne, alignées."));
            return 0;
        }
        if (paires) {
            for (size_t r = avant; r < n->nb_enfants; r += 2)
                if (strcmp(n->enfants[r]->texte, k->valeur) == 0) {
                    erreur(a, k, grym_formater("La clé « %s » est déjà envoyée.", k->valeur));
                    return 0;
                }
            Noeud *cle_n = noeud_creer(N_TEXTE, k->ligne, k->colonne, k->debut);
            cle_n->texte = entete ? grym_formater("\x01%s", k->valeur) : grym_dupliquer(k->valeur);
            avancer(a);
            if (cour(a)->type != J_DEUX_POINTS) {
                noeud_liberer(cle_n);
                erreur(a, cour(a), grym_formater("« : » attendu après la clé « %s ».", k->valeur));
                return 0;
            }
            avancer(a);
            noeud_ajouter(n, cle_n);
        }
        Noeud *v = expression(a);
        if (!v) return 0;
        noeud_ajouter(n, v);
        n->fin = v->fin;
        if (cour(a)->type != J_VIRGULE) return 1;
        avancer(a);
        if (premier_de_ligne(a, a->i) && est_mot(cour(a), "et")) return 2;
    }
}

/* « la réponse du port CAT du poste à « FA; », à 38400 bauds » (2.82) : une question à un port série, sa réponse en
 * texte ; reconnue au mot « bauds » sur la même ligne, après « , à ». Le port finit au premier « à », la question à la
 * virgule qui précède le dernier « à », la vitesse avant « bauds » : chaque borne est masquée le temps de sa lecture. */
static Noeud *port_serie(Analyse *a) {
    Jeton *t = cour(a);
    if (!est_mot(t, "la") || !est_mot(voir(a, 1), "réponse") || !(de_ou_d(voir(a, 2)) || est_mot(voir(a, 2), "du")))
        return NULL;
    size_t bauds = 0, virgule = 0, a1 = 0;
    for (size_t p = a->i + 3; p < a->n && a->j[p].ligne == t->ligne; p++) {
        if (!a1 && est_mot(&a->j[p], "à")) a1 = p;
        if (a->j[p].type == J_VIRGULE && p + 1 < a->n && est_mot(&a->j[p + 1], "à")) virgule = p;
        if (est_mot(&a->j[p], "bauds")) { bauds = p; break; }
    }
    if (!bauds || !virgule || !a1 || a1 >= virgule) return NULL;
    if (a->formule == 1)
        return erreur(a, t, grym_dupliquer("Un calcul ne parle pas à un port série : interroge-le dans une action."));
    Noeud *n = noeud_creer(N_PORT_SERIE, t->ligne, t->colonne, t->debut);
    const Jeton *contraction = est_mot(voir(a, 2), "du") ? voir(a, 2) : NULL;
    avancer(a);
    avancer(a);
    avancer(a);
    const size_t bornes[3] = {a1, virgule, bauds};
    for (int k = 0; k < 3; k++) {
        TypeJeton garde = a->j[bornes[k]].type;
        a->j[bornes[k]].type = J_POINT;
        if (k == 0 && contraction) { a->article_force = ART_LE; a->jeton_force = contraction; }
        Noeud *x = expression(a);
        a->article_force = ART_AUCUN;
        a->j[bornes[k]].type = garde;
        if (!x) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        n->fin = x->fin;
        if (a->i != bornes[k]) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« la réponse de « COM3 » à « FA; », à 38400 bauds » attendu."));
        }
        avancer(a);
        if (k == 1) avancer(a);   /* la virgule, puis « à » */
    }
    n->fin = fin_jeton(&a->j[bauds]);
    return n;
}

/* Vrai si les mots qui commencent à l'index k forment un nom déclaré : une variable, une formule ou un champ, le plus long
 * d'abord (§ 2.2). Les tournures sans mot réservé (§ 4.6, § 13.10) s'effacent devant lui : « la position d'essai ». */
static int nom_declare_en(Analyse *a, size_t k) {
    if (k >= a->n) return 0;
    if (a->j[k].type == J_CROCHETS) return 1;
    size_t f = k;
    while (f < a->n && mot_de_nom(a, f)) f++;
    for (size_t q = f; q > k; q--) {
        char *c = cle(a, k, q);
        Genre g;
        const int connu = visible(a, c) != NULL || champ_connu(a->portee, c, &g);
        free(c);
        if (connu) return 1;
    }
    return 0;
}

/* L'argument d'un calcul du § 3.7, après « de », « d' » ou « du » : celui d'un calcul déclaré (§ 9.1), lu par unaire().
 * Un nombre négatif s'y écrit directement (3.44) ; une puissance et une conversion en font partie (3.46), comme dans
 * « le double de 2 ^ 3 ». */
static Noeud *unaire(Analyse *a);
static Noeud *argument_math(Analyse *a) {
    const Jeton *p = cour(a);
    avancer(a);
    if (est_mot(p, "du")) { a->article_force = ART_LE; a->jeton_force = p; }
    Noeud *x = unaire(a);
    a->article_force = ART_AUCUN;
    return x;
}

/* § 3.7 : « la racine carrée de x », « le plus grand de a et de b », « le plus petit de a, de b et de c », « la somme des
 * notes », « la moyenne des notes », « le plus grand élément des notes », « le plus petit élément des notes ». NULL sans
 * erreur si rien de tel ne commence ici, ou si un calcul déclaré du même nom l'emporte. */
static Noeud *math(Analyse *a) {
    const Jeton *t = cour(a);
    const int m_le = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
    const int m_la = est_mot(t, "la") ? 1 : a->article_force == ART_LA ? 0 : -1;
    int forme = -1, saut = 0;
    size_t fe;
    if (m_la >= 0 && est_mot(voir(a, m_la), "racine") && est_mot(voir(a, m_la + 1), "carrée")
        && (de_ou_d(voir(a, m_la + 2)) || est_mot(voir(a, m_la + 2), "du")) && !visible(a, "racine carrée"))
        { forme = 0; saut = m_la + 2; }
    else if (m_le >= 0 && est_mot(voir(a, m_le), "plus") && (est_mot(voir(a, m_le + 1), "grand") || est_mot(voir(a, m_le + 1), "petit"))) {
        const int grand = est_mot(voir(a, m_le + 1), "grand");
        if ((de_ou_d(voir(a, m_le + 2)) || est_mot(voir(a, m_le + 2), "du")) && !visible(a, grand ? "plus grand" : "plus petit"))
            { forme = grand ? 1 : 2; saut = m_le + 2; }
        else if (est_mot(voir(a, m_le + 2), "élément") && est_mot(voir(a, m_le + 3), "des") && ensemble_en(a, a->i + (size_t)m_le + 4, &fe))
            { forme = grand ? 5 : 6; saut = m_le + 3; }
    } else if (m_la >= 0 && (est_mot(voir(a, m_la), "somme") || est_mot(voir(a, m_la), "moyenne")) && est_mot(voir(a, m_la + 1), "des")
               && ensemble_en(a, a->i + (size_t)m_la + 2, &fe)) {
        /* « la somme des montants des factures conservées » reste un agrégat de la base (§ 16.4) : après le nom, « des » */
        const Jeton *apres = fe < a->n ? &a->j[fe] : t;
        if (!(est_mot(apres, "des") || est_mot(apres, "du") || de_ou_d(apres)))
            { forme = est_mot(voir(a, m_la), "somme") ? 3 : 4; saut = m_la + 1; }
    }
    if (forme < 0) return NULL;
    Noeud *n = noeud_creer(N_MATH, t->ligne, t->colonne, t->debut);
    n->forme = forme;
    a->article_force = ART_AUCUN;
    for (int q = 0; q < saut; q++) avancer(a);
    if (forme >= 3) {   /* « des notes » : « des » tient lieu de « les » */
        Noeud *l = nom_ensemble(a);
        if (!l) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, l);
        n->fin = l->fin;
        return n;
    }
    for (;;) {   /* « de x », puis pour le plus grand et le plus petit « , de y » et « et de z » */
        Noeud *x = argument_math(a);
        if (!x) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        n->fin = x->fin;
        if (forme == 0) return n;
        const Jeton *suite = voir(a, 1);
        if ((cour(a)->type == J_VIRGULE || est_mot(cour(a), "et")) && (de_ou_d(suite) || est_mot(suite, "du"))) {
            const int fin = est_mot(cour(a), "et");
            avancer(a);
            if (fin) {
                Noeud *y = argument_math(a);
                if (!y) { noeud_liberer(n); return NULL; }
                noeud_ajouter(n, y);
                n->fin = y->fin;
                return n;
            }
            continue;
        }
        noeud_liberer(n);
        return erreur(a, cour(a), grym_formater("« et de » attendu : « le plus %s de a et de b ».", forme == 1 ? "grand" : "petit"));
    }
}

/* « g triés [par ordre croissant | décroissant] », « g triés par nom [décroissant] » (§ 13.12) : g trié ; NULL sur une
 * erreur (g libéré). Le jeton courant est « triés » ou « triées ». */
static Noeud *trier_apres(Analyse *a, Noeud *g) {
    /* « les notes triées [par ordre croissant | décroissant] », « les inscrits triés par nom [décroissant] » (§ 13.12) */
    Noeud *n = noeud_creer(N_TRI, g->ligne, g->colonne, g->debut);
    n->op_ligne = cour(a)->ligne;
    n->op_colonne = cour(a)->colonne;
    if (est_mot(cour(a), "triées")) n->forme |= 2;
    n->fin = fin_jeton(cour(a));
    avancer(a);
    if (est_mot(cour(a), "par") && est_mot(voir(a, 1), "le") && est_mot(voir(a, 2), "calcul")
        && (voir(a, 3)->type == J_CROCHETS || mot_de_nom(a, a->i + 3))) {
        /* « triés par le calcul poids [décroissant] » (2.97) : un calcul déclaré, d'un paramètre, appelé sur chaque élément */
        size_t d = a->i + 3, f = d;
        if (a->j[d].type == J_CROCHETS) f = d + 1;
        else while (f < a->n && mot_de_nom(a, f) && !est_mot(&a->j[f], "croissant") && !est_mot(&a->j[f], "décroissant")) f++;
        char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, f);
        Symbole *s = visible(a, nom);
        if (!s || s->sorte != S_CALCUL) {
            Noeud *x = erreur(a, &a->j[d], grym_formater("« %s » n'est pas un calcul déclaré.", nom));
            free(nom);
            noeud_liberer(n);
            noeud_liberer(g);
            return x;
        }
        if (s->nb_parametres != 1) {
            Noeud *x = erreur(a, &a->j[d], grym_formater("« %s » attend %d paramètres : pour trier, un calcul n'en a qu'un, l'élément.",
                                                         nom, s->nb_parametres));
            free(nom);
            noeud_liberer(n);
            noeud_liberer(g);
            return x;
        }
        n->forme |= 16;
        n->texte = nom;
        n->entier = a->nb_locaux;
        a->nb_locaux += 4;   /* la liste, les clés, le rang, l'élément */
        Noeud *ap = noeud_creer(N_APPEL, a->j[d].ligne, a->j[d].colonne, a->j[d].debut);
        ap->texte = grym_dupliquer(s->nom);
        Noeud *el = noeud_creer(N_LOCAL, a->j[d].ligne, a->j[d].colonne, a->j[d].debut);
        el->local = n->entier + 3;
        noeud_ajouter(ap, el);
        n->fin = fin_jeton(&a->j[f - 1]);
        a->i = f;
        if (est_mot(cour(a), "croissant") || est_mot(cour(a), "décroissant")) {
            n->forme |= est_mot(cour(a), "décroissant") ? 1 : 8;
            n->fin = fin_jeton(cour(a));
            avancer(a);
        }
        noeud_ajouter(n, g);
        noeud_ajouter(n, ap);
        return n;
    }
    if (est_mot(cour(a), "par") && est_mot(voir(a, 1), "ordre")
        && (est_mot(voir(a, 2), "croissant") || est_mot(voir(a, 2), "décroissant"))) {
        n->forme |= 4 | (est_mot(voir(a, 2), "décroissant") ? 1 : 8);
        n->fin = fin_jeton(voir(a, 2));
        a->i += 3;
    } else if (est_mot(cour(a), "par") && (voir(a, 1)->type == J_CROCHETS || mot_de_nom(a, a->i + 1))) {
        size_t d = a->i + 1, f = d;
        if (a->j[d].type == J_CROCHETS) f = d + 1;
        else while (f < a->n && mot_de_nom(a, f) && !est_mot(&a->j[f], "croissant") && !est_mot(&a->j[f], "décroissant")) f++;
        if (f == d) {
            noeud_liberer(n);
            noeud_liberer(g);
            return erreur(a, voir(a, 1), grym_dupliquer("Un champ attendu après « par » : « triés par nom »."));
        }
        n->texte = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, f);
        n->fin = fin_jeton(&a->j[f - 1]);
        a->i = f;
        if (est_mot(cour(a), "croissant") || est_mot(cour(a), "décroissant")) {
            n->forme |= est_mot(cour(a), "décroissant") ? 1 : 8;
            n->fin = fin_jeton(cour(a));
            avancer(a);
        }
    }
    noeud_ajouter(n, g);
    return n;
}

/* Le texte après « de », « d' » ou « du » (§ 4.6), comme « les mots de » ; NULL si la préposition manque. */
static Noeud *texte_apres_de(Analyse *a, const char *tournure) {
    if (!(de_ou_d(cour(a)) || est_mot(cour(a), "du")))
        return erreur(a, cour(a), grym_formater("« de » attendu : « %s ».", tournure));
    return mots_de(a);
}

/* Découper un texte (§ 4.6) : « le 3e caractère de t », « le premier caractère de t », « le caractère de rang k de t »,
 * « les 5 premiers caractères de t », « les caractères 3 à 7 de t », « la position de x dans t », « les morceaux de t séparés
 * par « ; » ». NULL sans erreur si le jeton courant n'en commence aucune ; « t après x », « t avant x » : conversion(). */
static Noeud *extraire(Analyse *a) {
    const Jeton *t = cour(a);
    const int m_le = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
    const int m_la = est_mot(t, "la") ? 1 : a->article_force == ART_LA ? 0 : -1;
    const int m_les = est_mot(t, "les") ? 1 : a->article_force == ART_LES ? 0 : -1;
    int forme = -1, saut = 0;
    if (m_le >= 0 && voir(a, m_le)->type == J_ORDINAL && est_mot(voir(a, m_le + 1), "caractère")) { forme = 0; saut = m_le; }
    else if (m_le >= 0 && est_mot(voir(a, m_le), "caractère") && est_mot(voir(a, m_le + 1), "de") && est_mot(voir(a, m_le + 2), "rang"))
        { forme = 1; saut = m_le + 3; }
    else if (m_le >= 0 && (est_mot(voir(a, m_le), "premier") || est_mot(voir(a, m_le), "dernier"))
             && est_mot(voir(a, m_le + 1), "caractère") && (de_ou_d(voir(a, m_le + 2)) || est_mot(voir(a, m_le + 2), "du")))
        { forme = est_mot(voir(a, m_le), "premier") ? 2 : 3; saut = m_le + 2; }
    else if (m_les >= 0 && est_mot(voir(a, m_les), "caractères") && !ensemble_en(a, a->i + (size_t)m_les, &(size_t){0}))
        { forme = 6; saut = m_les + 1; }
    else if (m_les >= 0 && est_mot(voir(a, m_les), "morceaux") && (de_ou_d(voir(a, m_les + 1)) || est_mot(voir(a, m_les + 1), "du"))
             && !ensemble_en(a, a->i + (size_t)m_les, &(size_t){0}))
        { forme = 10; saut = m_les + 1; }
    else if (m_la >= 0 && est_mot(voir(a, m_la), "position") && (de_ou_d(voir(a, m_la + 1)) || est_mot(voir(a, m_la + 1), "du")))
        { forme = 9; saut = m_la + 1; }
    else if (m_les >= 0) {   /* « les 5 premiers caractères de t » : « premiers caractères » plus loin sur la phrase */
        for (int q = m_les; q < m_les + 12; q++) {
            const Jeton *j = voir(a, q);
            if (j->type == J_POINT || j->type == J_FIN || j->type == J_DEUX_POINTS || j->type == J_VIRGULE) break;
            if ((est_mot(j, "premiers") || est_mot(j, "derniers")) && est_mot(voir(a, q + 1), "caractères") && q > m_les) {
                forme = est_mot(j, "premiers") ? 4 : 5;
                saut = m_les;
                break;
            }
        }
    }
    if (forme < 0) return NULL;
    {   /* un nom déclaré l'emporte : le premier mot de la tournure, après l'article */
        const int m = forme == 9 ? m_la : forme == 6 || forme == 10 || forme == 4 || forme == 5 ? m_les : m_le;
        if (forme != 0 && forme != 4 && forme != 5 && nom_declare_en(a, a->i + (size_t)m)) return NULL;
    }
    Noeud *n = noeud_creer(N_EXTRAIRE, t->ligne, t->colonne, t->debut);
    n->forme = forme;
    a->article_force = ART_AUCUN;
    Noeud *k = NULL, *k2 = NULL;
    if (forme == 0) {
        const Jeton *o = voir(a, saut);
        if (strstr(o->valeur, "re")) { noeud_liberer(n); return erreur(a, o, grym_dupliquer("« caractère » est masculin : écris « 1er »."));}
        const long r = strtol(o->valeur, NULL, 10);
        if (r < 1) { noeud_liberer(n); return erreur(a, o, grym_dupliquer("Le premier caractère a le rang 1 : « le 1er caractère »."));}
        k = noeud_creer(N_NOMBRE, o->ligne, o->colonne, o->debut);
        k->fin = fin_jeton(o);
        k->texte = grym_formater("%ld", r);
        for (int q = 0; q < saut + 2; q++) avancer(a);
    } else if (forme == 1) {
        for (int q = 0; q < saut; q++) avancer(a);
        k = expression_avant(a, "de", "du");
        if (!k) { noeud_liberer(n); return NULL; }
    } else if (forme == 4 || forme == 5) {
        for (int q = 0; q < saut; q++) avancer(a);
        k = expression_avant(a, "premiers", "derniers");
        if (!k) { noeud_liberer(n); return NULL; }
        avancer(a);   /* premiers */
        avancer(a);   /* caractères */
    } else if (forme == 6) {
        for (int q = 0; q < saut; q++) avancer(a);
        k = expression_avant(a, "à", NULL);
        if (!k) { noeud_liberer(n); return NULL; }
        if (!est_mot(cour(a), "à")) {
            noeud_liberer(k);
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« à » attendu : « les caractères 3 à 7 de t »."));
        }
        avancer(a);
        k2 = expression_avant(a, "de", "du");
        if (!k2) { noeud_liberer(k); noeud_liberer(n); return NULL; }
    } else for (int q = 0; q < saut; q++) avancer(a);
    static const char *const TOURNURES[] = { "le 3e caractère de t", "le caractère de rang k de t", "le premier caractère de t",
                                             "le dernier caractère de t", "les 5 premiers caractères de t",
                                             "les 3 derniers caractères de t", "les caractères 3 à 7 de t", "", "",
                                             "la position de « x » dans t", "les morceaux de t séparés par « ; »" };
    if (forme == 9) {   /* « la position de x dans t » : x, puis t */
        const Jeton *p = cour(a);
        avancer(a);
        if (est_mot(p, "du")) { a->article_force = ART_LE; a->jeton_force = p; }
        Noeud *x = expression_avant(a, "dans", NULL);
        a->article_force = ART_AUCUN;
        if (!x) { noeud_liberer(n); return NULL; }
        if (!est_mot(cour(a), "dans")) {
            noeud_liberer(x);
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« dans » attendu : « la position de « x » dans t »."));
        }
        avancer(a);
        Noeud *tx = base(a);
        if (!tx) { noeud_liberer(x); noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        noeud_ajouter(n, tx);
        n->fin = tx->fin;
        return n;
    }
    Noeud *tx = texte_apres_de(a, TOURNURES[forme]);
    if (!tx) { noeud_liberer(k); noeud_liberer(k2); noeud_liberer(n); return NULL; }
    noeud_ajouter(n, tx);
    n->fin = tx->fin;
    if (k) noeud_ajouter(n, k);
    if (k2) noeud_ajouter(n, k2);
    if (forme == 10) {
        if (!est_mot(cour(a), "séparés") || !est_mot(voir(a, 1), "par")) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« séparés par » attendu : « les morceaux de t séparés par « ; » »."));
        }
        a->i += 2;
        Noeud *s = base(a);
        if (!s) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, s);
        n->fin = s->fin;
    }
    return n;
}

/* Une tranche de liste commence au jeton k, juste après « les » (§ 13.10, 3.48) : rend 4 (« 3 premiers éléments des
 * étapes »), 5 (« 2 derniers éléments des … »), 6 (« éléments 2 à 4 des … »), ou -1. Un nom déclaré (« éléments »,
 * « premiers éléments ») l'emporte ; « les éléments du champ … » reste le § 22.18. */
static int tranche_en(Analyse *a, size_t k) {
    size_t ft = 0;
    if (k >= a->n) return -1;
    const int bornes = est_mot(&a->j[k], "éléments");
    int a_vu = 0;   /* « à » entre « éléments » et « des » : la tournure, même si ce qui suit « des » n'est pas une liste */
    if (bornes && nom_declare_en(a, k)) return -1;
    for (size_t q = k + (bornes ? 1 : 0); q < a->n && q < k + 40; q++) {
        const Jeton *j = &a->j[q];
        if (j->type == J_POINT || j->type == J_FIN || j->type == J_DEUX_POINTS || j->type == J_VIRGULE) break;
        if (bornes) {
            if (q == k + 1 && (de_ou_d(j) || est_mot(j, "du") || est_mot(j, "des"))) break;
            if (est_mot(j, "à")) a_vu = 1;
            if (est_mot(j, "des") && (a_vu || ensemble_en(a, q + 1, &ft))) return 6;
        } else if ((est_mot(j, "premiers") || est_mot(j, "derniers")) && q > k && q + 2 < a->n && est_mot(j + 1, "éléments")
                   && est_mot(j + 2, "des") && !nom_declare_en(a, q))
            return est_mot(j, "premiers") ? 4 : 5;
    }
    return -1;
}

static Noeud *expression_simple(Analyse *a);
static Noeud *cadrer(Analyse *a, Noeud *g);

/* « avec a, b et c » (3.163) : la virgule courante continue-t-elle la liste des valeurs ? Seulement si un « et » la finit
 * plus loin dans la phrase, au même niveau de parenthèses, et que rien de ce qui suit d'ordinaire une virgule (« , sans
 * passer à la ligne », « , en allemand », « , dans la langue de x », « , depuis m », « , et le texte … ») ne vient après
 * elle. Une valeur qui contiendrait ces mots s'écrit entre parenthèses. */
static int mot_de_construction(const Jeton *t);

static int liste_de_valeurs_continue(Analyse *a) {
    static const char *const APRES[] = { "sans", "en", "dans", "depuis", "avec", "et", "sur", "à", "puis", "pour" };
    const Jeton *x = voir(a, 1);
    for (size_t k = 0; k < sizeof APRES / sizeof *APRES; k++)
        if (est_mot(x, APRES[k])) return 0;
    /* la virgule qui ferme la condition d'un « Si » en forme courte : un verbe la suit (« , afficher … », « , refuser … »),
     * ou le nom d'une action déclarée (« , relancer x ») */
    if (mot_de_construction(x)) return 0;
    if (x->type == J_MOT && x->valeur) {
        const size_t l = strlen(x->valeur);
        /* une action dont le nom commence par un article (« Pour le saluer : ») ne coupe la liste que si son nom entier
         * suit la virgule : « avec le total, le reste et la date » reste une liste (3.168) */
        static const char *const ARTICLES[] = { "le", "la", "les", "un", "une", "des", "du" };
        int article = 0;
        for (size_t k = 0; k < sizeof ARTICLES / sizeof *ARTICLES; k++)
            if (est_mot(x, ARTICLES[k])) article = 1;
        for (size_t i = 0; i < a->portee->n; i++) {
            const Symbole *sy = &a->portee->s[i];
            if (sy->sorte != S_ACTION || strncmp(sy->nom, x->valeur, l) != 0 || (sy->nom[l] != '\0' && sy->nom[l] != ' '))
                continue;
            if (!article) return 0;
            const char *r = sy->nom + l;   /* les mots suivants du nom, un par jeton */
            size_t k = 2;
            while (*r == ' ') {
                const Jeton *y = voir(a, k++);
                const char *fin = strchr(r + 1, ' ');
                const size_t ly = fin ? (size_t)(fin - r - 1) : strlen(r + 1);
                if (y->type != J_MOT || !y->valeur || strlen(y->valeur) != ly || strncmp(y->valeur, r + 1, ly) != 0) break;
                r += 1 + ly;
            }
            if (*r == '\0') return 0;
        }
    }
    int p = 0;
    for (size_t k = a->i + 1; k < a->n; k++) {
        const Jeton *j = &a->j[k];
        if (j->type == J_FIN || j->type == J_POINT || j->type == J_DEUX_POINTS || j->type == J_GABARIT_DEBUT
            || j->type == J_POINT_VIRGULE) return 0;
        if (j->type == J_PAR_OUV) p++;
        else if (j->type == J_PAR_FERM && --p < 0) return 0;
        else if (p == 0 && (est_mot(j, "vaut") || est_mot(j, "valent") || est_mot(j, "devient") || est_mot(j, "deviennent")))
            return 0;   /* « , le y vaut … et … » : une phrase, pas une valeur */
        else if (p == 0 && est_mot(j, "et")) return a->j[k - 1].type != J_VIRGULE;
    }
    return 0;
}

/* « la traduction de « , en {1}. » avec a et b » (3.163, conception 7, § 3.2) : t, « la » (ou le nom, l'article déjà lu
 * quand m0 vaut 0), dans une application qui déclare ses langues. Un texte écrit entre guillemets, seul : il est la clé du
 * catalogue, trous compris ; ses trous se numérotent de {1} au nombre de trous, sans en sauter, et « avec » donne autant de
 * valeurs, dans l'ordre. */
static Noeud *traduction_de(Analyse *a, const Jeton *t, int m0) {
    const Jeton *td = voir(a, m0 + 1), *tt = voir(a, m0 + 2);
    if (!de_ou_d(td) || tt->type != J_TEXTE)   /* « de « … » », « d'« … » » */
        return erreur(a, de_ou_d(td) ? tt : td,
                      grym_dupliquer("« la traduction de » attend un texte écrit entre guillemets : un texte calculé ne se donne "
                                     "pas au traducteur."));
    Noeud *n = noeud_creer(N_TRADUCTION_DE, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(tt->valeur ? tt->valeur : "");
    a->article_force = ART_AUCUN;
    for (int k = 0; k < m0 + 3; k++) avancer(a);
    n->fin = fin_jeton(tt);
    if (est_mot(cour(a), "avec")) {
        avancer(a);
        for (;;) {
            Noeud *x = cadrer(a, expression_simple(a));
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            n->fin = x->fin;
            if (cour(a)->type == J_VIRGULE && liste_de_valeurs_continue(a)) { avancer(a); continue; }
            if (!est_mot(cour(a), "et")) break;
            avancer(a);
            x = cadrer(a, expression_simple(a));
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            n->fin = x->fin;
            break;
        }
    }
    long *trous;
    const size_t nb = message_trous(n->texte, &trous);
    char *refus = NULL;
    for (size_t k = 0; k < nb && !refus; k++)   /* {1}, {2}… sans en sauter : trous[k] doit valoir k + 1 */
        if (trous[k] != (long)k + 1)
            refus = trous[k] == 0 ? grym_formater("« %s » écrit {0} : ses trous se numérotent à partir de {1}, sans en sauter.", n->texte)
                                  : grym_formater("« %s » n'a pas de trou {%lu} : ses trous se numérotent à partir de {1}, sans en "
                                                  "sauter.", n->texte, (unsigned long)k + 1);
    free(trous);
    if (!refus && nb != n->nb_enfants) {
        char *ts = nb == 0 ? grym_dupliquer("n'a aucun trou") : grym_formater("a %lu trou%s", (unsigned long)nb, nb > 1 ? "s" : "");
        char *vs = n->nb_enfants == 0 ? grym_dupliquer("aucune valeur n'est donnée")
                   : n->nb_enfants == 1 ? grym_dupliquer("1 valeur est donnée")
                                        : grym_formater("%lu valeurs sont données", (unsigned long)n->nb_enfants);
        refus = grym_formater("« %s » %s : %s.", n->texte, ts, vs);
        free(ts);
        free(vs);
    }
    if (refus) {
        noeud_liberer(n);
        return erreur(a, tt, refus);
    }
    n->entier = (long)nb;
    return n;
}

static Noeud *base(Analyse *a) {
    Jeton *t = cour(a);
    {
        Noeud *ps = port_serie(a);
        if (ps || a->echec) return ps;
    }
    {
        /* « l'envoi à « https://… » de : », « la lecture de « https://… » avec : » (2.42) : la réponse d'un service web */
        const int envoi = t->type == J_ELISION && strcmp(t->valeur, "l") == 0 && est_mot(voir(a, 1), "envoi")
                          && (est_mot(voir(a, 2), "à") || est_mot(voir(a, 2), "au"));
        const int lecture = est_mot(t, "la") && est_mot(voir(a, 1), "lecture") && (de_ou_d(voir(a, 2)) || est_mot(voir(a, 2), "du"));
        const Jeton *contraction = (envoi || lecture) && (est_mot(voir(a, 2), "au") || est_mot(voir(a, 2), "du")) ? voir(a, 2) : NULL;
        if (envoi || lecture) {
            size_t q = a->i;   /* le premier jeton de la ligne : le retrait de la phrase */
            while (q > 0 && a->j[q - 1].ligne == t->ligne) q--;
            const Jeton *tligne = &a->j[q];
            Noeud *n = noeud_creer(N_ENVOI, t->ligne, t->colonne, t->debut);
            n->forme = lecture;
            for (int k = 0; k < 3; k++) avancer(a);
            /* l'adresse finit avant « de : », « avec : » ou « du tableau : » : « l'envoi à le service de : » ne lit pas un
             * nom « service de » (2.49) ; le jeton qui suit l'adresse est masqué le temps de la lire */
            size_t borne = 0;
            for (size_t p = a->i; p + 1 < a->n && a->j[p].ligne == t->ligne && !borne; p++)
                if (((de_ou_d(&a->j[p]) || est_mot(&a->j[p], "avec")) && a->j[p + 1].type == J_DEUX_POINTS)
                    || (est_mot(&a->j[p], "du") && est_mot(&a->j[p + 1], "tableau")))
                    borne = p;
            TypeJeton type_borne = borne ? a->j[borne].type : J_FIN;
            if (borne) a->j[borne].type = J_POINT;
            if (contraction) { a->article_force = ART_LE; a->jeton_force = contraction; }   /* « au service », « du service » */
            Noeud *url = expression(a);
            a->article_force = ART_AUCUN;
            if (borne) a->j[borne].type = type_borne;
            if (!url) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, url);
            n->fin = url->fin;
            /* « avec : » : des valeurs dans l'adresse (2.42, 2.43) */
            int suite = 0;
            if (est_mot(cour(a), "avec")) {
                avancer(a);
                suite = bloc_envoi(a, n, tligne, 3);   /* 3 : des paires, et des en-têtes permis (2.60) */
                if (!suite) { noeud_liberer(n); return NULL; }
            }
            n->entier = (long)(n->nb_enfants - 1) / 2;   /* les paires de l'adresse */
            if (suite == 2) {
                if (lecture) {
                    noeud_liberer(n);
                    return erreur(a, cour(a), grym_dupliquer("Une lecture n'a que des valeurs d'adresse : pas de « et de : »."));
                }
                avancer(a);   /* « et » */
            }
            /* le corps d'un envoi : « de : » un objet, « du tableau : » une liste (2.43) */
            if (envoi && (suite == 2 || suite == 0)) {
                if (de_ou_d(cour(a)) && voir(a, 1)->type == J_DEUX_POINTS) {
                    avancer(a);
                    n->op = 'o';
                    if (!bloc_envoi(a, n, tligne, 1)) { noeud_liberer(n); return NULL; }
                } else if (est_mot(cour(a), "du") && est_mot(voir(a, 1), "tableau")) {
                    avancer(a);
                    avancer(a);
                    n->op = 't';
                    if (!bloc_envoi(a, n, tligne, 0)) { noeud_liberer(n); return NULL; }
                } else if (suite == 2) {
                    noeud_liberer(n);
                    return erreur(a, cour(a), grym_dupliquer("Après « et », « de : » (un objet) ou « du tableau : » (une liste)."));
                }
            }
            return n;
        }
        /* « le calendrier des séances » (3.63) : le fichier qu'un calendrier déclaré écrit. Seulement pour un calendrier
         * déclaré plus haut : sans lui, « le calendrier de la saison » reste ce qu'il était (un champ, une variable). */
        {
            const int m2 = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
            if (m2 >= 0 && est_mot(voir(a, m2), "calendrier")
                && (lien_de_calendrier(voir(a, m2 + 1)) || voir(a, m2 + 1)->type == J_CROCHETS)) {
                const size_t d = a->i + (size_t)m2 + 1;
                size_t meilleur = 0, q_meilleur = 0;
                Portee *px = a->portee;
                for (size_t q = 0; q < px->nb_xml; q++) {
                    if (px->xml_racines[q][0] != '\x1f') continue;
                    if (a->j[d].type == J_CROCHETS) {   /* la forme compacte : « [des séances] », « [d agenda] » */
                        if (meme_nom_compact(a->j[d].valeur, px->xml_noms[q])) { meilleur = d + 1; q_meilleur = q; }
                        continue;
                    }
                    for (size_t k = d + 2; k <= a->n && mot_de_nom(a, k - 1); k++) {
                        char *x = cle(a, d, k);
                        if (!strcmp(x, px->xml_noms[q]) && k > meilleur) { meilleur = k; q_meilleur = q; }
                        free(x);
                    }
                }
                char *nom_c = meilleur ? grym_formater("calendrier %s", px->xml_noms[q_meilleur]) : NULL;
                Symbole *sc = nom_c ? visible(a, nom_c) : NULL;
                if (sc) {
                    Noeud *n = noeud_creer(N_XML, t->ligne, t->colonne, t->debut);
                    n->texte = nom_c;
                    n->texte2 = grym_dupliquer(px->xml_racines[q_meilleur]);
                    a->article_force = ART_AUCUN;
                    a->i = meilleur;
                    n->fin = fin_jeton(&a->j[a->i - 1]);
                    if (sc->nb_parametres > 0) {   /* ses valeurs, comme celles d'un XML (2.63) */
                        if (!complement_de(a, a->i)) {
                            char *m = grym_formater("Le calendrier %s attend %s : « le calendrier %s de la séance ».",
                                                    px->xml_noms[q_meilleur], sc->nb_parametres > 1 ? "ses valeurs" : "sa valeur",
                                                    px->xml_noms[q_meilleur]);
                            noeud_liberer(n);
                            return erreur(a, t, m);
                        }
                        Noeud *ap = appel_calcul(a, sc, t);
                        if (!ap) { noeud_liberer(n); return NULL; }
                        for (size_t q = 0; q < ap->nb_enfants; q++) noeud_ajouter(n, ap->enfants[q]);
                        n->fin = ap->fin;
                        ap->nb_enfants = 0;
                        noeud_liberer(ap);
                    }
                    return n;
                }
                free(nom_c);
            }
        }
        /* « le XML de facture » (2.46) : le fichier qu'un XML déclaré écrit */
        {
            const int m2 = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
            if (m2 >= 0 && est_mot(voir(a, m2), "xml") && de_ou_d(voir(a, m2 + 1))) {
                size_t d = a->i + (size_t)m2 + 2, meilleur = 0, q_meilleur = 0;
                Portee *px = a->portee;
                for (size_t q = 0; q < px->nb_xml; q++) {
                    if (px->xml_racines[q][0] == '\x1f') continue;   /* un calendrier (3.63) */
                    if (a->j[d].type == J_CROCHETS) {   /* la forme compacte : « [facture] » */
                        if (!strcmp(a->j[d].valeur, px->xml_noms[q])) { meilleur = d + 1; q_meilleur = q; }
                        continue;
                    }
                    for (size_t k = d + 1; k <= a->n && mot_de_nom(a, k - 1); k++) {
                        char *x = cle(a, d, k);
                        if (!strcmp(x, px->xml_noms[q]) && k > meilleur) { meilleur = k; q_meilleur = q; }
                        free(x);
                    }
                }
                if (!meilleur) return erreur(a, t, grym_dupliquer("XML inconnu : déclare-le avant, « Le XML de facture, « … », montre : »."));
                char *nom_x = grym_formater("xml de %s", px->xml_noms[q_meilleur]);
                Symbole *sx = visible(a, nom_x);
                if (!sx) {   /* déclaré dans un fichier interne d'une bibliothèque (2.62, 2.63) */
                    char *mi = message_interne(a, nom_x);
                    free(nom_x);
                    return erreur(a, t, mi ? mi : grym_dupliquer("XML inconnu."));
                }
                Noeud *n = noeud_creer(N_XML, t->ligne, t->colonne, t->debut);
                n->texte = nom_x;
                n->texte2 = grym_dupliquer(px->xml_racines[q_meilleur]);
                a->article_force = ART_AUCUN;
                a->i = meilleur;
                if (sx->nb_parametres > 0) {
                    /* « le XML de quittance de la facture » (2.63) : ses valeurs, comme celles d'un calcul (§ 9.1) */
                    if (!complement_de(a, a->i)) {
                        char *m = grym_formater("Le XML de %s attend %s : « le XML de %s de la facture ».",
                                                px->xml_noms[q_meilleur], sx->nb_parametres > 1 ? "ses valeurs" : "sa valeur",
                                                px->xml_noms[q_meilleur]);
                        noeud_liberer(n);
                        return erreur(a, t, m);
                    }
                    Noeud *ap = appel_calcul(a, sx, t);
                    if (!ap) { noeud_liberer(n); return NULL; }
                    for (size_t q = 0; q < ap->nb_enfants; q++) noeud_ajouter(n, ap->enfants[q]);
                    n->fin = ap->fin;
                    ap->nb_enfants = 0;
                    noeud_liberer(ap);
                }
                return n;
            }
        }
        /* « le nombre de mots de la transcription » (2.81) */
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && est_mot(voir(a, 2), "de") && est_mot(voir(a, 3), "mots")
            && (de_ou_d(voir(a, 4)) || est_mot(voir(a, 4), "du")) && !ensemble_en(a, a->i + 3, &(size_t){0})) {
            for (int k = 0; k < 4; k++) avancer(a);
            Noeud *texte = mots_de(a);
            if (!texte) return NULL;
            Noeud *n = noeud_creer(N_MOTS, t->ligne, t->colonne, t->debut);
            n->forme = 1;
            noeud_ajouter(n, texte);
            n->fin = texte->fin;
            return n;
        }
        /* « le nombre d'éléments du champ « collection » de r » (2.60) */
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && voir(a, 2)->type == J_ELISION && est_mot(voir(a, 3), "éléments")
            && est_mot(voir(a, 4), "du") && est_mot(voir(a, 5), "champ") && voir(a, 6)->type == J_TEXTE) {
            const Jeton *du = voir(a, 4);
            for (int k = 0; k < 5; k++) avancer(a);
            a->article_force = ART_LE;
            a->jeton_force = du;
            Noeud *x = base(a);
            if (!x) return NULL;
            if (x->type != N_CHAMP_JSON) { noeud_liberer(x); return erreur(a, t, grym_dupliquer("« le nombre d'éléments du champ « … » de r »."));}
            x->type = N_JSON_LISTE;
            x->forme = 1;
            x->ligne = t->ligne;
            x->colonne = t->colonne;
            x->debut = t->debut;
            return x;
        }
        /* « le champ « a.b » de r » (2.42) : un champ de la réponse JSON d'un envoi, en texte, ou absent */
        const int m1 = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
        if (m1 >= 0 && est_mot(voir(a, m1), "champ") && voir(a, m1 + 1)->type == J_TEXTE
            && (de_ou_d(voir(a, m1 + 2)) || est_mot(voir(a, m1 + 2), "du"))) {
            const Jeton *tc = voir(a, m1 + 1), *td = voir(a, m1 + 2);
            Noeud *n = noeud_creer(N_CHAMP_JSON, t->ligne, t->colonne, t->debut);
            n->texte = grym_dupliquer(tc->valeur);
            a->article_force = ART_AUCUN;
            for (int k = 0; k < m1 + 3; k++) avancer(a);
            if (est_mot(td, "du")) { a->article_force = ART_LE; a->jeton_force = td; }
            /* la réponse seule : « le champ « start_time » de r en date locale » convertit le champ, pas r (2.60) */
            Noeud *x = base(a);
            a->article_force = ART_AUCUN;
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            n->fin = x->fin;
            return n;
        }
    }
    {
        /* « les décodages WSJT [du port p] » (2.88) : ce que WSJT-X a décodé depuis la dernière lecture, en UDP sur le port p
         * (2237 sans port) ; une liste de textes JSON (« le champ « message » de d ») */
        const int m0 = est_mot(t, "les") ? 1 : a->article_force == ART_LES ? 0 : -1;
        if (m0 >= 0 && est_mot(voir(a, m0), "décodages") && (est_mot(voir(a, m0 + 1), "wsjt") || est_mot(voir(a, m0 + 1), "WSJT"))) {
            if (a->formule == 1)
                return erreur(a, t, grym_dupliquer("Un calcul n'écoute pas le réseau : lis les décodages WSJT dans une action."));
            if (voir(a, m0 + 2)->type == J_MOINS)
                return erreur_a(a, voir(a, m0 + 2)->ligne, voir(a, m0 + 2)->colonne,
                                grym_dupliquer("« les décodages WSJT » s'écrit sans « -X » : un trait d'union est une soustraction."));
            Noeud *n = noeud_creer(N_WSJTX, t->ligne, t->colonne, t->debut);
            a->article_force = ART_AUCUN;
            for (int k = 0; k < m0 + 2; k++) avancer(a);
            n->fin = fin_jeton(&a->j[a->i - 1]);
            if (est_mot(cour(a), "du") && est_mot(voir(a, 1), "port")) {
                a->i += 2;
                Noeud *x = base(a);
                if (!x) { noeud_liberer(n); return NULL; }
                noeud_ajouter(n, x);
                n->fin = x->fin;
            }
            return n;
        }
    }
    {
        /* « la traduction de « … » avec … » (3.163) : seulement dans une application qui déclare ses langues ; sans
         * « L'application parle … », tout se lit comme avant (un calcul, un nom, un champ « traduction », ou rien).
         * Suivie d'un texte entre guillemets, le gabarit (aucun champ ne se lit d'un texte écrit), sauf si un calcul
         * « traduction » visible l'emporte (charte, art. 13.2) ; autrement, un nom ou un champ « traduction » déclaré
         * l'emporte (Calepin : « la traduction du f ») ; sans eux, le refus du texte calculé */
        const int m0 = est_mot(t, "la") ? 1 : a->article_force == ART_LA ? 0 : -1;
        const Jeton *td = m0 >= 0 ? voir(a, m0 + 1) : NULL;
        if (a->langues_declarees && m0 >= 0 && est_mot(voir(a, m0), "traduction")
            && (de_ou_d(td) || est_mot(td, "du") || est_mot(td, "des"))) {
            const Symbole *s = visible(a, "traduction");
            if ((de_ou_d(td) && voir(a, m0 + 2)->type == J_TEXTE) ? !(s && s->sorte == S_CALCUL)
                                                                  : (!s && !champ_connu(a->portee, "traduction", NULL)))
                return traduction_de(a, t, m0);
        }
        /* sans la déclaration, « la traduction de « … » » qu'aucun calcul, nom ni champ « traduction » ne lit : le refus
         * nomme ce qui manque, au lieu de l'ancien « « traduction de » inconnu. » (3.168). Un programme qui compilait
         * compile pareil : seul un programme refusé change de message. */
        if (!a->langues_declarees && m0 >= 0 && est_mot(voir(a, m0), "traduction") && de_ou_d(td)
            && voir(a, m0 + 2)->type == J_TEXTE && !visible(a, "traduction") && !champ_connu(a->portee, "traduction", NULL))
            return erreur(a, t, grym_dupliquer("« la traduction de « … » » demande « L'application parle … » en tête du "
                                               "programme."));
    }
    {
        /* « la langue de l'application » (3.128) : la langue de session, son nom. Un nom « application » déclaré l'emporte. */
        const int m0 = est_mot(t, "la") ? 1 : a->article_force == ART_LA ? 0 : -1;
        const Jeton *te = m0 >= 0 ? voir(a, m0 + 2) : NULL;
        if (m0 >= 0 && est_mot(voir(a, m0), "langue") && est_mot(voir(a, m0 + 1), "de") && te->type == J_ELISION && te->valeur
            && strcmp(te->valeur, "l") == 0 && est_mot(voir(a, m0 + 3), "application") && !visible(a, "application")) {
            Noeud *n = noeud_creer(N_LANGUE_APPLICATION, t->ligne, t->colonne, t->debut);
            a->article_force = ART_AUCUN;
            for (int k = 0; k < m0 + 4; k++) avancer(a);
            n->fin = fin_jeton(&a->j[a->i - 1]);
            return n;
        }
    }
    {
        /* « la langue reconnue de t » (2.86) : la langue d'un texte par ses mots outils, en code ISO 639-1, ou absent */
        const int m0 = est_mot(t, "la") ? 1 : a->article_force == ART_LA ? 0 : -1;
        const Jeton *td = m0 >= 0 ? voir(a, m0 + 2) : NULL;
        if (m0 >= 0 && est_mot(voir(a, m0), "langue") && est_mot(voir(a, m0 + 1), "reconnue") && (de_ou_d(td) || est_mot(td, "du"))) {
            Noeud *n = noeud_creer(N_LANGUE, t->ligne, t->colonne, t->debut);
            a->article_force = ART_AUCUN;
            for (int k = 0; k < m0 + 3; k++) avancer(a);
            if (est_mot(td, "du")) { a->article_force = ART_LE; a->jeton_force = td; }
            Noeud *x = base(a);
            a->article_force = ART_AUCUN;
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            n->fin = x->fin;
            return n;
        }
    }
    {
        /* « l'historique de x » (2.85) : le journal d'un objet d'une entité journalisée, en texte, le plus récent d'abord ;
         * « l'historique de la base » : celui de toutes ses entités */
        const int m0 = t->type == J_ELISION && t->valeur && !strcmp(t->valeur, "l") ? 1
                       : a->article_force == ART_LE && est_mot(t, "historique") ? 0 : -1;
        const Jeton *td = m0 >= 0 ? voir(a, m0 + 1) : NULL;
        if (m0 >= 0 && est_mot(voir(a, m0), "historique") && (de_ou_d(td) || est_mot(td, "du"))) {
            if (a->formule == 1)
                return erreur(a, t, grym_dupliquer("Un calcul ne lit pas l'historique : lis-le dans une action ou un écran."));
            Noeud *n = noeud_creer(N_HISTORIQUE, t->ligne, t->colonne, t->debut);
            if (est_mot(td, "de") && est_mot(voir(a, m0 + 2), "la") && est_mot(voir(a, m0 + 3), "base")) {
                a->article_force = ART_AUCUN;
                for (int k = 0; k < m0 + 4; k++) avancer(a);
                n->forme = 1;
                n->fin = fin_jeton(&a->j[a->i - 1]);
                return n;
            }
            a->article_force = ART_AUCUN;
            for (int k = 0; k < m0 + 2; k++) avancer(a);
            if (est_mot(td, "du")) { a->article_force = ART_LE; a->jeton_force = td; }
            Noeud *x = base(a);
            a->article_force = ART_AUCUN;
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            n->fin = x->fin;
            return n;
        }
    }
    {
        /* « la dernière sauvegarde de « Sauvegardes/Praxis » » (2.85) : le chemin de la copie datée la plus récente de ce
         * préfixe (« , une par jour passé »), ou absent. Un texte écrit ou une parenthèse après « de » : « la dernière
         * sauvegarde du cabinet » reste le champ d'un objet. */
        const int m0 = est_mot(t, "la") ? 1 : -1;
        if (m0 >= 0 && est_mot(voir(a, 1), "dernière") && est_mot(voir(a, 2), "sauvegarde") && est_mot(voir(a, 3), "de")
            && (voir(a, 4)->type == J_TEXTE || voir(a, 4)->type == J_PAR_OUV)) {
            if (a->formule == 1)
                return erreur(a, t, grym_dupliquer("Un calcul ne lit pas le disque : cherche la dernière sauvegarde dans une action."));
            Noeud *n = noeud_creer(N_DERNIERE_SAUVEGARDE, t->ligne, t->colonne, t->debut);
            for (int k = 0; k < 4; k++) avancer(a);
            Noeud *x = base(a);
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            n->fin = x->fin;
            return n;
        }
    }
    {
        /* « le code QR de t », « le code QR suisse de t », « l'image du code QR suisse de t » (2.27) : l'image PNG du
         * code QR d'un texte */
        const int m0 = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
        if (m0 >= 0 && est_mot(voir(a, m0), "code") && est_mot(voir(a, m0 + 1), "qr")) {
            const int s0 = est_mot(voir(a, m0 + 2), "suisse");
            const Jeton *td = voir(a, m0 + 2 + s0);
            if (de_ou_d(td) || est_mot(td, "du")) {
                Noeud *n = noeud_creer(N_CODE_QR, t->ligne, t->colonne, t->debut);
                n->forme = s0;
                a->article_force = ART_AUCUN;
                for (int k = 0; k < m0 + 3 + s0; k++) avancer(a);
                if (est_mot(td, "du")) { a->article_force = ART_LE; a->jeton_force = td; }
                Noeud *x = expression(a);
                a->article_force = ART_AUCUN;
                if (!x) { noeud_liberer(n); return NULL; }
                noeud_ajouter(n, x);
                n->fin = x->fin;
                return n;
            }
        }
    }
    if (est_mot(t, "un") && est_mot(voir(a, 1), "saut") && est_mot(voir(a, 2), "de") && est_mot(voir(a, 3), "ligne")) {
        /* « un saut de ligne » (2.27) : le texte d'un retour à la ligne, pour les lignes d'un code QR suisse */
        Noeud *n = noeud_creer(N_TEXTE, t->ligne, t->colonne, t->debut);
        n->texte = grym_dupliquer("\n");
        a->i += 4;
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if ((est_mot(t, "le") || a->article_force == ART_LE) && est_mot(voir(a, est_mot(t, "le") ? 1 : 0), "document")) {
        /* « le document de quittance » (2.25) : un fichier, le PDF du document déclaré, calculé à cet instant */
        const size_t d = a->i + (est_mot(t, "le") ? 2 : 1);
        size_t f;
        char *nd = NULL;
        if (document_nomme(a, d, &f, &nd)) {
            Noeud *n = noeud_creer(N_DOCUMENT, t->ligne, t->colonne, t->debut);
            n->texte = nd;
            a->i = f;
            n->fin = fin_jeton(&a->j[a->i - 1]);
            PorteeLue pl;   /* « le document de quittance, en allemand » (3.158) */
            const int lu = portee_lire(a, &pl);
            if (lu < 0) { noeud_liberer(n); return NULL; }
            return lu ? portee_envelopper(n, &pl) : n;
        }
    }
    if (t->type == J_ELISION && est_mot(voir(a, 1), "écran") && !est_mot(voir(a, 2), "montre")) {
        /* « le pays de l'écran » : l'écran de l'événement en cours, un objet (§ 22.2) */
        if (!a->ecran)
            return erreur(a, t, grym_dupliquer("« l'écran » ne se lit que dans un événement « Quand on … » ou dans "
                                               "la déclaration d'un écran."));
        Noeud *n = noeud_creer(N_ECRAN, t->ligne, t->colonne, t->debut);
        n->texte = grym_dupliquer(a->ecran);
        a->i += 2;
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    {
        /* « le client conservé dont … » ; « le nombre de clients conservés dont … » (§ 16.4) */
        size_t apres;
        Classe *e = NULL;
        if (a->article_force == ART_LE && (e = entite_conservee(a, a->i, 0, &apres)) != NULL)
            return chercher(a, a->jeton_force, e, 1, apres, NULL);
        if (a->echec) return NULL;
        if (article_de(t) != ART_AUCUN && article_de(t) != ART_IMPLICITE
            && (e = entite_conservee(a, a->i + 1, 0, &apres)) != NULL) {
            Article art = article_de(t);
            if (!t->synthetique && (art == ART_LE || art == ART_LA) && genre_de(art) != e->genre)
                return erreur(a, t, grym_formater("« %s » est %s : « %s %s conservé%s ».", e->nom,
                                                  e->genre == GENRE_FEMININ ? "féminin" : "masculin",
                                                  e->genre == GENRE_FEMININ ? "la" : "le", e->nom,
                                                  e->genre == GENRE_FEMININ ? "e" : ""));
            return chercher(a, t, e, 1, apres, NULL);
        }
        if (a->echec) return NULL;
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && de_ou_d(voir(a, 2))
            && (e = entite_conservee(a, a->i + 3, 1, &apres)) != NULL)
            return chercher(a, t, e, 2, apres, NULL);
        /* « suivi du nombre de séances conservées » : « du » a déjà donné l'article (23 octobre 2026) */
        if (a->article_force == ART_LE && est_mot(t, "nombre") && de_ou_d(voir(a, 1))
            && (e = entite_conservee(a, a->i + 2, 1, &apres)) != NULL) {
            a->article_force = ART_AUCUN;
            return chercher(a, t, e, 2, apres, NULL);
        }
        if (a->echec) return NULL;
        size_t de;
        const char *champ, *sg;
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && de_ou_d(voir(a, 2))
            && (e = multiple_de(a, a->i + 3, 1, &de, &champ, &sg)) != NULL) {   /* « le nombre d'interprètes de o » */
            size_t de2;
            Classe *ent = entite_de(a, a->i + 3, 1, &de2);
            if (!ent || (ent == e && de2 == de)) {
                char *garde = grym_dupliquer(champ);
                Noeud *objet = objet_de(a, NULL, de);
                if (!objet) { free(garde); return NULL; }
                Noeud *n = chercher(a, t, e, 2, 0, objet);
                if (n) { n->op = 'M'; n->texte3 = garde; } else free(garde);
                return n;
            }
        }
        if (a->echec) return NULL;
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && de_ou_d(voir(a, 2))
            && (e = entite_de(a, a->i + 3, 1, &de)) != NULL) {   /* « le nombre d'œuvres de bach » (§ 16.10) */
            Noeud *objet = objet_de(a, e, de);
            if (!objet) return NULL;
            return chercher(a, t, e, 2, 0, objet);
        }

    }
    if (est_mot(t, "la") && est_mot(voir(a, 1), "somme") && est_mot(voir(a, 2), "des")) {   /* § 16.4 */
        Noeud *n = agregat(a, t, 3, a->i + 3);
        if (n || a->echec) return n;
    }
    if (est_mot(t, "la") && est_mot(voir(a, 1), "moyenne") && est_mot(voir(a, 2), "des")) {   /* § 16.4 */
        Noeud *n = agregat(a, t, 4, a->i + 3);
        if (n || a->echec) return n;
    }
    if ((est_mot(t, "le") || est_mot(t, "la")) && est_mot(voir(a, 1), "plus")) {   /* « le plus grand solde des … » */
        const Jeton *adj = voir(a, 2);
        int forme = est_mot(adj, "grand") || est_mot(adj, "grande") ? 5 : est_mot(adj, "petit") || est_mot(adj, "petite") ? 6 : 0;
        if (forme) {
            Noeud *n = agregat(a, t, forme, a->i + 3);
            if (n || a->echec) return n;
        }
    }
    {
        /* « l'arrondi de x à 0,05 [vers le bas | vers le haut | au pair] » (§ 3.4). Ne réserve rien : un nom, un calcul
         * ou un champ « arrondi » déclaré l'emporte. */
        size_t m0 = (t->type == J_ELISION && strcmp(t->valeur, "l") == 0) ? 1 : 0;
        const Jeton *ta = voir(a, (int)m0), *tde = voir(a, (int)m0 + 1);
        if (est_mot(ta, "arrondi") && (de_ou_d(tde) || est_mot(tde, "du")) && !visible(a, "arrondi")
            && !champ_connu(a->portee, "arrondi", NULL)) {
            Noeud *n = noeud_creer(N_ARRONDI, t->ligne, t->colonne, t->debut);
            n->forme = (int)m0;
            n->op = 'p';
            a->article_force = ART_AUCUN;
            for (size_t k = 0; k < m0 + 1; k++) avancer(a);
            Jeton *td = cour(a);
            avancer(a);
            if (est_mot(td, "du")) {
                a->article_force = ART_LE;
                a->jeton_force = td;
            } else if (est_mot(cour(a), "le")) {
                noeud_liberer(n);
                return erreur(a, td, grym_dupliquer("« de le » s'écrit « du »."));
            }
            const char *garde[3];
            int nb_garde = a->nb_arrets;
            memcpy(garde, a->arrets, sizeof garde);
            arrets(a, "à", "au");
            Noeud *x = expression(a);
            a->nb_arrets = nb_garde;
            memcpy(a->arrets, garde, sizeof garde);
            a->article_force = ART_AUCUN;
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            attendre_mot(a, a->i, "à", strlen("à"));
            Jeton *tp = cour(a);
            if (est_mot(tp, "au")) {
                avancer(a);
                a->article_force = ART_LE;
                a->jeton_force = tp;
            } else if (est_mot(tp, "à")) {
                avancer(a);
            } else {
                noeud_liberer(n);
                return erreur(a, tp, grym_dupliquer("L'arrondi se fait à un pas : « l'arrondi de x à 0,05 », "
                                                    "« l'arrondi de x à 1 »."));
            }
            arrets(a, "vers", "au");
            Noeud *p = unaire(a);
            a->nb_arrets = nb_garde;
            memcpy(a->arrets, garde, sizeof garde);
            a->article_force = ART_AUCUN;
            if (!p) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, p);
            n->fin = p->fin;
            attendre_mot(a, a->i, "vers le bas", strlen("vers le bas"));
            attendre_mot(a, a->i, "vers le haut", strlen("vers le haut"));
            attendre_mot(a, a->i, "au pair", strlen("au pair"));
            if (est_mot(cour(a), "vers") && est_mot(voir(a, 1), "le")
                && (est_mot(voir(a, 2), "bas") || est_mot(voir(a, 2), "haut"))) {
                n->op = est_mot(voir(a, 2), "bas") ? 'b' : 'h';
                n->fin = fin_jeton(voir(a, 2));
                a->i += 3;
            } else if (est_mot(cour(a), "au") && est_mot(voir(a, 1), "pair")) {
                n->op = 'e';
                n->fin = fin_jeton(voir(a, 1));
                a->i += 2;
            }
            return n;
        }
    }
    {
        size_t fe;
        if (est_mot(t, "les") && (liste_de_table_en(a, a->i + 1) || ensemble_en(a, a->i + 1, &fe) || table_en(a, a->i + 1, &fe)))
            return nom_ensemble(a);   /* « les couleurs » (§ 13.9), « les tarifs », « les clés des tarifs » (§ 13.11) */
        {
            /* « la valeur de k dans les tarifs » (§ 13.11) : seulement si « dans les » suivi d'une table vient plus loin
             * dans la phrase, hors de toute parenthèse ; un champ « valeur » garde son sens ailleurs */
            const int m_la = est_mot(t, "la") ? 1 : a->article_force == ART_LA ? 0 : -1;
            int vu = 0;
            if (m_la >= 0 && est_mot(voir(a, m_la), "valeur") && (de_ou_d(voir(a, m_la + 1)) || est_mot(voir(a, m_la + 1), "du"))) {
                int p = 0;
                for (size_t q = a->i + (size_t)m_la + 2; q + 2 < a->n && !vu; q++) {
                    const Jeton *j = &a->j[q];
                    if (j->type == J_POINT || j->type == J_FIN || j->type == J_DEUX_POINTS) break;
                    if (j->type == J_PAR_OUV) p++;
                    else if (j->type == J_PAR_FERM) { if (--p < 0) break; }
                    else if (p == 0 && est_mot(j, "dans") && est_mot(&a->j[q + 1], "les") && table_en(a, q + 2, &fe)) vu = 1;
                }
            }
            if (vu) {
                Noeud *n = noeud_creer(N_TABLE_LIRE, t->ligne, t->colonne, t->debut);
                a->article_force = ART_AUCUN;
                for (int q = 0; q < m_la + 1; q++) avancer(a);   /* la valeur */
                const Jeton *p = cour(a);
                avancer(a);
                if (est_mot(p, "du")) { a->article_force = ART_LE; a->jeton_force = p; }
                Noeud *k = expression_avant(a, "dans", NULL);
                a->article_force = ART_AUCUN;
                if (!k) { noeud_liberer(n); return NULL; }
                avancer(a);   /* dans */
                Noeud *tb = nom_ensemble(a);
                if (!tb) { noeud_liberer(k); noeud_liberer(n); return NULL; }
                noeud_ajouter(n, k);
                noeud_ajouter(n, tb);
                n->fin = tb->fin;
                return n;
            }
        }
        {
            /* Les tranches (§ 13.10, 3.48) : « les 3 premiers éléments des étapes », « les 2 derniers éléments des … »,
             * « les éléments 2 à 4 des … » : une nouvelle liste, comme les tranches d'un texte (§ 4.6). Un nom déclaré
             * (« éléments », « premiers éléments ») l'emporte. */
            const int m_les = est_mot(t, "les") ? 1 : a->article_force == ART_LES ? 0 : -1;
            const int forme = m_les >= 0 ? tranche_en(a, a->i + (size_t)m_les) : -1;
            size_t ft = 0;
            if (forme >= 0) {
                Noeud *n = noeud_creer(N_RANG, t->ligne, t->colonne, t->debut);
                n->forme = forme;
                a->article_force = ART_AUCUN;
                Noeud *k1 = NULL, *k2 = NULL;
                for (int q = 0; q < m_les + (forme == 6 ? 1 : 0); q++) avancer(a);
                if (forme == 6) {
                    k1 = expression_avant(a, "à", "des");
                    if (!k1) { noeud_liberer(n); return NULL; }
                    if (!est_mot(cour(a), "à")) {
                        const Jeton *x = cour(a);
                        noeud_liberer(k1);
                        noeud_liberer(n);
                        return erreur(a, x, grym_dupliquer("« à » attendu : « les éléments 2 à 4 des étapes »."));
                    }
                    avancer(a);
                    k2 = expression_avant(a, "des", NULL);
                    if (!k2) { noeud_liberer(k1); noeud_liberer(n); return NULL; }
                } else {
                    k1 = expression_avant(a, "premiers", "derniers");
                    if (!k1) { noeud_liberer(n); return NULL; }
                    if (!(est_mot(cour(a), "premiers") || est_mot(cour(a), "derniers")) || !est_mot(voir(a, 1), "éléments")) {
                        const Jeton *x = cour(a);
                        noeud_liberer(k1);
                        noeud_liberer(n);
                        return erreur(a, x, grym_dupliquer("Un nombre attendu : « les 3 premiers éléments des étapes »."));
                    }
                    a->i += 2;   /* premiers éléments */
                }
                if (!est_mot(cour(a), "des") || !ensemble_en(a, a->i + 1, &ft)) {
                    const Jeton *x = cour(a);
                    noeud_liberer(k1);
                    noeud_liberer(k2);
                    noeud_liberer(n);
                    return erreur(a, x, grym_formater("« %s » : une liste ou un ensemble attendu (§ 13.9, § 13.10).",
                                                      forme == 6 ? "les éléments 2 à 4 des …" : forme == 4 ? "les 3 premiers éléments des …"
                                                      : "les 3 derniers éléments des …"));
                }
                Noeud *l = nom_ensemble(a);
                if (!l) { noeud_liberer(k1); noeud_liberer(k2); noeud_liberer(n); return NULL; }
                noeud_ajouter(n, l);
                noeud_ajouter(n, k1);
                if (k2) noeud_ajouter(n, k2);
                n->fin = l->fin;
                return n;
            }
        }
        {
            /* Les rangs (§ 13.10) : « le 3e élément des étapes », « le premier élément des … », « le dernier élément
             * des … », « l'élément de rang k des … » ; aussi après « du », « de l' » (article forcé) */
            const int m_le = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
            const int m_l = t->type == J_ELISION && strcmp(t->valeur, "l") == 0 ? 1 : a->article_force == ART_L ? 0 : -1;
            int forme = -1, apres = 0;   /* apres : le nombre de jetons avant « des » (forme 1 : avant « de rang ») */
            if (m_le >= 0 && voir(a, m_le)->type == J_ORDINAL && est_mot(voir(a, m_le + 1), "élément")) { forme = 0; apres = m_le + 2; }
            else if (m_le >= 0 && (est_mot(voir(a, m_le), "premier") || est_mot(voir(a, m_le), "dernier"))
                     && est_mot(voir(a, m_le + 1), "élément") && est_mot(voir(a, m_le + 2), "des")
                     && ensemble_en(a, a->i + (size_t)m_le + 3, &fe)) {
                forme = est_mot(voir(a, m_le), "premier") ? 2 : 3;
                apres = m_le + 2;
            } else if (m_l >= 0 && est_mot(voir(a, m_l), "élément") && est_mot(voir(a, m_l + 1), "de")
                       && est_mot(voir(a, m_l + 2), "rang")) { forme = 1; apres = m_l + 3; }
            if (forme >= 1 && nom_declare_en(a, a->i + (size_t)(forme == 1 ? m_l : m_le))) forme = -1;   /* un nom l'emporte */
            if (forme >= 0) {
                Noeud *n = noeud_creer(N_RANG, t->ligne, t->colonne, t->debut);
                n->forme = forme;
                Noeud *rang = NULL;
                a->article_force = ART_AUCUN;
                if (forme == 0) {
                    const Jeton *o = voir(a, m_le);
                    const long k = strtol(o->valeur, NULL, 10);
                    if (strstr(o->valeur, "re")) {
                        noeud_liberer(n);
                        return erreur(a, o, grym_dupliquer("« élément » est masculin : écris « 1er »."));
                    }
                    if (k < 1) {
                        noeud_liberer(n);
                        return erreur(a, o, grym_dupliquer("Le premier élément a le rang 1 : « le 1er élément »."));
                    }
                    rang = noeud_creer(N_NOMBRE, o->ligne, o->colonne, o->debut);
                    rang->fin = fin_jeton(o);
                    rang->texte = grym_formater("%ld", k);
                    for (int q = 0; q < apres; q++) avancer(a);
                } else if (forme == 1) {
                    for (int q = 0; q < apres; q++) avancer(a);
                    rang = expression_avant(a, "des", NULL);
                    if (!rang) { noeud_liberer(n); return NULL; }
                } else for (int q = 0; q < apres; q++) avancer(a);
                if (!est_mot(cour(a), "des") || !ensemble_en(a, a->i + 1, &fe)) {
                    const Jeton *x = cour(a);
                    noeud_liberer(rang);
                    noeud_liberer(n);
                    return erreur(a, x, grym_formater("« %s » : une liste ou un ensemble attendu (§ 13.9, § 13.10).",
                                                      forme == 0 ? "le 3e élément des …" : forme == 1 ? "l'élément de rang k des …"
                                                      : forme == 2 ? "le premier élément des …" : "le dernier élément des …"));
                }
                Noeud *l = nom_ensemble(a);
                if (!l) { noeud_liberer(rang); noeud_liberer(n); return NULL; }
                noeud_ajouter(n, l);
                if (rang) noeud_ajouter(n, rang);
                n->fin = l->fin;
                return n;
            }
        }
        if ((est_mot(t, "les") || a->article_force == ART_LES) && est_mot(voir(a, est_mot(t, "les") ? 1 : 0), "documents")
            && est_mot(voir(a, est_mot(t, "les") ? 2 : 1), "sortis") && !visible(a, "documents sortis")) {
            /* « les documents sortis » (3.09) : dans un scénario, les titres des documents fabriqués */
            if (!a->scenario) return erreur(a, t, grym_dupliquer("« les documents sortis » se lisent dans un scénario (§ 9.7)."));
            const int saut = est_mot(t, "les") ? 3 : 2;
            Noeud *n = noeud_creer(N_DOCUMENTS_SORTIS, t->ligne, t->colonne, t->debut);
            a->article_force = ART_AUCUN;
            for (int q = 0; q < saut; q++) avancer(a);
            n->fin = fin_jeton(&a->j[a->i - 1]);
            return n;
        }
        if ((est_mot(t, "le") || a->article_force == ART_LE) && est_mot(voir(a, est_mot(t, "le") ? 1 : 0), "presse")
            && voir(a, est_mot(t, "le") ? 2 : 1)->type == J_MOINS && est_mot(voir(a, est_mot(t, "le") ? 3 : 2), "papiers")) {
            /* « le presse-papiers » (3.75) : dans un scénario, le dernier texte copié (§ 9.7, § 22.22) */
            if (!a->scenario)
                return erreur(a, t, grym_dupliquer("« le presse-papiers » se lit dans un scénario (§ 9.7) : un programme le remplit, "
                                                   "il ne le lit pas."));
            const int saut = est_mot(t, "le") ? 4 : 3;
            Noeud *n = noeud_creer(N_PRESSE_PAPIERS, t->ligne, t->colonne, t->debut);
            a->article_force = ART_AUCUN;
            for (int q = 0; q < saut; q++) avancer(a);
            n->fin = fin_jeton(&a->j[a->i - 1]);
            return n;
        }
        if ((est_mot(t, "la") && est_mot(voir(a, 1), "date") && est_mot(voir(a, 2), "prévue"))
            || (t->type == J_ELISION && strcmp(t->valeur, "l") == 0 && est_mot(voir(a, 1), "heure") && est_mot(voir(a, 2), "prévue"))) {
            /* « la date prévue », « l'heure prévue » (3.50, § 23) : l'occurrence de l'échéance jouée. Un nom déclaré l'emporte,
             * un champ aussi : « la date prévue de la visite », « dont la date prévue = … » */
            const int heure = est_mot(voir(a, 1), "heure");
            const char *nom = heure ? "heure prévue" : "date prévue";
            const Classe *ed = a->dont ? classe_de(a->portee, a->dont) : NULL;
            Genre g;
            if (!visible(a, nom) && !complement_de(a, a->i + 3) && !est_mot(voir(a, 3), "des")
                && !(ed && classe_champ(a->portee, ed, nom, &g, NULL))) {
                if (!a->echeance)
                    return erreur(a, t, grym_formater("« %s » ne vaut que dans une échéance (« Chaque jour à 7:00 : »).",
                                                      heure ? "l'heure prévue" : "la date prévue"));
                if (a->echeance == 8)   /* 3.54 : un dossier surveillé n'a pas d'occurrence */
                    return erreur(a, t, grym_dupliquer(heure ? "Un fichier arrivé n'a pas d'heure prévue : « maintenant » suffit."
                                                             : "Un fichier arrivé n'a pas de date prévue : « aujourd'hui » suffit."));
                if (a->echeance == 9 || a->echeance < 0)   /* 3.65 : un courriel reçu non plus */
                    return erreur(a, t, grym_dupliquer(heure ? "Un courriel reçu n'a pas d'heure prévue : « l'heure du courriel reçu »."
                                                             : "Un courriel reçu n'a pas de date prévue : « la date du courriel reçu »."));
                Noeud *n = noeud_creer(N_PREVUE, t->ligne, t->colonne, t->debut);
                n->forme = heure;
                a->i += 3;
                n->fin = fin_jeton(&a->j[a->i - 1]);
                return n;
            }
        }
        {   /* « le fichier arrivé », « du fichier arrivé » (3.54, § 23.8) : le fichier que le dossier surveillé reçoit, dans
             * son bloc seulement. Un nom déclaré l'emporte, un champ aussi (« le fichier arrivé de la pièce »). */
            const int le = est_mot(t, "le");
            const int force = !le && a->article_force == ART_LE;
            if ((le || force) && est_mot(voir(a, le ? 1 : 0), "fichier") && est_mot(voir(a, le ? 2 : 1), "arrivé")) {
                const size_t apres = a->i + (le ? 3 : 2);
                const Classe *ed = a->dont ? classe_de(a->portee, a->dont) : NULL;
                Genre g;
                if (!visible(a, "fichier arrivé") && !complement_de(a, apres) && !est_mot(&a->j[apres], "des")
                    && !(ed && classe_champ(a->portee, ed, "fichier arrivé", &g, NULL))) {
                    if (a->echeance != 8)
                        return erreur(a, t, grym_dupliquer("« le fichier arrivé » ne vaut que dans « Quand un fichier arrive dans "
                                                           "« … » : »."));
                    Noeud *n = noeud_creer(N_PREVUE, t->ligne, t->colonne, t->debut);
                    n->forme = 2;
                    a->article_force = ART_AUCUN;
                    a->i = apres;
                    n->fin = fin_jeton(&a->j[a->i - 1]);
                    return n;
                }
            }
        }
        {   /* « l'objet du courriel reçu » (3.65, § 25.3) : une partie du courriel que la relève joue, dans son bloc seulement.
             * Un nom déclaré l'emporte, un champ aussi. */
            Noeud *cr = NULL;
            if (courriel_recu(a, t, &cr)) return cr;
        }
        if (est_mot(t, "le") && est_mot(voir(a, 1), "service") && est_mot(voir(a, 2), "à") && est_mot(voir(a, 3), "plusieurs")
            && est_mot(voir(a, 4), "postes") && !visible(a, "service")) {
            /* « le service à plusieurs postes » (3.18, § 16.20) : le programme tourne dans une session de l'aiguilleur */
            Noeud *n = noeud_creer(N_POSTES, t->ligne, t->colonne, t->debut);
            a->i += 5;
            n->fin = fin_jeton(&a->j[a->i - 1]);
            return n;
        }
        if (t->type == J_ELISION && strcmp(t->valeur, "l") == 0 && est_mot(voir(a, 1), "utilisateur")
            && est_mot(voir(a, 2), "connecté") && !visible(a, "utilisateur connecté")) {
            /* « l'utilisateur connecté » (3.17, § 16.20) : absent sans « Les utilisateurs se connectent. » */
            Noeud *n = noeud_creer(N_CONNECTE, t->ligne, t->colonne, t->debut);
            a->i += 3;
            n->fin = fin_jeton(&a->j[a->i - 1]);
            return n;
        }
        if (est_mot(t, "la") && est_mot(voir(a, 1), "fonction") && est_mot(voir(a, 2), "c") && voir(a, 3)->type == J_TEXTE
            && !visible(a, "fonction c")) {
            /* « Le niveau d'un signal vaut la fonction C « signal_niveau ». » (3.14, § 21.10) */
            const Jeton *tf = voir(a, 3);
            if (a->formule != 1 || a->i != a->natif_debut || !a->natif_params)
                return erreur(a, t, grym_dupliquer("Une fonction C est tout le corps d'un calcul : « Le niveau d'un signal vaut "
                                                   "la fonction C « signal_niveau ». » (§ 21.10)."));
            const int b = bibliotheque_courante(a->portee);
            if (b <= 0 || (size_t)b > a->portee->nb_bibs)
                return erreur(a, t, grym_dupliquer("Une fonction C s'écrit dans une bibliothèque, qui livre son code à côté "
                                                   "d'elle : range ce calcul dans « bibliothèques/… » (§ 21.10)."));
            const char *f = tf->valeur;
            int bon = (*f >= 'a' && *f <= 'z') || (*f >= 'A' && *f <= 'Z') || *f == '_';
            for (const char *q = f; bon && *q; q++)
                bon = (*q >= 'a' && *q <= 'z') || (*q >= 'A' && *q <= 'Z') || (*q >= '0' && *q <= '9') || *q == '_';
            if (!bon || strncmp(f, "grym_natif", 10) == 0)
                return erreur(a, tf, grym_formater("« %s » n'est pas un nom de fonction C : des lettres sans accent, des "
                                                   "chiffres et « _ », sans chiffre en tête ; « grym_natif… » est réservé.", f));
            Noeud *n = noeud_creer(N_NATIF, t->ligne, t->colonne, t->debut);
            n->texte = grym_dupliquer(f);
            n->texte2 = grym_dupliquer(a->portee->bib_noms[b - 1]);
            for (size_t q = 0; q < a->natif_params->nb_enfants; q++) {
                const Noeud *pa = a->natif_params->enfants[q];
                Noeud *x = noeud_creer(N_NOM, pa->ligne, pa->colonne, pa->debut);
                x->texte = grym_dupliquer(pa->texte);
                x->local = pa->local;
                x->article = pa->article;
                noeud_ajouter(n, x);
            }
            a->i += 4;
            a->natif_vu = 1;
            n->fin = fin_jeton(tf);
            return n;
        }
        if ((est_mot(t, "la") || a->article_force == ART_LA) && !visible(a, "sortie")) {
            /* « la sortie de la commande « rigctl » [avec les arguments] » (§ 15.10) */
            const int m = est_mot(t, "la") ? 1 : 0;
            if (est_mot(voir(a, m), "sortie") && de_ou_d(voir(a, m + 1)) && est_mot(voir(a, m + 2), "la") && est_mot(voir(a, m + 3), "commande")) {
                if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul ne lance pas de commande : lance-la dans une action."));
                Noeud *n = noeud_creer(N_COMMANDE, t->ligne, t->colonne, t->debut);
                a->article_force = ART_AUCUN;
                for (int q = 0; q < m + 4; q++) avancer(a);
                Noeud *x = unaire(a);
                if (!x) { noeud_liberer(n); return NULL; }
                noeud_ajouter(n, x);
                n->fin = x->fin;
                if (est_mot(cour(a), "avec")) {
                    avancer(a);
                    Noeud *l = nom_ensemble(a);
                    if (!l) { noeud_liberer(n); return NULL; }
                    noeud_ajouter(n, l);
                    n->fin = l->fin;
                }
                return n;
            }
        }
        {
            /* « les lignes de x », « le JSON de x » (§ 15.9) : un nom déclaré l'emporte */
            const int m_les = est_mot(t, "les") ? 1 : a->article_force == ART_LES ? 0 : -1;
            const int m_le = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : -1;
            size_t fe0;
            int sorte = 0;
            const Jeton *apres = NULL;
            if (m_les >= 0 && est_mot(voir(a, m_les), "lignes") && !ensemble_en(a, a->i + (size_t)m_les, &fe0) && !visible(a, "lignes"))
                { sorte = 1; apres = voir(a, m_les + 1); }
            else if (m_les >= 0 && est_mot(voir(a, m_les), "segments") && !ensemble_en(a, a->i + (size_t)m_les, &fe0)
                     && !visible(a, "segments"))   /* « les segments de x » (3.39, § 15.8) : un son, transcrit par segments */
                { sorte = 3; apres = voir(a, m_les + 1); }
            else if (m_les >= 0 && est_mot(voir(a, m_les), "voix") && !ensemble_en(a, a->i + (size_t)m_les, &fe0)
                     && !visible(a, "voix"))   /* « les voix de x » (3.40, § 15.8) : qui parle quand, dans un son */
                { sorte = 4; apres = voir(a, m_les + 1); }
            else if (m_les == 1 && !visible(a, "voix")) {
                /* « les 3 voix de x », « les (n) voix de x » (3.40) : le nombre de personnes, connu */
                int k = 1;
                if (voir(a, 1)->type == J_NOMBRE) k = 2;
                else if (voir(a, 1)->type == J_PAR_OUV) {
                    int prof = 0;
                    for (k = 1; voir(a, k)->type != J_FIN; k++) {
                        if (voir(a, k)->type == J_PAR_OUV) prof++;
                        else if (voir(a, k)->type == J_PAR_FERM && --prof == 0) { k++; break; }
                    }
                    if (prof) k = 1;
                }
                if (k > 1 && est_mot(voir(a, k), "voix") && (de_ou_d(voir(a, k + 1)) || est_mot(voir(a, k + 1), "du"))) {
                    Noeud *n = noeud_creer(N_LIGNES, t->ligne, t->colonne, t->debut);
                    n->forme = 2;
                    a->article_force = ART_AUCUN;
                    avancer(a);   /* « les » */
                    Noeud *nb = base(a);   /* le nombre, ou l'expression entre parenthèses */
                    if (!nb) { noeud_liberer(n); return NULL; }
                    if (!est_mot(cour(a), "voix")) { noeud_liberer(nb); noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("« voix » attendu : « les 3 voix de l'enregistrement »."));}
                    avancer(a);   /* « voix » ; « de » reste, comme « les lignes » le laisse à mots_de */
                    Noeud *x = mots_de(a);
                    if (!x) { noeud_liberer(nb); noeud_liberer(n); return NULL; }
                    noeud_ajouter(n, x);
                    noeud_ajouter(n, nb);
                    n->fin = x->fin;
                    return n;
                }
            }
            else if (m_le >= 0 && est_mot(voir(a, m_le), "json") && !visible(a, "json")) { sorte = 2; apres = voir(a, m_le + 1); }
            const int des = sorte && est_mot(apres, "des");   /* « le JSON des données » : une table, une liste */
            if (sorte && (de_ou_d(apres) || est_mot(apres, "du") || des)) {
                Noeud *n = noeud_creer(sorte == 2 ? N_JSON_ECRIT : N_LIGNES, t->ligne, t->colonne, t->debut);
                n->forme = sorte == 3 ? 1 : sorte == 4 ? 2 : 0;   /* N_LIGNES, forme 1 : « les segments de x » (3.39) ; 2 : « les voix de x » (3.40) */
                const int saut = sorte == 2 ? m_le + 1 : m_les + 1;
                a->article_force = ART_AUCUN;
                for (int q = 0; q < saut; q++) avancer(a);
                Noeud *x = des ? nom_ensemble(a) : mots_de(a);
                if (!x) { noeud_liberer(n); return NULL; }
                noeud_ajouter(n, x);
                n->fin = x->fin;
                return n;
            }
        }
        {
            Noeud *x = math(a);   /* racine carrée, plus grand, plus petit, somme et moyenne d'une liste (§ 3.7) */
            if (x || a->echec) return x;
        }
        if (est_mot(t, "le") && est_mot(voir(a, 1), "texte") && est_mot(voir(a, 2), "suivant") && voir(a, 3)->type == J_DEUX_POINTS) {
            /* « le texte suivant : » et son bloc, plus indenté (§ 4.7) : le lexeur a découpé le texte brut et les accolades */
            if (voir(a, 4)->type != J_GABARIT_DEBUT)
                return erreur(a, voir(a, 3), grym_dupliquer("« le texte suivant : » attend ses lignes à la suite, plus indentées."));
            Noeud *n = noeud_creer(N_GABARIT, t->ligne, t->colonne, t->debut);
            a->i += 5;
            for (;;) {
                const Jeton *j = cour(a);
                if (j->type == J_GABARIT_FIN) { n->fin = fin_jeton(j); avancer(a); break; }
                if (j->type == J_GABARIT) {
                    if (j->valeur && *j->valeur) {
                        Noeud *m = feuille(N_TEXTE, j);
                        m->forme = 1;   /* un morceau brut, que l'imprimeur écrit tel quel */
                        noeud_ajouter(n, m);
                    }
                    avancer(a);
                    continue;
                }
                if (j->type == J_ACC_OUV) {
                    avancer(a);
                    Noeud *x = expression(a);
                    if (!x) { noeud_liberer(n); return NULL; }
                    if (cour(a)->type != J_ACC_FERM) {
                        noeud_liberer(x);
                        noeud_liberer(n);
                        return erreur(a, cour(a), grym_dupliquer("« } » attendu : une seule expression entre accolades, « {prénom du patient} »."));
                    }
                    noeud_ajouter(n, x);
                    avancer(a);
                    continue;
                }
                noeud_liberer(n);
                return erreur(a, j, grym_dupliquer("Texte suivant mal formé."));
            }
            return n;
        }
        {
            Noeud *x = extraire(a);   /* découper un texte (§ 4.6) */
            if (x || a->echec) return x;
        }
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && est_mot(voir(a, 2), "de") && !visible(a, "courriel reçu")
            && mots_en(a, a->i + 3, "pièces jointes du courriel reçu")) {
            /* « le nombre de pièces jointes du courriel reçu » (3.65) */
            if (a->echeance != 9)
                return erreur(a, voir(a, 3), grym_dupliquer("« le courriel reçu » ne vaut que dans « Quand un courriel arrive dans "
                                                            "… : »."));
            Noeud *n = noeud_creer(N_TAILLE, t->ligne, t->colonne, t->debut);
            const Jeton *tp = voir(a, 3);
            Noeud *x = noeud_creer(N_COURRIEL_RECU, tp->ligne, tp->colonne, tp->debut);
            x->forme = COURRIEL_PIECES;
            x->texte = grym_dupliquer(PARTIES_COURRIEL[COURRIEL_PIECES]);
            a->i += 8;
            x->fin = fin_jeton(&a->j[a->i - 1]);
            noeud_ajouter(n, x);
            n->fin = x->fin;
            return n;
        }
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && de_ou_d(voir(a, 2))
            && (ensemble_en(a, a->i + 3, &fe) || table_en(a, a->i + 3, &fe))) {
            Noeud *n = noeud_creer(N_TAILLE, t->ligne, t->colonne, t->debut);   /* « le nombre de couleurs », « de tarifs » */
            a->i += 3;
            Noeud *x = nom_expression(a);
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            n->fin = x->fin;
            return n;
        }
    }
    {
        /* « le nombre de mois entre d1 et d2 », « d'années », « de jours », « de semaines » (§ 14.6) */
        static const struct { const char *mot; char u; } U[] = { { "jours", 'j' }, { "semaines", 's' }, { "mois", 'm' },
                                                                 { "années", 'a' }, { "ans", 'a' }, { "minutes", 'n' },
                                                                 { "heures", 'h' } };
        int u = -1;
        /* « le nombre de jours ouvrables entre d1 et d2 » : du lundi au vendredi (§ 14.6) */
        const int ouvrables = est_mot(voir(a, 3), "jours") && est_mot(voir(a, 4), "ouvrables");
        if (est_mot(t, "le") && est_mot(voir(a, 1), "nombre") && de_ou_d(voir(a, 2)) && est_mot(voir(a, 4 + ouvrables), "entre"))
            for (size_t q = 0; q < sizeof U / sizeof *U; q++) if (est_mot(voir(a, 3), U[q].mot)) u = (int)q;
        if (u >= 0) {
            int elide = voyelle_initiale(U[u].mot) || U[u].u == 'h';   /* « d'heures » : h muet */
            if (elide != (voir(a, 2)->type == J_ELISION))
                return erreur(a, voir(a, 2), grym_formater("« le nombre %s%s entre … »", elide ? "d'" : "de ", U[u].mot));
            Noeud *n = noeud_creer(N_ECART, t->ligne, t->colonne, t->debut);
            n->op = ouvrables ? 'o' : U[u].u;
            n->texte = grym_dupliquer(ouvrables ? "jours ouvrables" : U[u].mot);
            a->i += 5 + ouvrables;
            const char *garde[3];
            int nb_garde = a->nb_arrets;
            memcpy(garde, a->arrets, sizeof garde);
            arrets(a, "et", NULL);
            Noeud *d1 = expression(a);
            a->nb_arrets = nb_garde;
            memcpy(a->arrets, garde, sizeof garde);
            if (!d1) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, d1);
            attendre_mot(a, a->i, "et", 2);
            if (!est_mot(cour(a), "et")) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_formater("« le nombre de %s entre une date et une autre » : « et » attendu.", U[u].mot));
            }
            avancer(a);
            Noeud *d2 = unaire(a);
            if (!d2) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, d2);
            n->fin = d2->fin;
            return n;
        }
    }
    if ((est_mot(t, "un") || est_mot(t, "une")) && est_mot(voir(a, 2), "au") && est_mot(voir(a, 3), "hasard")
        && (est_mot(voir(a, 1), "nombre") || est_mot(voir(a, 1), "élément"))) {
        /* « un nombre au hasard de 1 à 6 », « un élément au hasard parmi les invités » (§ 3.6) */
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne dépend pas du hasard : tire au hasard dans une action."));
        int parmi = est_mot(voir(a, 1), "élément");
        Noeud *n = noeud_creer(N_HASARD, t->ligne, t->colonne, t->debut);
        n->forme = parmi;
        a->i += 4;
        if (parmi) {
            size_t fe;
            if (!est_mot(cour(a), "parmi") || !est_mot(voir(a, 1), "les") || !ensemble_en(a, a->i + 2, &fe)) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("« un élément au hasard parmi les invités » : un ensemble attendu (§ 13.9)."));
            }
            avancer(a);
            Noeud *e = nom_ensemble(a);
            if (!e) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, e);
            n->fin = e->fin;
            return n;
        }
        if (!de_ou_d(cour(a))) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« un nombre au hasard de 1 à 6 » : les deux bornes attendues."));
        }
        avancer(a);
        Noeud *d1 = expression_avant(a, "à", NULL);
        if (!d1) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, d1);
        if (!est_mot(cour(a), "à")) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« un nombre au hasard de 1 à 6 » : « à » attendu."));
        }
        avancer(a);
        Noeud *d2 = unaire(a);
        if (!d2) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, d2);
        n->fin = d2->fin;
        return n;
    }
    if (est_mot(t, "la") && est_mot(voir(a, 1), "colonne") && (voir(a, 2)->type == J_TEXTE || voir(a, 2)->type == J_PAR_OUV)
        && !visible(a, "colonne") && !champ_connu(a->portee, "colonne", NULL)) {
        /* « la colonne « Nom » de la ligne » (§ 15.5) */
        a->i += 2;
        a->article_force = ART_AUCUN;
        Noeud *titre = base(a);
        if (!titre) return NULL;
        attendre_mot(a, a->i, "de", 2);
        Jeton *td = cour(a);
        if (est_mot(td, "du")) { a->article_force = ART_LE; a->jeton_force = td; }
        else if (!de_ou_d(td)) {
            noeud_liberer(titre);
            return erreur(a, td, grym_dupliquer("« la colonne « Nom » de la ligne » : la ligne attendue après « de »."));
        }
        avancer(a);
        if (est_mot(cour(a), "le")) { noeud_liberer(titre); return erreur(a, td, grym_dupliquer("« de le » s'écrit « du »."));}
        Noeud *ligne = base(a);
        a->article_force = ART_AUCUN;
        if (!ligne) { noeud_liberer(titre); return NULL; }
        Noeud *n = noeud_creer(N_COLONNE, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, titre);
        noeud_ajouter(n, ligne);
        n->fin = ligne->fin;
        return n;
    }
    if (est_mot(t, "le") && est_mot(voir(a, 1), "reste") && (de_ou_d(voir(a, 2)) || est_mot(voir(a, 2), "du"))
        && !visible(a, "reste") && !champ_connu(a->portee, "reste", NULL)) {
        /* « le reste de 17 par 5 » (§ 3.5) : ne réserve rien, un nom ou un champ « reste » déclaré l'emporte */
        Noeud *n = noeud_creer(N_RESTE, t->ligne, t->colonne, t->debut);
        a->article_force = ART_AUCUN;
        a->i += 2;
        Jeton *td = cour(a);
        avancer(a);
        if (est_mot(td, "du")) {
            a->article_force = ART_LE;
            a->jeton_force = td;
        } else if (est_mot(cour(a), "le")) {
            noeud_liberer(n);
            return erreur(a, td, grym_dupliquer("« de le » s'écrit « du »."));
        }
        const char *garde[3];
        int nb_garde = a->nb_arrets;
        memcpy(garde, a->arrets, sizeof garde);
        arrets(a, "par", NULL);
        Noeud *x = expression(a);
        a->article_force = ART_AUCUN;
        if (x) {
            noeud_ajouter(n, x);
            attendre_mot(a, a->i, "par", 3);
            if (!est_mot(cour(a), "par")) {
                a->nb_arrets = nb_garde;
                memcpy(a->arrets, garde, sizeof garde);
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("Le reste se calcule par un diviseur : « le reste de 17 par 5 »."));
            }
            avancer(a);
            x = unaire(a);
            a->article_force = ART_AUCUN;
        }
        a->nb_arrets = nb_garde;
        memcpy(a->arrets, garde, sizeof garde);
        if (!x) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        n->fin = x->fin;
        return n;
    }
    if (t->type == J_DATE) {
        Noeud *n = feuille(N_DATE, t);
        avancer(a);
        return n;
    }
    if (t->type == J_HEURE) {   /* « 14:30 » (§ 14.7) */
        Noeud *n = feuille(N_HEURE, t);
        n->entier = atoi(t->valeur) * 60 + atoi(t->valeur + 3);
        avancer(a);
        return n;
    }
    if (est_mot(t, "maintenant") && !visible(a, "maintenant")) {   /* § 14.7 */
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne dépend pas de l'heure : passe l'heure en paramètre."));
        Noeud *n = feuille(N_MAINTENANT, t);
        avancer(a);
        return n;
    }
    if (est_mot(t, "absent") || est_mot(t, "absente")) {   /* § 16.9 */
        Noeud *n = noeud_creer(N_ABSENT, t->ligne, t->colonne, t->debut);
        n->forme = est_mot(t, "absente") ? 2 : 1;
        n->entier = t->synthetique;   /* forme compacte : genre non écrit */
        n->fin = fin_jeton(t);
        avancer(a);
        return n;
    }
    /* « la sorte de l'échec », dans un bloc « En cas d'échec » (§ 18.2) */
    {
        size_t m0 = est_mot(t, "la") ? 1 : 0;
        const Jeton *el = voir(a, (int)m0 + 2);
        if (est_mot(voir(a, (int)m0), "sorte") && est_mot(voir(a, (int)m0 + 1), "de") && el->type == J_ELISION
            && strcmp(el->valeur, "l") == 0 && est_mot(voir(a, (int)m0 + 3), "échec")) {
            Genre g;
            if (a->sorte >= 0) {
                a->article_force = ART_AUCUN;
                Noeud *n = noeud_creer(N_SORTE, t->ligne, t->colonne, t->debut);
                n->local = a->sorte;
                n->fin = fin_jeton(voir(a, (int)m0 + 3));
                for (size_t k = 0; k < m0 + 4; k++) avancer(a);
                return n;
            }
            if (!visible(a, "sorte") && !champ_connu(a->portee, "sorte", &g))
                return erreur(a, t, grym_dupliquer("« la sorte de l'échec » ne s'emploie que dans un bloc « En cas d'échec »."));
        }
    }
    /* « le motif de l'échec », dans un bloc « En cas d'échec » (§ 18) */
    {
        size_t m0 = est_mot(t, "le") ? 1 : 0;
        const Jeton *el = voir(a, (int)m0 + 2);
        if (est_mot(voir(a, (int)m0), "motif") && est_mot(voir(a, (int)m0 + 1), "de") && el->type == J_ELISION
            && strcmp(el->valeur, "l") == 0 && est_mot(voir(a, (int)m0 + 3), "échec")) {
            Genre g;
            if (a->motif >= 0) {
                a->article_force = ART_AUCUN;
                Noeud *n = noeud_creer(N_MOTIF, t->ligne, t->colonne, t->debut);
                n->local = a->motif;
                n->fin = fin_jeton(voir(a, (int)m0 + 3));
                for (size_t k = 0; k < m0 + 4; k++) avancer(a);
                return n;
            }
            if (!visible(a, "motif") && !champ_connu(a->portee, "motif", &g))
                return erreur(a, t, grym_dupliquer("« le motif de l'échec » ne s'emploie que dans un bloc "
                                                   "« En cas d'échec »."));
        }
    }
    /* « la réponse à « Votre nom ? » », « la réponse en nombre à (question) » (§ 17) */
    {
        size_t r0 = est_mot(t, "la") ? 1 : est_mot(t, "réponse") ? 0 : 3;
        if (r0 < 3 && est_mot(voir(a, (int)r0), "réponse")) {
            size_t q = r0 + 1;
            const char *type = "texte";
            if (est_mot(voir(a, (int)q), "en")) {
                static const char *const T[] = { "nombre entier", "vrai ou faux", "nombre", "date", "année", "heure", "texte" };
                size_t mots = 0;
                for (size_t k = 0; k < sizeof T / sizeof *T && !mots; k++) {
                    size_t nb = 1;
                    for (const char *p = T[k]; *p; p++) nb += *p == ' ';
                    size_t v = q + 1;
                    char *vu = NULL;
                    for (size_t w = 0; w < nb; w++) {
                        char *x = vu;
                        vu = x ? grym_formater("%s %s", x, voir(a, (int)(v + w))->valeur ? voir(a, (int)(v + w))->valeur : "")
                               : grym_dupliquer(voir(a, (int)v)->valeur ? voir(a, (int)v)->valeur : "");
                        free(x);
                    }
                    if (vu && strcmp(vu, T[k]) == 0) { type = T[k]; mots = nb; }
                    free(vu);
                }
                if (mots) q += 1 + mots;
            }
            if ((est_mot(voir(a, (int)q), "à") || est_mot(voir(a, (int)q), "au"))
                && (voir(a, (int)q + 1)->type == J_TEXTE || voir(a, (int)q + 1)->type == J_PAR_OUV)) {
                if (a->formule == 1)
                    return erreur(a, t, grym_dupliquer("Un calcul ne pose pas de question : demande dans une action."));
                if (a->echeance) return erreur(a, t, grym_dupliquer("Une échéance ne pose pas de question : personne n'est devant l'écran."));   /* 3.50 */
                if (a->interactif)
                    return erreur(a, t, grym_dupliquer("La question se pose dans un programme lancé, "
                                                       "pas dans la boucle interactive."));
                a->article_force = ART_AUCUN;
                for (size_t k = 0; k <= q; k++) avancer(a);
                Noeud *question = base(a);
                if (!question) return NULL;
                Noeud *n = noeud_creer(N_REPONSE, t->ligne, t->colonne, t->debut);
                n->texte2 = grym_dupliquer(type);
                noeud_ajouter(n, question);
                n->fin = question->fin;
                return n;
            }
        }
    }
    /* « le fichier « chemin » », « du fichier (…) » (§ 15.2) */
    size_t f0 = est_mot(t, "le") ? 1 : a->article_force == ART_LE ? 0 : 2;
    if (f0 < 2 && est_mot(voir(a, (int)f0), "fichier")
        && (voir(a, (int)f0 + 1)->type == J_TEXTE || voir(a, (int)f0 + 1)->type == J_PAR_OUV)) {
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne lit pas le disque : lis le fichier dans une action."));
        a->article_force = ART_AUCUN;
        for (size_t q = 0; q <= f0; q++) avancer(a);
        Noeud *chemin = base(a);
        if (!chemin) return NULL;
        Noeud *n = noeud_creer(N_FICHIER, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, chemin);
        n->fin = chemin->fin;
        return n;
    }
    if (t->type == J_ELISION && strcmp(t->valeur, "aujourd") == 0 && est_mot(voir(a, 1), "hui")) {
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne dépend pas du jour : passe la date en paramètre."));
        Noeud *n = noeud_creer(N_AUJOURDHUI, t->ligne, t->colonne, t->debut);
        avancer(a);
        n->fin = fin_jeton(cour(a));
        avancer(a);
        return n;
    }
    if ((est_mot(t, "un") || est_mot(t, "une")) && est_nouveau(voir(a, 1))) return nouveau(a);
    if (a->article_force != ART_AUCUN && !debut_de_nom(a, a->i) && article_de(t) == ART_AUCUN) {
        char *x = texte_jeton(a->jeton_force);
        a->article_force = ART_AUCUN;
        char *m = grym_formater("Nom attendu après « %s ».", x);
        free(x);
        return erreur(a, t, m);
    }
    switch (t->type) {
    case J_NOMBRE: {
        Noeud *n = feuille(N_NOMBRE, t);
        n->forme = t->groupe;   /* « 1'000 » ou « 1000 » : l'auteur a choisi de grouper ou non (§ 12) */
        avancer(a);
        return n;
    }
    case J_PAR_OUV: {
        if (++a->profondeur > PROFONDEUR_MAX)
            return erreur(a, t, grym_dupliquer("Expression trop imbriquée."));
        avancer(a);
        Noeud *e = expression(a);
        a->profondeur--;
        if (!e) return NULL;
        if (t->synthetique && cour(a)->type == J_PAR_FERM) {   /* argument compact : f(a ; b) */
            avancer(a);
            return e;
        }
        attendre(a, A_PAR_FERM);
        if (cour(a)->type != J_PAR_FERM) {
            noeud_liberer(e);
            return erreur(a, cour(a), grym_formater(
                "Parenthèse fermante manquante : la parenthèse ouverte ligne %d, "
                "colonne %d n'est pas refermée.", t->ligne, t->colonne));
        }
        Noeud *g = noeud_creer(N_GROUPE, t->ligne, t->colonne, t->debut);
        noeud_ajouter(g, e);
        g->fin = fin_jeton(cour(a));
        avancer(a);
        return g;
    }
    case J_TEXTE: {             /* un texte est une valeur (§ 13 : les champs en contiennent) */
        Noeud *n = feuille(N_TEXTE, t);
        avancer(a);
        return n;
    }
    case J_MOT:
    case J_ELISION:
        if (!mot_de_nom(a, a->i) && article_de(t) == ART_AUCUN) return erreur_inattendu(a, t);
        return nom_expression(a);
    case J_CROCHETS:
        return nom_expression(a);
    case J_POINT:
    case J_FIN:
        return erreur(a, t, grym_dupliquer(
            "Expression incomplète : il manque un nombre, un nom ou une parenthèse."));
    default:
        return erreur_inattendu(a, t);
    }
}

/* « le nom en majuscules », « le code en nombre » (§ 4.5) : après une valeur, se lie comme elle. Les cibles, la plus
 * longue d'abord ; l'index sert d'opérande à l'instruction CONVERTIR. */
static const char *const CONVERSIONS[] = { "majuscules", "minuscules", "nombre entier", "nombre", "date", "année",
                                           "vrai ou faux", "heure", "toutes lettres",   /* une date (§ 14.8) */
                                           "format technique",     /* pour une machine : QR, XML (2.27) */
                                           "iban",                 /* vérifié, sans espaces (2.29) */
                                           "date locale", "heure locale", "format universel",   /* 2.60 */
                                           "fichier",   /* un texte écrit en UTF-8, à enregistrer (2.83) */
                                           "mp3",       /* un son allégé : MP3 mono (3.43) */
                                           "table", "liste" };   /* un JSON lu en table, en liste (3.70) */
#define NB_CONVERSIONS (sizeof CONVERSIONS / sizeof *CONVERSIONS)

static Noeud *conversion(Analyse *a, Noeud *g) {
    if (g && g->type == N_NOM && g->article == ART_LES && (est_mot(cour(a), "jointes") || est_mot(cour(a), "joints"))
        && est_mot(voir(a, 1), "par")) {   /* « les couleurs jointes par « , » » (§ 13.9) */
        Noeud *n = noeud_creer(N_JOINDRE, g->ligne, g->colonne, g->debut);
        n->forme = est_mot(cour(a), "joints");
        a->i += 2;
        Noeud *sep = base(a);
        if (!sep) { noeud_liberer(n); noeud_liberer(g); return NULL; }
        noeud_ajouter(n, g);
        noeud_ajouter(n, sep);
        n->fin = sep->fin;
        g = n;
    }
    for (;;) {
        /* « le numéro AVS sans « . » » (2.64) : chaque occurrence retirée ; suivi d'un texte ou d'un nom avec son article,
         * pour qu'un « sans » au milieu d'un nom pas encore déclaré ne s'y méprenne pas */
        const Jeton *suite = voir(a, 1);
        if (g && est_mot(cour(a), "sans")
            && (suite->type == J_TEXTE || est_mot(suite, "le") || est_mot(suite, "la") || est_mot(suite, "les")
                || (suite->type == J_ELISION && strcmp(suite->valeur, "l") == 0) || suite->type == J_CROCHETS)) {
            Noeud *n = noeud_creer(N_SANS, g->ligne, g->colonne, g->debut);
            n->op_ligne = cour(a)->ligne;
            n->op_colonne = cour(a)->colonne;
            avancer(a);
            Noeud *x = base(a);
            if (!x) { noeud_liberer(n); noeud_liberer(g); return NULL; }
            noeud_ajouter(n, g);
            noeud_ajouter(n, x);
            n->fin = x->fin;
            g = n;
            continue;
        }
        if (g && (est_mot(cour(a), "triés") || est_mot(cour(a), "triées"))) {   /* § 13.12 */
            g = trier_apres(a, g);
            if (!g) return NULL;
            continue;
        }
        if (g && (est_mot(cour(a), "après") || est_mot(cour(a), "avant"))
            && (suite->type == J_TEXTE || est_mot(suite, "le") || est_mot(suite, "la")
                || (suite->type == J_ELISION && strcmp(suite->valeur, "l") == 0) || suite->type == J_CROCHETS)) {
            /* « la réponse après « FA » avant « ; » » (§ 4.6) : la première occurrence ; se lie comme « sans » */
            Noeud *n = noeud_creer(N_EXTRAIRE, g->ligne, g->colonne, g->debut);
            n->forme = est_mot(cour(a), "après") ? 7 : 8;
            n->op_ligne = cour(a)->ligne;
            n->op_colonne = cour(a)->colonne;
            avancer(a);
            Noeud *x = base(a);
            if (!x) { noeud_liberer(n); noeud_liberer(g); return NULL; }
            noeud_ajouter(n, g);
            noeud_ajouter(n, x);
            n->fin = x->fin;
            g = n;
            continue;
        }
        if (g && est_mot(cour(a), "en") && est_mot(voir(a, 1), "remplaçant")) {
            /* « la transcription en remplaçant « Hotel » par « H » » (2.81) : chaque occurrence, de gauche à droite ;
             * se lie comme « sans », à la valeur qui précède, et se répète */
            Noeud *n = noeud_creer(N_REMPLACER, g->ligne, g->colonne, g->debut);
            n->op_ligne = cour(a)->ligne;
            n->op_colonne = cour(a)->colonne;
            avancer(a);
            avancer(a);
            Noeud *x = base(a);
            if (!x) { noeud_liberer(n); noeud_liberer(g); return NULL; }
            if (!est_mot(cour(a), "par")) {
                noeud_liberer(x);
                noeud_liberer(n);
                noeud_liberer(g);
                return erreur(a, cour(a), grym_dupliquer("« par » attendu : « t en remplaçant « a » par « b » »."));
            }
            avancer(a);
            Noeud *y = base(a);
            if (!y) { noeud_liberer(x); noeud_liberer(n); noeud_liberer(g); return NULL; }
            noeud_ajouter(n, g);
            noeud_ajouter(n, x);
            noeud_ajouter(n, y);
            n->fin = y->fin;
            g = n;
            continue;
        }
        if (!g || !est_mot(cour(a), "en")) break;
        size_t trouve = NB_CONVERSIONS, mots = 0;
        for (size_t k = 0; k < NB_CONVERSIONS; k++) {
            size_t nb = 1, ok = 1;
            const char *p = CONVERSIONS[k];
            for (const char *q = p; *q; q++) nb += *q == ' ';
            for (size_t w = 0; w < nb && ok; w++) {
                const char *e = strchr(p, ' ');
                size_t l = e ? (size_t)(e - p) : strlen(p);
                const Jeton *j = voir(a, (int)(w + 1));
                ok = j->type == J_MOT && j->valeur && strlen(j->valeur) == l && strncmp(j->valeur, p, l) == 0;
                p = e ? e + 1 : p + l;
            }
            if (ok && (trouve == NB_CONVERSIONS || nb > mots)) { trouve = k; mots = nb; }   /* la plus longue : « date locale » */
        }
        if (trouve == NB_CONVERSIONS) break;
        Noeud *n = noeud_creer(N_CONVERSION, g->ligne, g->colonne, g->debut);
        n->texte2 = grym_dupliquer(CONVERSIONS[trouve]);
        n->entier = (int)trouve;
        n->op_ligne = cour(a)->ligne;
        n->op_colonne = cour(a)->colonne;
        noeud_ajouter(n, g);
        a->i += mots;
        n->fin = fin_jeton(cour(a));
        avancer(a);
        g = n;
    }
    return g;
}

/* puissance = base [ "^" unaire ]  (associative à droite, § 3.1) */
static Noeud *puissance(Analyse *a) {
    Noeud *g = conversion(a, base(a));
    if (!g) return NULL;
    attendre(a, A_OP_PUISS);
    if (cour(a)->type != J_PUISSANCE) return g;
    if (++a->profondeur > PROFONDEUR_MAX) {
        noeud_liberer(g);
        return erreur(a, cour(a), grym_dupliquer("Expression trop imbriquée."));
    }
    Jeton *top = cour(a);
    avancer(a);
    Noeud *d = unaire(a);
    a->profondeur--;
    if (!d) { noeud_liberer(g); return NULL; }
    return operation('^', top, g, d);
}

/* unaire = "−" unaire | puissance   (−2 ^ 2 vaut −4) */
static Noeud *unaire(Analyse *a) {
    Jeton *t = cour(a);
    attendre(a, A_VALEUR);
    if (t->type != J_MOINS) return puissance(a);
    if (++a->profondeur > PROFONDEUR_MAX)
        return erreur(a, t, grym_dupliquer("Expression trop imbriquée."));
    avancer(a);
    Noeud *x = unaire(a);
    a->profondeur--;
    if (!x) return NULL;
    Noeud *n = noeud_creer(N_NEGATION, t->ligne, t->colonne, t->debut);
    noeud_ajouter(n, x);
    n->fin = x->fin;
    return n;
}

/* terme = unaire { ( "×" | "÷" ) unaire } */
/* Une chaîne trop longue est refusée dès sa construction, avant qu'un parcours récursif n'épuise la pile. */
static Noeud *borner(Analyse *a, Noeud *g, const Jeton *t) {
    if (!g || g->hauteur <= HAUTEUR_MAX) return g;
    noeud_liberer(g);
    return erreur(a, t, grym_formater("Expression trop longue : plus de %d opérations enchaînées. Découpe-la en "
                                      "plusieurs phrases, avec des valeurs intermédiaires.", HAUTEUR_MAX));
}

static Noeud *terme(Analyse *a) {
    Noeud *g = unaire(a);
    while (g) {
        attendre(a, A_OP_MUL);
        if (cour(a)->type != J_FOIS && cour(a)->type != J_DIVISE) break;
        char op = cour(a)->type == J_FOIS ? '*' : '/';
        Jeton *top = cour(a);
        avancer(a);
        Noeud *d = unaire(a);
        if (!d) { noeud_liberer(g); return NULL; }
        g = borner(a, operation(op, top, g, d), top);
    }
    return g;
}

/* Les unités d'une durée (§ 14.2) : « d + 3 mois ». nombre : 0 singulier, 1 pluriel, 2 invariable ; le singulier
 * précède son pluriel. */
static const struct { const char *mot; char unite; int nombre; } UNITES[] = {
    { "jour", 'j', 0 }, { "jours", 'j', 1 }, { "semaine", 's', 0 }, { "semaines", 's', 1 }, { "mois", 'm', 2 },
    { "an", 'a', 0 }, { "ans", 'a', 1 }, { "année", 'a', 0 }, { "années", 'a', 1 },
    { "minute", 'n', 0 }, { "minutes", 'n', 1 }, { "heure", 'h', 0 }, { "heures", 'h', 1 } };   /* § 14.7 */
#define NB_UNITES (sizeof UNITES / sizeof *UNITES)

static int unite_de(const Jeton *t) {
    for (size_t k = 0; k < NB_UNITES; k++) if (est_mot(t, UNITES[k].mot)) return (int)k;
    return -1;
}

/* « 3 mois » après le terme q, s'il est suivi d'une unité ; sinon q tel quel. L'unité s'accorde avec un nombre
 * écrit : « 1 an », « 2 ans », « 0 jour » ; « mois » ne change pas. */
static Noeud *duree(Analyse *a, Noeud *q) {
    for (size_t k = 0; k < NB_UNITES; k++) attendre_mot(a, a->i, UNITES[k].mot, strlen(UNITES[k].mot));
    int k = unite_de(cour(a));
    if (k < 0) return q;
    Jeton *t = cour(a);
    if (q->type == N_NOMBRE && UNITES[k].nombre != 2) {
        long entier = strtol(q->texte, NULL, 10);   /* forme canonique : chiffres, point décimal */
        int singulier = entier < 2;
        if (singulier != (UNITES[k].nombre == 0)) {
            Decimal d = dec_depuis_canonique(q->texte);
            char *x = dec_afficher(&d);
            dec_liberer(&d);
            char *m = grym_formater("Accord : « %s %s ».", x, UNITES[singulier ? k - 1 : k + 1].mot);
            free(x);
            noeud_liberer(q);
            return erreur(a, t, m);
        }
    }
    avancer(a);
    Noeud *n = noeud_creer(N_DUREE, q->ligne, q->colonne, q->debut);
    n->op = UNITES[k].unite;
    n->texte = grym_dupliquer(UNITES[k].mot);
    n->op_ligne = t->ligne;
    n->op_colonne = t->colonne;
    noeud_ajouter(n, q);
    n->fin = fin_jeton(t);
    return n;
}

/* expression = terme { ( "+" | "−" ) terme [ unité ] } */
static Noeud *cadrer(Analyse *a, Noeud *g);

/* Expression sans la largeur finale : « sur » ne se cadre pas lui-même. */
/* « l'objet du courriel reçu », « le courriel reçu » (3.65) : 1 si la phrase est la sienne (*n, ou NULL sur une erreur),
 * 0 si elle ne l'est pas (un nom déclaré, un champ, d'autres mots). */
static int courriel_recu(Analyse *a, const Jeton *t, Noeud **n) {
    size_t s = a->i;
    const int article = est_mot(t, "le") || est_mot(t, "la") || est_mot(t, "les") || (t->type == J_ELISION && strcmp(t->valeur, "l") == 0);
    if (a->article_force == ART_AUCUN) {
        if (!article) return 0;
        s++;
    }
    int partie = -1;
    size_t r = s;
    for (int q = 0; q < COURRIEL_PARTIES && partie < 0; q++) {
        const size_t f = mots_en(a, s, PARTIES_COURRIEL[q]);
        if (f && mots_en(a, f, "du courriel reçu")) { partie = q; r = f + 3; }
    }
    int expediteur = 0, seul = 0;
    if (partie < 0) {
        const size_t f = mots_en(a, s, "expéditeur");
        if (f && mots_en(a, f, "du courriel reçu")) { expediteur = 1; r = f + 3; }
        else if (mots_en(a, s, "courriel reçu")) { seul = 1; r = s + 2; }
        else return 0;
    }
    /* un nom déclaré ou un champ l'emporte */
    const Classe *ed = a->dont ? classe_de(a->portee, a->dont) : NULL;
    Genre g;
    if (visible(a, "courriel reçu") || (ed && classe_champ(a->portee, ed, "courriel reçu", &g, NULL))) return 0;
    if (seul && (complement_de(a, r) || est_mot(&a->j[r], "des"))) return 0;
    *n = NULL;
    if (a->echeance != 9) {
        erreur(a, t, grym_dupliquer("« le courriel reçu » ne vaut que dans « Quand un courriel arrive dans … : »."));
        return 1;
    }
    if (expediteur) {
        erreur(a, t, grym_dupliquer("L'expéditeur d'un courriel n'est pas prouvé : écris « l'expéditeur annoncé du courriel reçu »."));
        return 1;
    }
    if (seul) {
        erreur(a, t, grym_dupliquer("« le courriel reçu » se lit par ses parties : l'expéditeur annoncé, l'objet, le texte, la date, "
                                    "l'heure, l'identifiant, les pièces jointes."));
        return 1;
    }
    Noeud *x = noeud_creer(N_COURRIEL_RECU, t->ligne, t->colonne, t->debut);
    x->forme = partie;
    x->texte = grym_dupliquer(PARTIES_COURRIEL[partie]);
    a->article_force = ART_AUCUN;
    a->i = r;
    x->fin = fin_jeton(&a->j[a->i - 1]);
    *n = x;
    return 1;
}

static Noeud *expression_simple(Analyse *a) {
    Noeud *g = terme(a);
    if (g && !a->duree_permise && unite_de(cour(a)) >= 0) {
        char *m = grym_dupliquer("Une durée ne se range pas seule : elle s'ajoute à une date ou s'en retire, "
                                 "« d + 3 mois », « d − 1 an ».");
        noeud_liberer(g);
        return erreur(a, cour(a), m);
    }
    while (g) {
        attendre(a, A_OP_ADD);
        if (cour(a)->type != J_PLUS && cour(a)->type != J_MOINS) break;
        char op = cour(a)->type == J_PLUS ? '+' : '-';
        Jeton *top = cour(a);
        avancer(a);
        Noeud *d = terme(a);
        if (d) d = duree(a, d);
        if (!d) { noeud_liberer(g); return NULL; }
        g = borner(a, operation(op, top, g, d), top);
    }
    return g;
}

static Noeud *coller(Analyse *a, Noeud *g);

static Noeud *expression(Analyse *a) {
    return coller(a, cadrer(a, expression_simple(a)));
}

/* Un morceau d'assemblage : « de x », « que x » (élision selon la valeur), ou une valeur cadrée (§ 4.4). */
static Noeud *morceau(Analyse *a) {
    Jeton *t = cour(a);
    if (est_mot(t, "de") || est_mot(t, "que")) {
        avancer(a);
        Noeud *x = cadrer(a, expression_simple(a));
        if (!x) return NULL;
        Noeud *n = noeud_creer(N_ELISION, t->ligne, t->colonne, t->debut);
        n->op = est_mot(t, "que") ? 'q' : 'd';
        noeud_ajouter(n, x);
        n->fin = x->fin;
        return n;
    }
    return cadrer(a, expression_simple(a));
}

/* « a suivi de b suivi de c » : un texte, sans espace (§ 4.4). */
static Noeud *coller(Analyse *a, Noeud *g) {
    while (g) {
        attendre_mot(a, a->i, "suivi de", 8);
        if (!est_mot(cour(a), "suivi")) break;
        Jeton *ts = cour(a), *p = voir(a, 1);
        if (!de_ou_d(p) && !est_mot(p, "du")) {
            noeud_liberer(g);
            return erreur(a, p, grym_dupliquer("« suivi » attend « de » : « a suivi de b »."));
        }
        avancer(a);
        avancer(a);
        if (est_mot(p, "du")) { a->article_force = ART_LE; a->jeton_force = p; }
        Noeud *d = est_mot(p, "du") ? cadrer(a, expression_simple(a)) : morceau(a);
        a->article_force = ART_AUCUN;
        if (!d) { noeud_liberer(g); return NULL; }
        Noeud *n = noeud_creer(N_COLLAGE, g->ligne, g->colonne, g->debut);
        n->op_ligne = ts->ligne;
        n->op_colonne = ts->colonne;
        noeud_ajouter(n, g);
        noeud_ajouter(n, d);
        n->fin = d->fin;
        g = borner(a, n, ts);
    }
    return g;
}

/* « … sur 20 », « … sur 20 à droite » (§ 4.2) : une largeur collée à la valeur. */
static Noeud *cadrer(Analyse *a, Noeud *g) {
    if (!g) return NULL;
    attendre_mot(a, a->i, "sur", 3);
    if (est_mot(cour(a), "sur")) {
        const Jeton *tsur = cour(a);
        avancer(a);
        Noeud *largeur = expression_simple(a);   /* « sur l + 1 » : la largeur se calcule */
        if (!largeur) { noeud_liberer(g); return NULL; }
        Noeud *n = noeud_creer(N_CADRE, g->ligne, g->colonne, g->debut);
        noeud_ajouter(n, g);
        noeud_ajouter(n, largeur);
        n->fin = largeur->fin;
        n->op_ligne = tsur->ligne;
        n->op_colonne = tsur->colonne;
        attendre_mot(a, a->i, "à gauche", 8);
        attendre_mot(a, a->i, "à droite", 8);
        if (est_mot(cour(a), "à") && (est_mot(voir(a, 1), "gauche") || est_mot(voir(a, 1), "droite"))) {
            n->forme = est_mot(voir(a, 1), "droite") ? 2 : 1;
            avancer(a);
            n->fin = fin_jeton(cour(a));
            avancer(a);
        }
        g = n;
    } else if (est_mot(cour(a), "à") && (est_mot(voir(a, 1), "gauche") || est_mot(voir(a, 1), "droite"))) {
        noeud_liberer(g);
        return erreur(a, cour(a), grym_dupliquer("« à gauche » et « à droite » suivent une largeur : "
                                                 "« le nom sur 20 à droite »."));
    }
    return g;
}

/* ---------------------------------------------------------------- */
/* Phrases (§ 2, § 4, § 5)                                          */
/* ---------------------------------------------------------------- */

/* ---------------------------------------------------------------- */
/* Conditions (§ 5)                                                 */
/* ---------------------------------------------------------------- */

static Noeud *nom_expression(Analyse *a);
/* Un ensemble visible nommé à partir de l'index k (§ 13.9) : « couleurs » dans « les couleurs » ; *fin : sa fin. */
static Symbole *ensemble_en(Analyse *a, size_t k, size_t *fin) {
    if (k >= a->n) return NULL;
    if (a->j[k].type == J_CROCHETS) {
        Symbole *s = visible(a, a->j[k].valeur);
        if (s && s->ensemble) { *fin = k + 1; return s; }
        return NULL;
    }
    size_t f = k;
    while (f < a->n && mot_de_nom(a, f)) f++;
    for (size_t q = f; q > k; q--) {
        char *c = cle(a, k, q);
        Symbole *s = visible(a, c);
        free(c);
        if (s && s->ensemble) { *fin = q; return s; }
    }
    return NULL;
}

/* Une table visible nommée à partir de l'index k (§ 13.11) : « tarifs » dans « les tarifs » ; *fin : sa fin. */
static Symbole *table_en(Analyse *a, size_t k, size_t *fin) {
    if (k >= a->n) return NULL;
    if (a->j[k].type == J_CROCHETS) {
        Symbole *s = visible(a, a->j[k].valeur);
        if (s && s->table) { *fin = k + 1; return s; }
        return NULL;
    }
    size_t f = k;
    while (f < a->n && mot_de_nom(a, f)) f++;
    for (size_t q = f; q > k; q--) {
        char *c = cle(a, k, q);
        Symbole *s = visible(a, c);
        free(c);
        if (s && s->table) { *fin = q; return s; }
    }
    return NULL;
}

/* « clés des tarifs », « valeurs des tarifs » à partir de l'index k : les clés ou les valeurs d'une table (§ 13.11). */
static int liste_de_table_en(Analyse *a, size_t k) {
    size_t fe;
    return k + 2 < a->n && (est_mot(&a->j[k], "clés") || est_mot(&a->j[k], "valeurs")) && est_mot(&a->j[k + 1], "des")
           && table_en(a, k + 2, &fe);
}

/* « les couleurs » : le nom d'un ensemble, avec son article (§ 13.9) ; « les clés des tarifs » (§ 13.11). */
static Noeud *nom_ensemble(Analyse *a) {
    const Jeton *t = cour(a);
    if (liste_de_table_en(a, a->i + 1)) {
        Noeud *n = noeud_creer(N_TABLE_LISTE, t->ligne, t->colonne, t->debut);
        n->forme = est_mot(voir(a, 1), "valeurs");
        a->i += 2;   /* les clés */
        Noeud *x = nom_ensemble(a);   /* « des tarifs » : « des » tient lieu de « les » */
        if (!x) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        n->fin = x->fin;
        return n;
    }
    avancer(a);   /* les */
    Noeud *n = nom_expression(a);
    if (!n) return NULL;
    if (n->type == N_NOM) {
        n->article = ART_LES;
        n->ligne = t->ligne;
        n->colonne = t->colonne;
        n->debut = t->debut;
    }
    return n;
}

static Noeud *valeur(Analyse *a);

/* Une expression purement arithmétique n'est jamais vraie ni fausse. */
static int est_arithmetique(const Noeud *n) {
    switch (n->type) {
    case N_NOMBRE: case N_OPERATION: case N_NEGATION: case N_TEXTE: case N_COLLAGE: case N_ELISION:
        return 1;
    case N_GROUPE:
        return est_arithmetique(n->enfants[0]);
    default:
        return 0;
    }
}

/* Un nom peut contenir un booléen : il reste acceptable comme condition. */
static int peut_etre_condition(const Noeud *n) {
    return !est_arithmetique(n);
}

typedef struct {
    const char *m, *f;   /* forme masculine, forme féminine */
    char op;
    char complement;     /* 0 : aucun ; 'a' : à ; 'd' : de ; 'c' : à, ou « ou égal à » */
} Relation;

static const Relation RELATIONS[] = {
    { "égal",      "égale",      '=', 'a' },
    { "différent", "différente", '!', 'd' },
    { "inférieur", "inférieure", '<', 'c' },
    { "supérieur", "supérieure", '>', 'c' },
    { "positif",   "positive",   'P', 0 },
    { "négatif",   "négative",   'N', 0 },
    { "nul",       "nulle",      '0', 0 },
    { "vrai",      "vraie",      'V', 0 },
    { "faux",      "fausse",     'F', 0 },
    { "absent",    "absente",    'A', 0 },   /* champ facultatif sans valeur (§ 16.9) */
    { "présent",   "présente",   'R', 0 },
};
#define NB_RELATIONS (sizeof RELATIONS / sizeof *RELATIONS)

/* Suites possibles après « est » : les tournures, accordées au genre du sujet. */
static void attendre_relations(Analyse *a, Genre g) {
    for (size_t k = 0; k < NB_RELATIONS; k++) {
        const char *mot = g == GENRE_FEMININ ? RELATIONS[k].f : RELATIONS[k].m;
        char *t;
        switch (RELATIONS[k].complement) {
        case 'a': t = grym_formater("%s à", mot); break;
        case 'd': t = grym_formater("%s de", mot); break;
        case 'c':
            t = grym_formater("%s à", mot);
            attendre_mot(a, a->i, t, strlen(t));
            free(t);
            t = grym_formater("%s ou %s à", mot, g == GENRE_FEMININ ? "égale" : "égal");
            break;
        default:  t = grym_dupliquer(mot); break;
        }
        attendre_mot(a, a->i, t, strlen(t));
        free(t);
    }
}

/* Accord de l'adjectif avec un nom de genre connu ; un genre libre se fixe ici. */
static int accorder(Analyse *a, Symbole *s, Genre g, const Jeton *t, const char *forme_juste) {
    if (!s) return 1;
    if (s->genre == GENRE_LIBRE) {
        s->genre = g;
        s->ligne_genre = t->ligne;
        return 1;
    }
    if (s->genre != g) {
        erreur(a, t, grym_formater("« %s » est %s (déclaré ligne %d) : écris « %s ».", s->nom,
                                   s->genre == GENRE_MASCULIN ? "masculin" : "féminin",
                                   s->ligne_genre, forme_juste));
        return 0;
    }
    return 1;
}

/* « à » ou « au » (à le) ; « de », « d' » ou « du » (de le). */
static int complement(Analyse *a, char quoi) {
    const char *simple = quoi == 'a' ? "à" : "de";
    const char *contracte = quoi == 'a' ? "au" : "du";
    attendre_mot(a, a->i, simple, strlen(simple));
    attendre_mot(a, a->i, contracte, strlen(contracte));
    Jeton *t = cour(a);
    if (est_mot(t, simple) || (quoi == 'd' && t->type == J_ELISION && strcmp(t->valeur, "d") == 0)) {
        avancer(a);
        if (est_mot(cour(a), "le")) {
            erreur(a, t, grym_formater("« %s le » s'écrit « %s ».", simple, contracte));
            return 0;
        }
        return 1;
    }
    if (est_mot(t, contracte)) {
        avancer(a);
        a->article_force = ART_LE;
        a->jeton_force = t;
        return 1;
    }
    erreur_inattendu(a, t);
    return 0;
}

/* Ce qui suit « est » ou « n'est pas » (§ 5.1). */
static Noeud *relation(Analyse *a, Noeud *sujet, int negation, const Jeton *test) {
    if (!a->dont && a->portee->nb_adjectifs) {   /* « Si f est impayée » (3.28) : la base répond, avec la définition */
        const char *ty = type_statique(sujet);
        const Classe *ce = ty && !type_de_base(ty) ? classe_de(a->portee, ty) : NULL;
        size_t apres;
        int pl = 0;
        const AdjectifConnu *ad = adjectif_en(a, a->i, ce, &apres, &pl);
        if (!ad && ty && type_de_base(ty) && adjectif_en(a, a->i, NULL, &apres, &pl)) {   /* « x est impayée », x un nombre */
            const AdjectifConnu *x = adjectif_en(a, a->i, NULL, &apres, &pl);
            const Classe *cx = classe_de(a->portee, x->entite);
            noeud_liberer(sujet);
            return erreur(a, cour(a), grym_formater("« %s » se dit d'un%s %s, pas d'une valeur (%s).", x->forme,
                                                    cx && cx->genre == GENRE_FEMININ ? "e" : "", x->entite, ty));
        }
        if (ad && !ce) {   /* un sujet sans type connu : l'adjectif d'une seule entité suffit */
            size_t a2;
            int p2;
            for (size_t i = 0; i < a->portee->nb_adjectifs; i++) {
                const AdjectifConnu *x = &a->portee->adjectifs[i];
                if (x != ad && strcmp(x->forme, ad->forme) == 0 && adjectif_en(a, a->i, classe_de(a->portee, x->entite), &a2, &p2)) {
                    noeud_liberer(sujet);
                    return erreur(a, cour(a), grym_formater("« %s » se dit de plusieurs entités : de quelle sorte d'objet s'agit-il ?", ad->forme));
                }
            }
        }
        if (ad) {
            if (pl) { noeud_liberer(sujet); return erreur(a, cour(a), grym_formater("Accord : « est %s ».", ad->forme)); }
            Noeud *n = noeud_creer(N_ADJECTIF, sujet->ligne, sujet->colonne, sujet->debut);
            n->texte = grym_dupliquer(ad->forme);
            n->texte2 = grym_dupliquer(ad->entite);
            n->forme = 1;
            n->negation = negation;
            n->op_ligne = test->ligne;
            n->op_colonne = test->colonne;
            noeud_ajouter(n, sujet);
            n->fin = fin_jeton(&a->j[apres - 1]);
            a->i = apres;
            return n;
        }
    }
    Symbole *s = sujet->type == N_NOM ? visible(a, sujet->texte) : NULL;
    attendre_relations(a, s ? s->genre : GENRE_LIBRE);
    Jeton *t = cour(a);
    const Relation *r = NULL;
    Genre g = GENRE_MASCULIN;
    for (size_t k = 0; k < NB_RELATIONS && !r; k++) {
        if (est_mot(t, RELATIONS[k].m)) { r = &RELATIONS[k]; g = GENRE_MASCULIN; }
        else if (est_mot(t, RELATIONS[k].f)) { r = &RELATIONS[k]; g = GENRE_FEMININ; }
    }
    if (a->dont) attendre_mot(a, a->i, "parmi les", 9);
    size_t fe;
    if (!r && est_mot(t, "parmi") && est_mot(voir(a, 1), "les") && !liste_de_table_en(a, a->i + 2) && table_en(a, a->i + 2, &fe)) {
        const Jeton *x = voir(a, 2);   /* « parmi les tarifs » : une table n'est pas un ensemble (§ 13.11) */
        char *nt = x->type == J_CROCHETS ? grym_dupliquer(x->valeur) : cle(a, a->i + 2, fe);
        noeud_liberer(sujet);
        Noeud *e = erreur(a, x, grym_formater("« %s » est une table : « parmi les clés des %s ».", nt, nt));
        free(nt);
        return e;
    }
    if (!r && est_mot(t, "parmi") && est_mot(voir(a, 1), "les") && (liste_de_table_en(a, a->i + 2) || ensemble_en(a, a->i + 2, &fe))) {
        /* « m est parmi les élus » (§ 13.9) */
        avancer(a);
        Noeud *e = nom_ensemble(a);
        if (!e) { noeud_liberer(sujet); return NULL; }
        Noeud *n = noeud_creer(N_COMPARAISON, sujet->ligne, sujet->colonne, sujet->debut);
        n->op = 'm';
        n->negation = negation;
        n->op_ligne = t->ligne;
        n->op_colonne = t->colonne;
        noeud_ajouter(n, sujet);
        noeud_ajouter(n, e);
        n->fin = e->fin;
        return n;
    }
    if (!r && est_mot(t, "parmi") && !a->dont && est_mot(voir(a, 1), "les")) {
        /* hors d'un « dont » (3.19) : « Si baroque est parmi les genres de o » (le champ multiple, § 16.13), « Si o est
         * parmi les œuvres de baroque » (la relation inverse, § 16.10), « Si « deux » est parmi les lignes de t » (une
         * liste calculée, § 13.10). La droite est une recherche de forme 8 (la liste des objets liés), ou l'expression. */
        size_t de = 0, de2 = 0;
        const char *champ = NULL, *sg = NULL;
        Classe *e = multiple_de(a, a->i + 2, 1, &de, &champ, &sg);
        if (a->echec) { noeud_liberer(sujet); return NULL; }
        Classe *ent = e ? entite_de(a, a->i + 2, 1, &de2) : NULL;
        if (e && ent && !(ent == e && de2 == de)) e = NULL;   /* « les œuvres de … » : l'entité l'emporte, comme au § 16.10 */
        Noeud *droite = NULL;
        if (e) {
            char *garde = grym_dupliquer(champ);
            Noeud *objet = objet_de(a, NULL, de);
            if (objet) droite = chercher(a, t, e, 0, 0, objet);
            if (droite) { droite->forme = 8; droite->op = 'M'; droite->texte3 = garde; } else free(garde);
        } else if ((e = entite_de(a, a->i + 2, 1, &de)) != NULL) {
            Noeud *objet = objet_de(a, e, de);
            if (objet) droite = chercher(a, t, e, 0, 0, objet);
            if (droite) { droite->forme = 8; droite->op = 'I'; }
        } else {
            {   /* « parmi les amis », sans « de … » : un champ multiple sans son objet */
                size_t d = a->i + 2, f = d;
                if (d < a->n && a->j[d].type == J_CROCHETS) f = d + 1;
                else while (f < a->n && mot_de_nom(a, f)) f++;
                for (size_t q = f; q > d; q--) {
                    char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, q);
                    const char *type = NULL, *pl = NULL;
                    const int connu = multiple_connu(a->portee, nom, 0, &type, &pl) && !visible(a, nom);
                    free(nom);
                    if (connu) {
                        noeud_liberer(sujet);
                        return erreur(a, &a->j[d], grym_formater("« %s » est un champ multiple : de quel objet ? « est parmi les %s de p ».", pl, pl));
                    }
                }
            }
            avancer(a);   /* parmi : « les lignes de t », « les documents sortis »… lus comme une expression */
            droite = base(a);
        }
        if (!droite) { noeud_liberer(sujet); return NULL; }
        Noeud *n = noeud_creer(N_COMPARAISON, sujet->ligne, sujet->colonne, sujet->debut);
        n->op = 'm';
        n->negation = negation;
        n->op_ligne = t->ligne;
        n->op_colonne = t->colonne;
        noeud_ajouter(n, sujet);
        noeud_ajouter(n, droite);
        n->fin = droite->fin;
        return n;
    }
    if (!r && est_mot(t, "parmi")) {
        /* « dont baroque est parmi les genres » (§ 16.13) */
        const Classe *e = a->dont ? classe_de(a->portee, a->dont) : NULL;
        if (!e) {
            noeud_liberer(sujet);
            return erreur(a, t, grym_dupliquer("« parmi » ne s'emploie encore que dans une condition « dont » : "
                                               "« Pour chaque œuvre conservée dont baroque est parmi les genres »."));
        }
        if (sujet->type == N_CHAMP_DONT || contient_champ_dont(sujet)) {
            noeud_liberer(sujet);
            return erreur(a, t, grym_dupliquer("Deux champs ne se comparent pas entre eux : « dont baroque est parmi "
                                               "les genres » compare une valeur à un champ multiple."));
        }
        avancer(a);
        if (!est_mot(cour(a), "les")) { noeud_liberer(sujet); return erreur_inattendu(a, cour(a)); }
        avancer(a);
        size_t d = a->i, f = d;
        if (a->j[d].type == J_CROCHETS) f = d + 1;
        else while (f < a->n && mot_de_nom(a, f)) f++;
        char *champ = NULL;
        size_t k;
        for (k = f; k > d; k--) {
            char *c = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
            if (classe_multiple(a->portee, e, c, NULL, NULL)) { champ = c; break; }
            free(c);
            if (a->j[d].type == J_CROCHETS) break;
        }
        if (!champ) {
            for (const Classe *c = e; c; c = c->parent ? classe_de(a->portee, c->parent) : NULL)
                for (size_t q = 0; q < c->nb_multiples; q++) attendre_mot(a, d, c->multiples[q], strlen(c->multiples[q]));
            noeud_liberer(sujet);
            return erreur(a, &a->j[d], grym_formater("Champ multiple %s %s attendu après « parmi les ».",
                                                      e->genre == GENRE_FEMININ ? "de la" : "du", e->nom));
        }
        Noeud *nc = noeud_creer(N_CHAMP_DONT, a->j[d].ligne, a->j[d].colonne, a->j[d].debut);
        nc->texte = champ;
        nc->fin = fin_jeton(&a->j[k - 1]);
        a->i = k;
        Noeud *n = noeud_creer(N_COMPARAISON, sujet->ligne, sujet->colonne, sujet->debut);
        n->op = 'p';
        n->negation = negation;
        n->op_ligne = test->ligne;
        n->op_colonne = test->colonne;
        noeud_ajouter(n, nc);
        noeud_ajouter(n, sujet);
        n->fin = nc->fin;
        return n;
    }
    if (!r && a->dont && sujet->type != N_CHAMP_DONT && article_de(cour(a)) != ART_AUCUN) {
        /* « dont brel est l'auteur » : la relation renversée, pour dire quel lien (§ 16.10) */
        Noeud *champ = nom_expression(a);
        if (!champ) { noeud_liberer(sujet); return NULL; }
        if (champ->type != N_CHAMP_DONT) {
            noeud_liberer(champ);
            noeud_liberer(sujet);
            return erreur(a, t, grym_dupliquer("Champ attendu : « dont brel est l'auteur »."));
        }
        Noeud *n = noeud_creer(N_COMPARAISON, sujet->ligne, sujet->colonne, sujet->debut);
        n->op = '=';
        n->forme = 4;   /* renversée : réimprimée « brel est l'auteur » */
        n->negation = negation;
        n->op_ligne = test->ligne;
        n->op_colonne = test->colonne;
        noeud_ajouter(n, champ);
        noeud_ajouter(n, sujet);
        n->fin = champ->fin;
        return n;
    }
    if (!r && a->dont && sujet->type == N_CHAMP_DONT) {
        /* « dont la licence est « A-12 » » : égalité (§ 16.4) */
        Noeud *droite = expression(a);
        if (!droite) { noeud_liberer(sujet); return NULL; }
        Noeud *n = noeud_creer(N_COMPARAISON, sujet->ligne, sujet->colonne, sujet->debut);
        n->op = '=';
        n->forme = 3;   /* « est valeur » : réimprimé tel quel */
        n->negation = negation;
        n->op_ligne = test->ligne;
        n->op_colonne = test->colonne;
        noeud_ajouter(n, sujet);
        noeud_ajouter(n, droite);
        n->fin = droite->fin;
        return n;
    }
    if (!r) { noeud_liberer(sujet); return erreur_inattendu(a, t); }

    char op = r->op, quoi = r->complement;
    const Jeton *adjectif = t;
    avancer(a);
    int ou_egal = 0;
    if (quoi == 'c') {
        quoi = 'a';
        attendre_mot(a, a->i, "ou", 2);
        if (est_mot(cour(a), "ou")) {
            avancer(a);
            Jeton *te = cour(a);
            Genre ge = est_mot(te, "égale") ? GENRE_FEMININ : GENRE_MASCULIN;
            const char *egal = g == GENRE_FEMININ ? "égale" : "égal";
            attendre_mot(a, a->i, egal, strlen(egal));
            if (!est_mot(te, "égal") && !est_mot(te, "égale")) {
                noeud_liberer(sujet);
                return erreur_inattendu(a, te);
            }
            if (ge != g && !te->synthetique) {
                noeud_liberer(sujet);
                return erreur(a, te, grym_formater("Accord : écris « %s ou %s ».",
                                                   g == GENRE_FEMININ ? r->f : r->m,
                                                   g == GENRE_FEMININ ? "égale" : "égal"));
            }
            avancer(a);
            ou_egal = 1;
            op = op == '<' ? 'l' : 'g';
        }
    }
    char *juste = ou_egal ? grym_formater("%s ou %s", g == GENRE_FEMININ ? r->m : r->f,
                                          g == GENRE_FEMININ ? "égal" : "égale")
                          : grym_dupliquer(g == GENRE_FEMININ ? r->m : r->f);
    /* Une tournure produite par la forme compacte n'a pas de genre écrit : pas d'accord à vérifier. */
    int ok = adjectif->synthetique ? 1 : accorder(a, s, g, adjectif, juste);
    free(juste);
    if (!ok) { noeud_liberer(sujet); return NULL; }

    Noeud *droite = NULL;
    if (quoi) {
        if (!complement(a, quoi)) { noeud_liberer(sujet); return NULL; }
        droite = expression(a);
        a->article_force = ART_AUCUN;
        if (!droite) { noeud_liberer(sujet); return NULL; }
    }
    Noeud *n = noeud_creer(N_COMPARAISON, sujet->ligne, sujet->colonne, sujet->debut);
    n->op = op;
    n->genre_appel = g == GENRE_FEMININ ? 2 : 1;   /* l'accord écrit, pour réimprimer « l'ordonnance ouverte est présente » */
    n->negation = negation;
    n->op_ligne = test->ligne;
    n->op_colonne = test->colonne;
    noeud_ajouter(n, sujet);
    if (droite) noeud_ajouter(n, droite);
    n->fin = droite ? droite->fin : fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* comparaison = expression [ comparateur expression | "est" relation | "n'est pas" relation ] */
/* 3.34 : la famille d'un type, pour comparer : N nombre (et année), D date, H heure, B vrai ou faux, T texte, O objet ;
 * 0 si l'analyse ne sait pas. */
static char famille_de_type(Analyse *a, const char *t) {
    if (!t) return 0;
    if (strcmp(t, "nombre") == 0 || strcmp(t, "nombre entier") == 0 || strcmp(t, "année") == 0) return 'N';
    if (strcmp(t, "date") == 0) return 'D';
    if (strcmp(t, "heure") == 0) return 'H';
    if (strcmp(t, "vrai ou faux") == 0) return 'B';
    if (type_textuel(t)) return 'T';
    const Classe *c = classe_de(a->portee, t);
    return c && !c->aptitude && strncmp(c->nom, "écran ", 7) != 0 ? 'O' : 0;
}

static const char *nom_de_famille(char f) {
    return f == 'N' ? "un nombre" : f == 'D' ? "une date" : f == 'H' ? "une heure" : f == 'B' ? "vrai ou faux"
         : f == 'T' ? "un texte" : "un objet";
}

/* 3.34 : une comparaison que l'exécution refuserait toujours, les deux types connus : deux familles différentes
 * (« Comparaison impossible entre un texte et un nombre. »), ou un ordre entre textes, vrais ou faux, objets. */
static void verifier_comparaison(Analyse *a, const Noeud *n) {
    if (a->echec || !n || n->type != N_COMPARAISON || n->nb_enfants != 2) return;
    if (!strchr("=!<>lg", n->op) || !n->op) return;
    if (contient_champ_dont(n)) return;   /* 3.35 : une condition « dont » a sa propre vérification (verifier_dont) */
    const char f1 = famille_de_type(a, type_deduit(a, n->enfants[0])), f2 = famille_de_type(a, type_deduit(a, n->enfants[1]));
    if (!f1 || !f2) return;
    const int ligne = n->op_ligne ? n->op_ligne : n->ligne, colonne = n->op_ligne ? n->op_colonne : n->colonne;
    if (f1 != f2)
        avertir(a, ligne, colonne, grym_formater("Ici, %s se compare à %s : à l'exécution, la comparaison sera impossible.",
                                                 nom_de_famille(f1), nom_de_famille(f2)));
    else if (strchr("<>lg", n->op) && (f1 == 'T' || f1 == 'B' || f1 == 'O'))
        avertir(a, ligne, colonne, grym_formater("Seuls des nombres, des dates ou des heures se comparent par ordre : ici, %s.",
                                                 f1 == 'T' ? "des textes" : f1 == 'B' ? "des vrai ou faux" : "des objets"));
}

static Noeud *comparaison_lue(Analyse *a);

static Noeud *comparaison(Analyse *a) {
    Noeud *n = comparaison_lue(a);
    verifier_comparaison(a, n);   /* 3.34 */
    return n;
}

static Noeud *comparaison_lue(Analyse *a) {
    Noeud *x = expression(a);
    if (!x) return NULL;
    attendre(a, A_COMPARAISON);
    Jeton *t = cour(a);
    char op = 0;
    if (x->type == N_FICHIER) {   /* « le fichier « x » existe », « n'existe pas » (3.115) : est-il sur le disque */
        const int neg = t->type == J_ELISION && strcmp(t->valeur, "n") == 0 && est_mot(voir(a, 1), "existe");
        attendre_mot(a, a->i, "existe", strlen("existe"));
        if (neg || est_mot(t, "existe")) {
            if (neg) {
                avancer(a);
                avancer(a);
                if (!est_mot(cour(a), "pas")) {
                    noeud_liberer(x);
                    return erreur(a, cour(a), grym_dupliquer("« n'existe » doit être suivi de « pas » : « Si le fichier « a.wav » n'existe pas, … »."));
                }
            }
            avancer(a);
            Noeud *n = noeud_creer(N_COMPARAISON, x->ligne, x->colonne, x->debut);
            n->op = 'E';
            n->negation = neg;
            n->op_ligne = t->ligne;
            n->op_colonne = t->colonne;
            noeud_ajouter(n, x);
            n->fin = x->fin;
            return n;
        }
    }
    switch (t->type) {
    case J_EGAL:      op = '='; break;
    case J_DIFFERENT: op = '!'; break;
    case J_INFERIEUR: op = '<'; break;
    case J_SUPERIEUR: op = '>'; break;
    case J_INF_EGAL:  op = 'l'; break;
    case J_SUP_EGAL:  op = 'g'; break;
    default: break;
    }
    if (op) {
        avancer(a);
        if ((op == '=' || op == '!') && (est_mot(cour(a), "vrai") || est_mot(cour(a), "faux"))) {
            /* « b = vrai » (3.44) : la tournure existe, « b est vrai » (§ 5.1) ; le message la donne */
            const char *mot = est_mot(cour(a), "vrai") ? "vrai" : "faux";
            const char *est = op == '=' ? "est" : "n'est pas";
            noeud_liberer(x);
            return erreur(a, cour(a), grym_formater("« %s %s » s'écrit « %s %s » : « Si le paiement %s %s, … » (§ 5.1).",
                                                    op == '=' ? "=" : "≠", mot, est, mot, est, mot));
        }
        Noeud *y = expression(a);
        if (!y) { noeud_liberer(x); return NULL; }
        Noeud *n = noeud_creer(N_COMPARAISON, x->ligne, x->colonne, x->debut);
        n->op = op;
        n->forme = 1;
        n->op_ligne = t->ligne;
        n->op_colonne = t->colonne;
        noeud_ajouter(n, x);
        noeud_ajouter(n, y);
        n->fin = y->fin;
        return n;
    }
    {
        /* « le nom contient « mül » », « commence par », « finit par », « ne contient pas » (§ 4.5) */
        size_t k = est_mot(t, "ne") ? 1 : 0;
        const char *tx = type_statique(x);
        if (tx && type_textuel(tx)) {   /* proposés après un texte seulement : ailleurs, ils encombreraient */
            attendre_mot(a, a->i, "contient", strlen("contient"));
            attendre_mot(a, a->i, "commence par", strlen("commence par"));
            attendre_mot(a, a->i, "finit par", strlen("finit par"));
            if (!k) attendre_mot(a, a->i, "correspond à", strlen("correspond à"));
        }
        if (!k && est_mot(t, "correspond")) {
            /* « le code de l'écran correspond au code du membre » : un mot de passe vérifié contre son empreinte (§ 16.1) */
            avancer(a);
            if (!complement(a, 'a')) { noeud_liberer(x); return NULL; }
            Noeud *y = expression(a);
            if (!y) { noeud_liberer(x); return NULL; }
            Noeud *n = noeud_creer(N_COMPARAISON, x->ligne, x->colonne, x->debut);
            n->op = 'k';
            n->op_ligne = t->ligne;
            n->op_colonne = t->colonne;
            noeud_ajouter(n, x);
            noeud_ajouter(n, y);
            n->fin = y->fin;
            return n;
        }
        const Jeton *v = voir(a, (int)k);
        char sens = est_mot(v, "contient") ? 'c' : est_mot(v, "commence") ? 'd' : est_mot(v, "finit") ? 'f' : 0;
        if (sens) {
            size_t q = k + 1;
            if (k) {
                attendre_mot(a, a->i + q, "pas", 3);
                if (!est_mot(voir(a, (int)q), "pas")) {
                    noeud_liberer(x);
                    return erreur(a, voir(a, (int)q), grym_formater("« ne %s » doit être suivi de « pas ».", v->valeur));
                }
                q++;
            }
            if (sens != 'c') {
                attendre_mot(a, a->i + q, "par", 3);
                if (!est_mot(voir(a, (int)q), "par")) {
                    noeud_liberer(x);
                    return erreur(a, voir(a, (int)q), grym_formater("« %s » se suit de « par » : « %s par « A » ».",
                                                                     v->valeur, v->valeur));
                }
                q++;
            }
            a->i += q;
            Noeud *y = expression(a);
            if (!y) { noeud_liberer(x); return NULL; }
            Noeud *n = noeud_creer(N_COMPARAISON, x->ligne, x->colonne, x->debut);
            n->op = sens;
            n->negation = (int)k;
            n->op_ligne = v->ligne;
            n->op_colonne = v->colonne;
            noeud_ajouter(n, x);
            noeud_ajouter(n, y);
            n->fin = y->fin;
            return n;
        }
    }
    if (est_mot(t, "est")) {
        avancer(a);
        return relation(a, x, 0, t);
    }
    if (t->type == J_ELISION && strcmp(t->valeur, "n") == 0 && est_mot(voir(a, 1), "est")) {
        avancer(a);
        avancer(a);
        attendre_mot(a, a->i, "pas", 3);
        if (!est_mot(cour(a), "pas")) {
            noeud_liberer(x);
            return erreur(a, cour(a), grym_dupliquer("« n'est » doit être suivi de « pas »."));
        }
        avancer(a);
        return relation(a, x, 1, t);
    }
    return x;
}

/* Une parenthèse ouvre-t-elle un groupe logique plutôt qu'un calcul ?
 * Oui si elle contient, à son premier niveau, une comparaison, « et » ou « ou ». Ce qui suit un « dont » appartient à
 * sa condition, jusqu'à la parenthèse fermante : « (le nombre de notes conservées dont la date ≥ d) + 1 » est un
 * calcul (avant le 20 octobre 2026, la comparaison du « dont » en faisait un groupe logique, et le « + » était refusé). */
static int groupe_logique(Analyse *a) {
    int profondeur = 0;
    /* « (_traduction « … » _avec a ; b) » de la forme compacte (3.163) : des parenthèses synthétiques autour d'un gabarit ;
     * le « et » de sa liste n'est pas celui d'une condition */
    if (a->i + 3 < a->n && a->j[a->i].type == J_PAR_OUV && a->j[a->i].synthetique && est_mot(&a->j[a->i + 1], "la")
        && est_mot(&a->j[a->i + 2], "traduction") && est_mot(&a->j[a->i + 3], "de"))
        return 0;
    for (size_t k = a->i; k < a->n; k++) {
        const Jeton *t = &a->j[k];
        if (t->type == J_PAR_OUV) profondeur++;
        else if (t->type == J_PAR_FERM) { if (--profondeur == 0) return 0; }
        else if (profondeur == 1 && est_mot(t, "dont")) return 0;
        else if (profondeur == 1 && est_mot(t, "et") && k + 1 < a->n
                 && (est_mot(t + 1, "de") || est_mot(t + 1, "du") || (t[1].type == J_ELISION && strcmp(t[1].valeur, "d") == 0)))
            continue;   /* « (la moyenne de 4 et de 6) » (3.47) : « et de » continue les arguments d'un calcul (§ 9.1) */
        else if (t->type == J_POINT || t->type == J_FIN || t->type == J_VIRGULE
                 || t->type == J_DEUX_POINTS) return 0;
        else if (profondeur == 1 &&
                 (est_mot(t, "est") || est_mot(t, "et") || est_mot(t, "ou") || est_mot(t, "vrai")
                  || est_mot(t, "contient") || est_mot(t, "commence") || est_mot(t, "finit")
                  || est_mot(t, "faux") || (t->type >= J_EGAL && t->type <= J_SUP_EGAL)
                  || (t->type == J_ELISION && strcmp(t->valeur, "n") == 0)))
            return 1;
    }
    return 0;
}

static Noeud *element_logique(Analyse *a) {
    Jeton *t = cour(a);
    attendre(a, A_BOOLEEN);
    if (est_mot(t, "vrai") || est_mot(t, "faux")) {
        Noeud *n = feuille(N_BOOLEEN, t);
        avancer(a);
        return n;
    }
    if (t->type == J_PAR_OUV && groupe_logique(a)) {
        if (++a->profondeur > PROFONDEUR_MAX)
            return erreur(a, t, grym_dupliquer("Expression trop imbriquée."));
        avancer(a);
        Noeud *v = valeur(a);
        a->profondeur--;
        if (!v) return NULL;
        attendre(a, A_PAR_FERM);
        if (cour(a)->type != J_PAR_FERM) {
            noeud_liberer(v);
            return erreur(a, cour(a), grym_formater(
                "Parenthèse fermante manquante : la parenthèse ouverte ligne %d, "
                "colonne %d n'est pas refermée.", t->ligne, t->colonne));
        }
        Noeud *g = noeud_creer(N_GROUPE, t->ligne, t->colonne, t->debut);
        noeud_ajouter(g, v);
        g->fin = fin_jeton(cour(a));
        avancer(a);
        return g;
    }
    return comparaison(a);
}

/* valeur = élément { ("et" | "ou") élément }, sans mélange de « et » et « ou » (§ 5.3). */
static Noeud *valeur(Analyse *a) {
    Noeud *g = element_logique(a);
    char mode = 0;
    while (g) {
        if (peut_etre_condition(g)) attendre(a, A_LOGIQUE);
        Jeton *t = cour(a);
        char op = est_mot(t, "et") ? 'e' : est_mot(t, "ou") ? 'o' : 0;
        if (!op) break;
        if (mode && op != mode) {
            noeud_liberer(g);
            return erreur(a, t, grym_dupliquer(
                "« et » et « ou » mélangés sans parenthèses : écris « (A et B) ou C » "
                "ou « A et (B ou C) » selon le sens voulu."));
        }
        mode = op;
        if (!peut_etre_condition(g)) {
            noeud_liberer(g);
            return erreur(a, t, grym_formater(
                "« %s » relie deux conditions : ce qui précède n'est ni vrai ni faux.",
                op == 'e' ? "et" : "ou"));
        }
        avancer(a);
        Noeud *d = element_logique(a);
        if (!d) { noeud_liberer(g); return NULL; }
        if (!peut_etre_condition(d)) {
            noeud_liberer(g);
            noeud_liberer(d);
            return erreur(a, t, grym_formater(
                "« %s » relie deux conditions : ce qui suit n'est ni vrai ni faux.",
                op == 'e' ? "et" : "ou"));
        }
        Noeud *n = noeud_creer(N_LOGIQUE, g->ligne, g->colonne, g->debut);
        n->op = op;
        n->op_ligne = t->ligne;
        n->op_colonne = t->colonne;
        noeud_ajouter(n, g);
        noeud_ajouter(n, d);
        n->fin = d->fin;
        g = borner(a, n, t);
    }
    return g;
}

/* ---------------------------------------------------------------- */
/* Phrases (§ 2, § 4, § 5)                                          */
/* ---------------------------------------------------------------- */

static int fin_phrase(Analyse *a, int avec_puis) {
    Jeton *t = cour(a);
    attendre(a, A_POINT | (avec_puis ? A_PUIS : 0));
    if (t->type == J_POINT) {
        avancer(a);
        return 1;
    }
    Jeton *prec = a->i > 0 ? &a->j[a->i - 1] : t;
    if (t->type == J_FIN || t->ligne > prec->ligne) {
        if (t->type == J_FIN && a->interactif) return 1;
        erreur_a(a, prec->ligne, prec->colonne + (int)prec->longueur,
                 grym_formater("Point final manquant (ligne %d).", prec->ligne));
        return 0;
    }
    erreur_inattendu(a, t);
    return 0;
}

static Noeud *phrase_expression(Analyse *a) {
    Jeton *t = cour(a);
    Noeud *e = valeur(a);
    if (!e) return NULL;
    if (!fin_phrase(a, 0)) { noeud_liberer(e); return NULL; }
    Noeud *n = noeud_creer(P_EXPRESSION, t->ligne, t->colonne, t->debut);
    noeud_ajouter(n, e);
    n->fin = e->fin;
    return n;
}

/* Une comparaison commence à ce jeton : un symbole (§ 1.6), « est » ou « n'est » (§ 5.1). Dans Afficher, le texte entre
 * guillemets qui le précède est alors le membre gauche d'une comparaison, pas un élément à lui seul (3.44). */
static int comparaison_suit(const Jeton *t) {
    switch (t->type) {
    case J_EGAL: case J_DIFFERENT: case J_INFERIEUR: case J_SUPERIEUR: case J_INF_EGAL: case J_SUP_EGAL: return 1;
    default: break;
    }
    return est_mot(t, "est") || (t->type == J_ELISION && strcmp(t->valeur, "n") == 0 && est_mot(t + 1, "est"));
}

/* affichage = "Afficher" élément { "puis" élément } [ "," "sans" "passer" "à" "la" "ligne" ] "." */
static Noeud *affichage(Analyse *a) {
    Jeton *t = cour(a);
    a->affichage_vu = 1;
    avancer(a);
    {   /* « Afficher la fiche de p. » (§ 20), sauf si « fiche » est un nom ou un champ déclaré */
        Jeton *p = voir(a, 2);
        Genre g;
        if (est_mot(cour(a), "la") && est_mot(voir(a, 1), "fiche") && (de_ou_d(p) || est_mot(p, "du"))
            && !visible(a, "fiche") && !champ_connu(a->portee, "fiche", &g)) {
            a->i += 3;
            if (est_mot(p, "du")) { a->article_force = ART_LE; a->jeton_force = p; }
            Noeud *x = expression(a);
            a->article_force = ART_AUCUN;
            if (!x) return NULL;
            if (!fin_phrase(a, 1)) { noeud_liberer(x); return NULL; }
            Noeud *f = noeud_creer(P_FICHE, t->ligne, t->colonne, t->debut);
            noeud_ajouter(f, x);
            f->fin = x->fin;
            return f;
        }
    }
    Noeud *n = noeud_creer(P_AFFICHAGE, t->ligne, t->colonne, t->debut);
    for (;;) {
        Jeton *e = cour(a);
        attendre(a, A_VALEUR | A_TEXTE | A_BOOLEEN);
        if (e->type == J_POINT || e->type == J_FIN) {
            noeud_liberer(n);
            return erreur(a, e, grym_dupliquer(a->i > 0 && est_mot(&a->j[a->i - 1], "puis")
                ? "Élément manquant après « puis »."
                : "Rien à afficher : ajoute un texte ou une expression après « Afficher »."));
        }
        Noeud *el;
        if (est_mot(e, "de") || est_mot(e, "que")) {   /* « puis de nom du c » : élision (§ 4.4) */
            el = coller(a, morceau(a));
            if (!el) { noeud_liberer(n); return NULL; }
        } else if (e->type == J_TEXTE && !est_mot(voir(a, 1), "en") && !est_mot(voir(a, 1), "contient")
                   && !est_mot(voir(a, 1), "commence") && !est_mot(voir(a, 1), "finit")
                   && !est_mot(voir(a, 1), "ne") && !est_mot(voir(a, 1), "sans")
                   && !est_mot(voir(a, 1), "après") && !est_mot(voir(a, 1), "avant")
                   && !comparaison_suit(voir(a, 1))) {   /* « « 3 » en nombre », « « a » contient … »,
                                                                                         « « a.b » sans « . » » (2.64) : une expression */
            el = feuille(N_TEXTE, e);
            avancer(a);
            el = coller(a, cadrer(a, el));   /* « « x » sur 3 » (§ 4.2), « « ( » suivi de … » (§ 4.4) */
            if (!el) { noeud_liberer(n); return NULL; }
        } else {
            el = valeur(a);
            if (!el) { noeud_liberer(n); return NULL; }
        }
        noeud_ajouter(n, el);
        n->fin = el->fin;
        if (!est_mot(cour(a), "puis")) break;
        avancer(a);
    }
    attendre_mot(a, a->i, ", sans passer à la ligne", strlen(", sans passer à la ligne"));
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "sans")) {   /* § 4.2 */
        avancer(a);
        const char *suite[] = { "sans", "passer", "à", "la", "ligne" };
        for (size_t k = 0; k < 5; k++) {
            if (!est_mot(cour(a), suite[k])) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("Après « sans », écris « sans passer à la ligne »."));
            }
            avancer(a);
        }
        n->forme = 1;
    }
    if (!fin_phrase(a, 1)) { noeud_liberer(n); return NULL; }
    return n;
}

/* création     = article nom "vaut" valeur "."
 * modification = article nom "devient" valeur "." */
static Noeud *declaration(Analyse *a, size_t iverbe) {
    Jeton *tart = cour(a);
    Article art = article_de(tart);
    avancer(a);
    size_t d = a->i, f = iverbe;
    Jeton *verbe = &a->j[f];
    /* « Le prochain (état) vaut « à faire ». » : une variable d'un type nommé (§ 16.16) */
    char *permises = NULL;
    if (est_mot(verbe, "vaut") && f >= d + 4 && a->j[f - 1].type == J_PAR_FERM) {
        size_t o = f - 1;
        while (o > d && a->j[o].type != J_PAR_OUV) o--;
        if (a->j[o].type == J_PAR_OUV && o > d && o + 1 < f - 1) {
            char *nv = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, o);   /* le nom, pour le message */
            permises = annotation(a, o, f - 1, nv);
            free(nv);
            if (!permises) return NULL;
            f = o;
        }
    }

    if (d == f) {
        char *x = texte_jeton(tart);
        char *m = grym_formater("Nom manquant entre « %s » et « %s ».", x, verbe->valeur);
        free(x);
        return erreur(a, verbe, m);
    }
    char *nom;
    int crochets = a->j[d].type == J_CROCHETS;
    if (crochets && f > d + 1 && complement_de(a, d + 1) && champ_connu(a->portee, a->j[d].valeur, NULL))
        crochets = 0;   /* « [nom] du client devient … » : un champ, traité plus bas */
    if (crochets) {
        if (f != d + 1) {
            char *x = texte_jeton(&a->j[d + 1]);
            char *m = grym_formater("« %s » inattendu : un nom entre crochets s'écrit seul.", x);
            free(x);
            return erreur(a, &a->j[d + 1], m);
        }
        nom = grym_dupliquer(a->j[d].valeur);
        const char *p = nom;
        int article = strncmp(p, "le ", 3) == 0 || strncmp(p, "la ", 3) == 0 || strncmp(p, "l'", 2) == 0
                   || strcmp(p, "le") == 0 || strcmp(p, "la") == 0;
        if (article) {
            free(nom);
            return erreur(a, &a->j[d], grym_dupliquer("Un nom ne peut pas commencer par un article."));
        }
    } else if (a->j[d].type == J_CROCHETS) {
        nom = grym_dupliquer(a->j[d].valeur);   /* champ entre crochets, suivi de « de » */
    } else {
        /* « L'archivage de la fiche nommée de « A » devient … » : le champ d'un objet que rend un calcul, avec un argument
         * qui n'est pas un nom ; seul le champ, avant son « de », doit être un nom (2.51) */
        size_t prefixe = 0;
        int hors_nom = 0;   /* seulement si un mot de la cible n'est pas un mot de nom : sinon, rien ne change */
        for (size_t k = d; k < f && !hors_nom; k++) hors_nom = !mot_de_nom(a, k);
        for (size_t k = d + 1; k < f && hors_nom && !prefixe && !est_mot(verbe, "vaut"); k++) {
            if (!complement_de(a, k)) continue;
            int mots = 1;
            for (size_t q = d; q < k && mots; q++) mots = mot_de_nom(a, q);
            if (!mots) break;
            char *c = cle(a, d, k);
            if (champ_connu(a->portee, c, NULL)) prefixe = k;
            free(c);
        }
        for (size_t k = d; k < (prefixe ? prefixe : f); k++) {
            Jeton *t = &a->j[k];
            /* « Le tarif de suivi du s devient … » : « suivi » après « de » est un mot de nom, comme partout (mot_de_nom) */
            if ((est_reserve(t) || t->type == J_ELISION) && !mot_de_nom(a, k)) {
                char *nomx = cle(a, d, f);
                char *x = texte_jeton(t);
                char *m = grym_formater(
                    "« %s » est un mot réservé : pour l'utiliser dans un nom, écris [%s].", x, nomx);
                free(x);
                free(nomx);
                return erreur(a, t, m);
            }
            if (!mot_de_nom(a, k)) {
                char *x = texte_jeton(t);
                char *m = grym_formater("« %s » ne peut pas faire partie d'un nom.", x);
                free(x);
                return erreur(a, t, m);
            }
        }
        if (article_de(&a->j[d]) != ART_AUCUN || a->j[d].type == J_ELISION) {
            char *x = texte_jeton(&a->j[d]);
            char *m = grym_formater("Un nom ne peut pas commencer par « %s ».", x);
            free(x);
            return erreur(a, &a->j[d], m);
        }
        nom = cle(a, d, prefixe ? prefixe : f);
    }

    int creation = est_mot(verbe, "vaut");
    Symbole *s = visible(a, nom);
    /* « [statut] de séance devient statut » (la forme compacte, `séance.statut << statut`) : un champ, même si un nom
     * local s'appelle comme lui ; seul le premier mot était cherché, et la phrase modifiait le paramètre (2.34) */
    const int champ_entre_crochets = a->j[d].type == J_CROCHETS && !crochets;

    /* « Le solde du client devient … » : modification d'un champ (§ 13.3). Avec « vaut »,
     * c'est un champ seulement si ce qui suit « de » désigne un nom existant : « Le prix de
     * vente vaut 3. » crée un nom, même si « prix » est un champ. */
    if ((!s && !crochets) || champ_entre_crochets) {
        int champ = a->j[d].type == J_CROCHETS;
        for (size_t k = d + 1; k < f && !champ; k++) {
            if (!complement_de(a, k)) continue;
            char *c = cle(a, d, k);
            champ = champ_connu(a->portee, c, NULL);
            free(c);
            if (champ && creation) {
                size_t r = k + 1;
                if (r < f && article_de(&a->j[r]) != ART_AUCUN) r++;
                char *reste = r < f ? cle(a, r, f) : grym_dupliquer("");
                champ = r < f && visible(a, reste) != NULL;
                free(reste);
            }
        }
        if (champ) {
            free(nom);
            if (creation)
                return erreur(a, verbe, grym_dupliquer("Un champ se modifie avec « devient » : "
                                                       "« Le solde du client devient … »."));
            if (a->formule == 1)
                return erreur(a, tart, grym_dupliquer("Un calcul ne modifie pas les champs d'un objet."));
            a->i = (size_t)(tart - a->j);
            Noeud *cible = nom_expression(a);
            if (!cible) return NULL;
            if (cible->type != N_CHAMP || a->i != f) {
                noeud_liberer(cible);
                return erreur(a, &a->j[a->i], grym_dupliquer("« devient » attendu après le champ."));
            }
            a->i = f + 1;
            Noeud *v = valeur(a);
            if (!v) { noeud_liberer(cible); return NULL; }
            Genre gchamp = GENRE_LIBRE;
            champ_connu(a->portee, cible->texte, &gchamp);
            if (!verifier_type(a, cible->texte, type_commun(a->portee, cible->texte), v) || !accorder_absent(a, v, gchamp)) {
                noeud_liberer(cible);
                noeud_liberer(v);
                return NULL;
            }
            {   /* 3.37 : le champ de l'objet dont le type se déduit */
                const char *ts = cible->nb_enfants ? type_deduit(a, cible->enfants[0]) : NULL;
                const Classe *cc = ts && !type_de_base(ts) ? classe_de(a->portee, ts) : NULL;
                if (cc && !cc->aptitude && strncmp(cc->nom, "écran ", 7) != 0)
                    verifier_ecriture(a, cible->texte, type_du_champ(a->portee, cc, cible->texte), v);
            }
            if (v->type == N_NOUVEAU && cour(a)->type == J_DEUX_POINTS) {
                if (!bloc_initialisation(a, v, tart)) { noeud_liberer(cible); noeud_liberer(v); return NULL; }
            } else if (!fin_phrase(a, 0)) {
                noeud_liberer(cible);
                noeud_liberer(v);
                return NULL;
            }
            Noeud *n = noeud_creer(P_MODIF_CHAMP, tart->ligne, tart->colonne, tart->debut);
            n->texte = cible->texte;
            n->article = cible->article;
            cible->texte = NULL;
            noeud_ajouter(n, cible->enfants[0]);
            cible->nb_enfants = 0;
            noeud_liberer(cible);
            noeud_ajouter(n, v);
            n->fin = v->fin;
            return n;
        }
    }
    char *ecrit_nom = crochets || nom_a_crochets(nom) ? grym_formater("[%s]", nom) : grym_dupliquer(nom);

    if (creation && s) {
        char *ecrit = ecrire_avec_article(art, ecrit_nom);
        erreur(a, &a->j[d], grym_formater(
            "« %s » existe déjà (ligne %d). Pour le modifier, écris : %s devient …",
            nom, s->ligne_decl, ecrit));
        free(ecrit);
        free(ecrit_nom);
        free(nom);
        return NULL;
    }
    if (!creation) {
        if (!s) {
            const char *sug = suggerer(a, nom);
            char *mi = message_interne(a, nom);
            if (mi) {
                erreur(a, &a->j[d], mi);
            } else if (sug) {
                erreur(a, &a->j[d], grym_formater("« %s » inconnu, voulais-tu « %s » ?", nom, sug));
            } else {
                char *ecrit = ecrire_avec_article(art, ecrit_nom);
                erreur(a, &a->j[d], grym_formater(
                    "« %s » n'existe pas. Pour le créer, écris : %s vaut …", nom, ecrit));
                free(ecrit);
            }
            free(ecrit_nom);
            free(nom);
            return NULL;
        }
        if (s->lecture_seule) {
            erreur(a, &a->j[d], grym_formater(
                "« %s » est le compteur de la boucle : il avance tout seul et ne se modifie pas.", nom));
            free(ecrit_nom);
            free(nom);
            return NULL;
        }
        if (s->sorte != S_VARIABLE) {
            erreur(a, &a->j[d], grym_formater("« %s » est %s ne se modifie pas.", nom,
                                              s->sorte == S_CALCUL ? "un calcul : il" : "une action : elle"));
            free(ecrit_nom);
            free(nom);
            return NULL;
        }
        if (!verifier_genre(a, s, art, tart)) { free(ecrit_nom); free(nom); return NULL; }
    }
    free(ecrit_nom);

    a->i = iverbe + 1; /* après le verbe */
    Noeud *e = valeur(a);
    if (!e) { free(nom); free(permises); return NULL; }
    if (!permises && !creation && s && s->permises) permises = grym_dupliquer(s->permises);   /* « devient » : son type */
    if (permises && !verifier_permise(a, permises, e)) { noeud_liberer(e); free(nom); free(permises); return NULL; }
    if (e->type == N_NOUVEAU && cour(a)->type == J_DEUX_POINTS) {
        if (!bloc_initialisation(a, e, tart)) { noeud_liberer(e); free(nom); return NULL; }
    } else if (!fin_phrase(a, 0)) { noeud_liberer(e); free(nom); return NULL; }

    /* Le nom n'existe qu'après la phrase : « Le total vaut total + 1. » échoue. */
    int local = -1;
    if (creation) {
        portee_declarer(a->portee, nom, genre_de(art), tart->ligne);
        if (a->formule) a->portee->s[a->portee->n - 1].local = local = a->nb_locaux++;
        if (permises) a->portee->s[a->portee->n - 1].permises = grym_dupliquer(permises);
        {   /* 3.33 : le type de sa valeur, s'il se déduit ; sinon, celui de son nom d'entité */
            const char *te = type_deduit(a, e);
            Symbole *sy = &a->portee->s[a->portee->n - 1];
            if (te) { free(sy->type_deduit); sy->type_deduit = grym_dupliquer(te); }
            if (local < 0) {   /* 3.35 : une variable globale, et toutes les valeurs qu'elle reçoit */
                char *cle = grym_formater("G\x1f%s", nom);
                const char *ti = indice(cle);
                if (ti && (!sy->type_deduit || e->type == N_ABSENT)) { free(sy->type_deduit); sy->type_deduit = grym_dupliquer(ti); }
                noter_indice(a, cle, e);
            }
        }
    } else {
        local = s->local;
        /* 3.34 : « La créance en cours vaut absent. » puis « … devient la f. » : la première valeur typée donne le type */
        Symbole *sv = visible(a, nom);   /* relu : la lecture de la valeur a pu déplacer les symboles */
        if (sv && sv->sorte == S_VARIABLE && sv->local < 0) noter_indice(a, grym_formater("G\x1f%s", nom), e);   /* 3.35 */
        if (sv && sv->sorte == S_VARIABLE && !sv->type_deduit) {
            const char *te = type_deduit(a, e);
            if (te) sv->type_deduit = grym_dupliquer(te);
        }
    }

    Noeud *n = noeud_creer(creation ? P_CREATION : P_MODIFICATION,
                           tart->ligne, tart->colonne, tart->debut);
    n->local = local;
    n->texte2 = permises;   /* « état␝valeurs » : vérifiée à l'exécution, et « (état) » à l'impression d'une création */
    n->texte = nom;
    n->article = art == ART_IMPLICITE ? ART_AUCUN : art;
    n->crochets = crochets && !a->j[d].synthetique;
    noeud_ajouter(n, e);
    n->fin = e->fin;
    return n;
}

static Noeud *phrase(Analyse *a, int colonne);
static Noeud *bloc(Analyse *a, int colonne, int racine);

static int premier_de_ligne(const Analyse *a, size_t k) {
    return k == 0 || a->j[k - 1].ligne < a->j[k].ligne;
}

/* Forme courte : une seule phrase simple après la virgule. */
static Noeud *phrase_courte(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    attendre(a, A_DEBUT);
    if (est_mot(t, "si") || est_mot(t, "sinon") || t->type == J_REMARQUE) {
        char *x = texte_jeton(t);
        char *m = grym_formater("« %s » inattendu : la forme courte n'accepte qu'une phrase simple "
                                "(Le, La, L', Afficher). Pour davantage, ouvre un bloc avec « : ».", x);
        free(x);
        return erreur(a, t, m);
    }
    size_t sauve = a->portee->n;
    Noeud *p = phrase(a, colonne);
    portee_tronquer(a->portee, sauve);
    if (!p) return NULL;
    Noeud *b = noeud_creer(N_BLOC, p->ligne, p->colonne, p->debut);
    noeud_ajouter(b, p);
    b->fin = p->fin;
    return b;
}

/* Corps d'une branche : « , phrase » ou « : » suivi d'un bloc indenté. */
static Noeud *branche(Analyse *a, int colonne, const char *mot, int *forme_bloc) {
    attendre(a, A_SUITE_SI);
    Jeton *t = cour(a);
    if (t->type == J_VIRGULE) {
        avancer(a);
        *forme_bloc = 0;
        return phrase_courte(a, colonne);
    }
    if (t->type != J_DEUX_POINTS) return erreur_inattendu(a, t);
    avancer(a);
    *forme_bloc = 1;
    Jeton *suivant = cour(a);
    if (suivant->type == J_FIN || suivant->ligne == t->ligne || suivant->retrait <= colonne
        || est_mot(suivant, "sinon")) {
        char *m = grym_formater("Bloc vide : après « : », écris les phrases du bloc sur les lignes "
                                "suivantes, plus indentées que « %s ».",
                                mot);
        return erreur(a, suivant->type == J_FIN || suivant->ligne == t->ligne ? t : suivant, m);
    }
    return bloc(a, suivant->retrait, 0);
}

/* si = "Si" valeur branche [ "Sinon" ( "si" … | branche ) ] (§ 5.4) */
/* « s'il » à la position k : l'élision « s' » suivie de « il » (3.27). */
static int s_il(Analyse *a, size_t k) {
    return k + 1 < a->n && a->j[k].type == J_ELISION && strcmp(a->j[k].valeur, "s") == 0 && est_mot(&a->j[k + 1], "il");
}

/* « il existe un barème conservé [dont …] », « il n'existe aucune facture conservée [dont …] » (3.27), lu à partir de
 * « il » : un N_CHERCHER de forme 9, entier & 2 pour « aucun » ; la base s'arrête au premier objet trouvé. */
static Noeud *existence(Analyse *a) {
    const Jeton *il = cour(a);
    size_t k = a->i + 1;
    const int aucun = a->j[k].type == J_ELISION && strcmp(a->j[k].valeur, "n") == 0;
    if (aucun) k++;
    if (!est_mot(&a->j[k], "existe"))
        return erreur(a, &a->j[k], grym_dupliquer("« il existe » attendu : « S'il existe un barème conservé dont l'année est 2027, … »."));
    const Jeton *art = &a->j[k + 1];
    const int masc = aucun ? est_mot(art, "aucun") : est_mot(art, "un"), fem = aucun ? est_mot(art, "aucune") : est_mot(art, "une");
    if (!masc && !fem)
        return erreur(a, art, grym_dupliquer(aucun ? "« aucun » ou « aucune » attendu : « S'il n'existe aucune facture conservée dont … »."
                                                   : "« un » ou « une » attendu : « S'il existe un barème conservé dont … »."));
    size_t apres;
    Classe *e = entite_conservee(a, k + 2, 0, &apres);
    if (!e) {
        if (a->echec) return NULL;
        return erreur(a, &a->j[k + 2], grym_dupliquer("Une entité conservée attendue : « S'il existe un barème conservé dont … »."));
    }
    if (a->corbeille)
        return erreur(a, &a->j[apres - 1], grym_dupliquer("« il existe » cherche parmi les objets conservés, pas dans la corbeille."));
    if (!art->synthetique && (e->genre == GENRE_FEMININ) != (fem != 0))
        return erreur(a, art, grym_formater("Accord : « %s %s ».", aucun ? (e->genre == GENRE_FEMININ ? "aucune" : "aucun")
                                                                        : (e->genre == GENRE_FEMININ ? "une" : "un"), e->nom));
    a->i = apres;
    Noeud *cond = NULL;
    if (!clause_dont(a, e, &cond)) return NULL;
    Noeud *n = noeud_creer(N_CHERCHER, il->ligne, il->colonne, il->debut);
    n->texte = grym_dupliquer(e->nom);
    n->forme = 9;
    if (aucun) n->entier |= 2;
    if (cond) noeud_ajouter(n, cond);
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Une facture est impayée si le payé < le montant. » (3.28) : k, l'index de « est » ; q, celui de « si ». La condition
 * s'écrit comme après « dont » : des champs de l'objet, face à des valeurs ou à d'autres champs. */
static Noeud *definition_adjectif(Analyse *a, size_t k, size_t q) {
    const Jeton *t = cour(a);
    char *nom = a->j[a->i + 1].type == J_CROCHETS ? grym_dupliquer(a->j[a->i + 1].valeur) : cle(a, a->i + 1, k);
    const Classe *e = nom ? classe_de(a->portee, nom) : NULL;
    if (!e || e->aptitude || !e->conserve) {
        Noeud *r = erreur(a, &a->j[a->i + 1], grym_formater("« %s » n'est pas une entité conservée : un adjectif se définit pour une "
                                                            "entité, « Une facture est impayée si … » (3.28).", nom ? nom : ""));
        free(nom);
        return r;
    }
    free(nom);
    if ((e->genre == GENRE_FEMININ) != est_mot(t, "une") && !t->synthetique)
        return erreur(a, t, grym_formater("Accord : « %s %s ».", e->genre == GENRE_FEMININ ? "Une" : "Un", e->nom));
    char *forme = a->j[k + 1].type == J_CROCHETS && q == k + 2 ? grym_dupliquer(a->j[k + 1].valeur) : NULL;
    if (!forme) {
        for (size_t x = k + 1; x < q; x++)
            if (a->j[x].type != J_MOT) return erreur(a, &a->j[x], grym_dupliquer("Un adjectif s'écrit en mots : « Une facture est en retard si … »."));
        Chaine c = {0};
        for (size_t x = k + 1; x < q; x++) { if (x > k + 1) chaine_ajouter(&c, " "); chaine_ajouter(&c, a->j[x].valeur); }
        forme = chaine_rendre(&c);
    }
    for (size_t r = 0; r < NB_RELATIONS; r++)
        if (strcmp(forme, RELATIONS[r].m) == 0 || strcmp(forme, RELATIONS[r].f) == 0 || strcmp(forme, "parmi") == 0) {
            Noeud *x = erreur(a, &a->j[k + 1], grym_formater("« %s » est un mot du langage (« est %s ») : choisis un autre adjectif.", forme, forme));
            free(forme);
            return x;
        }
    for (size_t i = 0; i < a->portee->nb_adjectifs; i++)
        if (strcmp(a->portee->adjectifs[i].entite, e->nom) == 0 && strcmp(a->portee->adjectifs[i].forme, forme) == 0) {
            Noeud *x = erreur(a, &a->j[k + 1], grym_formater("« %s » est déjà défini pour %s %s (ligne %d).", forme,
                                                            e->genre == GENRE_FEMININ ? "une" : "un", e->nom, a->portee->adjectifs[i].ligne));
            free(forme);
            return x;
        }
    a->i = q + 1;
    const char *avant = a->dont;
    a->dont = e->nom;
    Noeud *c = valeur(a);
    a->dont = avant;
    if (!c || !verifier_dont(a, e, c)) { noeud_liberer(c); free(forme); return NULL; }
    if (!fin_phrase(a, 0)) { noeud_liberer(c); free(forme); return NULL; }
    /* l'accord se déduit : un mot prend un s au pluriel (sauf s, x, z) ; plusieurs mots restent invariables */
    const size_t l = strlen(forme);
    const int invariable = strchr(forme, ' ') || forme[l - 1] == 's' || forme[l - 1] == 'x' || forme[l - 1] == 'z';
    AdjectifConnu ad = { grym_dupliquer(e->nom), grym_dupliquer(forme), invariable ? grym_dupliquer(forme) : grym_formater("%ss", forme), t->ligne };
    AdjectifConnu *t2 = grym_allouer((a->portee->nb_adjectifs + 1) * sizeof *t2);
    if (a->portee->nb_adjectifs) memcpy(t2, a->portee->adjectifs, a->portee->nb_adjectifs * sizeof *t2);
    t2[a->portee->nb_adjectifs++] = ad;
    free(a->portee->adjectifs);
    a->portee->adjectifs = t2;
    Noeud *n = noeud_creer(P_ADJECTIF, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(e->nom);
    n->texte2 = forme;
    n->forme = e->genre == GENRE_FEMININ ? 2 : 1;
    noeud_ajouter(n, c);
    n->fin = c->fin;
    return n;
}

static Noeud *si(Analyse *a, int colonne, int sinon_si) {
    Jeton *t = cour(a);
    avancer(a);
    /* « S'il existe … », « Sinon, s'il n'existe aucun … » (3.27) : l'élision a pris la place de « si » */
    if (t->type != J_ELISION && est_mot(cour(a), "il") && (est_mot(voir(a, 1), "existe") || voir(a, 1)->type == J_ELISION))
        return erreur(a, t, grym_dupliquer("« si il » s'élide : « S'il existe un barème conservé dont … », « S'il n'existe aucun … »."));
    Noeud *cond = t->type == J_ELISION ? existence(a) : valeur(a);
    if (!cond) return NULL;
    if (!peut_etre_condition(cond)) {
        noeud_liberer(cond);
        return erreur(a, t, grym_dupliquer(
            "Condition attendue après « Si » : une comparaison, par exemple "
            "« Si le total est supérieur à 100 ». Un calcul seul n'est ni vrai ni faux."));
    }
    int forme_bloc = 0;
    /* la forme compacte dit la forme littéraire : « _alors _court », « _alors _bloc » (2.35) ; le bit 8 la fixe */
    const Jeton *dp = cour(a);
    const char *marque = dp->type == J_DEUX_POINTS && dp->synthetique ? dp->valeur : NULL;
    Noeud *alors = branche(a, colonne, "Si", &forme_bloc);
    if (!alors) { noeud_liberer(cond); return NULL; }
    if (marque && !strcmp(marque, "court")) forme_bloc = 0;
    Noeud *n = noeud_creer(P_SI, t->ligne, t->colonne, t->debut);
    n->forme = (forme_bloc ? 1 : 0) | (sinon_si ? 2 : 0) | (marque ? 8 : 0);
    noeud_ajouter(n, cond);
    noeud_ajouter(n, alors);
    n->fin = alors->fin;

    /* « Sinon » : sur la même ligne qu'une forme courte, ou aligné sur « Si ». */
    Jeton *s = cour(a);
    if (!est_mot(s, "sinon")) return n;
    if (premier_de_ligne(a, a->i) && s->retrait != colonne) {
        if (s->retrait < colonne) return n;   /* appartient à un bloc englobant */
        noeud_liberer(n);
        return erreur(a, s, grym_dupliquer("« Sinon » doit être aligné sur son « Si »."));
    }
    avancer(a);
    Noeud *autre;
    if (est_mot(cour(a), "si") || s_il(a, a->i)) {
        Noeud *imbrique = si(a, colonne, 1);
        if (!imbrique) { noeud_liberer(n); return NULL; }
        autre = noeud_creer(N_BLOC, imbrique->ligne, imbrique->colonne, imbrique->debut);
        noeud_ajouter(autre, imbrique);
        autre->fin = imbrique->fin;
    } else {
        int f = 0;
        const Jeton *dps = cour(a);
        const char *marque_sinon = dps->type == J_DEUX_POINTS && dps->synthetique ? dps->valeur : NULL;
        autre = branche(a, colonne, "Sinon", &f);
        if (!autre) { noeud_liberer(n); return NULL; }
        if (marque_sinon && !strcmp(marque_sinon, "court")) f = 0;
        if (marque_sinon) n->forme |= 16;   /* la forme du « Sinon » dite par la forme compacte (2.35) */
        if (f) n->forme |= 4;   /* « Sinon » en bloc */
    }
    noeud_ajouter(n, autre);
    n->fin = autre->fin;
    return n;
}

/* « En cas d'échec » à la position k ? */
static int en_cas_d_echec(Analyse *a, size_t k) {
    const Jeton *d = &a->j[k + 2 < a->n ? k + 2 : a->n - 1];
    return est_mot(&a->j[k], "en") && k + 3 < a->n && est_mot(&a->j[k + 1], "cas") && d->type == J_ELISION
        && strcmp(d->valeur, "d") == 0 && est_mot(&a->j[k + 3], "échec");
}

/* essayer = "Essayer" ":" bloc-indenté "En" "cas" "d'" "échec" branche (§ 18) */
static Noeud *essayer(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    avancer(a);
    if (cour(a)->type != J_DEUX_POINTS)
        return erreur(a, cour(a), grym_dupliquer("« Essayer » ouvre un bloc : écris « Essayer : », puis les "
                                                 "phrases à essayer sur les lignes suivantes, indentées."));
    int forme = 0;
    a->essais++;
    Noeud *corps = branche(a, colonne, "Essayer", &forme);
    a->essais--;
    if (!corps) return NULL;
    Jeton *e = cour(a);
    if (!en_cas_d_echec(a, a->i) || !premier_de_ligne(a, a->i) || e->retrait != colonne) {
        noeud_liberer(corps);
        return erreur(a, e->type == J_FIN ? t : e, grym_dupliquer(
            "« Essayer » attend son « En cas d'échec », aligné sur lui : une erreur ne passe jamais sous silence."));
    }
    int motif = a->nb_locaux++, sorte = a->nb_locaux++;
    int englobant = a->motif, englobante = a->sorte;
    Noeud *n = noeud_creer(P_ESSAYER, t->ligne, t->colonne, t->debut);
    n->entier = motif;
    n->local = sorte;
    noeud_ajouter(n, corps);
    static const char *const SORTES[] = { "division", "nombre", "lecture", "absence", "clé", "rang", "texte", "unicité", "lien",
                                          "fichier", "réseau", "port", "saisie", "refus", "commande", "natif", "conflit", "langue", "autre" };
    int seul_vu = 0, ligne_vue[sizeof SORTES / sizeof *SORTES] = { 0 };
    while (en_cas_d_echec(a, a->i) && premier_de_ligne(a, a->i) && cour(a)->retrait == colonne) {
        const Jeton *te = cour(a);
        if (seul_vu) {
            noeud_liberer(n);
            return erreur(a, te, grym_dupliquer("« En cas d'échec » sans sorte vient après les blocs qui en ont une."));
        }
        a->i += 4;
        Chaine sortes = {0};
        int nb = 0;
        /* « de réseau ou de fichier », « d'unicité » (§ 18.2) */
        while (de_ou_d(cour(a)) && voir(a, 1)->type == J_MOT) {
            const Jeton *ts = voir(a, 1);
            size_t q = 0;
            while (q < sizeof SORTES / sizeof *SORTES && !est_mot(ts, SORTES[q])) q++;
            if (q == sizeof SORTES / sizeof *SORTES) {
                free(chaine_rendre(&sortes));
                noeud_liberer(n);
                /* la liste vient de SORTES : elle ne peut plus oublier une sorte ajoutée (natif, conflit : 3.24) */
                const size_t nb_sortes = sizeof SORTES / sizeof *SORTES;
                Chaine liste = {0};
                for (size_t k = 0; k < nb_sortes; k++) {
                    if (k) chaine_ajouter(&liste, k + 1 == nb_sortes ? " ou " : ", ");
                    chaine_ajouter(&liste, SORTES[k]);
                }
                char *l = chaine_rendre(&liste);
                char *message = grym_formater("« %s » n'est pas une sorte d'échec : %s.", ts->valeur, l);
                free(l);
                return erreur(a, ts, message);
            }
            if (ligne_vue[q]) {
                free(chaine_rendre(&sortes));
                noeud_liberer(n);
                return erreur(a, ts, grym_formater("La sorte « %s » a déjà son bloc, ligne %d.", SORTES[q], ligne_vue[q]));
            }
            ligne_vue[q] = te->ligne;
            if (nb++) chaine_ajouter(&sortes, "|");
            chaine_ajouter(&sortes, SORTES[q]);
            a->i += 2;
            if (est_mot(cour(a), "ou") && de_ou_d(voir(a, 1))) { avancer(a); continue; }
            break;
        }
        a->motif = motif;
        a->sorte = sorte;
        int forme_echec = 0;
        Noeud *echec = branche(a, colonne, "En cas d'échec", &forme_echec);
        a->motif = englobant;
        a->sorte = englobante;
        if (!echec) { free(chaine_rendre(&sortes)); noeud_liberer(n); return NULL; }
        Noeud *cas = noeud_creer(P_CAS_ECHEC, te->ligne, te->colonne, te->debut);
        cas->texte = nb ? chaine_rendre(&sortes) : (free(chaine_rendre(&sortes)), NULL);
        cas->forme = forme_echec;
        noeud_ajouter(cas, echec);
        cas->fin = echec->fin;
        noeud_ajouter(n, cas);
        n->fin = cas->fin;
        if (!nb) seul_vu = 1;
    }
    return n;
}

/* ---------------------------------------------------------------- */
/* Formules (§ 9)                                                   */
/* ---------------------------------------------------------------- */

static int mot_de_construction(const Jeton *t);

static int est_un(const Jeton *t, Genre *g) {
    if (est_mot(t, "un"))  { *g = GENRE_MASCULIN; return 1; }
    if (est_mot(t, "une")) { *g = GENRE_FEMININ;  return 1; }
    return 0;
}

static int marque_parametre(const Analyse *a, size_t k) {
    Genre g;
    return a->j[k].type == J_ELISION && strcmp(a->j[k].valeur, "d") == 0 && est_un(&a->j[k + 1], &g);
}

/* Paramètres entre d et f : « d'un nombre et d'une remise » (calcul, avec_de)
 * ou « un client et une remise » (action). Renvoie un N_BLOC de N_NOM ; forme 1 masculin, 2 féminin. */
static Noeud *parametres(Analyse *a, size_t d, size_t f, int avec_de) {
    Noeud *liste = noeud_creer(N_BLOC, a->j[d].ligne, a->j[d].colonne, a->j[d].debut);
    size_t k = d;
    while (k < f) {
        if (avec_de) {
            if (!marque_parametre(a, k)) break;
            k++;
        }
        Genre g;
        if (!est_un(&a->j[k], &g)) break;
        Jeton *tun = &a->j[k++];
        size_t debut = k;
        if (k < f && a->j[k].type == J_CROCHETS) k++;
        else while (k < f && mot_de_nom(a, k)) k++;
        if (k == debut) {
            noeud_liberer(liste);
            char *x = texte_jeton(tun);
            char *m = grym_formater("Nom de paramètre attendu après « %s ».", x);
            free(x);
            return erreur(a, &a->j[k], m);
        }
        if (article_de(&a->j[debut]) != ART_AUCUN) {
            noeud_liberer(liste);
            return erreur(a, &a->j[debut], grym_dupliquer("Un paramètre ne commence pas par un article : écris « un nombre »."));
        }
        char *nom = a->j[debut].type == J_CROCHETS ? grym_dupliquer(a->j[debut].valeur) : cle(a, debut, k);
        char *type_param = NULL;   /* « un délai (nombre) » (3.00) */
        if (k + 2 < f && a->j[k].type == J_PAR_OUV) {
            size_t fe = k + 1;
            while (fe < f && a->j[fe].type != J_PAR_FERM) fe++;
            if (fe < f && fe > k + 1) {
                type_param = annotation(a, k, fe, nom);
                if (!type_param) { free(nom); noeud_liberer(liste); return NULL; }
                k = fe + 1;
            }
        }
        char *aptitude = NULL;
        if (strncmp(nom, "chose ", 6) == 0) {
            /* « une chose horodatée » : paramètre nommé « chose », de l'aptitude « horodatée » (§ 13.7) */
            int feminin;
            Classe *ap = aptitude_de(a->portee, nom + 6, &feminin);
            if (ap && (feminin || tun->synthetique)) {
                aptitude = grym_dupliquer(ap->nom);
                free(nom);
                nom = grym_dupliquer("chose");
            }
        }
        for (size_t q = 0; q < liste->nb_enfants; q++)
            if (strcmp(liste->enfants[q]->texte, nom) == 0) {
                noeud_liberer(liste);
                erreur(a, &a->j[debut], grym_formater("Paramètre « %s » déjà nommé.", nom));
                free(nom);
                return NULL;
            }
        Noeud *p = noeud_creer(N_NOM, tun->ligne, tun->colonne, tun->debut);
        p->texte = nom;
        p->texte2 = aptitude;
        p->texte3 = type_param;   /* son type, vérifié en tête de la formule (3.00) */
        p->forme = g == GENRE_FEMININ ? 2 : 1;
        noeud_ajouter(liste, p);
        if (k < f && est_mot(&a->j[k], "et")) { k++; continue; }
        break;
    }
    if (k < f) {
        noeud_liberer(liste);
        char *x = texte_jeton(&a->j[k]);
        char *m = grym_formater("« %s » inattendu dans la liste des paramètres : écris %s.", x,
                                avec_de ? "« d'un nombre et d'une remise »" : "« un client et une remise »");
        free(x);
        return erreur(a, &a->j[k], m);
    }
    return liste;
}

/* Une formule peut avoir plusieurs versions, une par classe de son premier paramètre (§ 13.6).
 * Renvoie la classe de la nouvelle version (NULL si son premier paramètre n'est pas une classe),
 * ou met *refus à 1 après avoir signalé l'erreur. */
static char *version_de_formule(Analyse *a, const char *nom, Sorte sorte, const Noeud *params,
                                const Jeton *t, int *refus) {
    *refus = 0;
    char *classe = NULL;
    if (params->nb_enfants && params->enfants[0]->texte2)
        classe = grym_dupliquer(params->enfants[0]->texte2);          /* aptitude */
    else if (params->nb_enfants && classe_de(a->portee, params->enfants[0]->texte))
        classe = grym_dupliquer(params->enfants[0]->texte);
    for (size_t i = 0; i < a->portee->n; i++) {
        const Symbole *s = &a->portee->s[i];
        if (strcmp(s->nom, nom) != 0) continue;
        char *m = NULL;
        if (s->sorte == S_VARIABLE || !s->classe || !classe)
            m = s->sorte != S_VARIABLE && (s->classe || classe)
              ? grym_formater("« %s » existe déjà : chaque version d'une formule a pour premier paramètre "
                              "une classe différente.", nom)
              : s->fichier != a->portee->fichier_index
              ? grym_formater("« %s » existe déjà : déclaré dans « %s », ligne %d.", nom, nom_court(a->portee, s->fichier),
                              s->ligne_decl)
              : grym_formater("« %s » existe déjà.", nom);
        else if (strcmp(s->classe, classe) == 0 && !s->abstrait)   /* la version d'un contrat se remplit (§ 13.7 bis) */
            m = grym_formater("« %s » existe déjà pour « %s ».", nom, classe);
        else if (s->sorte != sorte)
            m = grym_formater("« %s » est déjà %s : toutes ses versions sont de la même sorte.", nom,
                              s->sorte == S_CALCUL ? "un calcul" : "une action");
        else if (s->nb_parametres != (int)params->nb_enfants)
            m = grym_formater("« %s » a déjà %d paramètre%s : toutes ses versions en ont autant.", nom,
                              s->nb_parametres, s->nb_parametres > 1 ? "s" : "");
        if (m) {
            erreur(a, t, m);
            free(classe);
            *refus = 1;
            return NULL;
        }
    }
    return classe;
}

typedef struct { int formule, nb_locaux, niveau, boucle; size_t barriere; } Contexte;

/* Entre dans le corps d'une formule : les paramètres deviennent les premières cases locales. */
static Contexte entrer_formule(Analyse *a, int sorte, Noeud *params) {
    Contexte c = { a->formule, a->nb_locaux, a->niveau, a->boucle, a->barriere };
    a->formule = sorte;
    a->boucle = 0;
    a->nb_locaux = 0;
    a->barriere = a->portee->n;
    free(a->rendu_type);   /* 3.35 : les « Rendre » de cette formule */
    a->rendu_type = NULL;
    a->rendu_etat = 0;
    for (size_t k = 0; k < params->nb_enfants; k++) {
        Noeud *p = params->enfants[k];
        portee_declarer(a->portee, p->texte, p->forme == 2 ? GENRE_FEMININ : GENRE_MASCULIN, p->ligne);
        a->portee->s[a->portee->n - 1].local = p->local = a->nb_locaux++;
        if (p->texte3 && p->type == N_NOM && p->entier != 1) a->portee->s[a->portee->n - 1].permises = grym_dupliquer(p->texte3);
        Symbole *sp = &a->portee->s[a->portee->n - 1];
        if (a->nom_formule && appliquer) {   /* 3.35 : le type de tous les arguments de ses appels */
            char *cle = grym_formater("P\x1f%s\x1f%zu", a->nom_formule, k);
            const char *ti = indice(cle);
            const Indice *brut = indice_de(&appliques, cle);
            free(cle);
            if (ti) { free(sp->type_deduit); sp->type_deduit = grym_dupliquer(ti); }
            else if (brut && sp->type_deduit && brut->conflit != 3) {
                /* 3.38 : des appels qui contredisent le nom du paramètre (« une prise », un texte quand une entité
                 * « prise » existe) : le nom ne dit plus son type */
                const int nb = strcmp(brut->type ? brut->type : "", "nombre") == 0 || strcmp(brut->type ? brut->type : "", "nombre entier") == 0;
                const int ns = strcmp(sp->type_deduit, "nombre") == 0 || strcmp(sp->type_deduit, "nombre entier") == 0;
                if (brut->conflit == 2 || (brut->type && strcmp(brut->type, sp->type_deduit) != 0 && !(nb && ns)
                                           && !ancetre_commun(a->portee, brut->type, sp->type_deduit))) {
                    free(sp->type_deduit);
                    sp->type_deduit = NULL;
                }
            }
        }
        if (p->texte3 && p->type == N_NOM && p->entier != 1 && p->texte3[0] == '\x1c') {   /* 3.35 : « d'un seuil (nombre) » */
            const char *f = strchr(p->texte3 + 1, '\x1c');
            if (f) { free(sp->type_deduit); sp->type_deduit = grym_formater("%.*s", (int)(f - p->texte3 - 1), p->texte3 + 1); }
        }
    }
    return c;
}

static void sortir_formule(Analyse *a, Contexte c) {
    portee_tronquer(a->portee, a->barriere);
    a->formule = c.formule;
    a->nb_locaux = c.nb_locaux;
    a->niveau = c.niveau;
    a->boucle = c.boucle;
    a->barriere = c.barriere;
}

static int premier_niveau(Analyse *a, const Jeton *t) {
    if (a->niveau == 0 && a->formule == 0) return 1;
    erreur(a, t, grym_dupliquer("Une formule se définit au premier niveau du programme, hors de tout bloc."));
    return 0;
}

/* Corps en bloc après « : » (même règles qu'un Si, § 5.4). */
static Noeud *corps_en_bloc(Analyse *a, const Jeton *deux_points, int colonne) {
    Jeton *suivant = cour(a);
    if (suivant->type == J_FIN || suivant->ligne == deux_points->ligne || suivant->retrait <= colonne)
        return erreur(a, suivant->type == J_FIN || suivant->ligne == deux_points->ligne ? deux_points : suivant,
                      grym_dupliquer("Bloc vide : après « : », écris les phrases de la formule sur les "
                                     "lignes suivantes, indentées."));
    return bloc(a, suivant->retrait, 0);
}

/* Calcul : « Le carré d'un nombre vaut nombre × nombre. » ou « … d'un nombre : » suivi d'un bloc. */
static Noeud *definition_calcul(Analyse *a, size_t marque, size_t fin_entete, int colonne) {
    Jeton *tart = cour(a);
    Article art = article_de(tart);
    if (!premier_niveau(a, tart)) return NULL;
    avancer(a);
    size_t d = a->i;
    if (d == marque)
        return erreur(a, &a->j[d], grym_dupliquer("Nom du calcul attendu : « Le carré d'un nombre vaut … »."));
    int crochets = a->j[d].type == J_CROCHETS && marque == d + 1;
    for (size_t k = d; k < marque && !crochets; k++)
        if (!mot_de_nom(a, k)) {
            char *x = texte_jeton(&a->j[k]);
            char *m = grym_formater("« %s » ne peut pas faire partie du nom d'un calcul.", x);
            free(x);
            return erreur(a, &a->j[k], m);
        }
    char *nom = crochets ? grym_dupliquer(a->j[d].valeur) : cle(a, d, marque);
    if (champ_connu(a->portee, nom, NULL)) {
        erreur(a, &a->j[d], grym_formater("« %s » est un champ : un calcul ne peut pas porter ce nom.", nom));
        free(nom);
        return NULL;
    }
    Noeud *params = parametres(a, marque, fin_entete, 1);
    if (!params) { free(nom); return NULL; }
    int refus;
    char *classe = version_de_formule(a, nom, S_CALCUL, params, &a->j[d], &refus);
    if (refus) { noeud_liberer(params); free(nom); return NULL; }

    portee_declarer(a->portee, nom, genre_de(art), tart->ligne);
    const size_t rang_calcul = a->portee->n - 1;   /* 3.34 : le symbole bougera peut-être (les locaux du corps) */
    Symbole *s = &a->portee->s[a->portee->n - 1];
    s->sorte = S_CALCUL;
    s->nb_parametres = (int)params->nb_enfants;
    s->types_params = types_des_parametres(params);   /* 3.00 */
    s->classe = classe;
    free(s->type_deduit);   /* un calcul ne prend pas le type de son nom : son corps le dira */
    s->type_deduit = NULL;

    a->nom_formule = nom;   /* 3.35 */
    Contexte ctx = entrer_formule(a, 1, params);
    a->nom_formule = NULL;
    Jeton *verbe = &a->j[fin_entete];
    a->i = fin_entete + 1;
    Noeud *corps;
    int forme;
    if (est_mot(verbe, "vaut")) {
        forme = 0;
        a->natif_debut = a->i;   /* une fonction C n'a sa place qu'ici (3.14) */
        a->natif_params = params;
        a->natif_vu = 0;
        corps = valeur(a);
        a->natif_debut = 0;
        a->natif_params = NULL;
        if (corps && a->natif_vu && corps->type != N_NATIF) {
            erreur(a, tart, grym_dupliquer("Une fonction C est tout le corps d'un calcul : « Le niveau d'un signal vaut la "
                                           "fonction C « signal_niveau ». » (§ 21.10)."));
            noeud_liberer(corps);
            corps = NULL;
        }
        a->natif_vu = 0;
        if (corps && !fin_phrase(a, 0)) { noeud_liberer(corps); corps = NULL; }
    } else {
        forme = 1;
        corps = corps_en_bloc(a, verbe, colonne);
        if (corps) {
            const Noeud *dernier = NULL;
            for (size_t k = corps->nb_enfants; k > 0 && !dernier; k--)
                if (corps->enfants[k - 1]->type != P_REMARQUE) dernier = corps->enfants[k - 1];
            if (!dernier || dernier->type != P_RENDRE) {
                noeud_liberer(corps);
                corps = NULL;
                erreur(a, tart, grym_formater("Le calcul « %s » doit se terminer par « Rendre … ».", nom));
            }
        }
    }
    int locaux = a->nb_locaux;
    if (corps) {   /* 3.34 : le type rendu, lu tant que les paramètres sont visibles */
        const char *tr = type_rendu(a, corps, forme);
        if (tr && rang_calcul < a->portee->n) a->portee->s[rang_calcul].type_deduit = grym_dupliquer(tr);
    }
    sortir_formule(a, ctx);
    if (!corps) {
        noeud_liberer(params);
        free(nom);
        return NULL;   /* le calcul reste déclaré dans la copie de travail, abandonnée en cas d'échec */
    }
    Noeud *n = noeud_creer(P_CALCUL, tart->ligne, tart->colonne, tart->debut);
    n->texte = nom;
    n->texte2 = classe ? grym_dupliquer(classe) : NULL;
    n->article = art;
    n->forme = forme;
    n->entier = locaux;
    noeud_ajouter(n, params);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

static EcranConnu *ecran_connu(Portee *p, const char *nom);
static char *lire_nom_ecran(Analyse *a, size_t d, size_t *f);


/* Une action dans un ou plusieurs écrans (2.55, 2.58) : chaque zone « … de l'écran » qu'elle lit ou écrit existe dans
 * chacun ; sinon, l'erreur nomme la zone et l'écran où elle manque. */
static int zones_dans_ecrans(Analyse *a, const Noeud *n, const char *const *ecrans, int ne) {
    if (!n) return 1;
    if ((n->type == N_CHAMP || n->type == P_MODIF_CHAMP) && n->texte && n->nb_enfants && n->enfants[0]
        && n->enfants[0]->type == N_ECRAN) {
        for (int q = 0; q < ne; q++) {
            char *nom_c = grym_formater("écran %s", ecrans[q]);
            const Classe *c = classe_de(a->portee, nom_c);
            free(nom_c);
            if (c && !type_du_champ(a->portee, c, n->texte)) {
                Jeton faux = a->j[0];
                faux.ligne = n->ligne;
                faux.colonne = n->colonne;
                erreur(a, &faux, grym_formater("L'écran « %s » n'a pas de zone « %s » : l'action y travaille aussi.",
                                               ecrans[q], n->texte));
                return 0;
            }
        }
    }
    for (size_t k = 0; k < n->nb_enfants; k++)
        if (!zones_dans_ecrans(a, n->enfants[k], ecrans, ne)) return 0;
    return 1;
}

/* Action : « Pour relancer un client : » suivi d'un bloc. */
/* ---------- Types nommés (§ 16.16) ---------- */

static const TypeNomme *type_nomme(const Portee *p, const char *nom) {
    for (size_t i = 0; i < p->nb_types; i++) if (strcmp(p->types[i].nom, nom) == 0) return &p->types[i];
    return NULL;
}

/* Les types simples d'une annotation (point 8 de l'audit, 3.00) : « (nombre) », « (vrai ou faux) »… */
static const char *const TYPES_SIMPLES[] = { "texte", "nombre", "date", "heure", "vrai ou faux" };

/* « (état) », « (nombre) » aux index o (« ( ») à f (« ) ») : la forme pour la vérification, « état␝valeurs » d'un type
 * nommé, « ␜nombre␜nom » d'un type simple, nom étant celui de la variable ou du paramètre ; NULL et une erreur sinon. */
static char *annotation(Analyse *a, size_t o, size_t f, const char *nom) {
    char *nt = a->j[o + 1].type == J_CROCHETS && f == o + 2 ? grym_dupliquer(a->j[o + 1].valeur) : cle(a, o + 1, f);
    const TypeNomme *tn = type_nomme(a->portee, nt);
    if (tn) { free(nt); return grym_formater("%s\x1d%s", tn->nom, tn->valeurs); }
    for (size_t q = 0; q < sizeof TYPES_SIMPLES / sizeof *TYPES_SIMPLES; q++)
        if (strcmp(nt, TYPES_SIMPLES[q]) == 0) {
            char *r = grym_formater("\x1c%s\x1c%s", nt, nom);
            free(nt);
            return r;
        }
    erreur(a, &a->j[o + 1], grym_formater("« %s » n'est pas un type : texte, nombre, date, heure, vrai ou faux, ou un type déclaré "
                                          "plus haut (§ 16.16).", nt));
    free(nt);
    return NULL;
}

/* Les types des paramètres, séparés par U+001F, vides pour un paramètre sans type ; NULL si aucun n'en a (3.00). */
static char *types_des_parametres(const Noeud *params) {
    int un = 0;
    for (size_t k = 0; k < params->nb_enfants; k++) un |= params->enfants[k]->texte3 != NULL && params->enfants[k]->entier != 1;
    if (!un) return NULL;
    Chaine c = {0};
    for (size_t k = 0; k < params->nb_enfants; k++) {
        if (k) chaine_ajouter(&c, "\x1f");
        const Noeud *q = params->enfants[k];
        if (q->texte3 && q->entier != 1) chaine_ajouter(&c, q->texte3);
    }
    return chaine_rendre(&c);
}

/* Les arguments d'un appel, contre les types des paramètres : une constante se juge ici, le reste en tête de la formule. */
static int verifier_arguments(Analyse *a, const Symbole *s, const Noeud *appel) {
    for (size_t k = 0; relever && k < appel->nb_enfants && (int)k < s->nb_parametres; k++)   /* 3.35 */
        noter_indice(a, grym_formater("P\x1f%s\x1f%zu", s->nom, k), appel->enfants[k]);
    if (!s->types_params) return 1;
    const char *p = s->types_params;
    for (size_t k = 0; k < appel->nb_enfants && p; k++) {
        const char *q = strchr(p, '\x1f');
        if (q != p && *p) {
            char *t = q ? grym_formater("%.*s", (int)(q - p), p) : grym_dupliquer(p);
            const int ok = verifier_permise(a, t, appel->enfants[k]);
            free(t);
            if (!ok) return 0;
        }
        p = q ? q + 1 : NULL;
    }
    return 1;
}

/* t est-il dans les valeurs (séparées par U+001E) ? */
static int dans_valeurs(const char *valeurs, const char *t) {
    const size_t l = strlen(t);
    for (const char *p = valeurs; p;) {
        const char *q = strchr(p, '\x1e');
        const size_t n = q ? (size_t)(q - p) : strlen(p);
        if (n == l && strncmp(p, t, l) == 0) return 1;
        p = q ? q + 1 : NULL;
    }
    return 0;
}

/* « « à faire », « en cours » ou « fini » » */
static char *lister_permises(const char *valeurs) {
    Chaine c = {0};
    size_t nb = 1, k = 0;
    for (const char *p = valeurs; *p; p++) nb += *p == '\x1e';
    for (const char *p = valeurs;; k++) {
        const char *q = strchr(p, '\x1e');
        if (k) chaine_ajouter(&c, k + 1 == nb ? " ou " : ", ");
        char *x = q ? grym_formater("« %.*s »", (int)(q - p), p) : grym_formater("« %s »", p);
        chaine_ajouter(&c, x);
        free(x);
        if (!q) break;
        p = q + 1;
    }
    return chaine_rendre(&c);
}

/* Une valeur rangée dans une variable d'un type nommé (« nom␝valeurs ») : un texte écrit en clair se vérifie ici ; une valeur
 * calculée, à l'exécution (instruction PERMIS). Rend 0 sur un refus. */
static int verifier_permise(Analyse *a, const char *permises, const Noeud *v) {
    if (permises[0] == '\x1c') {   /* un type simple : « ␜nombre␜total » ; seule une constante se juge ici */
        const char *s2 = strchr(permises + 1, '\x1c');
        if (!s2) return 1;
        char *type = grym_formater("%.*s", (int)(s2 - permises - 1), permises + 1);
        const char *nom = s2 + 1;
        const char *est = v->type == N_TEXTE ? "texte" : v->type == N_NOMBRE || v->type == N_NEGATION ? "nombre"
                        : v->type == N_DATE ? "date" : v->type == N_HEURE ? "heure"
                        : v->type == N_BOOLEEN || v->type == N_COMPARAISON || v->type == N_LOGIQUE ? "vrai ou faux" : NULL;
        int ok = !est || strcmp(est, type) == 0;
        if (!ok) {
            static const char *const UN[] = { "un texte", "un nombre", "une date", "une heure", "vrai ou faux" };
            const char *un = "cette valeur";
            for (size_t q = 0; q < 5; q++) if (strcmp(est, TYPES_SIMPLES[q]) == 0) un = UN[q];
            erreur_a(a, v->ligne, v->colonne, grym_formater("« %s » est déclaré (%s) : il ne reçoit pas %s.", nom, type, un));
        }
        free(type);
        return ok;
    }
    const char *sep = strchr(permises, '\x1d');
    if (!sep) return 1;
    char *nom = grym_formater("%.*s", (int)(sep - permises), permises);
    const char *valeurs = sep + 1;
    int ok = 1;
    if (v->type == N_TEXTE && !dans_valeurs(valeurs, v->texte ? v->texte : "")) ok = 0;
    else if (v->type == N_NOMBRE || v->type == N_DATE || v->type == N_HEURE || v->type == N_BOOLEEN) ok = 0;
    if (!ok) {
        char *l = lister_permises(valeurs), *x = v->type == N_TEXTE ? grym_formater("« %s »", v->texte ? v->texte : "")
                                                                     : grym_dupliquer(v->texte ? v->texte : "cette valeur");
        erreur_a(a, v->ligne, v->colonne, grym_formater("%s n'est pas une valeur permise de « %s » : %s.", x, nom, l));
        free(l);
        free(x);
    }
    free(nom);
    return ok;
}

/* « Un état est « à faire », « en cours » ou « fini ». » (§ 16.16) : un type nommé, au premier niveau. */
static Noeud *definition_type(Analyse *a, size_t iest) {
    Jeton *tun = cour(a);
    Genre g = GENRE_MASCULIN;   /* est_un le pose toujours ; gcc ne le voit pas */
    est_un(tun, &g);
    if (!premier_niveau(a, tun)) return NULL;
    const size_t d = a->i + 1;
    if (iest == d) return erreur(a, &a->j[iest], grym_dupliquer("Nom de type attendu : « Un état est « à faire » ou « fini ». »"));
    char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, iest);
    if (type_nomme(a->portee, nom)) {
        Noeud *x = erreur(a, &a->j[d], grym_formater("Le type « %s » existe déjà.", nom));
        free(nom);
        return x;
    }
    a->i = iest + 1;
    Chaine c = {0};
    size_t nb = 0;
    for (;;) {
        Jeton *v = cour(a);
        if (v->type != J_TEXTE || !v->valeur || !*v->valeur) {
            free(chaine_rendre(&c));
            free(nom);
            return erreur(a, v, grym_dupliquer(v->type == J_TEXTE ? "Une valeur permise n'est pas vide."
                                                                  : "Valeur attendue : « Un état est « à faire », « en cours » ou « fini ». »"));
        }
        if (nb && dans_valeurs(c.d, v->valeur)) {
            free(chaine_rendre(&c));
            free(nom);
            return erreur(a, v, grym_formater("« %s » est déjà dans la liste.", v->valeur));
        }
        if (nb) chaine_ajouter(&c, "\x1e");
        chaine_ajouter(&c, v->valeur);
        nb++;
        avancer(a);
        if (cour(a)->type == J_VIRGULE || est_mot(cour(a), "ou")) { avancer(a); continue; }
        break;
    }
    if (nb < 2) {
        free(chaine_rendre(&c));
        free(nom);
        return erreur(a, cour(a), grym_dupliquer("Au moins deux valeurs : « Un état est « ouvert » ou « fermé ». »"));
    }
    if (!fin_phrase(a, 0)) { free(chaine_rendre(&c)); free(nom); return NULL; }
    Portee *pt = a->portee;
    TypeNomme *nt = grym_allouer((pt->nb_types + 1) * sizeof *nt);
    if (pt->nb_types) memcpy(nt, pt->types, pt->nb_types * sizeof *nt);
    free(pt->types);
    pt->types = nt;
    char *valeurs = chaine_rendre(&c);
    pt->types[pt->nb_types++] = (TypeNomme){ grym_dupliquer(nom), grym_dupliquer(valeurs), g == GENRE_FEMININ };
    Noeud *n = noeud_creer(P_TYPE, tun->ligne, tun->colonne, tun->debut);
    n->texte = nom;
    n->texte3 = valeurs;
    n->forme = g == GENRE_FEMININ ? 2 : 1;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* Une constante, valeur de départ d'un paramètre facultatif (2.98) : un texte, un nombre (négatif compris), une date,
 * une heure, vrai ou faux ; comme celle d'un champ d'entité (« « Suisse » au départ »). */
static int constante_de_depart(const Noeud *v) {
    if (!v) return 0;
    if (v->type == N_NEGATION) return v->nb_enfants == 1 && v->enfants[0]->type == N_NOMBRE;
    return v->type == N_TEXTE || v->type == N_NOMBRE || v->type == N_DATE || v->type == N_HEURE || v->type == N_BOOLEEN;
}

/* Le début d'une constante : ce qui peut suivre le « de » qui sépare le nom d'un facultatif de sa valeur. */
static int debut_de_constante(const Jeton *j) {
    return j->type == J_TEXTE || j->type == J_NOMBRE || j->type == J_DATE || j->type == J_HEURE || j->type == J_MOINS
           || est_mot(j, "vrai") || est_mot(j, "faux");
}

/* « un délai de 30 et un ton de « poli » », à partir de l'index k (après « avec ») ; *fin : le jeton qui suit (« : » ou
 * la virgule de « , dans l'écran »). Rend un N_BLOC de N_NOM (texte : le nom ; forme : 1 masculin, 2 féminin ; entier :
 * 1, facultatif ; enfants[0] : la valeur de départ), ou NULL sur une erreur (2.98). */
static Noeud *facultatifs_action(Analyse *a, size_t k, size_t *fin) {
    Noeud *liste = noeud_creer(N_BLOC, a->j[k].ligne, a->j[k].colonne, a->j[k].debut);
    for (;;) {
        Genre g;
        if (k >= a->n || !est_un(&a->j[k], &g)) {
            noeud_liberer(liste);
            return erreur(a, &a->j[k < a->n ? k : a->n - 1], grym_dupliquer("Un paramètre facultatif s'écrit « un délai de 30 » : un article, son nom, « de » et sa valeur de départ."));
        }
        const Jeton *tun = &a->j[k++];
        const size_t debut = k;
        size_t de = k;
        if (de < a->n && a->j[de].type == J_CROCHETS) de++;   /* « [délai] », de la forme compacte */
        /* le nom va jusqu'au « de » qui précède une constante : « un délai de paiement de 30 » */
        else while (de < a->n && !((est_mot(&a->j[de], "de") || (a->j[de].type == J_ELISION && strcmp(a->j[de].valeur, "d") == 0))
                              && de > debut && de + 1 < a->n && debut_de_constante(&a->j[de + 1]))
               && (mot_de_nom(a, de) || est_mot(&a->j[de], "de") || a->j[de].type == J_ELISION))
            de++;
        if (de == debut || de >= a->n || !(est_mot(&a->j[de], "de") || a->j[de].type == J_ELISION)) {
            noeud_liberer(liste);
            return erreur(a, &a->j[de < a->n ? de : a->n - 1], grym_dupliquer("Valeur de départ attendue : « un délai de 30 », « un ton de « poli » ». C'est une constante : un texte, un nombre, une date, une heure, vrai ou faux."));
        }
        char *nom = a->j[debut].type == J_CROCHETS ? grym_dupliquer(a->j[debut].valeur) : cle(a, debut, de);
        for (size_t q = 0; q < liste->nb_enfants; q++)
            if (strcmp(liste->enfants[q]->texte, nom) == 0) {
                Noeud *x = erreur(a, &a->j[debut], grym_formater("Paramètre « %s » déjà nommé.", nom));
                free(nom);
                noeud_liberer(liste);
                return x;
            }
        a->i = de + 1;
        Noeud *v;
        if (est_mot(cour(a), "vrai") || est_mot(cour(a), "faux")) {   /* vrai, faux : une constante, que unaire() ne lit pas ici */
            v = feuille(N_BOOLEEN, cour(a));
            avancer(a);
        } else v = unaire(a);
        if (!v) { free(nom); noeud_liberer(liste); return NULL; }
        if (!constante_de_depart(v)) {
            Noeud *x = erreur_a(a, v->ligne, v->colonne, grym_formater("La valeur de départ de « %s » est une constante : un texte, un nombre, une date, une heure, vrai ou faux.", nom));
            noeud_liberer(v);
            free(nom);
            noeud_liberer(liste);
            return x;
        }
        Noeud *p = noeud_creer(N_NOM, tun->ligne, tun->colonne, tun->debut);
        p->texte = nom;
        p->forme = g == GENRE_FEMININ ? 2 : 1;
        p->entier = 1;   /* facultatif */
        noeud_ajouter(p, v);
        noeud_ajouter(liste, p);
        k = a->i;
        if (k < a->n && est_mot(&a->j[k], "et")) { k++; continue; }
        break;
    }
    *fin = k;
    if (k >= a->n || (a->j[k].type != J_DEUX_POINTS && !(a->j[k].type == J_VIRGULE && est_mot(&a->j[k + 1], "dans")))) {
        noeud_liberer(liste);
        return erreur(a, &a->j[k < a->n ? k : a->n - 1], grym_dupliquer("« : » attendu après les paramètres facultatifs : « Pour relancer un client, avec un délai de 30 : »."));
    }
    return liste;
}

static Noeud *definition_action(Analyse *a, int colonne) {
    Jeton *tpour = cour(a);
    if (!premier_niveau(a, tpour)) return NULL;
    avancer(a);
    size_t d = a->i, k = d;
    Genre g;
    if (a->j[k].type == J_CROCHETS) k++;
    else while (mot_de_nom(a, k) && !est_un(&a->j[k], &g)) k++;
    if (k == d)
        return erreur(a, cour(a), grym_dupliquer(
            "Nom d'action attendu après « Pour » : « Pour relancer un client : »."));
    if (mot_de_construction(&a->j[d])) {
        char *x = texte_jeton(&a->j[d]);
        char *m = grym_formater("« %s » commence une construction du langage : il ne peut pas "
                                "commencer le nom d'une action.", x);
        free(x);
        return erreur(a, &a->j[d], m);
    }
    size_t fin = k;
    while (a->j[fin].type != J_DEUX_POINTS && a->j[fin].type != J_POINT && a->j[fin].type != J_FIN
           && a->j[fin].type != J_VIRGULE)
        fin++;
    attendre_en(a, fin, A_SUITE_SI);
    /* « Pour remplir la fiche, dans l'écran du patient : » (2.55) : l'action lit et écrit les zones de cet écran,
     * comme ses événements ; elle s'appelle depuis l'un d'eux */
    char *dans_ecran = NULL;
    char *autres_ecrans[8];   /* « … ou l'écran du patient » (2.58) : les écrans suivants, vérifiés eux aussi */
    int nb_autres = 0;
    const size_t fin_params = fin;
    /* « , avec un délai de 30 et un ton de « poli » » (2.98) : les paramètres facultatifs, chacun avec sa valeur de départ,
     * une constante ; lus ici, ajoutés aux paramètres plus bas */
    Noeud *facultatifs = NULL;
    if (a->j[fin].type == J_VIRGULE && est_mot(&a->j[fin + 1], "avec")) {
        facultatifs = facultatifs_action(a, fin + 2, &fin);
        if (!facultatifs) return NULL;
    }
    if (a->j[fin].type == J_VIRGULE && est_mot(&a->j[fin + 1], "dans") && a->j[fin + 2].type == J_ELISION
        && est_mot(&a->j[fin + 3], "écran")) {
        size_t debut_nom = fin + 4;
        for (int rang = 0;; rang++) {
            /* le nom s'arrête avant « ou l'écran » : la marque est masquée le temps de le lire */
            size_t ou = debut_nom;
            while (ou + 2 < a->n && a->j[ou].type != J_DEUX_POINTS && a->j[ou].type != J_FIN
                   && !(est_mot(&a->j[ou], "ou") && a->j[ou + 1].type == J_ELISION && est_mot(&a->j[ou + 2], "écran"))) ou++;
            const int suite = ou + 2 < a->n && est_mot(&a->j[ou], "ou") && a->j[ou + 1].type == J_ELISION;
            TypeJeton garde = a->j[ou].type;
            if (suite) a->j[ou].type = J_DEUX_POINTS;
            size_t f2 = debut_nom;
            char *nom_e = lire_nom_ecran(a, debut_nom, &f2);
            if (suite) a->j[ou].type = garde;
            if (!nom_e) {
                free(dans_ecran);
                for (int q = 0; q < nb_autres; q++) free(autres_ecrans[q]);
                return a->echec ? NULL : erreur(a, &a->j[debut_nom], grym_dupliquer("Nom d'écran attendu : « , dans l'écran du patient : »."));
            }
            if (!ecran_connu(a->portee, nom_e)) {
                Noeud *r = erreur(a, &a->j[debut_nom], grym_formater("L'écran « %s » n'est pas déclaré (avant cette action).", nom_e));
                free(nom_e);
                free(dans_ecran);
                for (int q = 0; q < nb_autres; q++) free(autres_ecrans[q]);
                return r;
            }
            if (rang == 0) dans_ecran = nom_e;
            else if (nb_autres < 8) autres_ecrans[nb_autres++] = nom_e;
            else free(nom_e);
            fin = f2;
            if (!suite) break;
            debut_nom = ou + 3;
        }
    }
    if (a->j[fin].type != J_DEUX_POINTS) {
        free(dans_ecran);
        for (int q = 0; q < nb_autres; q++) free(autres_ecrans[q]);   /* 3.67 : les écrans suivants et les facultatifs se libèrent aussi */
        noeud_liberer(facultatifs);
        return erreur(a, &a->j[fin], grym_dupliquer(
            "« : » attendu : une action s'écrit en bloc (« Pour relancer un client : »)."));
    }
    char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
    if (k > d + 1 && a->j[k - 1].type == J_ELISION && strcmp(a->j[k - 1].valeur, "d") == 0) {
        /* « Pour acquitter le solde d'un relevé : » : l'élision devant « un » est un « de » ; le nom finit par « de », comme
         * celui de « Pour régler le solde de un relevé : », et s'appelle « … de 4 », « … du relevé », « … d'Anne » */
        char *debut = cle(a, d, k - 1);
        free(nom);
        nom = grym_formater("%s de", debut);
        free(debut);
    }
    Noeud *params = parametres(a, k, fin_params, 0);
    if (!params) { free(nom); free(dans_ecran); for (int q = 0; q < nb_autres; q++) free(autres_ecrans[q]); noeud_liberer(facultatifs); return NULL; }
    for (size_t q = 0; facultatifs && q < facultatifs->nb_enfants; q++) {   /* un nom pour deux paramètres : refusé */
        const Noeud *f = facultatifs->enfants[q];
        for (size_t r = 0; r < params->nb_enfants; r++)
            if (strcmp(params->enfants[r]->texte, f->texte) == 0) {
                Noeud *x = erreur_a(a, f->ligne, f->colonne, grym_formater("Paramètre « %s » déjà nommé.", f->texte));
                noeud_liberer(params);
                noeud_liberer(facultatifs);
                free(nom);
                free(dans_ecran);
                for (int q = 0; q < nb_autres; q++) free(autres_ecrans[q]);
                return x;
            }
    }
    const int nb_obligatoires = (int)params->nb_enfants;
    for (size_t q = 0; facultatifs && q < facultatifs->nb_enfants; q++) noeud_ajouter(params, noeud_copier(facultatifs->enfants[q]));
    int refus;
    char *classe = version_de_formule(a, nom, S_ACTION, params, &a->j[d], &refus);
    if (refus) { noeud_liberer(params); free(nom); free(dans_ecran); for (int q = 0; q < nb_autres; q++) free(autres_ecrans[q]); return NULL; }

    portee_declarer(a->portee, nom, GENRE_LIBRE, tpour->ligne);
    Symbole *s = &a->portee->s[a->portee->n - 1];
    s->sorte = S_ACTION;
    s->nb_parametres = (int)params->nb_enfants;
    s->types_params = types_des_parametres(params);   /* 3.00 */
    s->classe = classe;
    s->facultatifs = facultatifs;   /* le symbole les possède (2.98) */
    (void)nb_obligatoires;

    const size_t indice_symbole = a->portee->n - 1;
    const int rend_avant = a->action_rend, rend_liste_avant = a->action_rend_liste;
    a->action_rend = 0;
    a->action_rend_liste = 0;
    a->nom_formule = nom;   /* 3.35 */
    Contexte ctx = entrer_formule(a, 2, params);
    a->nom_formule = NULL;
    const char *ecran_avant = a->ecran;
    if (dans_ecran) a->ecran = dans_ecran;
    a->i = fin + 1;
    Noeud *corps = corps_en_bloc(a, &a->j[fin], colonne);
    a->ecran = ecran_avant;
    if (indice_symbole < a->portee->n) {
        Symbole *sa = &a->portee->s[indice_symbole];
        sa->rend = a->action_rend;
        sa->rend_liste = a->action_rend_liste;   /* 3.72 */
        free(sa->type_deduit);   /* 3.35 : ce que l'action rend (« , qui donne … »), s'il se déduit */
        const char *tr = corps && a->action_rend ? type_rendu(a, corps, 1) : NULL;
        sa->type_deduit = tr ? grym_dupliquer(tr) : NULL;
    }
    a->action_rend = rend_avant;
    a->action_rend_liste = rend_liste_avant;
    int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    /* les zones de « l'écran » qu'emploie le corps (2.55, 2.58) : chacune doit exister dans chaque écran nommé */
    if (corps && dans_ecran && !a->echec) {
        const char *ecrans[9];
        int ne = 0;
        ecrans[ne++] = dans_ecran;
        for (int q = 0; q < nb_autres; q++) ecrans[ne++] = autres_ecrans[q];
        if (!zones_dans_ecrans(a, corps, ecrans, ne)) { noeud_liberer(corps); corps = NULL; }
    }
    if (dans_ecran && nb_autres) {   /* les noms, pour l'imprimeur : « a␟b » */
        for (int q = 0; q < nb_autres; q++) {
            char *x = grym_formater("%s\x1f%s", dans_ecran, autres_ecrans[q]);
            free(dans_ecran);
            free(autres_ecrans[q]);
            dans_ecran = x;
        }
    }
    if (a->echec) { noeud_liberer(corps); corps = NULL; }
    if (!corps) { noeud_liberer(params); free(nom); free(dans_ecran); return NULL; }
    Noeud *n = noeud_creer(P_ACTION, tpour->ligne, tpour->colonne, tpour->debut);
    n->texte = nom;
    n->texte3 = dans_ecran;   /* l'écran de l'action (2.55), ou NULL */
    n->texte2 = classe ? grym_dupliquer(classe) : NULL;
    n->forme = 1;
    n->entier = locaux;
    noeud_ajouter(n, params);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

/* « Relancer le client. » : arguments séparés par « et » (§ 9.2). */
/* « comme une personne » après un appel de méthode (§ 13.8) : la version de cette classe, ou de sa parente la plus
 * proche, au lieu de celle de la classe réelle. 1 si rien n'est écrit ou si c'est lu (n->texte2 : la classe) ; 0 et une
 * erreur sinon. */
static int comme_classe(Analyse *a, const Symbole *s, Noeud *n) {
    const Jeton *t = cour(a);
    if (!est_mot(t, "comme") || !(est_mot(voir(a, 1), "un") || est_mot(voir(a, 1), "une"))) return 1;
    const Jeton *art = voir(a, 1);
    size_t d = a->i + 2, k = d;
    if (a->j[k].type == J_CROCHETS) k++;
    else while (mot_de_nom(a, k)) k++;
    char *nom = k > d ? (a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k)) : NULL;
    const Classe *c = nom ? classe_de(a->portee, nom) : NULL;
    if (!c || c->aptitude) {
        erreur(a, &a->j[d], nom ? grym_formater("« comme » nomme une classe : « comme une personne », pas « %s ».", nom)
                                : grym_dupliquer("« comme » nomme une classe : « comme une personne »."));
        free(nom);
        return 0;
    }
    if (!s->classe) {
        erreur(a, t, grym_formater("« %s » n'est pas une méthode : « comme %s %s » ne choisit aucune version (§ 13.6).",
                                   s->nom, c->genre == GENRE_FEMININ ? "une" : "un", nom));
        free(nom);
        return 0;
    }
    if (!art->synthetique && (c->genre == GENRE_FEMININ) != est_mot(art, "une")) {
        erreur(a, art, grym_formater("Accord : « comme %s %s ».", c->genre == GENRE_FEMININ ? "une" : "un", nom));
        free(nom);
        return 0;
    }
    n->texte2 = nom;
    n->fin = fin_jeton(&a->j[k - 1]);
    a->i = k;
    return 1;
}

/* À l'appel, « , avec le délai de 10 et le ton de « ferme » » (2.98) : chaque facultatif écrit prend sa valeur ; les autres,
 * une copie de leur valeur de départ. n->entier : un bit par facultatif écrit ; n->texte3 : leurs noms et genres, pour
 * l'imprimeur (« 1délai␟2ton »). Rend 0 sur une erreur. */
static int facultatifs_appel(Analyse *a, const Symbole *s, Noeud *n) {
    const Noeud *fac = s->facultatifs;
    Noeud *donnes[32] = { 0 };
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "avec")) {
        a->i += 2;
        for (;;) {
            const Jeton *tart = cour(a);
            const Article art = article_de(tart);
            if (art != ART_LE && art != ART_LA && art != ART_L && art != ART_IMPLICITE) {   /* implicite : la forme compacte */
                erreur(a, tart, grym_dupliquer("Un facultatif s'écrit avec son article : « , avec le délai de 10 »."));
                break;
            }
            avancer(a);
            /* le nom le plus long parmi les facultatifs de l'action, suivi de « de », « d' » ou « du » */
            int q = -1;
            size_t fin_nom = 0;
            if (cour(a)->type == J_CROCHETS)   /* « [délai] », de la forme compacte */
                for (size_t r = 0; r < fac->nb_enfants && r < 32 && q < 0; r++)
                    if (strcmp(cour(a)->valeur, fac->enfants[r]->texte) == 0 && a->i + 1 < a->n
                        && (de_ou_d(&a->j[a->i + 1]) || est_mot(&a->j[a->i + 1], "du"))) { q = (int)r; fin_nom = a->i + 1; }
            for (size_t r = 0; cour(a)->type != J_CROCHETS && r < fac->nb_enfants && r < 32; r++) {   /* le plus long */
                size_t f = a->i;
                while (f < a->n && mot_de_nom(a, f)) {
                    f++;
                    char *c = cle(a, a->i, f);
                    const int pareil = strcmp(c, fac->enfants[r]->texte) == 0;
                    free(c);
                    if (pareil && f > fin_nom && f < a->n && (de_ou_d(&a->j[f]) || est_mot(&a->j[f], "du"))) { q = (int)r; fin_nom = f; }
                }
            }
            if (q < 0) {
                Chaine noms = {0};
                for (size_t r = 0; r < fac->nb_enfants; r++) {
                    if (r) chaine_ajouter(&noms, r + 1 == fac->nb_enfants ? " ou " : ", ");
                    chaine_ajouter(&noms, "« ");
                    chaine_ajouter(&noms, fac->enfants[r]->texte);
                    chaine_ajouter(&noms, " »");
                }
                char *l = chaine_rendre(&noms);
                erreur(a, cour(a), grym_formater("« %s » a pour facultatifs %s, suivis de « de » et de leur valeur : « , avec le %s de … ».",
                                                 s->nom, l, fac->enfants[0]->texte));
                free(l);
                break;
            }
            if (donnes[q]) {
                erreur(a, cour(a), grym_formater("Le facultatif « %s » est déjà donné.", fac->enfants[q]->texte));
                break;
            }
            a->i = fin_nom;
            const Jeton *de = cour(a);
            avancer(a);
            if (est_mot(de, "du")) { a->article_force = ART_LE; a->jeton_force = de; }
            Noeud *v;
            const Jeton *apres_v = voir(a, 1);
            if ((est_mot(cour(a), "vrai") || est_mot(cour(a), "faux"))   /* « avec la quittance différée de vrai » (3.10) */
                && (apres_v->type == J_POINT || apres_v->type == J_VIRGULE || est_mot(apres_v, "et"))) {
                v = feuille(N_BOOLEEN, cour(a));
                avancer(a);
            } else v = cour(a)->type == J_PAR_OUV && groupe_logique(a) ? element_logique(a) : comparaison(a);
            a->article_force = ART_AUCUN;
            if (!v) break;
            donnes[q] = v;
            if (!est_mot(cour(a), "et")) break;
            avancer(a);
        }
        if (a->echec) {
            for (int r = 0; r < 32; r++) noeud_liberer(donnes[r]);
            return 0;
        }
    }
    Chaine noms = {0};
    for (size_t r = 0; r < fac->nb_enfants && r < 32; r++) {
        if (donnes[r]) n->entier |= 1 << r;
        noeud_ajouter(n, donnes[r] ? donnes[r] : noeud_copier(fac->enfants[r]->enfants[0]));
        if (r) chaine_ajouter(&noms, "\x1f");
        chaine_ajouter(&noms, fac->enfants[r]->forme == 2 ? "2" : "1");
        chaine_ajouter(&noms, fac->enfants[r]->texte);
    }
    n->texte3 = chaine_rendre(&noms);
    if (n->nb_enfants) n->fin = n->enfants[n->nb_enfants - 1]->fin;
    return 1;
}

static Noeud *appel_action(Analyse *a, Symbole *s, size_t fin) {
    Jeton *t = cour(a);
    if (a->formule == 1)
        return erreur(a, t, grym_formater("Un calcul n'appelle pas d'action : « %s » est une action.", s->nom));
    a->i = fin;
    Noeud *n = noeud_creer(P_APPEL, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(s->nom);
    int nb = 0;
    if (cour(a)->type != J_POINT && cour(a)->type != J_FIN
        && !(cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "qui") && est_mot(voir(a, 2), "donne"))   /* sans argument (2.57) */
        && !(cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "avec") && s->facultatifs)   /* « Saluer, avec … » (2.98) */
        && !(est_mot(cour(a), "comme") && (est_mot(voir(a, 1), "un") || est_mot(voir(a, 1), "une")))) {
        for (;;) {
            /* un argument logique entre parenthèses, « (le reste > 0 et le dé ≤ 15) » (§ 9.2) : un groupe logique,
             * comme dans une condition ; avant le 21 octobre 2026, la parenthèse attendait un calcul et était refusée */
            Noeud *arg = cour(a)->type == J_PAR_OUV && groupe_logique(a) ? element_logique(a) : comparaison(a);
            if (!arg) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, arg);
            n->fin = arg->fin;
            nb++;
            if (!est_mot(cour(a), "et")) break;
            avancer(a);
        }
    }
    const int nb_fac = s->facultatifs ? (int)s->facultatifs->nb_enfants : 0;
    if (nb != s->nb_parametres - nb_fac) {
        char *att = pluriel(s->nb_parametres - nb_fac, "paramètre");
        erreur(a, t, grym_formater("« %s » attend %s%s, %d donné%s.", s->nom, att, nb_fac ? " (et des facultatifs, après « , avec »)" : "",
                                   nb, nb > 1 ? "s" : ""));
        free(att);
        noeud_liberer(n);
        return NULL;
    }
    if (nb_fac && !facultatifs_appel(a, s, n)) { noeud_liberer(n); return NULL; }
    if (!verifier_arguments(a, s, n) || !comme_classe(a, s, n)) { noeud_liberer(n); return NULL; }   /* 3.00 */
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "qui") && est_mot(voir(a, 2), "donne")) {
        /* « Faire une quittance pour le p et 120, qui donne la q. » (2.57) : ce que l'action rend, dans une variable */
        if (!s->rend) {
            Noeud *r = erreur(a, voir(a, 2), grym_formater("« %s » ne rend rien : écris « Rendre … » dans l'action.", s->nom));
            noeud_liberer(n);
            return r;
        }
        a->i += 3;
        Jeton *tart = cour(a);
        Article art = article_de(tart);
        if (art == ART_IMPLICITE) art = ART_AUCUN;
        if (art != ART_AUCUN) avancer(a);
        const size_t d = a->i;
        size_t f = d;
        if (a->j[d].type == J_CROCHETS) f = d + 1;   /* la forme compacte : « [q] » */
        else while (f < a->n && mot_de_nom(a, f)) f++;
        if (f == d) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("Le nom qui reçoit la valeur : « , qui donne la q »."));}
        char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, f);
        a->i = f;
        if (!fin_phrase(a, 0)) { free(nom); noeud_liberer(n); return NULL; }
        Symbole *v = visible(a, nom);
        if (v && v->sorte != S_VARIABLE) {
            Noeud *r = erreur(a, &a->j[d], grym_formater("« %s » n'est pas une variable : elle ne reçoit pas de valeur.", nom));
            free(nom);
            noeud_liberer(n);
            return r;
        }
        int local = v ? v->local : -1;
        /* 3.72 : lu avant de déclarer : portee_declarer peut déplacer la table des symboles, et « s » avec elle (lecture
         * après libération, chute de test_atelier sous macOS le 2 décembre 2026, retrouvée par AddressSanitizer) */
        const int rend_liste = s->rend_liste;
        if (!v) {
            portee_declarer(a->portee, nom, genre_de(art), tart->ligne);
            if (a->formule) a->portee->s[a->portee->n - 1].local = local = a->nb_locaux++;
        }
        n->type = N_APPEL;   /* l'appel devient une valeur */
        {   /* 3.35 : la variable prend le type que rend l'action, comme « vaut » */
            Symbole *sv = visible(a, nom);
            if (sv && sv->sorte == S_VARIABLE) {
                const char *te = type_deduit(a, n);
                if (te && (!v || !sv->type_deduit)) { free(sv->type_deduit); sv->type_deduit = grym_dupliquer(te); }
                if (local < 0) {
                    char *cle = grym_formater("G\x1f%s", nom);
                    const char *ti = indice(cle);
                    if (ti && !sv->type_deduit) sv->type_deduit = grym_dupliquer(ti);
                    noter_indice(a, cle, n);
                }
            }
        }
        {   /* 3.72 : la variable reçoit une liste ; ce qu'elle reçoit ensuite par « , qui donne » la redit */
            Symbole *sv = visible(a, nom);
            if (sv && sv->sorte == S_VARIABLE) sv->rend_liste = rend_liste;
        }
        Noeud *m = noeud_creer(v ? P_MODIFICATION : P_CREATION, t->ligne, t->colonne, t->debut);
        m->local = local;
        m->texte = nom;
        m->article = art;
        m->forme = 9;   /* « , qui donne … » : réimprimée ainsi */
        if (v && v->permises) m->texte2 = grym_dupliquer(v->permises);   /* une variable d'un type nommé (§ 16.16) */
        noeud_ajouter(m, n);
        m->fin = fin_jeton(&a->j[a->i - 1]);
        return m;
    }
    if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
    return n;
}

/* Action visible dont le nom commence la phrase (plus longue correspondance). Un nom qui finit par « de » s'appelle
 * aussi avec « du », « des » ou « d' » : « Acquitter le solde du relevé. » pour « Pour acquitter le solde d'un relevé : ».
 * La contraction rend son article à l'argument, comme « suivi du » (§ 4.4). */
static Symbole *action_en_tete(Analyse *a, size_t *fin) {
    size_t f = a->i;
    while (f < a->n && mot_de_nom(a, f)) f++;
    for (size_t k = f; k > a->i; k--) {
        char *c = cle(a, a->i, k);
        Symbole *s = visible(a, c);
        free(c);
        if (s && s->sorte == S_ACTION) { *fin = k; return s; }
        const Jeton *x = &a->j[k - 1];
        const int du = est_mot(x, "du"), des = est_mot(x, "des"), elision = x->type == J_ELISION && strcmp(x->valeur, "d") == 0;
        if (k - 1 > a->i && (du || des || elision)) {
            char *debut = cle(a, a->i, k - 1), *avec_de = grym_formater("%s de", debut);
            Symbole *t = visible(a, avec_de);
            free(debut);
            free(avec_de);
            if (t && t->sorte == S_ACTION) {
                *fin = k;
                if (du || des) { a->article_force = du ? ART_LE : ART_LES; a->jeton_force = (Jeton *)x; }
                return t;
            }
        }
    }
    return NULL;
}

/* ---------------------------------------------------------------- */
/* Boucles et Selon (§ 10)                                          */
/* ---------------------------------------------------------------- */

/* Consomme une suite de mots fixes (« de la boucle ») ; 0 et une erreur sinon. */
static int mots_fixes(Analyse *a, const char *const *mots, int nb) {
    for (int k = 0; k < nb; k++) {
        attendre_mot(a, a->i, mots[k], strlen(mots[k]));
        if (!est_mot(cour(a), mots[k])) {
            erreur_inattendu(a, cour(a));
            return 0;
        }
        avancer(a);
    }
    return 1;
}

static void arrets(Analyse *a, const char *m1, const char *m2) {
    a->nb_arrets = 0;
    if (m1) a->arrets[a->nb_arrets++] = m1;
    if (m2) a->arrets[a->nb_arrets++] = m2;
}

/* Expression suivie d'un mot de liaison : « de 1 à 12 », « 3 fois ». */
static Noeud *expression_avant(Analyse *a, const char *m1, const char *m2) {
    arrets(a, m1, m2);
    Noeud *e = expression(a);
    arrets(a, NULL, NULL);
    return e;
}

static int de_ou_d(const Jeton *t) {
    return est_mot(t, "de") || (t->type == J_ELISION && strcmp(t->valeur, "d") == 0);
}

/* « le calendrier des séances », « de garde », « du cabinet », « d'agenda » (3.63) : le mot qui lie fait partie du nom. */
static int lien_de_calendrier(const Jeton *t) {
    return de_ou_d(t) || est_mot(t, "des") || est_mot(t, "du");
}

/* Le nom d'un calendrier en forme compacte, « d agenda » pour « d'agenda » : l'apostrophe y devient une espace. */
static int meme_nom_compact(const char *compact, const char *nom) {
    for (;; compact++, nom++) {
        const char c = *compact == '\'' ? ' ' : *compact, n = *nom == '\'' ? ' ' : *nom;
        if (c != n) return 0;
        if (!c) return 1;
    }
}

/* « … de la transcription », « … du texte », « … d'une phrase », « … de « CQ CQ » » : le texte dont on prend les mots
 * (2.81), lu après « de », « d' » ou « du » ; le jeton courant est cette préposition. */
static Noeud *mots_de(Analyse *a) {
    const Jeton *p = cour(a);
    if (est_mot(p, "du")) {
        avancer(a);
        a->article_force = ART_LE;
        a->jeton_force = p;
        Noeud *x = base(a);
        a->article_force = ART_AUCUN;
        return x;
    }
    avancer(a);
    return base(a);
}

/* Tant que condition , phrase | : bloc */
static Noeud *tant_que(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    avancer(a);
    static const char *const QUE[] = { "que" };
    if (!mots_fixes(a, QUE, 1)) return NULL;
    Noeud *cond = valeur(a);
    if (!cond) return NULL;
    if (!peut_etre_condition(cond)) {
        noeud_liberer(cond);
        return erreur(a, t, grym_dupliquer("Condition attendue après « Tant que » : un calcul seul "
                                           "n'est ni vrai ni faux."));
    }
    int forme = 0;
    a->boucle++;
    Noeud *corps = branche(a, colonne, "Tant que", &forme);
    a->boucle--;
    if (!corps) { noeud_liberer(cond); return NULL; }
    Noeud *n = noeud_creer(P_TANT_QUE, t->ligne, t->colonne, t->debut);
    n->forme = forme;
    noeud_ajouter(n, cond);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

/* Répéter expression fois , phrase | : bloc */
static Noeud *repeter(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    avancer(a);
    Noeud *nb = expression_avant(a, "fois", NULL);
    if (!nb) return NULL;
    static const char *const FOIS[] = { "fois" };
    if (!mots_fixes(a, FOIS, 1)) { noeud_liberer(nb); return NULL; }
    int case_reste = a->nb_locaux++;
    int forme = 0;
    a->boucle++;
    Noeud *corps = branche(a, colonne, "Répéter", &forme);
    a->boucle--;
    if (!corps) { noeud_liberer(nb); return NULL; }
    Noeud *n = noeud_creer(P_REPETER, t->ligne, t->colonne, t->debut);
    n->forme = forme;
    n->entier = case_reste;
    noeud_ajouter(n, nb);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

/* Pour chaque nom de début à fin [ par pas de pas ] , phrase | : bloc */
/* « Pour chaque client conservé [dont …] [, par nom [décroissant]] : » (§ 16.4) */
static Noeud *pour_chaque_conserve(Analyse *a, int colonne, const Jeton *t, const Classe *e, size_t apres, size_t de,
                                   const char *multiple, const char *singulier) {
    int corbeille = !de && a->corbeille;
    const Jeton *tnom = cour(a);
    char *nom = grym_dupliquer(multiple ? singulier : e->nom);
    if (visible(a, nom) && multiple) {
        erreur(a, tnom, grym_formater("« %s » existe déjà : renomme-le, car « Pour chaque %s de … » donne ce nom "
                                      "à l'objet de chaque tour.", nom, nom));
        free(nom);
        return NULL;
    }
    if (visible(a, nom)) {
        erreur(a, tnom, grym_formater("« %s » existe déjà : renomme-le, car « Pour chaque %s %s » donne ce nom "
                                      "à l'objet de chaque tour.", nom, nom,
                                      e->genre == GENRE_FEMININ ? "conservée" : "conservé"));
        free(nom);
        return NULL;
    }
    Noeud *objet = NULL;
    if (de) {   /* « Pour chaque œuvre de bach » (§ 16.10) */
        objet = objet_de(a, multiple ? NULL : e, de);
        if (!objet) { free(nom); return NULL; }
    } else {
        a->i = apres;
    }
    Noeud *cond;
    if (!clause_dont(a, e, &cond)) { free(nom); noeud_liberer(objet); return NULL; }
    Noeud *cherche = noeud_creer(N_CHERCHER, t->ligne, t->colonne, t->debut);
    cherche->texte = grym_dupliquer(e->nom);
    cherche->forme = 0;
    cherche->negation = corbeille;
    if (cond) noeud_ajouter(cherche, cond);
    if (objet) { cherche->op = multiple ? 'M' : 'I'; noeud_ajouter(cherche, objet); }
    if (multiple) cherche->texte3 = grym_dupliquer(multiple);
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "par")) {
        avancer(a);
        avancer(a);
        size_t d = a->i, k = d;
        if (a->j[k].type == J_CROCHETS) k++;
        else while (mot_de_nom(a, k) && !est_mot(&a->j[k], "décroissant") && !est_mot(&a->j[k], "croissant")) k++;
        if (k > d && article_de(&a->j[d]) != ART_AUCUN) d++;   /* « par le nom » */
        char *champ = k > d ? (a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k)) : NULL;
        const char *type = champ ? type_du_champ(a->portee, e, champ) : NULL;
        if (!champ || !type || type_fichier(type) || !type_de_base(type)) {
            erreur(a, &a->j[d], champ && !type
                ? grym_formater("« %s » n'est pas un champ %s %s.", champ, e->genre == GENRE_FEMININ ? "de la" : "du", e->nom)
                : grym_dupliquer("Tri attendu sur un champ de texte, de nombre, de date ou vrai ou faux : « , par nom »."));
            free(champ);
            free(nom);
            noeud_liberer(cherche);
            return NULL;
        }
        cherche->texte2 = champ;
        a->i = k;
        if (est_mot(cour(a), "décroissant")) { cherche->entier = 1; avancer(a); }
        else if (est_mot(cour(a), "croissant")) avancer(a);
    }
    size_t sauve = a->portee->n;
    portee_declarer(a->portee, nom, multiple ? GENRE_LIBRE : e->genre, t->ligne);
    Symbole *tour = &a->portee->s[a->portee->n - 1];
    tour->lecture_seule = 1;
    int case_objet = tour->local = a->nb_locaux++;
    int case_liste = a->nb_locaux++;
    a->nb_locaux++;   /* rang dans la liste */
    int forme = 0;
    a->boucle++;
    Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
    a->boucle--;
    portee_tronquer(a->portee, sauve);
    if (!corps) { noeud_liberer(cherche); free(nom); return NULL; }
    Noeud *n = noeud_creer(P_POUR_CONSERVE, t->ligne, t->colonne, t->debut);
    n->texte = nom;
    n->local = case_objet;
    n->entier = case_liste;
    n->forme = forme;
    noeud_ajouter(n, cherche);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

static Noeud *pour_chaque(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    avancer(a);
    avancer(a);   /* chaque */
    {
        size_t apres;
        Classe *e = entite_conservee(a, a->i, 0, &apres);
        if (e) return pour_chaque_conserve(a, colonne, t, e, apres, 0, NULL, NULL);
        if (a->echec) return NULL;
        size_t de;
        const char *champ, *sg;
        /* « Pour chaque interprète de o » (§ 16.13) : le champ multiple l'emporte sur l'entité de même nom
         * quand il en contient les objets ; la machine revient à la relation inverse si l'objet n'a pas ce champ */
        e = multiple_de(a, a->i, 0, &de, &champ, &sg);
        if (a->echec) return NULL;
        size_t de2;
        Classe *ent = entite_de(a, a->i, 0, &de2);
        if (e && (!ent || (ent == e && de2 == de))) {
            int compteur = 0;
            for (size_t q = de + 1; q < a->n; q++) {
                const Jeton *x = &a->j[q];
                if (x->type == J_DEUX_POINTS || x->type == J_VIRGULE || x->type == J_FIN || est_mot(x, "dont")) break;
                if (est_mot(x, "à") || est_mot(x, "au")) { compteur = 1; break; }
            }
            if (!compteur) return pour_chaque_conserve(a, colonne, t, e, 0, de, champ, sg);
        }
        e = entite_de(a, a->i, 0, &de);
        if (e) {
            /* « Pour chaque i de 1 à 9 » garde son sens : un « à » avant « dont », « , » ou « : » en fait un compteur */
            int compteur = 0;
            for (size_t q = de + 1; q < a->n; q++) {
                const Jeton *x = &a->j[q];
                if (x->type == J_DEUX_POINTS || x->type == J_VIRGULE || x->type == J_FIN || est_mot(x, "dont")) break;
                if (est_mot(x, "à") || est_mot(x, "au")) { compteur = 1; break; }
            }
            if (!compteur) return pour_chaque_conserve(a, colonne, t, e, 0, de, NULL, NULL);
        }
        if (a->echec) return NULL;

    }
    size_t d = a->i, k = d;
    if (a->j[k].type == J_CROCHETS) k++;
    else while (mot_de_nom(a, k) && !de_ou_d(&a->j[k]) && !est_mot(&a->j[k], "du")) k++;
    {
        size_t k2 = d, fe;
        if (a->j[k2].type == J_CROCHETS) k2++;
        else while (mot_de_nom(a, k2) && !est_mot(&a->j[k2], "parmi")) k2++;
        if (k2 > d && est_mot(&a->j[k2], "parmi") && est_mot(&a->j[k2 + 1], "les")
            && ((est_mot(&a->j[k2 + 2], "décodages") && est_mot(&a->j[k2 + 3], "wsjt"))
                || tranche_en(a, k2 + 2) >= 0   /* « parmi les 3 premiers éléments des étapes » (3.48) */
                || (est_mot(&a->j[k2 + 2], "lignes") && !visible(a, "lignes")   /* « parmi les lignes de t » (§ 15.9) */
                    && (de_ou_d(&a->j[k2 + 3]) || est_mot(&a->j[k2 + 3], "du") || est_mot(&a->j[k2 + 3], "des")))
                || (est_mot(&a->j[k2 + 2], "segments") && !visible(a, "segments")   /* « parmi les segments de x » (3.39) */
                    && (de_ou_d(&a->j[k2 + 3]) || est_mot(&a->j[k2 + 3], "du")))
                || (est_mot(&a->j[k2 + 2], "voix") && !visible(a, "voix")   /* « parmi les voix de x » (3.40) */
                    && (de_ou_d(&a->j[k2 + 3]) || est_mot(&a->j[k2 + 3], "du")))
                || (a->j[k2 + 2].type == J_NOMBRE && est_mot(&a->j[k2 + 3], "voix") && !visible(a, "voix"))   /* « parmi les 3 voix » */
                || (a->j[k2 + 2].type == J_PAR_OUV && voix_apres_parenthese(a, k2 + 2)))   /* « parmi les (n) voix » */
            && article_de(&a->j[d]) == ART_AUCUN) {
            /* « Pour chaque d parmi les décodages WSJT [du port p] : » (2.88) : lus une fois au début */
            char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k2);
            if (visible(a, nom)) {
                erreur(a, &a->j[d], grym_formater("« %s » existe déjà : choisis un autre nom.", nom));
                free(nom);
                return NULL;
            }
            a->i = k2 + 1;
            Noeud *source = base(a);
            if (!source) { free(nom); return NULL; }
            size_t sauve = a->portee->n;
            portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
            Symbole *s = &a->portee->s[a->portee->n - 1];
            s->lecture_seule = 1;
            int case_el = s->local = a->nb_locaux++;
            int case_ens = a->nb_locaux++;
            a->nb_locaux++;   /* rang */
            int forme = 0;
            a->boucle++;
            while (est_mot(cour(a), "triés") || est_mot(cour(a), "triées")) {   /* « parmi … triés par … » (§ 13.12) */
                source = trier_apres(a, source);
                if (!source) return NULL;
            }
            Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
            a->boucle--;
            portee_tronquer(a->portee, sauve);
            if (!corps) { noeud_liberer(source); free(nom); return NULL; }
            Noeud *n = noeud_creer(P_POUR_TABLEAU, t->ligne, t->colonne, t->debut);
            n->op = 'p';
            n->texte = nom;
            n->local = case_el;
            n->entier = case_ens;
            noeud_ajouter(n, source);
            noeud_ajouter(n, corps);
            n->fin = corps->fin;
            return n;
        }
        if (k2 > d && est_mot(&a->j[k2], "parmi") && est_mot(&a->j[k2 + 1], "les") && est_mot(&a->j[k2 + 2], "ports")
            && est_mot(&a->j[k2 + 3], "série") && (a->j[k2 + 4].type == J_DEUX_POINTS || a->j[k2 + 4].type == J_VIRGULE)
            && article_de(&a->j[d]) == ART_AUCUN) {
            /* « Pour chaque port parmi les ports série : » (2.82) : les ports de l'ordinateur, lus une fois au début */
            if (a->formule == 1)
                return erreur(a, t, grym_dupliquer("Un calcul ne parcourt pas les ports série : parcours-les dans une action."));
            char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k2);
            if (visible(a, nom)) {
                erreur(a, &a->j[d], grym_formater("« %s » existe déjà : choisis un autre nom.", nom));
                free(nom);
                return NULL;
            }
            a->i = k2 + 4;
            Noeud *source = noeud_creer(N_PORTS, a->j[k2 + 1].ligne, a->j[k2 + 1].colonne, a->j[k2 + 1].debut);
            source->fin = fin_jeton(&a->j[k2 + 3]);
            size_t sauve = a->portee->n;
            portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
            Symbole *s = &a->portee->s[a->portee->n - 1];
            s->lecture_seule = 1;
            int case_el = s->local = a->nb_locaux++;
            int case_ens = a->nb_locaux++;
            a->nb_locaux++;   /* rang */
            int forme = 0;
            a->boucle++;
            Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
            a->boucle--;
            portee_tronquer(a->portee, sauve);
            if (!corps) { noeud_liberer(source); free(nom); return NULL; }
            Noeud *n = noeud_creer(P_POUR_TABLEAU, t->ligne, t->colonne, t->debut);
            n->op = 'p';
            n->texte = nom;
            n->local = case_el;
            n->entier = case_ens;
            noeud_ajouter(n, source);
            noeud_ajouter(n, corps);
            n->fin = corps->fin;
            return n;
        }
        if (k2 > d && est_mot(&a->j[k2], "parmi") && est_mot(&a->j[k2 + 1], "les") && est_mot(&a->j[k2 + 2], "mots")
            && (de_ou_d(&a->j[k2 + 3]) || est_mot(&a->j[k2 + 3], "du")) && !ensemble_en(a, k2 + 2, &fe)
            && article_de(&a->j[d]) == ART_AUCUN) {
            /* « Pour chaque mot parmi les mots de la transcription : » (2.81) : les mots du texte, lus une fois au début,
             * dans l'ordre, doublons compris */
            char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k2);
            if (visible(a, nom)) {
                erreur(a, &a->j[d], grym_formater("« %s » existe déjà : choisis un autre nom.", nom));
                free(nom);
                return NULL;
            }
            a->i = k2 + 3;
            Noeud *texte = mots_de(a);
            if (!texte) { free(nom); return NULL; }
            Noeud *source = noeud_creer(N_MOTS, a->j[k2 + 1].ligne, a->j[k2 + 1].colonne, a->j[k2 + 1].debut);
            noeud_ajouter(source, texte);
            source->fin = texte->fin;
            size_t sauve = a->portee->n;
            portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
            Symbole *s = &a->portee->s[a->portee->n - 1];
            s->lecture_seule = 1;
            int case_el = s->local = a->nb_locaux++;
            int case_ens = a->nb_locaux++;
            a->nb_locaux++;   /* rang */
            int forme = 0;
            a->boucle++;
            while (est_mot(cour(a), "triés") || est_mot(cour(a), "triées")) {   /* « parmi … triés par … » (§ 13.12) */
                source = trier_apres(a, source);
                if (!source) return NULL;
            }
            Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
            a->boucle--;
            portee_tronquer(a->portee, sauve);
            if (!corps) { noeud_liberer(source); free(nom); return NULL; }
            Noeud *n = noeud_creer(P_POUR_TABLEAU, t->ligne, t->colonne, t->debut);
            n->op = 'p';
            n->texte = nom;
            n->local = case_el;
            n->entier = case_ens;
            noeud_ajouter(n, source);
            noeud_ajouter(n, corps);
            n->fin = corps->fin;
            return n;
        }
        if (k2 > d && est_mot(&a->j[k2], "parmi") && est_mot(&a->j[k2 + 1], "les")
            && (liste_de_table_en(a, k2 + 2) || ensemble_en(a, k2 + 2, &fe)) && article_de(&a->j[d]) == ART_AUCUN) {
            /* « Pour chaque couleur parmi les couleurs : » (§ 13.9) : l'ensemble figé au début, parcouru dans l'ordre */
            char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k2);
            if (visible(a, nom)) {
                erreur(a, &a->j[d], grym_formater("« %s » existe déjà : choisis un autre nom.", nom));
                free(nom);
                return NULL;
            }
            a->i = k2 + 1;
            Noeud *source = nom_ensemble(a);
            if (!source) { free(nom); return NULL; }
            while (est_mot(cour(a), "triés") || est_mot(cour(a), "triées")) {   /* « parmi les inscrits triés par nom » (§ 13.12) */
                source = trier_apres(a, source);
                if (!source) { free(nom); return NULL; }
            }
            size_t sauve = a->portee->n;
            portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
            Symbole *s = &a->portee->s[a->portee->n - 1];
            s->lecture_seule = 1;
            int case_el = s->local = a->nb_locaux++;
            int case_ens = a->nb_locaux++;
            a->nb_locaux++;   /* rang */
            int forme = 0;
            a->boucle++;
            Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
            a->boucle--;
            portee_tronquer(a->portee, sauve);
            if (!corps) { noeud_liberer(source); free(nom); return NULL; }
            Noeud *n = noeud_creer(P_POUR_TABLEAU, t->ligne, t->colonne, t->debut);
            n->op = 'p';
            n->texte = nom;
            n->local = case_el;
            n->entier = case_ens;
            noeud_ajouter(n, source);
            noeud_ajouter(n, corps);
            n->fin = corps->fin;
            return n;
        }
    }
    if (k > d && est_mot(&a->j[k], "du") && est_mot(&a->j[k + 1], "champ") && a->j[k + 2].type == J_TEXTE
        && article_de(&a->j[d]) == ART_AUCUN) {
        /* « Pour chaque rendez-vous du champ « collection » de la réponse : » (2.60) : chaque élément de la liste, en texte
         * (un objet en JSON, qu'on lit avec « le champ « … » de ») */
        char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
        if (visible(a, nom)) {
            erreur(a, &a->j[d], grym_formater("« %s » existe déjà : choisis un autre nom.", nom));
            free(nom);
            return NULL;
        }
        a->i = k + 1;
        a->article_force = ART_LE;
        a->jeton_force = &a->j[k];
        Noeud *source = base(a);
        a->article_force = ART_AUCUN;
        if (!source) { free(nom); return NULL; }
        if (source->type != N_CHAMP_JSON) {
            noeud_liberer(source);
            free(nom);
            return erreur(a, &a->j[k], grym_dupliquer("« Pour chaque rendez-vous du champ « collection » de la réponse : »."));
        }
        source->type = N_JSON_LISTE;
        size_t sauve = a->portee->n;
        portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
        Symbole *s = &a->portee->s[a->portee->n - 1];
        s->lecture_seule = 1;
        int case_el = s->local = a->nb_locaux++;
        int case_ens = a->nb_locaux++;
        a->nb_locaux++;   /* rang */
        int forme = 0;
        a->boucle++;
        while (est_mot(cour(a), "triés") || est_mot(cour(a), "triées")) {   /* « parmi … triés par … » (§ 13.12) */
            source = trier_apres(a, source);
            if (!source) return NULL;
        }
        Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
        a->boucle--;
        portee_tronquer(a->portee, sauve);
        if (!corps) { noeud_liberer(source); free(nom); return NULL; }
        Noeud *n = noeud_creer(P_POUR_TABLEAU, t->ligne, t->colonne, t->debut);
        n->op = 'p';
        n->texte = nom;
        n->local = case_el;
        n->entier = case_ens;
        noeud_ajouter(n, source);
        noeud_ajouter(n, corps);
        n->fin = corps->fin;
        return n;
    }
    if (k > d && est_mot(&a->j[k], "du") && est_mot(&a->j[k + 1], "tableau") && article_de(&a->j[d]) == ART_AUCUN) {
        /* « Pour chaque ligne du tableau « import.csv » : » (§ 15.5) */
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne lit pas le disque : lis le tableau dans une action."));
        char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
        if (visible(a, nom)) {
            erreur(a, &a->j[d], grym_formater("« %s » existe déjà : choisis un autre nom de ligne.", nom));
            free(nom);
            return NULL;
        }
        a->i = k + 2;
        Noeud *chemin = valeur(a);
        if (!chemin) { free(nom); return NULL; }
        size_t sauve = a->portee->n;
        portee_declarer(a->portee, nom, GENRE_FEMININ, t->ligne);
        Symbole *s = &a->portee->s[a->portee->n - 1];
        s->lecture_seule = 1;
        int case_ligne = s->local = a->nb_locaux++;
        int case_tableau = a->nb_locaux++;
        a->nb_locaux++;   /* rang */
        int forme = 0;
        a->boucle++;
        Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
        a->boucle--;
        portee_tronquer(a->portee, sauve);
        if (!corps) { noeud_liberer(chemin); free(nom); return NULL; }
        Noeud *n = noeud_creer(P_POUR_TABLEAU, t->ligne, t->colonne, t->debut);
        n->texte = nom;
        n->local = case_ligne;
        n->entier = case_tableau;
        n->forme = forme;
        noeud_ajouter(n, chemin);
        noeud_ajouter(n, corps);
        n->fin = corps->fin;
        return n;
    }
    if (k == d)
        return erreur(a, cour(a), grym_dupliquer(
            "Nom du compteur attendu : « Pour chaque mois de 1 à 12 : »."));
    if (article_de(&a->j[d]) != ART_AUCUN)
        return erreur(a, &a->j[d], grym_dupliquer(
            "Le compteur se nomme sans article : « Pour chaque mois de 1 à 12 : »."));
    char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
    if (visible(a, nom)) {
        erreur(a, &a->j[d], grym_formater("« %s » existe déjà : choisis un autre nom de compteur.", nom));
        free(nom);
        return NULL;
    }
    a->i = k;
    attendre_mot(a, a->i, "de", 2);
    attendre_mot(a, a->i, "du", 2);
    int contracte = 0;   /* « du 05.10.2026 au 02.11.2026 » : contraction sans article à porter (§ 12) */
    if (est_mot(cour(a), "du")) {             /* « du début » : de + le */
        contracte |= 2;
        a->article_force = ART_LE;
        a->jeton_force = cour(a);
    } else if (!de_ou_d(cour(a))) {
        free(nom);
        return erreur_inattendu(a, cour(a));
    }
    avancer(a);
    Noeud *debut = expression_avant(a, "à", "au");
    a->article_force = ART_AUCUN;
    if (debut && debut->article != ART_AUCUN) contracte &= ~2;   /* l'article du nom porte déjà la contraction */
    Noeud *fin = NULL, *pas = NULL;
    if (debut && est_mot(cour(a), "au")) contracte |= 4;
    if (debut && complement(a, 'a')) {
        fin = expression_avant(a, "par", NULL);
        a->article_force = ART_AUCUN;
    }
    if (fin && fin->article != ART_AUCUN) contracte &= ~4;
    if (fin) {
        attendre_mot(a, a->i, "par pas de", 10);
        if (est_mot(cour(a), "par")) {
            static const char *const PAS[] = { "par", "pas" };
            if (mots_fixes(a, PAS, 2)) {
                attendre_mot(a, a->i, "de", 2);
                if (!de_ou_d(cour(a))) erreur_inattendu(a, cour(a));
                else {
                    avancer(a);
                    a->duree_permise = 1;       /* « par pas de 1 mois » (§ 14.2) */
                    pas = expression(a);
                    a->duree_permise = 0;
                    if (pas) pas = duree(a, pas);
                }
            }
            if (!pas) { noeud_liberer(fin); fin = NULL; }
        }
    }
    if (!fin) { noeud_liberer(debut); free(nom); return NULL; }

    size_t sauve = a->portee->n;
    portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
    Symbole *compteur = &a->portee->s[a->portee->n - 1];
    compteur->lecture_seule = 1;
    int case_compteur = compteur->local = a->nb_locaux++;
    int case_fin = a->nb_locaux++;
    a->nb_locaux++;   /* case du pas */
    if (pas && pas->type == N_DUREE) a->nb_locaux += 2;   /* date de départ, et nombre d'unités écoulées (§ 14.2) */
    int forme = 0;
    a->boucle++;
    Noeud *corps = branche(a, colonne, "Pour chaque", &forme);
    a->boucle--;
    portee_tronquer(a->portee, sauve);
    if (!corps) {
        noeud_liberer(debut);
        noeud_liberer(fin);
        noeud_liberer(pas);
        free(nom);
        return NULL;
    }
    Noeud *n = noeud_creer(P_POUR_CHAQUE, t->ligne, t->colonne, t->debut);
    n->texte = nom;
    n->local = case_compteur;
    n->entier = case_fin;
    n->forme = (pas ? 1 : 0) | contracte;
    noeud_ajouter(n, debut);
    noeud_ajouter(n, fin);
    if (pas) noeud_ajouter(n, pas);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

/* Sortir de la boucle. | Passer au tour suivant. */
static Noeud *sortie_de_boucle(Analyse *a) {
    Jeton *t = cour(a);
    int sortir = est_mot(t, "sortir");
    avancer(a);
    static const char *const SORTIR[] = { "de", "la", "boucle" };
    static const char *const PASSER[] = { "au", "tour", "suivant" };
    if (!mots_fixes(a, sortir ? SORTIR : PASSER, 3)) return NULL;
    if (!fin_phrase(a, 0)) return NULL;
    if (a->boucle == 0)
        return erreur(a, t, grym_formater("« %s » hors d'une boucle.",
                                          sortir ? "Sortir de la boucle" : "Passer au tour suivant"));
    return noeud_creer(sortir ? P_SORTIR : P_PASSER, t->ligne, t->colonne, t->debut);
}

static Noeud *sujet(const Jeton *t, int case_sujet) {
    Noeud *n = noeud_creer(N_SUJET, t->ligne, t->colonne, t->debut);
    n->local = case_sujet;
    return n;
}

/* Une condition de cas : une valeur, « de a à b », ou une tournure (« négatif », « supérieur à 100 »). */
static Noeud *element_cas(Analyse *a, int case_sujet) {
    Jeton *t = cour(a);
    if (de_ou_d(t)) {
        avancer(a);
        Noeud *x = expression_avant(a, "à", "au");
        if (!x) return NULL;
        if (!complement(a, 'a')) { noeud_liberer(x); return NULL; }
        Noeud *y = expression(a);
        a->article_force = ART_AUCUN;
        if (!y) { noeud_liberer(x); return NULL; }
        Noeud *n = noeud_creer(N_INTERVALLE, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, x);
        noeud_ajouter(n, y);
        n->fin = y->fin;
        return n;
    }
    for (size_t k = 0; k < NB_RELATIONS; k++)
        if (est_mot(t, RELATIONS[k].m) || est_mot(t, RELATIONS[k].f))
            return relation(a, sujet(t, case_sujet), 0, t);
    Noeud *v = expression(a);
    if (!v) return NULL;
    Noeud *n = noeud_creer(N_COMPARAISON, v->ligne, v->colonne, v->debut);
    n->op = '=';
    n->forme = 2;   /* égalité implicite d'un cas */
    n->op_ligne = v->ligne;
    n->op_colonne = v->colonne;
    noeud_ajouter(n, sujet(t, case_sujet));
    noeud_ajouter(n, v);
    n->fin = v->fin;
    return n;
}

/* Selon valeur : puis, indentés, des « Cas … » et un « Autrement » final facultatif. */
static Noeud *selon(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    avancer(a);
    Noeud *s = valeur(a);
    if (!s) return NULL;
    attendre_en(a, a->i, 0);
    attendre_mot(a, a->i, ":", 1);
    if (cour(a)->type != J_DEUX_POINTS) {
        noeud_liberer(s);
        return erreur_inattendu(a, cour(a));
    }
    Jeton *dp = cour(a);
    avancer(a);
    Jeton *premier = cour(a);
    if (premier->type == J_FIN || premier->ligne == dp->ligne || premier->retrait <= colonne) {
        noeud_liberer(s);
        return erreur(a, premier->type == J_FIN || premier->ligne == dp->ligne ? dp : premier,
                      grym_dupliquer("« Selon » sans cas : écris les « Cas … » sur les lignes suivantes, indentés."));
    }
    int c = premier->retrait;
    Noeud *n = noeud_creer(P_SELON, t->ligne, t->colonne, t->debut);
    n->entier = a->nb_locaux++;
    noeud_ajouter(n, s);
    int autrement = 0;
    for (;;) {
        Jeton *u = cour(a);
        if (u->type == J_FIN) break;
        if (u->type == J_REMARQUE) {
            /* moins indentée que les cas, et suivie d'une phrase moins indentée aussi : elle appartient au bloc
             * englobant, comme pour un bloc ordinaire ; le Selon s'arrête avant elle */
            if (premier_de_ligne(a, a->i) && u->retrait < c) {
                size_t k = a->i;
                while (a->j[k].type == J_REMARQUE) k++;
                if (a->j[k].type == J_FIN || (premier_de_ligne(a, k) && a->j[k].retrait < c)) break;
            }
            noeud_ajouter(n, feuille(P_REMARQUE, u));
            avancer(a);
            continue;
        }
        if (!premier_de_ligne(a, a->i) || u->retrait < c) break;
        if (u->retrait > c) {
            noeud_liberer(n);
            return erreur(a, u, grym_dupliquer("Indentation inattendue : les cas s'alignent les uns sous les autres."));
        }
        attendre_mot(a, a->i, "Cas", 3);
        attendre_mot(a, a->i, "Autrement", 9);
        Noeud *cas;
        if (est_mot(u, "cas")) {
            if (autrement) {
                noeud_liberer(n);
                return erreur(a, u, grym_dupliquer("« Autrement » vient après tous les cas."));
            }
            avancer(a);
            cas = noeud_creer(N_CAS, u->ligne, u->colonne, u->debut);
            for (;;) {
                Noeud *e = element_cas(a, n->entier);
                if (!e) { noeud_liberer(cas); noeud_liberer(n); return NULL; }
                noeud_ajouter(cas, e);
                attendre_mot(a, a->i, "ou", 2);
                if (!est_mot(cour(a), "ou")) break;
                avancer(a);
            }
        } else if (est_mot(u, "autrement")) {
            if (autrement) {
                noeud_liberer(n);
                return erreur(a, u, grym_dupliquer("Un seul « Autrement » par « Selon »."));
            }
            autrement = 1;
            avancer(a);
            cas = noeud_creer(N_CAS, u->ligne, u->colonne, u->debut);
            cas->forme = 1;
        } else {
            noeud_liberer(n);
            return erreur(a, u, grym_dupliquer("« Cas » ou « Autrement » attendu dans un « Selon »."));
        }
        int forme = 0;
        Noeud *corps = branche(a, c, est_mot(u, "cas") ? "Cas" : "Autrement", &forme);
        if (!corps) { noeud_liberer(cas); noeud_liberer(n); return NULL; }
        noeud_ajouter(cas, corps);
        cas->fin = corps->fin;
        noeud_ajouter(n, cas);
        n->fin = corps->fin;
    }
    return n;
}

/* ---------------------------------------------------------------- */
/* Classes et objets (§ 13)                                         */
/* ---------------------------------------------------------------- */

/* Liste des champs « un nom, une date. » ; base : classe (avec lignée et aptitudes) dont
 * les champs ne peuvent pas être repris, ou NULL. */
/* « (texte) », « (nombre entier) », « (client) » : type d'un champ d'entité (§ 16.1). soi : l'entité
 * en cours de déclaration, qui peut se désigner elle-même (« un parrain (client) »). */
static char *lire_type(Analyse *a, const char *soi) {
    Jeton *ouv = cour(a);
    avancer(a);
    free(a->valeurs_lues);
    a->valeurs_lues = NULL;
    free(a->couleurs_lues);
    a->couleurs_lues = NULL;
    if (cour(a)->type == J_TEXTE) {
        /* valeurs permises (§ 16.15) : « (« à faire », « en cours » ou « fini ») » ; un champ texte, fermé */
        Chaine c = {0}, couleurs = {0};
        size_t nb = 0;
        int colore = 0;
        for (;;) {
            Jeton *v = cour(a);
            if (v->type != J_TEXTE) {
                free(chaine_rendre(&couleurs));
                free(chaine_rendre(&c));
                erreur(a, v, grym_dupliquer("Valeur attendue : « (« à faire », « en cours » ou « fini ») »."));
                return NULL;
            }
            if (!v->valeur || !*v->valeur) {
                free(chaine_rendre(&couleurs));
                free(chaine_rendre(&c));
                erreur(a, v, grym_dupliquer("Une valeur permise n'est pas vide."));
                return NULL;
            }
            for (const char *p = c.d, *q; p && nb && !a->echec; p = q ? q + 1 : NULL) {
                q = strchr(p, '\x1e');
                size_t l = q ? (size_t)(q - p) : strlen(p);
                if (strlen(v->valeur) == l && strncmp(p, v->valeur, l) == 0)
                    erreur(a, v, grym_formater("« %s » est déjà dans la liste.", v->valeur));
            }
            if (a->echec) { free(chaine_rendre(&c)); free(chaine_rendre(&couleurs)); return NULL; }
            if (nb) chaine_ajouter(&c, "\x1e");
            chaine_ajouter(&c, v->valeur);
            nb++;
            avancer(a);
            {   /* « « payée » en vert » : la couleur de son étiquette (§ 16.15) */
                static const char *const NOMS[] = {"bleu", "vert", "turquoise", "violet", "gris", "rouge", "orange"};
                static const char LETTRES[] = "bvtpgro";
                char l = '-';
                if (est_mot(cour(a), "en"))
                    for (int q = 0; q < 7; q++)
                        if (est_mot(voir(a, 1), NOMS[q])) { l = LETTRES[q]; avancer(a); avancer(a); colore = 1; break; }
                char lc[2] = {l, 0};
                chaine_ajouter(&couleurs, lc);
            }
            if (cour(a)->type == J_VIRGULE || (cour(a)->type == J_POINT_VIRGULE && cour(a)->synthetique)) { avancer(a); continue; }
            if (est_mot(cour(a), "ou")) {
                avancer(a);
                if (cour(a)->type == J_TEXTE) continue;
            }
            break;
        }
        if (nb < 2 || cour(a)->type != J_PAR_FERM) {
            free(chaine_rendre(&couleurs));
            free(chaine_rendre(&c));
            erreur(a, cour(a), grym_dupliquer(nb < 2 ? "Au moins deux valeurs permises : « (« oui », « non ») »."
                                                     : "Valeurs permises : « (« à faire », « en cours » ou « fini ») »."));
            return NULL;
        }
        avancer(a);
        a->valeurs_lues = chaine_rendre(&c);
        free(a->couleurs_lues);
        a->couleurs_lues = colore ? chaine_rendre(&couleurs) : (free(chaine_rendre(&couleurs)), NULL);
        return grym_dupliquer("texte");
    }
    size_t d = a->i, k = d;
    while (a->j[k].type == J_MOT || a->j[k].type == J_CROCHETS || a->j[k].type == J_ELISION) k++;
    if (k > d && a->j[k].type == J_PAR_FERM) {   /* « (état) » : un type nommé, ses valeurs permises (§ 16.16) */
        char *nt = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
        const TypeNomme *tn = type_nomme(a->portee, nt);
        free(nt);
        if (tn) {
            a->i = k + 1;
            a->valeurs_lues = grym_dupliquer(tn->valeurs);
            return grym_dupliquer("texte");
        }
    }
    if (k == d || a->j[k].type != J_PAR_FERM) {
        erreur(a, a->j[k].type == J_PAR_FERM ? ouv : &a->j[k], grym_dupliquer(
            "Type attendu entre parenthèses : texte, nombre, nombre entier, vrai ou faux, date, fichier, image, "
            "ou le nom d'une entité."));
        return NULL;
    }
    Chaine c = {0};
    for (size_t q = d; q < k; q++) {
        if (q > d && a->j[q - 1].type != J_ELISION) chaine_ajouter(&c, " ");
        chaine_ajouter(&c, a->j[q].valeur);
        if (a->j[q].type == J_ELISION) chaine_ajouter(&c, "'");
    }
    char *type = chaine_rendre(&c);
    int connu = 0;
    for (size_t q = 0; q < sizeof TYPES / sizeof *TYPES; q++) connu |= strcmp(type, TYPES[q]) == 0;
    if (!connu) {
        const Classe *e = classe_de(a->portee, type);
        if ((soi && strcmp(type, soi) == 0) || (e && e->conserve)) connu = 1;
        else {
            erreur(a, &a->j[d], e ? grym_formater("« %s » n'est pas une entité : un lien pointe vers une entité "
                                                  "conservée.", type)
                                  : grym_formater("Type « %s » inconnu : texte, nombre, nombre entier, vrai ou faux, "
                                                  "date, fichier, image, ou le nom d'une entité.", type));
            free(type);
            return NULL;
        }
    }
    a->i = k + 1;
    return type;
}

static Noeud *unaire(Analyse *a);

static int est_fichier_type(const char *t) {
    return t && (type_fichier(t));
}

static char *lire_type(Analyse *a, const char *soi);

/* Suite d'un champ multiple, après son nom : « (travail) » facultatif, le singulier irrégulier, puis
 * « (tâche) », le type, une entité (§ 16.13). Aucune autre mention : l'ensemble part vide. */
static char *lire_ancien_nom(Analyse *a, const Jeton *t);

static int champ_multiple(Analyse *a, Noeud *c, const char *soi) {
    const char *champ = c->texte;
    if (cour(a)->type == J_PAR_OUV) {
        size_t k = a->i + 1;
        if (a->j[k].type == J_CROCHETS) k++;   /* forme compacte : « (travail) » en un seul nom */
        else while (a->j[k].type == J_MOT || a->j[k].type == J_ELISION) k++;
        if (k > a->i + 1 && a->j[k].type == J_PAR_FERM && a->j[k + 1].type == J_PAR_OUV) {
            c->texte3 = a->j[a->i + 1].type == J_CROCHETS ? grym_dupliquer(a->j[a->i + 1].valeur) : cle(a, a->i + 1, k);
            a->i = k + 1;
        }
    }
    if (!c->texte3) {
        char *sg = singulier_regulier(champ);
        int pareil = strcmp(sg, champ) == 0;
        free(sg);
        if (pareil) {
            erreur(a, &a->j[a->i - 1], grym_formater(
                "« %s » : un champ multiple porte un nom au pluriel, « des %ss », ou déclare son singulier entre "
                "parenthèses, « des %s (singulier) (type) ».", champ, champ, champ));
            return 0;
        }
    }
    if (cour(a)->type != J_PAR_OUV) {
        erreur(a, cour(a), grym_formater("Type attendu entre parenthèses : « des %s (genre) », une entité.", champ));
        return 0;
    }
    c->texte2 = lire_type(a, soi);
    if (!c->texte2) return 0;
    if (type_de_base(c->texte2)) {
        erreur(a, &a->j[a->i - 2], grym_formater("« %s » est multiple : son type est une entité, pas « %s ».",
                                                  champ, c->texte2));
        return 0;
    }
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "anciennement")) {   /* § 16.7 : sa table de liaison suit */
        char *ancien = lire_ancien_nom(a, voir(a, 2));
        if (!ancien) return 0;
        if (strcmp(ancien, champ) == 0) {
            erreur(a, voir(a, 2), grym_formater("« %s » est déjà le nom de ce champ.", ancien));
            free(ancien);
            return 0;
        }
        c->ancien = ancien;
        avancer(a);
        avancer(a);
        avancer(a);
    }
    if (cour(a)->type == J_VIRGULE) {
        const Jeton *x = voir(a, 1);
        const char *refus = NULL;
        if (est_mot(x, "facultatif") || est_mot(x, "facultative"))
            refus = "il n'est pas facultatif, un ensemble vide lui suffit";
        else if (est_mot(x, "unique"))
            refus = "il n'est pas unique, plusieurs objets peuvent gagner le même élément";
        else if (est_mot(x, "et") && est_mot(voir(a, 2), "disparaît"))
            refus = "« disparaît avec » ne vaut que pour un lien simple";
        else if (x->type == J_TEXTE || x->type == J_NOMBRE || x->type == J_DATE || x->type == J_MOINS
                 || est_mot(x, "vrai") || est_mot(x, "faux"))
            refus = "il n'a pas de valeur de départ, il part vide";
        if (refus) {
            erreur(a, x, grym_formater("« %s » est multiple : %s.", champ, refus));
            return 0;
        }
    }
    return 1;
}

/* Champs : mode 0 classe ordinaire (sans type), 1 entité (type obligatoire, « unique » permis),
 * 2 aptitude (type facultatif). */
static int lire_champs(Analyse *a, Noeud *n, const Classe *base, int mode, const char *soi) {
    for (;;) {
        Jeton *u = cour(a);
        Genre gc = GENRE_LIBRE;
        attendre_mot(a, a->i, "un", 2);
        attendre_mot(a, a->i, "une", 3);
        if (mode == 1) attendre_mot(a, a->i, "des", 3);
        int multiple = est_mot(u, "des");   /* « des genres (genre) » : un ensemble (§ 16.13) */
        if (!multiple && !est_un(u, &gc)) {
            erreur(a, u, grym_dupliquer("Champ attendu : « un nom », « une date »."));
            return 0;
        }
        if (multiple && mode != 1) {
            erreur(a, u, grym_dupliquer("Seule une entité a un champ multiple : « Une œuvre, conservée, a : des genres (genre). »"));
            return 0;
        }
        avancer(a);
        size_t dc = a->i, kc = dc;
        if (a->j[kc].type == J_CROCHETS) kc++;
        else while (mot_de_nom(a, kc)) kc++;
        if (kc == dc) {
            erreur(a, cour(a), grym_dupliquer("Nom de champ attendu après « un »."));
            return 0;
        }
        if (article_de(&a->j[dc]) != ART_AUCUN) {
            erreur(a, &a->j[dc], grym_dupliquer("Un nom de champ ne commence pas par un article."));
            return 0;
        }
        char *champ = a->j[dc].type == J_CROCHETS ? grym_dupliquer(a->j[dc].valeur) : cle(a, dc, kc);
        char *probleme = NULL;
        Genre autre;
        for (size_t q = 0; q < n->nb_enfants && !probleme; q++)
            if (strcmp(n->enfants[q]->texte, champ) == 0) probleme = grym_formater("Champ « %s » déjà nommé.", champ);
        Symbole *sy = visible(a, champ);
        if (!probleme && sy && sy->sorte != S_VARIABLE)
            probleme = grym_formater("« %s » est %s : un champ ne peut pas porter ce nom.", champ,
                                     sy->sorte == S_CALCUL ? "un calcul" : "une action");
        const Classe *origine = NULL;
        if (!probleme && base && classe_champ(a->portee, base, champ, NULL, &origine))
            probleme = grym_formater("« %s » est déjà un champ %s « %s ».", champ,
                                     origine->aptitude ? "de l'aptitude" : "hérité de", origine->nom);
        if (!probleme && base && classe_multiple(a->portee, base, champ, NULL, &origine))
            probleme = grym_formater("« %s » est déjà un champ hérité de « %s ».", champ, origine->nom);
        if (!probleme && !multiple && champ_connu(a->portee, champ, &autre) && autre != gc)
            probleme = grym_formater("« %s » est déjà un champ %s dans une autre classe.", champ,
                                     autre == GENRE_MASCULIN ? "masculin" : "féminin");
        if (probleme) {
            free(champ);
            erreur(a, &a->j[dc], probleme);
            return 0;
        }
        Noeud *c = noeud_creer(N_NOM, u->ligne, u->colonne, u->debut);
        c->texte = champ;
        c->forme = multiple ? 3 : gc == GENRE_FEMININ ? 2 : 1;
        noeud_ajouter(n, c);
        a->i = kc;
        if (multiple) {
            if (!champ_multiple(a, c, soi)) return 0;
            attendre(a, A_POINT);
            attendre_mot(a, a->i, ",", 1);
            if (cour(a)->type == J_VIRGULE) { avancer(a); continue; }
            if (cour(a)->type == J_POINT) { avancer(a); break; }
            erreur_inattendu(a, cour(a));
            return 0;
        }
        if (cour(a)->type == J_PAR_OUV) {
            if (mode == 0) {
                erreur(a, cour(a), grym_dupliquer("Seuls les champs d'une entité ou d'une aptitude ont un type : "
                                                  "« Un client, conservé, a : »."));
                return 0;
            }
            c->texte2 = lire_type(a, soi);
            if (!c->texte2) return 0;
            if (a->valeurs_lues) { c->texte3 = a->valeurs_lues; a->valeurs_lues = NULL; }   /* valeurs permises (§ 16.15) */
            if (a->couleurs_lues) { c->couleurs = a->couleurs_lues; a->couleurs_lues = NULL; }   /* leurs couleurs */
        } else if (mode == 1) {
            erreur(a, cour(a), grym_formater("Type attendu entre parenthèses : « un %s (texte) ».", champ));
            return 0;
        }
        for (;;) {
            if (cour(a)->type == J_VIRGULE && (est_mot(voir(a, 1), "facultatif") || est_mot(voir(a, 1), "facultative"))
                && !(c->entier & 1)) {
                /* « , facultatif » : le champ peut rester absent (§ 16.9) */
                const Jeton *tf = voir(a, 1);
                if (!tf->synthetique && est_mot(tf, "facultative") != (gc == GENRE_FEMININ)) {
                    erreur(a, tf, grym_formater("Accord : « %s ».", gc == GENRE_FEMININ ? "facultative" : "facultatif"));
                    return 0;
                }
                c->entier |= 1;
                avancer(a);
                avancer(a);
                continue;
            }
            if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "et") && est_mot(voir(a, 2), "disparaît")
                && est_mot(voir(a, 3), "avec") && (est_mot(voir(a, 4), "elle") || est_mot(voir(a, 4), "lui"))
                && !(c->entier & 2)) {
                /* « , et disparaît avec elle » : supprimé avec l'objet que le lien désigne (§ 16.12) */
                const Jeton *pron = voir(a, 4);
                if (!c->texte2 || type_de_base(c->texte2) || mode != 1) {
                    erreur(a, voir(a, 2), grym_dupliquer("Seul un lien d'entité « disparaît avec » l'objet qu'il désigne."));
                    return 0;
                }
                const Classe *cible = classe_de(a->portee, c->texte2);
                if (cible && !pron->synthetique && est_mot(pron, "elle") != (cible->genre == GENRE_FEMININ)) {
                    erreur(a, pron, grym_formater("Accord : « avec %s ».", cible->genre == GENRE_FEMININ ? "elle" : "lui"));
                    return 0;
                }
                c->entier |= 2;
                for (int q = 0; q < 5; q++) avancer(a);
                continue;
            }
            if (cour(a)->type == J_VIRGULE && (est_mot(voir(a, 1), "transcrit") || est_mot(voir(a, 1), "transcrite"))
                && !c->transcrit_de) {
                /* « , transcrite du mémo » : le texte que la machine tire d'un champ (son) (§ 15.8) */
                const Jeton *tt = voir(a, 1);
                if (!tt->synthetique && est_mot(tt, "transcrite") != (gc == GENRE_FEMININ)) {
                    erreur(a, tt, grym_formater("Accord : « %s ».", gc == GENRE_FEMININ ? "transcrite" : "transcrit"));
                    return 0;
                }
                if (mode != 1 || !c->texte2 || strcmp(c->texte2, "texte") != 0 || c->texte3) {
                    erreur(a, tt, grym_dupliquer("Seul un champ de texte d'une entité est transcrit : « une note (texte), transcrite du mémo »."));
                    return 0;
                }
                size_t d = a->i + 2;   /* « du mémo », « de la note vocale », « de l'enregistrement » */
                if (est_mot(&a->j[d], "du")) d++;
                else if (est_mot(&a->j[d], "de") && (est_mot(&a->j[d + 1], "la") || (a->j[d + 1].type == J_ELISION && strcmp(a->j[d + 1].valeur, "l") == 0))) d += 2;
                else if (a->j[d].type == J_ELISION && strcmp(a->j[d].valeur, "d") == 0) d++;
                else {
                    erreur(a, &a->j[d], grym_dupliquer("« transcrite du mémo » : le champ (son) attendu après « du »."));
                    return 0;
                }
                size_t k = d;
                while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN
                       && a->j[k].type != J_POINT_VIRGULE && !est_mot(&a->j[k], "et")) k++;
                char *source = k > d ? (a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k)) : NULL;
                const Noeud *src = NULL;
                for (size_t q = 0; source && q < n->nb_enfants; q++)
                    if (n->enfants[q]->texte && strcmp(n->enfants[q]->texte, source) == 0) src = n->enfants[q];
                if (!src || !src->texte2 || strcmp(src->texte2, "son") != 0) {
                    erreur(a, &a->j[d], source ? grym_formater("« %s » : un champ (son) de l'entité, déclaré avant celui-ci.", source)
                                               : grym_dupliquer("Le champ (son) à transcrire est attendu."));
                    free(source);
                    return 0;
                }
                c->transcrit_de = source;
                a->i = k;
                continue;
            }
            if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "anciennement") && !c->ancien) {
                /* « , anciennement « client » » : le champ s'appelait ainsi ; la migration le renomme (§ 16.7) */
                if (mode != 1) {
                    erreur(a, voir(a, 1), grym_dupliquer("Seul un champ d'entité se renomme : « un patient (patient), "
                                                         "anciennement « client » »."));
                    return 0;
                }
                char *ancien = lire_ancien_nom(a, voir(a, 2));
                if (!ancien) return 0;
                if (strcmp(ancien, champ) == 0) {
                    erreur(a, voir(a, 2), grym_formater("« %s » est déjà le nom de ce champ.", ancien));
                    free(ancien);
                    return 0;
                }
                c->ancien = ancien;
                avancer(a);
                avancer(a);
                avancer(a);
                continue;
            }
            if (cour(a)->type == J_VIRGULE && (est_mot(voir(a, 1), "abandonné") || est_mot(voir(a, 1), "abandonnée"))
                && !(c->entier & ABANDONNE)) {
                /* « , abandonné » (2.49) : le champ ne sert plus ; la migration efface ses valeurs, même conservées */
                if (mode != 1) {
                    erreur(a, voir(a, 1), grym_dupliquer("Seul un champ d'entité s'abandonne : « un code (texte), abandonné »."));
                    return 0;
                }
                c->entier |= ABANDONNE;
                avancer(a);
                avancer(a);
                continue;
            }
            if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "unique") && c->op != 'U') {
                if (mode != 1) {
                    erreur(a, voir(a, 1), grym_dupliquer("Seul un champ d'entité est unique."));
                    return 0;
                }
                c->op = 'U';
                avancer(a);
                avancer(a);
                continue;
            }
            /* « , « Suisse » au départ » : valeur des objets déjà conservés quand le champ apparaît (§ 16.7) */
            /* par voir(), qui s'arrête au dernier jeton : lus par leur rang seul (a->j[q]), ces jetons se cherchaient après
             * la fin du tableau quand le texte s'arrête sur le dernier champ, sans point final (29 novembre 2026) */
            const size_t q = voir(a, 1)->type == J_MOINS ? 2 : 1;
            const Jeton *jq = voir(a, q);
            int litteral = jq->type == J_TEXTE || jq->type == J_NOMBRE || jq->type == J_DATE
                           || jq->type == J_HEURE   /* « 08:00 au départ » (§ 14.7) */
                           || est_mot(jq, "vrai") || est_mot(jq, "faux");
            if (cour(a)->type == J_VIRGULE && litteral && est_mot(voir(a, q + 1), "au") && est_mot(voir(a, q + 2), "départ")
                && !c->nb_enfants) {
                if (mode != 1) {
                    erreur(a, jq, grym_dupliquer("Seul un champ d'entité a une valeur de départ."));
                    return 0;
                }
                avancer(a);
                Noeud *v;
                if (est_mot(cour(a), "vrai") || est_mot(cour(a), "faux")) {
                    v = feuille(N_BOOLEEN, cour(a));
                    avancer(a);
                } else {
                    v = unaire(a);
                }
                if (!v) return 0;
                if (!verifier_type(a, champ, c->texte2, v)) { noeud_liberer(v); return 0; }
                if (est_fichier_type(c->texte2) || !type_de_base(c->texte2)) {
                    erreur(a, cour(a), grym_formater("« %s » : un fichier ou un lien n'a pas de valeur de départ.", champ));
                    noeud_liberer(v);
                    return 0;
                }
                noeud_ajouter(c, v);
                avancer(a);
                avancer(a);
                continue;
            }
            break;
        }
        attendre(a, A_POINT);
        attendre_mot(a, a->i, ",", 1);
        if (cour(a)->type == J_VIRGULE) { avancer(a); continue; }
        if (cour(a)->type == J_POINT) { avancer(a); break; }
        erreur_inattendu(a, cour(a));
        return 0;
    }
    return 1;
}

/* « anciennement « client » » (§ 16.7) : le nom d'avant, écrit entre guillemets, ramené à la forme d'un nom
 * (minuscules, espaces simples) ; NULL et une erreur si le texte n'en est pas un. */
static char *lire_ancien_nom(Analyse *a, const Jeton *t) {
    if (t->type != J_TEXTE || !t->valeur) {
        erreur(a, t, grym_dupliquer("Le nom d'avant s'écrit entre guillemets : « , anciennement « client » »."));
        return NULL;
    }
    char *m = texte_minuscules(t->valeur);
    Chaine c = {0};
    int espace = 0, lettres = 0;
    for (const unsigned char *p = (const unsigned char *)m; *p; p++) {
        if (*p == ' ' || *p == '\t') { espace = lettres > 0; continue; }
        if (espace) chaine_ajouter(&c, " ");
        espace = 0;
        char u[2] = { (char)*p, 0 };
        chaine_ajouter(&c, u);
        lettres++;
    }
    free(m);
    char *r = chaine_rendre(&c);
    if (!*r) {
        free(r);
        erreur(a, t, grym_dupliquer("Le nom d'avant est vide : « , anciennement « client » »."));
        return NULL;
    }
    return r;
}

/* Nouvelle classe dans la portée (conservée d'une saisie à l'autre). */
static Classe *ajouter_classe(Portee *p, const char *nom, Genre g, const char *parent) {
    Classe *t = grym_allouer((p->nb_classes + 1) * sizeof *t);
    if (p->nb_classes) memcpy(t, p->classes, p->nb_classes * sizeof *t);
    free(p->classes);
    p->classes = t;
    Classe *c = &p->classes[p->nb_classes++];
    c->nom = grym_dupliquer(nom);
    c->genre = g;
    c->parent = parent ? grym_dupliquer(parent) : NULL;
    c->aptitude = 0;
    c->masculin = NULL;
    c->aptitudes = NULL;
    c->nb_aptitudes = 0;
    c->ligne = 0;
    c->fichier = p->fichier_index;
    c->conserve = 0;
    c->hors_fiches = 0;
    c->pluriel = NULL;
    c->champs = NULL;
    c->genres = NULL;
    c->types = NULL;
    c->uniques = NULL;
    c->facultatifs = NULL;
    c->valeurs = NULL;
    c->nb = 0;
    c->multiples = c->singuliers = c->types_multiples = NULL;
    c->nb_multiples = 0;
    return c;
}

/* Champs d'une classe ou d'une aptitude, pris dans sa déclaration (N_NOM ; les N_TEXTE sont des aptitudes). */
static void classe_remplir(Classe *c, const Noeud *n) {
    classe_champs_liberer(c);
    size_t nb = 0, nm = 0;
    for (size_t q = 0; q < n->nb_enfants; q++) nb += n->enfants[q]->type == N_NOM && n->enfants[q]->forme != 3;
    for (size_t q = 0; q < n->nb_enfants; q++) nm += n->enfants[q]->type == N_NOM && n->enfants[q]->forme == 3;
    c->multiples = grym_allouer((nm ? nm : 1) * sizeof *c->multiples);
    c->singuliers = grym_allouer((nm ? nm : 1) * sizeof *c->singuliers);
    c->types_multiples = grym_allouer((nm ? nm : 1) * sizeof *c->types_multiples);
    for (size_t q = 0; q < n->nb_enfants; q++) {
        const Noeud *ch = n->enfants[q];
        if (ch->type != N_NOM || ch->forme != 3 || (ch->entier & ABANDONNE)) continue;
        c->multiples[c->nb_multiples] = grym_dupliquer(ch->texte);
        c->singuliers[c->nb_multiples] = ch->texte3 ? grym_dupliquer(ch->texte3) : singulier_regulier(ch->texte);
        c->types_multiples[c->nb_multiples] = grym_dupliquer(ch->texte2);
        c->nb_multiples++;
    }
    c->champs = grym_allouer((nb ? nb : 1) * sizeof *c->champs);
    c->genres = grym_allouer((nb ? nb : 1) * sizeof *c->genres);
    c->types = grym_allouer((nb ? nb : 1) * sizeof *c->types);
    c->uniques = grym_allouer((nb ? nb : 1) * sizeof *c->uniques);
    c->facultatifs = grym_allouer((nb ? nb : 1) * sizeof *c->facultatifs);
    c->valeurs = grym_allouer((nb ? nb : 1) * sizeof *c->valeurs);
    for (size_t q = 0; q < n->nb_enfants; q++) {
        const Noeud *ch = n->enfants[q];
        if (ch->type != N_NOM || ch->forme == 3 || (ch->entier & ABANDONNE)) continue;   /* abandonné : hors d'usage (2.49) */
        c->champs[c->nb] = grym_dupliquer(ch->texte);
        c->genres[c->nb] = ch->forme == 2 ? GENRE_FEMININ : GENRE_MASCULIN;
        c->types[c->nb] = ch->texte2 ? grym_dupliquer(ch->texte2) : NULL;
        c->uniques[c->nb] = ch->op == 'U';
        c->facultatifs[c->nb] = ch->entier & 1;
        c->valeurs[c->nb] = ch->texte3 ? grym_dupliquer(ch->texte3) : NULL;
        c->nb++;
    }
}

/* Forme masculine régulière : « horodatée » → « horodaté ». */
static char *masculin_regulier(const char *feminin) {
    size_t l = strlen(feminin);
    if (l > 1 && feminin[l - 1] == 'e') return grym_formater("%.*s", (int)(l - 1), feminin);
    return grym_dupliquer(feminin);
}

/* « Une chose horodatée a : » ; forme masculine irrégulière entre parenthèses : « Une chose active (actif) a : ». */
static Noeud *definition_aptitude(Analyse *a, const Jeton *tun) {
    if (!tun->synthetique && !est_mot(tun, "une"))
        return erreur(a, tun, grym_dupliquer("« chose » est féminin : « Une chose horodatée a : »."));
    avancer(a);   /* chose */
    Jeton *tadj = cour(a);
    if (!(tadj->type == J_CROCHETS || (tadj->type == J_MOT && !est_reserve(tadj) && !est_mot(tadj, "a"))))
        return erreur(a, tadj, grym_dupliquer("Adjectif attendu : « Une chose horodatée a : »."));
    char *fem = grym_dupliquer(tadj->valeur);
    avancer(a);
    char *masc = NULL;
    if (cour(a)->type == J_PAR_OUV) {
        Jeton *tm = voir(a, 1);
        if (!(tm->type == J_MOT || tm->type == J_CROCHETS) || voir(a, 2)->type != J_PAR_FERM) {
            free(fem);
            return erreur(a, cour(a), grym_dupliquer("Forme masculine attendue entre parenthèses : « (actif) »."));
        }
        masc = grym_dupliquer(tm->valeur);
        avancer(a); avancer(a); avancer(a);
    }
    char *probleme = NULL;
    if (aptitude_de(a->portee, fem, NULL) || (masc && aptitude_de(a->portee, masc, NULL)))
        probleme = grym_formater("L'aptitude « %s » existe déjà.", fem);
    else if (classe_de(a->portee, fem))
        probleme = grym_formater("« %s » est déjà une classe.", fem);
    if (!probleme && (!est_mot(cour(a), "a") || voir(a, 1)->type != J_DEUX_POINTS)) {
        free(fem);
        free(masc);
        attendre_mot(a, a->i, "a :", 3);
        return erreur_inattendu(a, cour(a));
    }
    if (probleme) { free(fem); free(masc); return erreur(a, tadj, probleme); }
    avancer(a); avancer(a);
    Noeud *n = noeud_creer(P_APTITUDE, tun->ligne, tun->colonne, tun->debut);
    n->texte = fem;
    n->texte2 = masc;
    if (!lire_champs(a, n, NULL, 2, NULL)) { noeud_liberer(n); return NULL; }
    Classe *c = ajouter_classe(a->portee, fem, GENRE_FEMININ, NULL);
    c->aptitude = 1;
    c->masculin = masc ? grym_dupliquer(masc) : masculin_regulier(fem);
    c->ligne = tun->ligne;
    classe_remplir(c, n);
    return n;
}

/* « Un membre est une personne. » (§ 13.5) */
static Noeud *heritage(Analyse *a, const Jeton *tun, Genre g, char *nom, size_t k, int conserve, const char *pluriel) {
    a->i = k + 1;   /* après « est » */
    Jeton *tp = cour(a);
    Genre gp;
    attendre_mot(a, a->i, "un", 2);
    attendre_mot(a, a->i, "une", 3);
    if (!est_un(tp, &gp)) { free(nom); return erreur_inattendu(a, tp); }
    avancer(a);
    size_t d = a->i, f = d;
    Classe *parent = NULL;
    int chose = est_mot(&a->j[d], "chose");
    if (chose) {
        f = d + 1;
        if (!tp->synthetique && gp != GENRE_FEMININ) {
            free(nom);
            return erreur(a, tp, grym_dupliquer("« chose » est féminin : écris « une chose »."));
        }
    } else if (a->j[d].type == J_CROCHETS) {
        parent = classe_de(a->portee, a->j[d].valeur);
        f = d + 1;
    } else {
        size_t q = d;
        while (q < a->n && mot_de_nom(a, q)) q++;
        for (f = q; f > d; f--) {
            char *c = cle(a, d, f);
            parent = classe_de(a->portee, c);
            free(c);
            if (parent) break;
        }
    }
    if (!parent && !chose && !(a->j[d].type == J_CROCHETS || mot_de_nom(a, d))) {
        free(nom);
        return erreur(a, &a->j[d], grym_dupliquer("Classe parente attendue : « Un membre est une personne. »."));
    }
    if (!parent && !chose) {
        size_t q = d + 1;
        while (q < a->n && mot_de_nom(a, q)) q++;
        char *p = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, q);
        erreur(a, &a->j[d], grym_formater("Classe « %s » inconnue : une classe hérite d'une classe déjà déclarée.", p));
        free(p);
        free(nom);
        return NULL;
    }
    if (parent && parent->conserve != conserve) {
        erreur(a, &a->j[d], parent->conserve
            ? grym_formater("« %s » est une entité : écris « %s %s, %s, est %s %s. ».", parent->nom,
                            g == GENRE_FEMININ ? "Une" : "Un", nom, g == GENRE_FEMININ ? "conservée" : "conservé",
                            parent->genre == GENRE_FEMININ ? "une" : "un", parent->nom)
            : grym_formater("« %s » n'est pas une entité : une entité hérite d'une entité.", parent->nom));
        free(nom);
        return NULL;
    }
    if (parent && !tp->synthetique && gp != parent->genre) {
        erreur(a, tp, grym_formater("« %s » est %s : écris « %s %s ».", parent->nom,
                                    parent->genre == GENRE_FEMININ ? "féminin" : "masculin",
                                    parent->genre == GENRE_FEMININ ? "une" : "un", parent->nom));
        free(nom);
        return NULL;
    }
    /* Aptitudes adoptées : adjectifs accordés au nom qu'ils suivent (§ 13.7). */
    a->i = f;
    Genre gn = chose ? GENRE_FEMININ : parent->genre;
    Noeud *n = noeud_creer(P_CLASSE, tun->ligne, tun->colonne, tun->debut);
    n->texte = nom;
    n->texte2 = parent ? grym_dupliquer(parent->nom) : NULL;
    n->texte3 = pluriel ? grym_dupliquer(pluriel) : NULL;
    n->forme = (g == GENRE_FEMININ ? 2 : 1) | 16 | (conserve ? 32 : 0);
    for (;;) {
        Jeton *t = cour(a);
        if (!(t->type == J_CROCHETS || (t->type == J_MOT && !est_reserve(t)))) break;
        int feminin;
        Classe *ap = aptitude_de(a->portee, t->valeur, &feminin);
        char *probleme = NULL;
        if (!ap) probleme = grym_formater("Aptitude « %s » inconnue.", t->valeur);
        else if (!t->synthetique && (gn == GENRE_FEMININ) != feminin)
            probleme = grym_formater("Accord : « %s %s ».", chose ? "chose" : parent->nom,
                                     gn == GENRE_FEMININ ? ap->nom : ap->masculin);
        for (size_t q = 0; ap && q < n->nb_enfants && !probleme; q++)
            if (strcmp(n->enfants[q]->texte, ap->nom) == 0)
                probleme = grym_formater("Aptitude « %s » adoptée deux fois.", ap->nom);
        for (size_t q = 0; ap && conserve && q < ap->nb && !probleme; q++)
            if (!ap->types[q])
                probleme = grym_formater("L'aptitude « %s » a un champ sans type (« %s ») : une entité ne l'adopte "
                                         "pas.", ap->nom, ap->champs[q]);
        if (probleme) { noeud_liberer(n); return erreur(a, t, probleme); }
        Noeud *x = noeud_creer(N_TEXTE, t->ligne, t->colonne, t->debut);
        x->texte = grym_dupliquer(ap->nom);
        noeud_ajouter(n, x);
        avancer(a);
        if (cour(a)->type == J_VIRGULE || est_mot(cour(a), "et")) { avancer(a); continue; }
        break;
    }
    if (chose && !n->nb_enfants) {
        noeud_liberer(n);
        return erreur(a, cour(a), grym_dupliquer("Aptitude attendue : « Un document est une chose horodatée. »."));
    }
    /* Deux sources ne fournissent pas le même champ. */
    for (size_t q = 0; q < n->nb_enfants; q++) {
        Classe *ap = aptitude_de(a->portee, n->enfants[q]->texte, NULL);
        for (size_t k = 0; k < ap->nb; k++) {
            const Classe *origine = NULL;
            int deja = parent && classe_champ(a->portee, parent, ap->champs[k], NULL, &origine);
            for (size_t r = 0; r < q && !deja; r++) {
                Classe *autre = aptitude_de(a->portee, n->enfants[r]->texte, NULL);
                if (champ_propre(autre, ap->champs[k], NULL)) { deja = 1; origine = autre; }
            }
            if (deja) {
                erreur(a, &a->j[a->i - 1], grym_formater("« %s » : l'aptitude « %s » apporte un champ que « %s » a déjà.",
                                                         ap->champs[k], ap->nom, origine->nom));
                noeud_liberer(n);
                return NULL;
            }
        }
    }
    if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
    Classe *c = ajouter_classe(a->portee, nom, g, n->texte2);   /* l'ajout déplace le tableau des classes */
    c->ligne = tun->ligne;
    c->conserve = conserve;
    c->pluriel = pluriel ? grym_dupliquer(pluriel) : NULL;
    c->nb_aptitudes = n->nb_enfants;
    c->aptitudes = n->nb_enfants ? grym_allouer(n->nb_enfants * sizeof *c->aptitudes) : NULL;
    for (size_t q = 0; q < n->nb_enfants; q++) c->aptitudes[q] = grym_dupliquer(n->enfants[q]->texte);
    free(a->a_completer);
    a->a_completer = grym_dupliquer(nom);   /* ses champs peuvent suivre, à la phrase suivante */
    return n;
}

/* « Un client a : un nom, un solde. » */
static Noeud *definition_classe(Analyse *a) {
    Jeton *tun = cour(a);
    Genre g = est_mot(tun, "une") ? GENRE_FEMININ : GENRE_MASCULIN;
    if (!premier_niveau(a, tun)) return NULL;
    avancer(a);
    if (est_mot(cour(a), "chose")) return definition_aptitude(a, tun);
    size_t d = a->i, k = d;
    if (a->j[k].type == J_CROCHETS) k++;
    else while (mot_de_nom(a, k) && !est_mot(&a->j[k], "a")) k++;
    if (k == d)
        return erreur(a, cour(a), grym_dupliquer("Nom de classe attendu : « Un client a : »."));
    size_t fin_nom = k;
    /* « Un cheval (chevaux), conservé, a : » : pluriel irrégulier, puis entité (§ 16.1) */
    const Jeton *tpluriel = NULL, *tconserve = NULL;
    /* 3.151 : un pluriel de plusieurs mots, « Une image clé (images clés), conservée, a : », tel que la forme canonique
       l'écrit (elle l'écrivait déjà ainsi, et ne se relisait pas) ; quatre mots au plus */
    char pluriel_lu[256] = "";
    if (a->j[k].type == J_PAR_OUV && (a->j[k + 1].type == J_MOT || a->j[k + 1].type == J_CROCHETS)) {
        size_t q = k + 1;
        if (a->j[q].type == J_CROCHETS) q++;
        else while (q < a->n && a->j[q].type == J_MOT && q - k <= 4) q++;
        if (q < a->n && a->j[q].type == J_PAR_FERM) {
            size_t lu = 0;
            for (size_t m = k + 1; m < q; m++) {
                const size_t l = strlen(a->j[m].valeur);
                if (lu + l + 2 > sizeof pluriel_lu) break;
                if (lu) pluriel_lu[lu++] = ' ';
                memcpy(pluriel_lu + lu, a->j[m].valeur, l);
                lu += l;
                pluriel_lu[lu] = '\0';
            }
            tpluriel = &a->j[k + 1];
            k = q + 1;
        }
    }
    if (a->j[k].type == J_VIRGULE && (est_mot(&a->j[k + 1], "conservé") || est_mot(&a->j[k + 1], "conservée"))
        && a->j[k + 2].type == J_VIRGULE) {
        tconserve = &a->j[k + 1];
        k += 3;
    }
    /* « Une note, conservée, hors des fiches, a : » : l'entité ne paraît pas dans les fiches (§ 22.3) */
    const Jeton *thors = NULL;
    if (tconserve && est_mot(&a->j[k], "hors") && est_mot(&a->j[k + 1], "des") && est_mot(&a->j[k + 2], "fiches")
        && a->j[k + 3].type == J_VIRGULE) {
        thors = &a->j[k];
        k += 4;
    } else if (!tconserve && a->j[k].type == J_VIRGULE && est_mot(&a->j[k + 1], "hors") && est_mot(&a->j[k + 2], "des")
               && est_mot(&a->j[k + 3], "fiches") && a->j[k + 4].type == J_VIRGULE) {
        thors = &a->j[k + 1];   /* refusé plus bas, avec un message qui dit pourquoi */
        k += 5;
    }
    /* « Un patient, conservé, journalisé, a : » (2.85) : chaque changement d'un de ses objets s'inscrit au journal */
    const Jeton *tjournal = NULL;
    if (tconserve && (est_mot(&a->j[k], "journalisé") || est_mot(&a->j[k], "journalisée")) && a->j[k + 1].type == J_VIRGULE) {
        tjournal = &a->j[k];
        k += 2;
    } else if (!tconserve && a->j[k].type == J_VIRGULE && (est_mot(&a->j[k + 1], "journalisé") || est_mot(&a->j[k + 1], "journalisée"))
               && a->j[k + 2].type == J_VIRGULE) {
        tjournal = &a->j[k + 1];   /* refusé plus bas */
        k += 3;
    }
    /* « Un patient, conservé, anciennement « client », a : » : l'entité s'appelait ainsi (§ 16.7) */
    const Jeton *tancien = NULL;
    if (tconserve && est_mot(&a->j[k], "anciennement") && a->j[k + 2].type == J_VIRGULE) {
        tancien = &a->j[k + 1];
        k += 3;
    } else if (!tconserve && a->j[k].type == J_VIRGULE && est_mot(&a->j[k + 1], "anciennement")
               && a->j[k + 3].type == J_VIRGULE) {
        tancien = &a->j[k + 2];   /* refusé plus bas */
        k += 4;
    }
    int herite = est_mot(&a->j[k], "est");
    if (!herite && (!est_mot(&a->j[k], "a") || a->j[k + 1].type != J_DEUX_POINTS)) {
        a->i = k;
        attendre_mot(a, k, "a :", 3);
        attendre_mot(a, k, "est", 3);
        if (!tconserve && a->j[k].type == J_VIRGULE) attendre_mot(a, k, ", conservé,", 3);
        if (tconserve && !thors) attendre_mot(a, k, "hors des fiches,", 15);   /* § 22.3 */
        if (tconserve && !tancien) attendre_mot(a, k, "anciennement", 12);   /* § 16.7 */
        if (tconserve && !tjournal) attendre_mot(a, k, "journalisé,", 11);   /* 2.85 */
        return erreur_inattendu(a, &a->j[k]);
    }
    if (article_de(&a->j[d]) != ART_AUCUN)
        return erreur(a, &a->j[d], grym_dupliquer("Un nom de classe ne commence pas par un article."));
    if (thors && !tconserve)
        return erreur(a, thors, grym_dupliquer("Seule une entité se tient hors des fiches : « Une note, conservée, hors des "
                                               "fiches, a : »."));
    if (tancien && !tconserve)
        return erreur(a, tancien, grym_dupliquer("Seule une entité se renomme : « Un patient, conservé, anciennement "
                                                 "« client », a : »."));
    if (tjournal && !tconserve)
        return erreur(a, tjournal, grym_dupliquer("Seule une entité tient un journal : « Un patient, conservé, journalisé, a : »."));
    if (tjournal && !tjournal->synthetique && est_mot(tjournal, "journalisée") != (g == GENRE_FEMININ))
        return erreur(a, tjournal, grym_formater("Accord : « %s ».", g == GENRE_FEMININ ? "journalisée" : "journalisé"));
    if (tpluriel && !tconserve)
        return erreur(a, tpluriel, grym_dupliquer("Seule une entité déclare son pluriel : « Un cheval (chevaux), conservé, a : »."));
    if (tconserve && !tconserve->synthetique && est_mot(tconserve, "conservée") != (g == GENRE_FEMININ))
        return erreur(a, tconserve, grym_formater("Accord : « %s ».", g == GENRE_FEMININ ? "conservée" : "conservé"));
    char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, fin_nom);
    if (aptitude_de(a->portee, nom, NULL)) {
        erreur(a, &a->j[d], grym_formater("« %s » est une aptitude, pas une classe.", nom));
        free(nom);
        return NULL;
    }
    if (tconserve && type_de_base(nom)) {
        erreur(a, &a->j[d], grym_formater("« %s » est un type : une entité ne peut pas porter ce nom.", nom));
        free(nom);
        return NULL;
    }
    Classe *existante = classe_de(a->portee, nom);
    int complement = existante && !herite && a->a_completer && strcmp(a->a_completer, nom) == 0
                     && existante->nb == 0;
    if (existante && !complement) {
        erreur(a, &a->j[d], existante->fichier != a->portee->fichier_index
                            ? grym_formater("La classe « %s » existe déjà : déclarée dans « %s », ligne %d.", nom,
                                            nom_court(a->portee, existante->fichier), existante->ligne)
                            : grym_formater("La classe « %s » existe déjà.", nom));
        free(nom);
        return NULL;
    }
    char *ancien = NULL;
    if (tancien) {
        ancien = lire_ancien_nom(a, tancien);
        if (!ancien) { free(nom); return NULL; }
        if (strcmp(ancien, nom) == 0 || classe_de(a->portee, ancien) || aptitude_de(a->portee, ancien, NULL)) {
            erreur(a, tancien, strcmp(ancien, nom) == 0 ? grym_formater("« %s » est déjà le nom de cette entité.", ancien)
                               : grym_formater("« %s » est encore déclarée : un renommage suppose que l'ancien nom a "
                                               "disparu du programme.", ancien));
            free(ancien);
            free(nom);
            return NULL;
        }
    }
    if (complement && (tconserve || tpluriel || thors || tjournal)) {
        free(ancien);
        erreur(a, tconserve ? tconserve : tpluriel ? tpluriel : thors ? thors : tjournal, grym_formater(
            "« %s » est déjà déclaré : ses champs suivent avec « %s %s a : ».", nom, g == GENRE_FEMININ ? "Une" : "Un", nom));
        free(nom);
        return NULL;
    }
    if (herite) {
        Noeud *h = heritage(a, tun, g, nom, k, tconserve != NULL, tpluriel ? pluriel_lu : NULL);
        if (h) h->ancien = ancien;
        else free(ancien);
        if (h && thors) {
            h->forme |= 64;
            Classe *ch = classe_de(a->portee, h->texte);
            if (ch) ch->hors_fiches = 1;
        }
        if (h && tjournal) h->forme |= 128;   /* 2.85 */
        return h;
    }
    if (complement && existante->genre != g && !tun->synthetique) {
        erreur(a, tun, grym_formater("« %s » est %s.", nom, existante->genre == GENRE_FEMININ ? "féminin" : "masculin"));
        free(ancien);
        free(nom);
        return NULL;
    }
    a->i = k + 2;
    Noeud *n = noeud_creer(P_CLASSE, tun->ligne, tun->colonne, tun->debut);
    n->texte = nom;
    int conserve = complement ? existante->conserve : tconserve != NULL;
    int hors = complement ? existante->hors_fiches : thors != NULL;
    n->forme = (g == GENRE_FEMININ ? 2 : 1) | (complement ? 4 : 0) | (conserve ? 32 : 0) | (hors ? 64 : 0)
               | (tjournal ? 128 : 0);
    if (tpluriel) n->texte3 = grym_dupliquer(pluriel_lu);
    n->ancien = ancien;

    if (!lire_champs(a, n, complement ? existante : NULL, conserve, nom)) { noeud_liberer(n); return NULL; }
    /* un nom d'avant ne désigne aucun champ d'aujourd'hui, ni deux champs à la fois (§ 16.7) */
    for (size_t q = 0; q < n->nb_enfants; q++) {
        const Noeud *x = n->enfants[q];
        if (x->type != N_NOM || !x->ancien) continue;
        for (size_t r = 0; r < n->nb_enfants; r++) {
            const Noeud *y = n->enfants[r];
            if (y->type != N_NOM || r == q) continue;
            if ((y->texte && strcmp(y->texte, x->ancien) == 0) || (r < q && y->ancien && strcmp(y->ancien, x->ancien) == 0)) {
                erreur_a(a, x->ligne, x->colonne, y->texte && strcmp(y->texte, x->ancien) == 0
                    ? grym_formater("« %s » est encore un champ de « %s » : un renommage suppose que l'ancien nom a disparu.",
                                    x->ancien, nom)
                    : grym_formater("Deux champs de « %s » s'appelaient « %s » : un seul peut reprendre ses valeurs.",
                                    nom, x->ancien));
                noeud_liberer(n);
                return NULL;
            }
        }
    }
    /* La classe entre dans la portée ; un complément remplit la classe déclarée par « est ». */
    Classe *c = complement ? existante : ajouter_classe(a->portee, n->texte, g, NULL);
    if (!complement) c->ligne = n->ligne;
    c->conserve = conserve;
    c->hors_fiches = hors;
    if (tpluriel) c->pluriel = grym_dupliquer(pluriel_lu);
    classe_remplir(c, n);
    return n;
}

/* Bloc qui initialise un nouvel objet : « Le nom vaut « Dupont ». » (§ 13.2). */
static int bloc_initialisation(Analyse *a, Noeud *nv, const Jeton *tphrase) {
    Jeton *dp = cour(a);
    avancer(a);
    Jeton *premier = cour(a);
    if (premier->type == J_FIN || premier->ligne == dp->ligne || premier->retrait <= tphrase->retrait) {
        erreur(a, premier->type == J_FIN || premier->ligne == dp->ligne ? dp : premier, grym_dupliquer(
            "Bloc vide : après « : », initialise les champs sur les lignes suivantes, indentées."));
        return 0;
    }
    Classe *cl = classe_de(a->portee, nv->texte);
    int c = premier->retrait;
    for (;;) {
        Jeton *u = cour(a);
        if (u->type == J_FIN || !premier_de_ligne(a, a->i) || u->retrait < c) break;
        if (u->retrait > c) {
            erreur(a, u, grym_dupliquer("Indentation inattendue : les champs s'alignent les uns sous les autres."));
            return 0;
        }
        Article art = article_de(u);
        if (art == ART_AUCUN) {
            erreur(a, u, grym_formater("Initialisation attendue : « Le %s vaut … ».", cl->nb ? cl->champs[0] : "champ"));
            return 0;
        }
        avancer(a);
        size_t d = a->i, k = d;
        if (a->j[k].type == J_CROCHETS) k++;
        else while (mot_de_nom(a, k)) k++;
        char *champ = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
        Genre gchamp = GENRE_LIBRE;
        if (!classe_champ(a->portee, cl, champ, &gchamp, NULL)) {
            erreur(a, &a->j[d], grym_formater("%s « %s » n'a pas de champ « %s ».",
                                              cl->genre == GENRE_FEMININ ? "Une" : "Un", cl->nom, champ));
            free(champ);
            return 0;
        }
        for (size_t r = 0; r < nv->nb_enfants; r++)
            if (strcmp(nv->enfants[r]->texte, champ) == 0) {
                erreur(a, &a->j[d], grym_formater("Champ « %s » déjà initialisé.", champ));
                free(champ);
                return 0;
            }
        if (!u->synthetique && (art == ART_LE || art == ART_LA) && genre_de(art) != gchamp) {
            erreur(a, u, grym_formater("« %s » est %s.", champ, gchamp == GENRE_FEMININ ? "féminin" : "masculin"));
            free(champ);
            return 0;
        }
        a->i = k;
        static const char *const VAUT[] = { "vaut" };
        if (!mots_fixes(a, VAUT, 1)) { free(champ); return 0; }
        Noeud *v = valeur(a);
        if (!v) { free(champ); return 0; }
        if (!verifier_type(a, champ, type_du_champ(a->portee, cl, champ), v) || !accorder_absent(a, v, gchamp)
            || !fin_phrase(a, 0)) { free(champ); noeud_liberer(v); return 0; }
        if (!cl->aptitude && strncmp(cl->nom, "écran ", 7) != 0) verifier_ecriture(a, champ, type_du_champ(a->portee, cl, champ), v);   /* 3.37 */
        Noeud *init = noeud_creer(N_INIT, u->ligne, u->colonne, u->debut);
        init->texte = champ;
        init->article = art == ART_IMPLICITE ? ART_AUCUN : art;
        noeud_ajouter(init, v);
        init->fin = v->fin;
        noeud_ajouter(nv, init);
    }
    nv->forme = 1;
    return 1;
}

/* Mots qui commencent une construction et ne peuvent donc pas commencer le nom d'une action. */
static int mot_de_construction(const Jeton *t) {
    static const char *const M[] = { "tant", "répéter", "chaque", "sortir", "passer", "selon", "cas",
                                     "autrement", "afficher", "si", "sinon", "pour", "rendre", "enregistrer", "effacer", "essayer", "saisir",
                                     "conserver", "supprimer", "rétablir", "utiliser", "quand", "ouvrir", "fermer", "refuser", "signaler", "amorcer", "signer", "dans" };
    for (size_t k = 0; k < sizeof M / sizeof *M; k++) if (est_mot(t, M[k])) return 1;
    return 0;
}

/* Aide à la saisie : une suite possible à la position courante (grammaire, § 8). */
static void attendre_ici(Analyse *a, const char *suite) { attendre_mot(a, a->i, suite, strlen(suite)); }

/* « Les nombres s'affichent à la française. » (§ 4.1) : une fois, au premier niveau, avant tout affichage. */
static Noeud *style_des_nombres(Analyse *a, const Jeton *t) {
    static const char *const STYLES[] = { "suisse", "française", "séparateur" };
    if (!est_mot(voir(a, 3), "affichent") || voir(a, 2)->type != J_ELISION)
        return erreur(a, t, grym_dupliquer("Écris « Les nombres s'affichent à la suisse. », « à la française. » "
                                           "ou « sans séparateur. »."));
    a->i += 4;   /* les nombres s'affichent */
    attendre_ici(a, "à la suisse");
    attendre_ici(a, "à la française");
    attendre_ici(a, "sans séparateur");
    int style = -1;
    if (est_mot(cour(a), "à") && est_mot(voir(a, 1), "la")) {
        if (est_mot(voir(a, 2), STYLES[0])) style = 0;
        else if (est_mot(voir(a, 2), STYLES[1])) style = 1;
        if (style >= 0) a->i += 3;
    } else if (est_mot(cour(a), "sans") && est_mot(voir(a, 1), STYLES[2])) {
        style = 2;
        a->i += 2;
    }
    if (style < 0)
        return erreur(a, cour(a), grym_dupliquer("Style attendu : « à la suisse », « à la française » "
                                                 "ou « sans séparateur »."));
    if (a->formule || a->niveau)
        return erreur(a, t, grym_dupliquer("Le style des nombres se déclare au premier niveau du programme."));
    if (a->style_declare)
        return erreur(a, t, grym_dupliquer("Le style des nombres se déclare une seule fois."));
    if (a->affichage_vu)
        return erreur(a, t, grym_dupliquer("Le style des nombres se déclare avant le premier affichage."));
    a->style_declare = 1;
    Noeud *n = noeud_creer(P_STYLE, t->ligne, t->colonne, t->debut);
    n->entier = style;
    if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* Les cinq couleurs d'accent (§ 22.5), au féminin (« la couleur verte »), puis leur masculin, pour l'accord. */
static const char *const COULEURS[] = { "bleue", "verte", "turquoise", "violette", "grise" };
static const char *const COULEURS_MASCULIN[] = { "bleu", "vert", NULL, "violet", "gris" };

/* Une image que l'atelier sait montrer : PNG, JPEG, GIF ou WebP, reconnue à sa signature (§ 15.1). */
static int fichier_image(const char *chemin) {
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) return -1;
    unsigned char o[12] = { 0 };
    size_t n = fread(o, 1, sizeof o, f);
    fclose(f);
    if (n >= 8 && !memcmp(o, "\x89PNG\r\n\x1a\n", 8)) return 1;
    if (n >= 3 && o[0] == 0xFF && o[1] == 0xD8 && o[2] == 0xFF) return 1;
    if (n >= 6 && (!memcmp(o, "GIF87a", 6) || !memcmp(o, "GIF89a", 6))) return 1;
    if (n >= 12 && !memcmp(o, "RIFF", 4) && !memcmp(o + 8, "WEBP", 4)) return 1;
    return 0;
}

static char *dossier_de(const char *chemin);

/* Un chemin écrit absolu : « /… », « \\… », et sous Windows « C:/… » ou « C:\\… » (29 octobre 2026 : le logo, la police,
   une image donnés par leur chemin complet sous Windows passaient pour relatifs, et introuvables), comme la machine. */
static int ecrit_absolu(const char *e) {
    return e[0] == '/' || e[0] == '\\' || (e[0] && e[1] == ':' && (e[2] == '/' || e[2] == '\\'));
}

/* « Chaque écriture conservée dont la comptabilisation est présente vérifie :
 *       la somme des débits … = la somme des crédits …,
 *       sinon « L'écriture » puis la pièce de l'écriture puis « n'est pas équilibrée. ». » (§ 16.14)
 * Une règle devient un calcul sans paramètre : il parcourt les objets concernés et refuse au premier qui viole la
 * condition. Calcul, elle lit la base et n'écrit rien. La machine l'appelle avant chaque validation. */
static Noeud *regle(Analyse *a, int colonne) {
    (void)colonne;
    Jeton *t = cour(a);
    if (!premier_niveau(a, t)) return NULL;
    size_t apres;
    a->corbeille = 0;
    Classe *e = entite_conservee(a, a->i + 1, 0, &apres);
    if (!e || a->corbeille)
        return erreur(a, voir(a, 1), grym_dupliquer("Après « Chaque », une entité conservée : « Chaque écriture conservée vérifie : »."));
    Noeud *params = noeud_creer(N_BLOC, t->ligne, t->colonne, t->debut);
    Contexte ctx = entrer_formule(a, 1, params);
    a->i = apres;
    Noeud *filtre = NULL, *cond = NULL, *refus = NULL;
    int ok = clause_dont(a, e, &filtre);
    if (ok && !est_mot(cour(a), "vérifie")) {
        attendre_mot(a, a->i, "vérifie", 7);
        erreur(a, cour(a), grym_dupliquer("« vérifie : » attendu : « Chaque écriture conservée vérifie : »."));
        ok = 0;
    }
    if (ok) avancer(a);
    if (ok && cour(a)->type != J_DEUX_POINTS) {
        erreur(a, cour(a), grym_dupliquer("« : » attendu après « vérifie »."));
        ok = 0;
    }
    if (ok) avancer(a);
    /* l'objet examiné porte le nom de l'entité, comme dans « Pour chaque écriture conservée » */
    portee_declarer(a->portee, e->nom, e->genre, t->ligne);
    Symbole *objet = &a->portee->s[a->portee->n - 1];
    objet->lecture_seule = 1;
    const int case_objet = objet->local = a->nb_locaux++;
    const int case_liste = a->nb_locaux++;
    a->nb_locaux++;   /* rang dans la liste */
    if (ok) cond = valeur(a);
    if (cond && !(cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "sinon"))) {
        erreur(a, cour(a), grym_dupliquer("« , sinon « message ». » attendu après la condition d'une règle."));
        noeud_liberer(cond);
        cond = NULL;
    }
    if (cond) {
        avancer(a);
        avancer(a);   /* , sinon */
        refus = noeud_creer(P_REFUSER, t->ligne, t->colonne, t->debut);
        for (;;) {   /* le message, comme celui de « Refuser » (§ 18.1) */
            attendre(a, A_TEXTE);
            Noeud *v = valeur(a);
            if (!v) { noeud_liberer(refus); refus = NULL; break; }
            noeud_ajouter(refus, v);
            refus->fin = v->fin;
            attendre(a, A_PUIS);
            if (!est_mot(cour(a), "puis")) break;
            avancer(a);
        }
        if (refus && !fin_phrase(a, 0)) { noeud_liberer(refus); refus = NULL; }
    }
    const int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    if (!refus) {
        noeud_liberer(params);
        noeud_liberer(filtre);
        noeud_liberer(cond);
        return NULL;
    }
    /* Si condition : (rien) ; sinon : refuser */
    Noeud *si = noeud_creer(P_SI, cond->ligne, cond->colonne, cond->debut);
    noeud_ajouter(si, cond);
    noeud_ajouter(si, noeud_creer(N_BLOC, cond->ligne, cond->colonne, cond->debut));
    Noeud *sinon = noeud_creer(N_BLOC, refus->ligne, refus->colonne, refus->debut);
    noeud_ajouter(sinon, refus);
    noeud_ajouter(si, sinon);
    Noeud *corps_boucle = noeud_creer(N_BLOC, si->ligne, si->colonne, si->debut);
    noeud_ajouter(corps_boucle, si);
    Noeud *cherche = noeud_creer(N_CHERCHER, t->ligne, t->colonne, t->debut);
    cherche->texte = grym_dupliquer(e->nom);
    if (filtre) noeud_ajouter(cherche, filtre);
    Noeud *boucle = noeud_creer(P_POUR_CONSERVE, t->ligne, t->colonne, t->debut);
    boucle->texte = grym_dupliquer(e->nom);
    boucle->local = case_objet;
    boucle->entier = case_liste;
    boucle->forme = 1;
    noeud_ajouter(boucle, cherche);
    noeud_ajouter(boucle, corps_boucle);
    Noeud *vrai = noeud_creer(N_BOOLEEN, t->ligne, t->colonne, t->debut);
    vrai->texte = grym_dupliquer("vrai");
    Noeud *rendre = noeud_creer(P_RENDRE, t->ligne, t->colonne, t->debut);
    noeud_ajouter(rendre, vrai);
    Noeud *corps = noeud_creer(N_BLOC, t->ligne, t->colonne, t->debut);
    noeud_ajouter(corps, boucle);
    noeud_ajouter(corps, rendre);
    Noeud *calcul = noeud_creer(P_CALCUL, t->ligne, t->colonne, t->debut);
    calcul->texte = grym_dupliquer("\x01règle");   /* le compilateur lui donne son nom définitif */
    calcul->forme = 1;
    calcul->entier = locaux;
    noeud_ajouter(calcul, params);
    noeud_ajouter(calcul, corps);
    Noeud *n = noeud_creer(P_REGLE, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(e->nom);
    noeud_ajouter(n, calcul);
    n->fin = refus->fin;
    calcul->fin = boucle->fin = n->fin;
    return n;
}

/* Un fichier de police : TrueType ou OpenType (§ 22.5). 1 oui, 0 non, -1 introuvable. */
static int fichier_police(const char *chemin) {
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) return -1;
    unsigned char o[4] = { 0 };
    size_t n = fread(o, 1, sizeof o, f);
    fclose(f);
    if (n < 4) return 0;
    return !memcmp(o, "\x00\x01\x00\x00", 4) || !memcmp(o, "OTTO", 4) || !memcmp(o, "true", 4);
}

/* Une image SVG (§ 22.5, le logo) : le texte commence par « <svg », ou par une déclaration XML suivie de « <svg ».
 * 1 oui, 0 non, -1 introuvable. */
static int fichier_svg(const char *chemin) {
    FILE *f = grym_fopen(chemin, "rb");
    if (!f) return -1;
    char o[1025];
    size_t n = fread(o, 1, sizeof o - 1, f);
    fclose(f);
    o[n] = '\0';
    const char *p = o;
    if (n >= 3 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (!strncmp(p, "<svg", 4)) return 1;
    return (!strncmp(p, "<?xml", 5) || !strncmp(p, "<!--", 4)) && strstr(p, "<svg") != NULL;
}

/* « Les boutons se déplacent. » (3.118, § 22.5 ; décision du 5 décembre 2026) : la personne qui se sert du programme peut
 * changer l'ordre des boutons et les passer d'un groupe à l'autre, par le mode « Arranger » de l'atelier et des applications
 * fabriquées, et revenir à la version d'origine. Une fois, au premier niveau. Un P_APPARENCE de forme 2, sans réglage :
 * rien à l'exécution, un drapeau sur la description de chaque bouton. */
static Noeud *boutons_mobiles(Analyse *a, const Jeton *t) {
    if (!est_mot(voir(a, 2), "se") || !est_mot(voir(a, 3), "déplacent"))
        return erreur(a, voir(a, 2), grym_dupliquer("Forme attendue : « Les boutons se déplacent. » Avec elle, la personne qui se sert du "
                                                     "programme range les boutons à sa main (le mode « Arranger ») ; sans elle, ils "
                                                     "restent où le programme les met."));
    a->i += 4;
    if (!fin_phrase(a, 0)) return NULL;
    if (a->formule || a->niveau) return erreur(a, t, grym_dupliquer("« Les boutons se déplacent. » se déclare au premier niveau du programme."));
    if (a->boutons_mobiles) return erreur(a, t, grym_dupliquer("« Les boutons se déplacent. » se dit une seule fois."));
    a->boutons_mobiles = 1;
    Noeud *n = noeud_creer(P_APPARENCE, t->ligne, t->colonne, t->debut);
    n->entier = -1;
    n->forme = 2;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Les écrans sont sombres. » (3.85, § 22.5) : les écrans restent sombres, quel que soit le réglage du système. Une fois,
 * au premier niveau, avant le premier « Ouvrir », avant ou après « Les écrans ont … » ; jamais avec un fond, qui est clair.
 * Un P_APPARENCE de forme 1. */
static Noeud *ecrans_sombres(Analyse *a, const Jeton *t) {
    a->i += 3;   /* les écrans sont */
    attendre_ici(a, "sombres");
    if (!est_mot(cour(a), "sombres"))
        return erreur(a, cour(a), grym_dupliquer("Forme attendue : « Les écrans sont sombres. » Sans elle, les écrans suivent le réglage "
                                                 "du système, ou restent clairs avec un fond (« Les écrans ont le fond « #E8E2D6 ». »)."));
    avancer(a);
    if (!fin_phrase(a, 0)) return NULL;
    if (a->formule || a->niveau) return erreur(a, t, grym_dupliquer("L'apparence des écrans se déclare au premier niveau du programme."));
    if (a->sombres_declares) return erreur(a, t, grym_dupliquer("« Les écrans sont sombres. » se dit une seule fois."));
    if (a->ouvrir_vu) return erreur(a, t, grym_dupliquer("L'apparence des écrans se déclare avant le premier « Ouvrir »."));
    if (a->fond_declare)
        return erreur(a, t, grym_dupliquer("Un fond est clair : il ne va pas avec « Les écrans sont sombres. ». Garde l'un des deux."));
    a->sombres_declares = 1;
    Noeud *n = noeud_creer(P_APPARENCE, t->ligne, t->colonne, t->debut);
    n->entier = -1;
    n->forme = 1;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « L'application parle anglais, français et allemand. » (conception 7) : les langues de l'interface, la première est celle de
 * départ. Une fois, au premier niveau. Des noms de langues, en toutes lettres, sans article ; virgules entre eux, « et » devant
 * le dernier. Reconnue par la position (« l' application parle »), sans mot réservé (charte, art. 13.2). Un P_LANGUES. */
static Noeud *application_parle(Analyse *a, const Jeton *t) {
    a->i += 3;   /* l' application parle */
    Noeud *n = noeud_creer(P_LANGUES, t->ligne, t->colonne, t->debut);
    const char *forme = "Forme attendue : « L'application parle anglais, français et allemand. »";
    int dernier_avec_et = 0;
    for (;;) {
        const Jeton *tl = cour(a);
        Langue l = LANGUE_AUCUNE;
        if (tl->type == J_MOT) {
            l = langue_par_nom(tl->valeur);
            if (l != LANGUE_AUCUNE && strcmp(langue_nom(l), tl->valeur) != 0) l = LANGUE_AUCUNE;   /* les codes (« de ») ne s'écrivent pas ici */
        }
        if (tl->type != J_MOT) {
            noeud_liberer(n);
            return erreur(a, tl, grym_dupliquer("Langue attendue : « L'application parle anglais, français et allemand. »"));
        }
        if (l == LANGUE_AUCUNE) {
            noeud_liberer(n);
            return erreur(a, tl, grym_formater("« L'application parle » attend des langues connues : « %s » n'en est pas une "
                                               "(français, allemand, italien ou anglais).", tl->valeur));
        }
        for (int k = 0; k < n->nb_langues; k++)
            if (n->langues[k] == l) {
                noeud_liberer(n);
                return erreur(a, tl, grym_formater("« %s » est nommé deux fois.", tl->valeur));
            }
        n->langues[n->nb_langues++] = l;
        avancer(a);
        if (dernier_avec_et) break;   /* après « et », la dernière : ni virgule ni second « et » */
        if (cour(a)->type == J_VIRGULE && n->nb_langues < 4) { avancer(a); continue; }
        if (est_mot(cour(a), "et") && n->nb_langues < 4) { avancer(a); dernier_avec_et = 1; continue; }
        break;
    }
    /* au-delà d'une langue, l'avant-dernière est suivie de « et » : « français, allemand. » se refuse */
    if (n->nb_langues > 1 && !dernier_avec_et) {
        Noeud *x = erreur(a, &a->j[a->i - 1], grym_dupliquer(forme));
        noeud_liberer(n);
        return x;
    }
    if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
    if (a->formule || a->niveau) {
        noeud_liberer(n);
        return erreur(a, t, grym_dupliquer("« L'application parle … » s'écrit au premier niveau."));
    }
    if (a->langues_declarees) {
        noeud_liberer(n);
        return erreur(a, t, grym_dupliquer("« L'application parle … » se dit une seule fois."));
    }
    a->langues_declarees = 1;
    memcpy(a->langues_parlees, n->langues, sizeof a->langues_parlees);
    a->nb_langues_parlees = n->nb_langues;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Passer l'application en allemand. » (3.128, conception 7) : la langue de session. Un nom de langue en toutes lettres,
 * comme dans « L'application parle … », qui doit être dit plus haut ; une langue connue que l'application ne parle pas
 * s'analyse, et échoue à l'exécution (sorte langue). N'importe où, comme une instruction. Un P_PASSER_LANGUE. */
static Noeud *passer_application(Analyse *a, const Jeton *t) {
    if (!a->langues_declarees)
        return erreur(a, t, grym_dupliquer("« Passer l'application » demande « L'application parle … » en tête du programme."));
    a->i += 3;   /* passer l' application */
    if (!est_mot(cour(a), "en"))
        return erreur(a, cour(a), grym_dupliquer("Forme attendue : « Passer l'application en allemand. »"));
    avancer(a);
    const Jeton *tl = cour(a);
    if (tl->type != J_MOT)
        return erreur(a, tl, grym_dupliquer("Langue attendue : « Passer l'application en allemand. »"));
    Langue l = langue_par_nom(tl->valeur);
    if (l != LANGUE_AUCUNE && strcmp(langue_nom(l), tl->valeur) != 0) l = LANGUE_AUCUNE;   /* les codes (« de ») ne s'écrivent pas ici */
    if (l == LANGUE_AUCUNE)
        return erreur(a, tl, grym_formater("« %s » n'est pas une langue connue (français, allemand, italien ou anglais).", tl->valeur));
    avancer(a);
    if (!fin_phrase(a, 1)) return NULL;
    Noeud *n = noeud_creer(P_PASSER_LANGUE, t->ligne, t->colonne, t->debut);
    n->langues[0] = l;
    n->nb_langues = 1;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « En allemand, « Facture » se dit « Rechnung ». » (3.133, conception 7, § 3.2) : une traduction du catalogue. Au premier
 * niveau, après « L'application parle … », dans une langue qu'elle parle, autre que le français (la clé est déjà le
 * français). La clé est le texte tel qu'écrit ; la traduction s'affichera telle quelle. Le compilateur range la paire dans
 * le catalogue et refuse une clé traduite deux fois dans une langue. Un P_TRADUCTION. */
static Noeud *traduction(Analyse *a, const Jeton *t) {
    if (!a->langues_declarees)
        return erreur(a, t, grym_dupliquer("« En allemand, … se dit … » demande « L'application parle … » en tête du programme."));
    if (a->formule || a->niveau) return erreur(a, t, grym_dupliquer("« En allemand, … se dit … » s'écrit au premier niveau."));
    const char *forme = "Forme attendue : « En allemand, « Facture » se dit « Rechnung ». »";
    const Jeton *tl = voir(a, 1);
    Langue l = langue_par_nom(tl->valeur);
    if (l != LANGUE_AUCUNE && strcmp(langue_nom(l), tl->valeur) != 0) l = LANGUE_AUCUNE;   /* les noms, pas les codes */
    if (l == LANGUE_AUCUNE)
        return erreur(a, tl, grym_formater("« %s » n'est pas une langue connue (français, allemand, italien ou anglais).", tl->valeur));
    if (l == LANGUE_FRANCAIS)
        return erreur(a, tl, grym_dupliquer("« En français » ne se dit pas : le texte entre guillemets est déjà le français."));
    int parlee = 0;
    for (int k = 0; k < a->nb_langues_parlees; k++) parlee |= a->langues_parlees[k] == l;
    if (!parlee) {
        Chaine noms = {0};
        for (int k = 0; k < a->nb_langues_parlees; k++) {
            if (k) chaine_ajouter(&noms, k == a->nb_langues_parlees - 1 ? " et " : ", ");
            chaine_ajouter(&noms, langue_nom(a->langues_parlees[k]));
        }
        char *liste = chaine_rendre(&noms);
        Noeud *x = erreur(a, tl, grym_formater("L'application ne parle pas %s : elle parle %s.", langue_nom(l), liste));
        free(liste);
        return x;
    }
    a->i += 3;   /* en allemand , */
    const Jeton *tc = cour(a);
    if (tc->type != J_TEXTE) return erreur(a, tc, grym_dupliquer(forme));
    if (!*tc->valeur) return erreur(a, tc, grym_dupliquer("Texte français vide : il n'y a rien à traduire."));
    avancer(a);
    if (!est_mot(cour(a), "se") || !est_mot(voir(a, 1), "dit")) return erreur(a, cour(a), grym_dupliquer(forme));
    a->i += 2;
    const Jeton *tt = cour(a);
    if (tt->type != J_TEXTE) return erreur(a, tt, grym_dupliquer(forme));
    if (!*tt->valeur) return erreur(a, tt, grym_dupliquer("Traduction vide : sans traduction, le français s'affiche."));
    avancer(a);
    if (!fin_phrase(a, 0)) return NULL;
    Noeud *n = noeud_creer(P_TRADUCTION, t->ligne, t->colonne, t->debut);
    n->langues[0] = l;
    n->nb_langues = 1;
    n->texte = grym_dupliquer(tc->valeur);
    n->texte2 = grym_dupliquer(tt->valeur);
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Les traductions se lisent dans « traductions.csv ». » (3.133, conception 7, § 3.2) : le tableau des traductions, lu
 * à la compilation. Au premier niveau, une fois, après « L'application parle … ». Le chemin part du dossier du fichier
 * analysé, comme « Utiliser » (§ 21.3) ; le compilateur lit le tableau. Un P_CATALOGUE. */
static Noeud *catalogue(Analyse *a, const Jeton *t) {
    if (!a->langues_declarees)
        return erreur(a, t, grym_dupliquer("« Les traductions se lisent dans … » demande « L'application parle … » en tête du "
                                           "programme."));
    if (a->formule || a->niveau)
        return erreur(a, t, grym_dupliquer("« Les traductions se lisent dans … » s'écrit au premier niveau."));
    if (a->catalogue_vu) return erreur(a, t, grym_dupliquer("« Les traductions se lisent dans … » se dit une seule fois."));
    a->i += 5;   /* les traductions se lisent dans */
    const Jeton *tc = cour(a);
    if (tc->type != J_TEXTE)
        return erreur(a, tc, grym_dupliquer("Forme attendue : « Les traductions se lisent dans « traductions.csv ». »"));
    if (!*tc->valeur) return erreur(a, tc, grym_dupliquer("Nom de fichier vide."));
    {   /* dans le dossier du programme, jamais ailleurs : ni chemin absolu, ni lettre de lecteur, ni segment « .. » */
        const char *e = tc->valeur;
        int dehors = ecrit_absolu(e) || (e[0] && e[1] == ':');
        for (const char *p = e; *p && !dehors; ) {
            size_t n = strcspn(p, "/\\");
            dehors = n == 2 && p[0] == '.' && p[1] == '.';
            p += n;
            if (*p) p++;
        }
        if (dehors) return erreur(a, tc, grym_formater("Le catalogue « %s » doit être dans le dossier du programme.", e));
    }
    avancer(a);
    if (!fin_phrase(a, 0)) return NULL;
    a->catalogue_vu = 1;
    Noeud *n = noeud_creer(P_CATALOGUE, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(tc->valeur);
    char *dossier = dossier_de(a->portee->fichier);
    n->texte2 = grym_formater("%s%s", dossier, tc->valeur);   /* le dossier du programme, ou un de ses sous-dossiers */
    free(dossier);
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Les écrans ont la couleur verte et le logo « logo.png ». » (§ 22.5) ; et, depuis 2.13, une couleur libre, un
 * fond, une police : « Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police « Outfit.ttf » et le
 * logo « logo.svg ». » Une fois, au premier niveau, avant le premier « Ouvrir ». Les réglages dans cet ordre, au
 * moins un ; des virgules entre eux, « et » devant le dernier. */
static Noeud *apparence(Analyse *a, const Jeton *t) {
    a->i += 3;   /* les écrans ont */
    static const char *const ARTICLE[] = { "la", "le", "la", "le", "la" };
    static const char *const NOM[] = { "couleur", "fond", "police", "logo", "signature" };
    int couleur = -1, vu = -1, nb = 0, virgule = 0;
    char *textes[5] = { NULL, NULL, NULL, NULL, NULL };   /* couleur libre, fond, police, logo, signature (2.16) */
    const Jeton *jetons[5] = { NULL, NULL, NULL, NULL, NULL };
    Noeud *calcules[5] = { NULL, NULL, NULL, NULL, NULL };   /* le logo, la signature, donnés par une expression (2.33) */
    int echec = 0;
    for (;;) {
        for (int r = vu + 1; r < 5; r++) {
            char *propose = grym_formater("%s %s", ARTICLE[r], NOM[r]);
            attendre_ici(a, propose);
            free(propose);
        }
        int r = -1;
        for (int q = 0; q < 5; q++)
            if (est_mot(cour(a), ARTICLE[q]) && est_mot(voir(a, 1), NOM[q])) r = q;
        if (r < 0) {
            if (nb) echec = 1, erreur(a, cour(a), grym_dupliquer("Réglage attendu : « la couleur », « le fond », « la police », « le logo » ou « la signature »."));
            break;
        }
        if (r <= vu) {
            echec = 1, erreur(a, cour(a), grym_dupliquer("Les réglages s'écrivent dans cet ordre : la couleur, le fond, la police, "
                                                       "le logo, la signature : « Les écrans ont la couleur verte et le logo « … ». »"));
            break;
        }
        a->i += 2;
        if (r == 0) {
            const Jeton *tc = cour(a);
            for (int k = 0; k < 5; k++) attendre_ici(a, COULEURS[k]);
            attendre(a, A_TEXTE);
            if (tc->type == J_TEXTE) {
                textes[0] = grym_dupliquer(tc->valeur);
                jetons[0] = tc;
                int rgb[3];
                if (!teinte_lire(tc->valeur, rgb)) {
                    echec = 1, erreur(a, tc, grym_formater("Couleur « %s » mal écrite : # et six chiffres hexadécimaux, "
                                                        "« #46433B ».", tc->valeur));
                    break;
                }
            } else {
                for (int k = 0; k < 5; k++) {
                    if (est_mot(tc, COULEURS[k])) couleur = k;
                    else if (COULEURS_MASCULIN[k] && est_mot(tc, COULEURS_MASCULIN[k])) {
                        echec = 1, erreur(a, tc, grym_formater("Accord : « %s » (la couleur).", COULEURS[k]));
                        break;
                    }
                }
                if (echec) break;
                if (couleur < 0) {
                    echec = 1, erreur(a, tc, grym_dupliquer("Couleur attendue : bleue, verte, turquoise, violette, grise, ou une "
                                                         "couleur libre entre guillemets, « #46433B »."));
                    break;
                }
            }
            avancer(a);
        } else if ((r == 3 || r == 4) && cour(a)->type == J_PAR_OUV) {
            /* « le logo (le logo du cabinet conservé) » (2.33) : une image calculée à l'exécution, d'une entité par exemple ;
             * absente, pas de logo ; l'aperçu de l'atelier, qui n'exécute rien, ne la montre pas */
            Noeud *g = base(a);
            if (!g) { echec = 1; break; }
            g->op = r == 3 ? 'L' : 'S';
            calcules[r] = g;
            jetons[r] = NULL;
        } else {
            const Jeton *tt = cour(a);
            attendre(a, A_TEXTE);
            if (tt->type != J_TEXTE) {
                static const char *const EX[] = { "", "le fond « #E8E2D6 »", "la police « Outfit.ttf »", "le logo « logo.png »",
                                                  "la signature « signature.png »" };
                echec = 1, erreur(a, tt, grym_formater("%s s'écrit entre guillemets : « %s ».",
                                                    r == 1 ? "Le fond" : r == 2 ? "La police" : r == 3 ? "Le logo" : "La signature", EX[r]));
                break;
            }
            textes[r] = grym_dupliquer(tt->valeur);
            jetons[r] = tt;
            avancer(a);
        }
        vu = r;
        nb++;
        if (cour(a)->type == J_VIRGULE) {
            if (vu == 4) { echec = 1, erreur(a, cour(a), grym_dupliquer("La signature est le dernier réglage.")); break; }
            avancer(a);
            virgule = 1;
            continue;
        }
        for (int k = vu + 1; k < 5; k++) {   /* « et le logo », « et la police »… : la suite possible */
            char *propose = grym_formater("et %s %s", ARTICLE[k], NOM[k]);
            attendre_ici(a, propose);
            free(propose);
        }
        attendre(a, A_POINT);
        if (est_mot(cour(a), "et")) {
            avancer(a);
            virgule = 0;
            int q = -1;
            for (int k = 0; k < 5; k++)
                if (est_mot(cour(a), ARTICLE[k]) && est_mot(voir(a, 1), NOM[k])) q = k;
            if (q < 0) {
                for (int k = vu + 1; k < 5; k++) {
                    char *propose = grym_formater("%s %s", ARTICLE[k], NOM[k]);
                    attendre_ici(a, propose);
                    free(propose);
                }
                echec = 1, erreur(a, cour(a), grym_dupliquer("Réglage attendu après « et » : « le fond », « la police », « le logo » ou « la signature »."));
                break;
            }
            continue;
        }
        if (virgule) echec = 1, erreur(a, cour(a), grym_dupliquer("Le dernier réglage se relie par « et » : « Les écrans ont "
                                                                  "la couleur verte, le fond « … » et le logo « … ». »"));
        break;
    }
    if (!echec && !nb)
        echec = 1, erreur(a, cour(a), grym_dupliquer("Écris « Les écrans ont la couleur verte. », « Les écrans ont le logo "
                                                  "« logo.png ». », ou plusieurs réglages : la couleur, le fond, la police, le logo."));
    if (!echec && !fin_phrase(a, 0)) echec = 1;
    if (!echec && (a->formule || a->niveau))
        echec = 1, erreur(a, t, grym_dupliquer("L'apparence des écrans se déclare au premier niveau du programme."));
    if (!echec && a->apparence_declaree)
        echec = 1, erreur(a, t, grym_dupliquer("L'apparence des écrans se déclare une seule fois."));
    if (!echec && a->ouvrir_vu)
        echec = 1, erreur(a, t, grym_dupliquer("L'apparence des écrans se déclare avant le premier « Ouvrir »."));
    if (!echec && textes[1] && a->sombres_declares)   /* 3.85 */
        echec = 1, erreur(a, jetons[1] ? jetons[1] : t, grym_dupliquer("Un fond est clair : il ne va pas avec « Les écrans sont sombres. ». "
                                                                      "Garde l'un des deux."));
    if (!echec && (textes[0] || textes[1])) {   /* les contrastes, dès l'analyse (teinte.c) */
        TeinteTheme th;
        char *probleme = NULL;
        /* 3.88 : sans fond, la couleur sur le fond clair se mesure une fois tout le programme lu, car « Les écrans sont
         * sombres. » peut venir après et dispenser de cette mesure ; ici, seulement l'écriture et le fond sombre */
        const int differer = textes[0] && !textes[1];
        if (differer && !a->couleur_a_mesurer) {
            a->couleur_a_mesurer = grym_dupliquer(textes[0]);
            a->couleur_l = jetons[0] ? jetons[0]->ligne : t->ligne;
            a->couleur_c = jetons[0] ? jetons[0]->colonne : t->colonne;
        }
        if (!teinte_theme_mode(textes[0], textes[1], differer, &th, &probleme)) {
            /* le fond, s'il est en cause (texte secondaire, bord, fond mal écrit) ; sinon la couleur */
            const int fond_en_cause = !strncmp(probleme, "Le texte secondaire", 19) || !strncmp(probleme, "Le bord", 7)
                                      || !strncmp(probleme, "Fond", 4);
            echec = 1, erreur(a, fond_en_cause || !jetons[0] ? jetons[1] : jetons[0], probleme);
        }
    }
    /* la police et le logo existent, dès l'analyse : l'aperçu de l'atelier les montre sans exécuter le programme */
    for (int r = 2; r < 5 && !echec; r++) {
        if (!textes[r]) continue;
        if (!*textes[r]) { echec = 1, erreur(a, jetons[r], grym_dupliquer("Nom de fichier vide.")); break; }
        char *dossier = dossier_de(a->portee->fichier);
        char *chemin = ecrit_absolu(textes[r]) ? grym_dupliquer(textes[r]) : grym_formater("%s%s", dossier, textes[r]);
        const int bon = r == 2 ? fichier_police(chemin) : fichier_image(chemin) == 1 ? 1 : fichier_svg(chemin);
        free(dossier);
        free(chemin);
        if (bon < 0) echec = 1, erreur(a, jetons[r], grym_formater("Fichier « %s » introuvable ou illisible.", textes[r]));
        else if (!bon)
            echec = 1, erreur(a, jetons[r], r == 2 ? grym_formater("« %s » n'est pas une police (TrueType ou OpenType : .ttf, .otf).", textes[r])
                                                 : grym_formater("« %s » n'est pas une image (PNG, JPEG, GIF, WebP ou SVG).", textes[r]));
    }
    if (echec) {
        for (int r = 0; r < 5; r++) { free(textes[r]); noeud_liberer(calcules[r]); }
        return NULL;
    }
    a->apparence_declaree = 1;
    a->fond_declare = textes[1] != NULL;
    Noeud *n = noeud_creer(P_APPARENCE, t->ligne, t->colonne, t->debut);
    n->entier = couleur;
    n->texte = textes[3];     /* le logo */
    n->texte2 = textes[0];    /* la couleur libre */
    n->texte3 = textes[1];    /* le fond */
    if (textes[2]) {          /* la police : un enfant, le seul */
        Noeud *x = noeud_creer(N_TEXTE, jetons[2]->ligne, jetons[2]->colonne, jetons[2]->debut);
        x->texte = textes[2];
        noeud_ajouter(n, x);
    }
    if (textes[4]) {          /* la signature (2.16) : un enfant de forme 1 */
        Noeud *x = noeud_creer(N_TEXTE, jetons[4]->ligne, jetons[4]->colonne, jetons[4]->debut);
        x->texte = textes[4];
        x->forme = 1;
        noeud_ajouter(n, x);
    }
    if (calcules[3]) noeud_ajouter(n, calcules[3]);   /* 2.33 : N_GROUPE, op 'L' */
    if (calcules[4]) noeud_ajouter(n, calcules[4]);   /* op 'S' */
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Les genres de o gagnent baroque. », « … perdent fugue. » (§ 16.13) */
static Noeud *gagner_perdre(Analyse *a, const Jeton *t) {
    if (a->formule == 1)
        return erreur(a, t, grym_dupliquer("Un calcul ne modifie pas la base : faites-le dans une action."));
    avancer(a);
    size_t d = a->i, f = d, k;
    if (a->j[d].type == J_CROCHETS) f = d + 1;
    else while (f < a->n && mot_de_nom(a, f)) f++;
    char *champ = NULL;
    const char *type = NULL;
    for (k = f; k > d && !champ; k--) {
        if (!complement_de(a, k)) continue;
        char *c = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
        if (multiple_connu(a->portee, c, 0, &type, NULL)) { champ = c; break; }
        free(c);
    }
    if (!champ) {
        if (f < a->n && a->j[f].type == J_FIN) {   /* aide à la saisie : les champs multiples déclarés */
            for (size_t i = 0; i < a->portee->nb_classes; i++)
                for (size_t q = 0; q < a->portee->classes[i].nb_multiples; q++)
                    attendre_mot(a, d, a->portee->classes[i].multiples[q], strlen(a->portee->classes[i].multiples[q]));
        }
        return erreur(a, &a->j[d], grym_dupliquer(
            "Champ multiple attendu après « Les » : « Les genres de l'œuvre gagnent baroque. »"));
    }
    const Jeton *tde = &a->j[k];
    a->i = k + 1;
    if (est_mot(tde, "du")) {
        a->article_force = ART_LE;
        a->jeton_force = tde;
    } else if (est_mot(cour(a), "le")) {
        free(champ);
        return erreur(a, tde, grym_dupliquer("« de le » s'écrit « du »."));
    }
    a->nb_arrets = 2;   /* « de o gagnent … » : le nom s'arrête au verbe */
    a->arrets[0] = "gagnent";
    a->arrets[1] = "perdent";
    Noeud *objet = base(a);
    a->nb_arrets = 0;
    a->article_force = ART_AUCUN;
    if (!objet) { free(champ); return NULL; }
    attendre_mot(a, a->i, "gagnent", 7);
    attendre_mot(a, a->i, "perdent", 7);
    const Jeton *verbe = cour(a);
    if (!est_mot(verbe, "gagnent") && !est_mot(verbe, "perdent")) {
        free(champ);
        noeud_liberer(objet);
        return erreur_inattendu(a, verbe);
    }
    avancer(a);
    Noeud *v = expression(a);
    if (!v) { free(champ); noeud_liberer(objet); return NULL; }
    if (!verifier_type(a, champ, type, v) || !fin_phrase(a, 0)) {
        free(champ);
        noeud_liberer(objet);
        noeud_liberer(v);
        return NULL;
    }
    Noeud *n = noeud_creer(P_GAGNER, t->ligne, t->colonne, t->debut);
    n->texte = champ;
    n->forme = est_mot(verbe, "perdent");
    n->op_ligne = verbe->ligne;
    n->op_colonne = verbe->colonne;
    noeud_ajouter(n, objet);
    noeud_ajouter(n, v);
    n->fin = v->fin;
    return n;
}

/* ---------------------------------------------------------------- */
/* Écrans (§ 22)                                                     */
/* ---------------------------------------------------------------- */

/* Un champ de plus dans une classe (les zones d'un écran, § 22.1). */
static void classe_ajouter_zone(Classe *c, const char *nom, Genre g, const char *type, int facultatif, const char *valeurs) {
    size_t n = c->nb + 1;
    char **ch = grym_allouer(n * sizeof *ch), **ty = grym_allouer(n * sizeof *ty);
    Genre *ge = grym_allouer(n * sizeof *ge);
    int *un = grym_allouer(n * sizeof *un), *fa = grym_allouer(n * sizeof *fa);
    for (size_t k = 0; k < c->nb; k++) {
        ch[k] = c->champs[k];
        ty[k] = c->types ? c->types[k] : NULL;
        ge[k] = c->genres[k];
        un[k] = c->uniques ? c->uniques[k] : 0;
        fa[k] = c->facultatifs ? c->facultatifs[k] : 0;
    }
    ch[c->nb] = grym_dupliquer(nom);
    ty[c->nb] = grym_dupliquer(type);
    ge[c->nb] = g;
    un[c->nb] = 0;
    fa[c->nb] = facultatif;
    if (c->valeurs || valeurs) {   /* une zone d'écran peut avoir des valeurs permises (§ 22.7) */
        char **va = grym_allouer(n * sizeof *va);
        for (size_t k = 0; k < c->nb; k++) va[k] = c->valeurs ? c->valeurs[k] : NULL;
        va[c->nb] = valeurs ? grym_dupliquer(valeurs) : NULL;
        free(c->valeurs);
        c->valeurs = va;
    }
    free(c->champs); free(c->types); free(c->genres); free(c->uniques); free(c->facultatifs);
    c->champs = ch; c->types = ty; c->genres = ge; c->uniques = un; c->facultatifs = fa;
    c->nb = n;
}

/* Une colonne choisie, jetons d à f : « la naissance du compositeur » ; le chemin se lit de droite à gauche, la
 * dernière partie étant un champ de l'entité c, chaque partie précédente un champ de l'objet que la suivante
 * désigne. Les séparateurs : « de », « du », « d' », suivis d'un article éventuel. Rend « a␟b… » (dans l'ordre
 * de lecture depuis l'objet de la liste), ou NULL. La plus longue partie de droite l'emporte (§ 2.2). */
static int jeton_de(const Jeton *j) { return est_mot(j, "de") || est_mot(j, "du") || (j->type == J_ELISION && strcmp(j->valeur, "d") == 0); }

static char *chemin_colonne(Analyse *a, size_t d, size_t f, const Classe *c) {
    if (d < f && article_de(&a->j[d]) != ART_AUCUN) d++;   /* l'article du début */
    if (d >= f) return NULL;
    /* sans séparateur : un champ de c */
    for (size_t s = d; s <= f; s++) {
        size_t droite = s;   /* début de la partie de droite */
        if (s < f) {
            if (!jeton_de(&a->j[s]) || s == d) continue;
            droite = s + 1;
            if (!est_mot(&a->j[s], "du") && droite < f && (est_mot(&a->j[droite], "la") || (a->j[droite].type == J_ELISION && strcmp(a->j[droite].valeur, "l") == 0)))
                droite++;   /* « de la », « de l' » */
        } else {
            droite = d;
        }
        if (droite >= f) continue;
        char *champ = a->j[droite].type == J_CROCHETS && droite + 1 == f ? grym_dupliquer(a->j[droite].valeur) : cle(a, droite, f);
        Genre g;
        const char *type = champ ? type_du_champ(a->portee, c, champ) : NULL;
        if (!champ || !classe_champ(a->portee, c, champ, &g, NULL)) { free(champ); continue; }
        if (s == f) return champ;   /* tout est un seul champ de c */
        const Classe *lie = type ? classe_de(a->portee, type) : NULL;
        if (!lie || !lie->conserve) { free(champ); continue; }
        char *reste = chemin_colonne(a, d, s, lie);
        if (!reste) { free(champ); continue; }
        char *r = grym_formater("%s\x1f%s", champ, reste);
        free(champ);
        free(reste);
        return r;
    }
    return NULL;
}

/* Le nom d'un écran, des jetons d à f exclus : « des compositeurs », « d'accueil ». */
static char *nom_ecran(Analyse *a, size_t d, size_t f) {
    Chaine c = {0};
    for (size_t k = d; k < f; k++) {
        const Jeton *j = &a->j[k];
        if (j->type == J_ELISION) {
            chaine_ajouter(&c, j->valeur);
            chaine_ajouter(&c, "'");
        } else {
            chaine_ajouter(&c, j->valeur ? j->valeur : "");
            if (k + 1 < f) chaine_ajouter(&c, " ");
        }
    }
    return chaine_rendre(&c);
}

static EcranConnu *ecran_connu(Portee *p, const char *nom) {
    for (size_t i = 0; i < p->nb_ecrans; i++)
        if (strcmp(p->ecrans[i].nom, nom) == 0) return &p->ecrans[i];
    return NULL;
}

/* « L'écran X montre : » ou « L'écran X, « Titre », montre : » : le mot « montre » sur la même ligne. */
static int ecran_suit(Analyse *a) {
    for (size_t k = a->i + 2; k < a->n && a->j[k].type != J_FIN && a->j[k].type != J_POINT; k++) {
        if (a->j[k].ligne != a->j[a->i].ligne) return 0;
        if (est_mot(&a->j[k], "montre")) return 1;
    }
    return 0;
}

/* Le nom d'écran à partir de d, jusqu'à « montre », une virgule, « : » ou « . » ; *f reçoit sa fin. NULL si vide. */
static char *lire_nom_ecran(Analyse *a, size_t d, size_t *f) {
    size_t k = d;
    while (k < a->n && a->j[k].type != J_FIN && a->j[k].type != J_POINT && a->j[k].type != J_DEUX_POINTS
           && a->j[k].type != J_VIRGULE && !est_mot(&a->j[k], "montre") && a->j[k].ligne == a->j[d].ligne) k++;
    *f = k;
    for (size_t q = d; q < k; q++)   /* « l'écran des rendez-vous » : le trait d'union, refusé comme dans tout nom (§ 1.4) */
        if (a->j[q].type == J_MOINS) { erreur(a, &a->j[q], grym_dupliquer("Un nom d'écran ne prend pas de trait d'union.")); return NULL; }
    return k > d ? nom_ecran(a, d, k) : NULL;
}

/* Les plans dessinés d'une ligne de temps (3.136, § 22.31) : les messages, et la lecture de la clause. */
#define PLANS_DESSINES_FORME "Forme attendue : « , les plans dessinés d'après le chemin du média, l'entrée et la vitesse »."
#define PLANS_DESSINES_HORS "Les plans se dessinent sur une ligne de temps : « …, avec la piste, le début, la durée et le nom, " \
                            "en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse »."
#define PLANS_DESSINES_PLACE "Les plans se dessinent après les fondus et avant la coupe : « …, en ligne de temps, les fondus par " \
                             "l'ouverture au noir et la fermeture au noir, les plans dessinés d'après le chemin du média, l'entrée " \
                             "et la vitesse, la coupe par « Couper » »."

/* Les images clés d'une ligne de temps (3.151, § 22.31) : les messages. */
#define IMAGES_CLES_FORME "Forme attendue : « , les images clés par le relevé des clés »."
#define IMAGES_CLES_HORS "Les images clés se disent sur une ligne de temps : « …, avec la piste, le début, la durée et le nom, " \
                         "en ligne de temps, les images clés par le relevé des clés »."
#define IMAGES_CLES_PLACE "Les images clés se disent après les plans dessinés et avant la coupe : « …, en ligne de temps, les " \
                          "plans dessinés d'après le chemin du média, l'entrée et la vitesse, les images clés par le relevé des " \
                          "clés, la coupe par « Couper » »."

/* Le type du dernier champ d'un chemin de colonne (« média␟chemin » : le type de « chemin » dans « média »), ou NULL. */
static const char *type_au_bout(Analyse *a, const Classe *c, const char *chemin) {
    const Classe *cl = c;
    const char *type = NULL;
    for (const char *p = chemin; cl && p;) {
        const char *f = strchr(p, '\x1f');
        char *seg = f ? grym_formater("%.*s", (int)(f - p), p) : grym_dupliquer(p);
        type = type_du_champ(a->portee, cl, seg);
        free(seg);
        cl = f && type ? classe_de(a->portee, type) : NULL;
        p = f ? f + 1 : NULL;
        if (p && !cl) return NULL;
    }
    return type;
}

static const char *type_au_bout(Analyse *a, const Classe *c, const char *chemin);

/* « , les images clés par <champ> » (3.151), à partir de la virgule (a->i) : un champ texte, écrit comme une colonne
 * (chemin_colonne), les images clés de chaque objet depuis son début, séparées par « ; » ; ajouté en toute dernière
 * colonne de la liste (texte3). Rend 1 et place *fin après le champ, ou 0, l'erreur dite. */
static int images_cles(Analyse *a, Noeud *el, const Classe *c, size_t *fin) {
    const size_t i = a->i;   /* , les images clés par */
    const Jeton *ou = voir(a, 3);
    const size_t d = i + 5;
    size_t k = d;
    while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN) k++;
    if (!est_mot(voir(a, 4), "par") || k == d) {
        erreur(a, ou, grym_dupliquer(IMAGES_CLES_FORME));
        return 0;
    }
    char *chemin = chemin_colonne(a, d, k, c);
    char *x = nom_ecran(a, d, k);
    const char *type = chemin ? type_au_bout(a, c, chemin) : NULL;
    int ok = 0;
    if (!chemin)
        erreur(a, &a->j[d], grym_formater("Colonne « %s » : un champ de « %s », ou le champ d'un objet qu'il désigne "
                                          "(« le nom de la piste »).", x, c->nom));
    else if (!type || strcmp(type, "texte") != 0)
        erreur(a, &a->j[d], grym_formater("Les images clés se lisent dans un texte, des images séparées par « ; » : « %s » "
                                          "n'en est pas un.", x));
    else {
        char *t3 = grym_formater("%s\x1e%s\x1d%s", el->texte3, x, chemin);
        free(el->texte3);
        el->texte3 = t3;
        ok = 1;
    }
    free(x);
    free(chemin);
    *fin = k;
    return ok;
}

/* « , les plans dessinés d'après <chemin>, <entrée> et <vitesse> », à partir de la virgule (a->i) : le chemin du fichier
 * (un texte ou une vidéo), l'entrée (un nombre entier d'images) et la vitesse (un nombre), chacun écrit comme une colonne
 * (chemin_colonne), ajoutés en colonnes de fin de la liste (texte3). Rend 1 et place *fin après la vitesse, ou 0, l'erreur
 * dite. */
static int plans_dessines(Analyse *a, Noeud *el, const Classe *c, size_t *fin) {
    const size_t i = a->i;   /* , les plans dessinés d' après */
    const Jeton *ou = voir(a, 3);
    if (voir(a, 4)->type != J_ELISION || strcmp(voir(a, 4)->valeur, "d") != 0 || !est_mot(voir(a, 5), "après")) {
        erreur(a, ou, grym_dupliquer(PLANS_DESSINES_FORME));
        return 0;
    }
    const size_t d1 = i + 6;
    size_t k1 = d1;   /* la virgule après le chemin */
    while (k1 < a->n && a->j[k1].type != J_VIRGULE && a->j[k1].type != J_POINT && a->j[k1].type != J_FIN) k1++;
    if (k1 >= a->n || a->j[k1].type != J_VIRGULE || k1 == d1) {
        erreur(a, ou, grym_dupliquer(PLANS_DESSINES_FORME));
        return 0;
    }
    const size_t d2 = k1 + 1;
    size_t k3 = d2;   /* la fin de la vitesse */
    while (k3 < a->n && a->j[k3].type != J_VIRGULE && a->j[k3].type != J_POINT && a->j[k3].type != J_FIN) k3++;
    size_t et = 0;
    for (size_t q = d2 + 1; q + 1 < k3 && !et; q++) if (est_mot(&a->j[q], "et")) et = q;
    if (!et) {
        erreur(a, ou, grym_dupliquer(PLANS_DESSINES_FORME));
        return 0;
    }
    const size_t debuts[3] = { d1, d2, et + 1 }, fins[3] = { k1, et, k3 };
    char *chemins[3] = { NULL, NULL, NULL };
    int ok = 1;
    for (int r = 0; r < 3 && ok; r++) {
        chemins[r] = chemin_colonne(a, debuts[r], fins[r], c);
        char *x = nom_ecran(a, debuts[r], fins[r]);
        const char *type = chemins[r] ? type_au_bout(a, c, chemins[r]) : NULL;
        if (!chemins[r])
            erreur(a, &a->j[debuts[r]], grym_formater("Colonne « %s » : un champ de « %s », ou le champ d'un objet qu'il désigne "
                                                      "(« le nom de la piste »).", x, c->nom));
        else if (r == 0 && (!type || (strcmp(type, "texte") != 0 && strcmp(type, "vidéo") != 0)))
            erreur(a, &a->j[debuts[r]], grym_formater("Un plan se dessine d'après le chemin de son fichier : « %s » n'est ni un "
                                                      "texte ni une vidéo.", x));
        else if (r == 1 && (!type || strcmp(type, "nombre entier") != 0))
            erreur(a, &a->j[debuts[r]], grym_formater("L'entrée se compte en images : « %s » n'est pas un nombre entier.", x));
        else if (r == 2 && (!type || (strcmp(type, "nombre") != 0 && strcmp(type, "nombre entier") != 0)))
            erreur(a, &a->j[debuts[r]], grym_formater("La vitesse est un nombre : « %s » n'en est pas un.", x));
        else {
            char *t3 = grym_formater("%s\x1e%s\x1d%s", el->texte3, x, chemins[r]);
            free(el->texte3);
            el->texte3 = t3;
            free(x);
            continue;
        }
        free(x);
        ok = 0;
    }
    for (int r = 0; r < 3; r++) free(chemins[r]);
    *fin = k3;
    return ok;
}

/* Une paire de fondus d'une ligne de temps (3.124, § 22.31) : « <champ> et <champ> », de d jusqu'à la virgule ou au point
 * qui suit. Chaque champ s'écrit comme une colonne (chemin_colonne) et compte des images : un nombre entier. Les deux
 * s'ajoutent en colonnes de fin de la liste (texte3). `ou` est le jeton où dire la forme attendue, `forme` cette forme.
 * Rend 1 et place *fin après la paire, ou 0, l'erreur dite. */
static int paire_de_fondus(Analyse *a, Noeud *el, const Classe *c, size_t d, size_t *fin, const Jeton *ou, const char *forme) {
    size_t k = d;
    while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN) k++;
    size_t et = k, premier_et = k;
    char *entree = NULL, *sortie = NULL;
    for (size_t q = d + 1; q + 1 < k && !sortie; q++) {
        if (!est_mot(&a->j[q], "et")) continue;
        if (premier_et == k) premier_et = q;
        entree = chemin_colonne(a, d, q, c);
        sortie = entree ? chemin_colonne(a, q + 1, k, c) : NULL;
        if (sortie) et = q;
        else { free(entree); entree = NULL; }
    }
    if (premier_et == k) {   /* pas de « et » : un seul champ, ou aucun */
        erreur(a, ou, grym_dupliquer(forme));
        return 0;
    }
    if (!sortie) {   /* le premier champ que l'entité n'a pas */
        char *gauche = chemin_colonne(a, d, premier_et, c);
        const size_t dx = gauche ? premier_et + 1 : d, fx = gauche ? k : premier_et;
        free(gauche);
        char *x = nom_ecran(a, dx, fx);
        erreur(a, &a->j[dx], grym_formater("Colonne « %s » : un champ de « %s », ou le champ d'un objet qu'il "
                                          "désigne (« le nom de la piste »).", x, c->nom));
        free(x);
        return 0;
    }
    char *chemins[2] = { entree, sortie };
    const size_t debuts[2] = { d, et + 1 }, fins[2] = { et, k };
    int ok = 1;
    for (int r = 0; r < 2 && ok; r++) {   /* des images : le dernier champ du chemin est un nombre entier */
        const Classe *cl = c;
        const char *type = NULL;
        for (const char *p = chemins[r]; cl && p;) {
            const char *f = strchr(p, '\x1f');
            char *seg = f ? grym_formater("%.*s", (int)(f - p), p) : grym_dupliquer(p);
            type = type_du_champ(a->portee, cl, seg);
            free(seg);
            cl = f && type ? classe_de(a->portee, type) : NULL;
            p = f ? f + 1 : NULL;
        }
        if (!type || strcmp(type, "nombre entier") != 0) {
            char *x = nom_ecran(a, debuts[r], fins[r]);
            erreur(a, &a->j[debuts[r]], grym_formater("Un fondu se compte en images : « %s » n'est pas un nombre entier.", x));
            free(x);
            ok = 0;
        }
    }
    for (int r = 0; r < 2 && ok; r++) {
        char *ecrit = nom_ecran(a, debuts[r], fins[r]);
        char *t3 = grym_formater("%s\x1e%s\x1d%s", el->texte3, ecrit, chemins[r]);
        free(el->texte3);
        el->texte3 = t3;
        free(ecrit);
    }
    free(entree);
    free(sortie);
    *fin = k;
    return ok;
}

static void ajouter_nom(char ***t, size_t *n, const char *nom) {
    char **u = grym_allouer((*n + 1) * sizeof *u);
    for (size_t k = 0; k < *n; k++) u[k] = (*t)[k];
    u[*n] = grym_dupliquer(nom);
    free(*t);
    *t = u;
    (*n)++;
}

/* « L'écran des compositeurs montre : » suivi de ses éléments (§ 22.1). */

/* Un état d'un bouton, d'un texte ou d'une zone (§ 22.6) : « , sur plusieurs lignes », « , en lecture seule »
 * (zones), « , actif si … », « , visible si … ». La condition se relit avant chaque attente. Rend 1 si un état
 * est lu, 0 si la virgule annonce autre chose, −1 sur erreur. *vus : 1 actif, 2 visible, 4 lignes, 8 lecture seule. */
/* Aide à la saisie dans un écran (§ 8, § 22) : les débuts d'un élément, selon le bloc ouvert (0 : l'écran lui-même ;
 * 5 : les onglets, qui n'ont que des onglets ; 7 : un menu, qui n'a que des boutons ; le menu, au premier niveau seulement). */
static void attendre_elements_ecran(Analyse *a, int forme_ouverte) {
    static const char *const debuts[] = {"un bouton «", "un choix de langue", "le texte «", "un", "une", "la liste des",
                                         "le graphique des", "l'image «", "l'image de", "côte à côte :", "l'un sous l'autre :",
                                         "le groupe «", "en position libre :", "les onglets :", "le menu «", "l'onglet «"};
    for (size_t k = 0; k < sizeof debuts / sizeof *debuts; k++) {
        const char *d = debuts[k];
        const int onglet = strcmp(d, "l'onglet «") == 0, menu = strcmp(d, "le menu «") == 0;
        const int langue = strcmp(d, "un choix de langue") == 0;   /* 3.143 : seulement quand il y a de quoi choisir */
        if (langue && a->nb_langues_parlees < 2) continue;
        if (forme_ouverte == 5 ? !onglet : forme_ouverte == 7 ? strcmp(d, "un bouton «") != 0 && !langue : onglet) continue;
        if (menu && forme_ouverte != 0) continue;   /* le menu, au premier niveau seulement (§ 22.12) */
        attendre_ici(a, d);
        /* le premier mot déjà écrit (« le », « l' », « un »…) : la suite de la tournure, à la position suivante */
        const Jeton *t = cour(a);
        const char *reste = NULL;
        if (strncmp(d, "l'", 2) == 0) { if (t->type == J_ELISION && strcmp(t->valeur, "l") == 0) reste = d + 2; }
        else {
            const char *sp = strchr(d, ' ');
            if (sp && t->type == J_MOT && strlen(t->valeur) == (size_t)(sp - d) && strncmp(t->valeur, d, (size_t)(sp - d)) == 0)
                reste = sp + 1;
        }
        if (reste) attendre_mot(a, a->i + 1, reste, strlen(reste));
    }
}

/* Après la virgule d'un élément : ses états, accordés au genre (§ 22.6). La place et la taille, dans un bloc libre, sont
 * proposées par place_element. */
static void attendre_etats_ecran(Analyse *a, const Noeud *el, Genre g, int zone) {
    const size_t pos = a->i + 1;
    const int fem = g == GENRE_FEMININ;
    if (zone) {
        attendre_mot(a, pos, fem ? "facultative" : "facultatif", strlen(fem ? "facultative" : "facultatif"));
        attendre_mot(a, pos, "sur plusieurs lignes", strlen("sur plusieurs lignes"));
        attendre_mot(a, pos, "en lecture seule", strlen("en lecture seule"));
        if (el->texte2 && strcmp(el->texte2, "texte") == 0) attendre_mot(a, pos, fem ? "masquée" : "masqué", strlen(fem ? "masquée" : "masqué"));
        if (el->texte2 && strcmp(el->texte2, "vrai ou faux") == 0) attendre_mot(a, pos, "en interrupteur", strlen("en interrupteur"));
        if (el->borne_min && el->borne_max && !(el->entier & 131072)) attendre_mot(a, pos, "en curseur", strlen("en curseur"));
        if ((el->entier & 131072) && !el->pas) attendre_mot(a, pos, "par", strlen("par"));
        const Classe *lie = el->texte2 ? classe_de(a->portee, el->texte2) : NULL;
        if (lie && lie->conserve) attendre_mot(a, pos, "avec recherche", strlen("avec recherche"));
    }
    if (el->type == N_BOUTON && !(el->entier & 256)) attendre_mot(a, pos, "principal", strlen("principal"));
    if (zone || el->type == N_BOUTON || el->type == N_CHOIX_LANGUE) attendre_mot(a, pos, fem ? "active si" : "actif si", strlen(fem ? "active si" : "actif si"));
    attendre_mot(a, pos, "visible si", strlen("visible si"));
}

/* Un nombre de pixels (§ 22.9) : entier, de `min` à 4000. Rend −1 avec l'erreur posée. */
static int pixels(Analyse *a, const Jeton *t, int min) {
    if (t->type != J_NOMBRE) return -1;
    for (const char *p = t->valeur; *p; p++)
        if (*p < '0' || *p > '9') return erreur(a, t, grym_dupliquer("Un nombre entier de pixels, sans virgule.")), -1;
    const long v = strlen(t->valeur) > 5 ? 99999 : strtol(t->valeur, NULL, 10);
    if (v < min || v > 4000)
        return erreur(a, t, grym_dupliquer(min ? "La taille va de 8 à 4000 pixels." : "La place va de 0 à 4000 pixels.")), -1;
    return (int)v;
}

/* La place et la taille d'un élément en position libre (§ 22.9), après sa virgule : « à 96 de la gauche et 16 du
 * haut », « large de 240 », « haut de 80 » (« haute » pour un élément féminin). Rend 1 si lu, 0 sinon, −1 sur
 * erreur. `vus` reçoit 16, 32, 64. */
static int place_element(Analyse *a, Noeud *el, Genre g, int *vus) {
    if (cour(a)->type != J_VIRGULE) return 0;
    if (a->libre) {   /* aide à la saisie (§ 8) : la place et la taille, après la virgule */
        const size_t pos = a->i + 1;
        if (!(*vus & 16)) attendre_mot(a, pos, "à", strlen("à"));
        if (!(*vus & 32)) attendre_mot(a, pos, "large de", strlen("large de"));
        if (!(*vus & 64)) attendre_mot(a, pos, g == GENRE_FEMININ ? "haute de" : "haut de", strlen(g == GENRE_FEMININ ? "haute de" : "haut de"));
    }
    const Jeton *x = voir(a, 1);
    const int a_gauche = est_mot(x, "à") && voir(a, 2)->type == J_NOMBRE;
    const int large = est_mot(x, "large") && est_mot(voir(a, 2), "de");
    const int haut = (est_mot(x, "haut") || est_mot(x, "haute")) && est_mot(voir(a, 2), "de");
    if (!a_gauche && !large && !haut) return 0;
    if (large && !a->libre && voir(a, 3)->type == J_NOMBRE && (est_mot(voir(a, 4), "caractères") || est_mot(voir(a, 4), "caractère"))) {
        /* « , large de 12 caractères » (2.34) : une zone de texte à la largeur de 12 caractères, partout */
        if (*vus & 32) return erreur(a, x, grym_dupliquer("« large de » est déjà dit pour cet élément.")), -1;
        const long n = strtol(voir(a, 3)->valeur, NULL, 10);
        if (strchr(voir(a, 3)->valeur, '.') || n < 1 || n > 200)
            return erreur(a, voir(a, 3), grym_dupliquer("Une largeur en caractères va de 1 à 200 : « , large de 12 caractères ».")), -1;
        *vus |= 32;
        el->place[2] = (int)n;
        el->place_dite |= 8;
        a->i += 5;
        return 1;
    }
    if (!a->libre && !(a->document && !a_gauche)) {
        if (a_gauche) return erreur(a, x, grym_dupliquer("« à … de la gauche » ne vaut que dans un bloc « en position libre : ».")), -1;
        return erreur(a, x, grym_dupliquer("Une taille ne vaut que dans un bloc « en position libre : ».")), -1;
    }
    const int bit = a_gauche ? 16 : large ? 32 : 64;
    if (*vus & bit)
        return erreur(a, x, grym_formater("« %s » est déjà dit pour cet élément.", a_gauche ? "à … de la gauche" : large ? "large de" : "haut de")), -1;
    *vus |= bit;
    if (a_gauche) {
        if (!(est_mot(voir(a, 3), "de") && est_mot(voir(a, 4), "la") && est_mot(voir(a, 5), "gauche") && est_mot(voir(a, 6), "et")
              && voir(a, 7)->type == J_NOMBRE && est_mot(voir(a, 8), "du") && est_mot(voir(a, 9), "haut")))
            return erreur(a, x, grym_dupliquer("Place attendue : « à 96 de la gauche et 16 du haut ».")), -1;
        const int gauche = pixels(a, voir(a, 2), 0);
        if (gauche < 0) return -1;
        const int dessus = pixels(a, voir(a, 7), 0);
        if (dessus < 0) return -1;
        el->place[0] = gauche;
        el->place[1] = dessus;
        el->place_dite |= 1;
        a->i += 10;
        return 1;
    }
    if (haut && !est_mot(x, g == GENRE_FEMININ ? "haute" : "haut"))
        return erreur(a, x, grym_formater("Accord : « %s de ».", g == GENRE_FEMININ ? "haute" : "haut")), -1;
    if (voir(a, 3)->type != J_NOMBRE)
        return erreur(a, voir(a, 3), grym_formater("Nombre de pixels attendu : « %s de 80 ».", x->valeur)), -1;
    const int v = pixels(a, voir(a, 3), 8);
    if (v < 0) return -1;
    el->place[large ? 2 : 3] = v;
    el->place_dite |= large ? 2 : 4;
    a->i += 4;
    return 1;
}

static int etat_element(Analyse *a, Noeud *el, Genre g, int zone, int *vus_) {
    int vus = *vus_;
    if (cour(a)->type != J_VIRGULE) return 0;
    attendre_etats_ecran(a, el, g, zone);   /* aide à la saisie (§ 8) */
    if (el->type == N_TEXTE_ECRAN && voir(a, 0)->type == J_VIRGULE) {
        /* « , en petites capitales » (2.20) : un surtitre, un titre de section, en capitales espacées */
        const Jeton *x = voir(a, 1);
        if (!(el->entier & 2048)) attendre_mot(a, a->i + 1, "en petites capitales", strlen("en petites capitales"));
        if (est_mot(x, "en") && est_mot(voir(a, 2), "petites") && est_mot(voir(a, 3), "capitales")) {
            if (el->entier & 2048) return erreur(a, x, grym_dupliquer("« en petites capitales » est déjà dit.")), -1;
            el->entier |= 2048;
            a->i += 4;
            return 1;
        }
    }
    if (el->type == N_BOUTON && voir(a, 0)->type == J_VIRGULE) {
        /* une tuile (2.15) : « , en tuile », « , avec la description « … » », « , avec l'image « coeur.png » » */
        const Jeton *x = voir(a, 1);
        if (!(el->entier & 512)) attendre_mot(a, a->i + 1, "en tuile", strlen("en tuile"));
        if (!el->indication) attendre_mot(a, a->i + 1, "avec la description «", strlen("avec la description «"));
        if (!el->texte2) attendre_mot(a, a->i + 1, "avec l'image «", strlen("avec l'image «"));
        if (!(el->entier & 1024)) attendre_mot(a, a->i + 1, "à côté du titre", strlen("à côté du titre"));
        if (!el->confirmation) attendre_mot(a, a->i + 1, "à confirmer par «", strlen("à confirmer par «"));
        if (!el->raccourci) attendre_mot(a, a->i + 1, "au clavier «", strlen("au clavier «"));
        if (!el->touche) attendre_mot(a, a->i + 1, "à la touche «", strlen("à la touche «"));
        if (!el->destructif && !(el->entier & 256)) attendre_mot(a, a->i + 1, "destructif", strlen("destructif"));
        if (!(el->entier & 8192)) attendre_mot(a, a->i + 1, "qui ferme l'écran", strlen("qui ferme l'écran"));
        if (!(el->entier & 8192) && a->ecran_objet)
            attendre_mot(a, a->i + 1, "qui enregistre et ferme l'écran", strlen("qui enregistre et ferme l'écran"));
        if (est_mot(x, "qui") && est_mot(voir(a, 2), "enregistre") && est_mot(voir(a, 3), "et") && est_mot(voir(a, 4), "ferme")
            && voir(a, 5)->type == J_ELISION && est_mot(voir(a, 6), "écran")) {
            /* « , qui enregistre et ferme l'écran » (3.25) : « Enregistrer le salarié de l'écran. » puis « Fermer l'écran. » */
            if (!a->ecran_objet)
                return erreur(a, x, grym_dupliquer("« qui enregistre » demande un écran qui montre un objet : « L'écran du salarié, "
                                                   "pour un salarié, montre : » (3.25).")), -1;
            if (el->entier & 8192) return erreur(a, x, grym_dupliquer("Ce bouton ferme déjà l'écran : un seul « qui … »."))
                                          , -1;
            el->entier |= 8192 | 32768;
            a->i += 7;
            return 1;
        }
        if (est_mot(x, "qui") && est_mot(voir(a, 2), "choisit")) {
            /* « , qui choisit des fichiers pour le dépôt de fichiers » (3.112, 5 décembre 2026) : le clic ouvre le sélecteur
               de fichiers du système ; les chemins choisis s'ajoutent à la zone nommée, un par ligne, puis l'événement
               du bouton se joue. Annulé, rien ne se passe. La zone est une zone (texte) sur plusieurs lignes de l'écran,
               vérifiée à la fin de l'écran (choix_ecran). */
            if (el->coupe) return erreur(a, x, grym_dupliquer("« qui choisit des fichiers » est déjà dit.")), -1;
            if (el->entier & (8192 | 32768)) return erreur(a, x, grym_dupliquer("Ce bouton ferme déjà l'écran : un seul « qui … ».")), -1;
            size_t d = a->i + 6, k = d;
            if (est_mot(voir(a, 3), "des") && est_mot(voir(a, 4), "fichiers") && est_mot(voir(a, 5), "pour")) {
                if (a->j[k].type == J_ELISION) k++;
                while (mot_de_nom(a, k)) k++;
            }
            if (k <= d + (a->j[d].type == J_ELISION ? 1 : 0) || (a->j[d].type != J_ELISION && article_de(&a->j[d]) == ART_AUCUN))
                return erreur(a, voir(a, 2), grym_dupliquer("Forme attendue : « , qui choisit des fichiers pour le dépôt de fichiers » "
                                                             "(une zone (texte) sur plusieurs lignes de l'écran).")), -1;
            el->coupe = nom_ecran(a, d, k);
            a->i = k;
            return 1;
        }
        if (est_mot(x, "qui") && est_mot(voir(a, 2), "ferme") && voir(a, 3)->type == J_ELISION && est_mot(voir(a, 4), "écran")) {
            if (el->coupe) return erreur(a, x, grym_dupliquer("Ce bouton choisit déjà des fichiers : un seul « qui … ».")), -1;
            /* « , qui ferme l'écran » (3.22) : le bouton ferme son écran, sans « Quand on clique » ; sa confirmation
             * (« à confirmer par « … » si l'écran a changé ») se pose avant, comme pour tout bouton */
            if (el->entier & 8192) return erreur(a, x, grym_dupliquer((el->entier & 32768) ? "Ce bouton ferme déjà l'écran : un seul « qui … »."
                                                                         : "« qui ferme l'écran » est déjà dit.")), -1;
            el->entier |= 8192;
            a->i += 5;
            return 1;
        }
        if (est_mot(x, "destructif") || est_mot(x, "destructive")) {
            /* « , destructif » (2.72) : un bouton qui retire ou efface, dessiné en rouge, à l'écart de l'action attendue */
            if (est_mot(x, "destructive")) return erreur(a, x, grym_dupliquer("Accord : « destructif » (le bouton).")), -1;
            if (el->destructif) return erreur(a, x, grym_dupliquer("« destructif » est déjà dit.")), -1;
            if (el->entier & 256) return erreur(a, x, grym_dupliquer("Un bouton principal n'est pas destructif : l'action attendue ne détruit rien.")), -1;
            el->destructif = 1;
            a->i += 2;
            return 1;
        }
        if (est_mot(x, "au") && est_mot(voir(a, 2), "clavier")) {
            /* « , au clavier « N » » (2.68) : Cmd+N sous macOS, Ctrl+N ailleurs, comme un clic, tant que l'écran est
               dessus et le bouton actif. Une lettre ou un chiffre ; celles du système et de l'édition restent à eux. */
            if (el->raccourci) return erreur(a, x, grym_dupliquer("« au clavier » est déjà dit.")), -1;
            const Jeton *t = voir(a, 3);
            /* 3.94 : une touche seule, sans Ctrl, tant qu'on n'écrit pas dans une zone : « Suppr » (rangée en 0x7F), « , »,
               « ; », « . » */
            if (t->type == J_TEXTE && (!strcmp(t->valeur, "Suppr") || !strcmp(t->valeur, "suppr")
                                       || (strlen(t->valeur) == 1 && strchr(",;.", t->valeur[0])))) {
                el->raccourci = t->valeur[1] ? '\x7f' : t->valeur[0];
                a->i += 4;
                return 1;
            }
            if (t->type != J_TEXTE || strlen(t->valeur) != 1 || !isalnum((unsigned char)t->valeur[0]))
                return erreur(a, t->type == J_TEXTE ? t : x,
                              grym_dupliquer("Une lettre ou un chiffre attendu : « , au clavier « N » » (Cmd+N sous macOS, Ctrl+N "
                                             "ailleurs), ou une touche seule : « Suppr », « , », « ; » ou « . ».")), -1;
            const char c = (char)toupper((unsigned char)t->valeur[0]);
            static const char *reservees = "ACHJMQVWXZ";
            if (strchr(reservees, c))
                return erreur(a, t, grym_formater("« %c » sert déjà au système ou à l'édition (copier, coller, annuler, quitter, "
                                                  "fermer, masquer…) : choisis une autre lettre que A, C, H, J, M, Q, V, W, X ou Z.", c)), -1;
            el->raccourci = c;
            a->i += 4;
            return 1;
        }
        if (est_mot(x, "à") && est_mot(voir(a, 2), "la") && est_mot(voir(a, 3), "touche")) {
            /* « , à la touche « S » » (3.103, décision du 4 décembre 2026) : la lettre ou le chiffre pressé seul, sans Ctrl
               ni Cmd, comme dans Le Clap (S coupe, T écrit un titre), tant qu'on n'écrit pas dans une zone. Aucune lettre
               n'est réservée : le système ne prend les siennes qu'avec Ctrl ou Cmd. Les touches nommées restent à
               « au clavier » (3.94), pour qu'une touche n'ait qu'une écriture. */
            if (el->touche) return erreur(a, x, grym_dupliquer("« à la touche » est déjà dit.")), -1;
            const Jeton *t = voir(a, 4);
            if (t->type == J_TEXTE && (!strcmp(t->valeur, "Suppr") || !strcmp(t->valeur, "suppr")
                                       || (strlen(t->valeur) == 1 && strchr(",;.", t->valeur[0]))))
                return erreur(a, t, grym_formater("« %s » s'écrit « au clavier « %s » » : c'est déjà une touche seule.",
                                                  t->valeur[1] ? "Suppr" : t->valeur, t->valeur[1] ? "Suppr" : t->valeur)), -1;
            if (t->type != J_TEXTE || strlen(t->valeur) != 1 || !isalnum((unsigned char)t->valeur[0]))
                return erreur(a, t->type == J_TEXTE ? t : x,
                              grym_dupliquer("Une lettre ou un chiffre attendu : « , à la touche « S » » (S pressé seul, sans Ctrl "
                                             "ni Cmd).")), -1;
            el->touche = (char)toupper((unsigned char)t->valeur[0]);
            a->i += 5;
            return 1;
        }
        if (est_mot(x, "à") && est_mot(voir(a, 2), "confirmer")) {
            /* « , à confirmer par « Supprimer ce patient ? » » (2.65) : avant l'événement, une fenêtre demande
               Annuler ou le bouton ; « … en tapant « effacer » » : le bouton ne s'active qu'une fois le mot tapé, pour
               ce qui ne revient pas */
            if (el->confirmation) return erreur(a, x, grym_dupliquer("La confirmation est déjà donnée.")), -1;
            if (!est_mot(voir(a, 3), "par") || voir(a, 4)->type != J_TEXTE || !*voir(a, 4)->valeur)
                return erreur(a, voir(a, 3), grym_dupliquer("Question attendue : « , à confirmer par « Supprimer ce patient ? » ».")), -1;
            el->confirmation = grym_dupliquer(voir(a, 4)->valeur);
            a->i += 5;
            attendre_mot(a, a->i, "en tapant «", strlen("en tapant «"));
            if (est_mot(cour(a), "en") && est_mot(voir(a, 1), "tapant")) {
                const Jeton *m = voir(a, 2);
                if (m->type != J_TEXTE || !*m->valeur)
                    return erreur(a, m, grym_dupliquer("Mot attendu : « … en tapant « effacer » ».")), -1;
                el->confirmation_mot = grym_dupliquer(m->valeur);
                a->i += 3;
            }
            /* « … si l'écran est modifié » (2.67) : la question ne se pose qu'après une saisie pas encore enregistrée */
            attendre_mot(a, a->i, "si l'écran est modifié", strlen("si l'écran est modifié"));
            if (est_mot(cour(a), "si") && voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "écran")) {
                if (!est_mot(voir(a, 3), "est") || !est_mot(voir(a, 4), "modifié"))
                    return erreur(a, voir(a, 3), grym_dupliquer("Attendu : « , à confirmer par « … » si l'écran est modifié ».")), -1;
                el->confirmation_si_modifie = 1;
                a->i += 5;
            }
            return 1;
        }
        if (est_mot(x, "à") && est_mot(voir(a, 2), "côté") && est_mot(voir(a, 3), "du") && est_mot(voir(a, 4), "titre")) {
            /* « , à côté du titre » (2.17) : sur la ligne du titre, à droite, comme l'action d'une page */
            if (el->entier & 1024) return erreur(a, x, grym_dupliquer("« à côté du titre » est déjà dit.")), -1;
            if (el->entier & 512) return erreur(a, x, grym_dupliquer("Une tuile ne se met pas à côté du titre.")), -1;
            el->entier |= 1024;
            a->i += 5;
            return 1;
        }
        if (est_mot(x, "en") && est_mot(voir(a, 2), "tuile")) {
            if (el->entier & 1024) return erreur(a, x, grym_dupliquer("Une tuile ne se met pas à côté du titre.")), -1;
            if (el->entier & 512) return erreur(a, x, grym_dupliquer("« en tuile » est déjà dit.")), -1;
            el->entier |= 512;
            a->i += 3;
            return 1;
        }
        if (est_mot(x, "avec") && est_mot(voir(a, 2), "la") && est_mot(voir(a, 3), "description")) {
            if (el->indication) return erreur(a, x, grym_dupliquer("La description est déjà donnée.")), -1;
            if (voir(a, 4)->type != J_TEXTE || !*voir(a, 4)->valeur)
                return erreur(a, voir(a, 4), grym_dupliquer("Texte attendu : « , avec la description « Fiches et historiques » ».")), -1;
            el->indication = grym_dupliquer(voir(a, 4)->valeur);
            a->i += 5;
            return 1;
        }
        if (est_mot(x, "avec") && voir(a, 2)->type == J_ELISION && est_mot(voir(a, 3), "image")) {
            if (el->texte2) return erreur(a, x, grym_dupliquer("L'image est déjà donnée.")), -1;
            const Jeton *ti = voir(a, 4);
            if (ti->type != J_TEXTE || !*ti->valeur)
                return erreur(a, ti, grym_dupliquer("Chemin attendu : « , avec l'image « images/coeur.png » ».")), -1;
            char *dossier = dossier_de(a->portee->fichier);
            char *chemin = ecrit_absolu(ti->valeur) ? grym_dupliquer(ti->valeur) : grym_formater("%s%s", dossier, ti->valeur);
            const int img = fichier_image(chemin) == 1 ? 1 : fichier_svg(chemin);
            free(dossier);
            free(chemin);
            if (img < 0) return erreur(a, ti, grym_formater("Fichier « %s » introuvable ou illisible.", ti->valeur)), -1;
            if (!img) return erreur(a, ti, grym_formater("« %s » n'est pas une image (PNG, JPEG, GIF, WebP ou SVG).", ti->valeur)), -1;
            el->texte2 = grym_dupliquer(ti->valeur);
            a->i += 5;
            return 1;
        }
    }
    if (el->type == N_NOM) {   /* « , avec l'indication « 4 chiffres » » : une phrase sous le libellé (§ 22.6) */
        const Jeton *x = voir(a, 1);
        if (!el->indication) attendre_mot(a, a->i + 1, "avec l'indication «", strlen("avec l'indication «"));
        if (!el->unite && el->texte2 && (type_textuel(el->texte2) || strncmp(el->texte2, "nombre", 6) == 0))
            attendre_mot(a, a->i + 1, "avec l'unité «", strlen("avec l'unité «"));
        if (est_mot(x, "avec") && voir(a, 2)->type == J_ELISION && est_mot(voir(a, 3), "unité")) {
            /* « , avec l'unité « CHF » [devant] » : affichée près du champ, ôtée si on la tape (§ 22.6) */
            if (!el->texte2 || !(type_textuel(el->texte2) || strcmp(el->texte2, "nombre") == 0 || strcmp(el->texte2, "nombre entier") == 0)
                || el->texte3)
                return erreur(a, x, grym_dupliquer("Seule une zone de nombre ou de texte a une unité : « une remise (nombre), avec l'unité « % » ».")), -1;
            if (el->unite) return erreur(a, x, grym_dupliquer("L'unité est déjà donnée.")), -1;
            if (voir(a, 4)->type != J_TEXTE || !*voir(a, 4)->valeur)
                return erreur(a, voir(a, 4), grym_dupliquer("Texte attendu : « , avec l'unité « CHF » ».")), -1;
            el->unite = grym_dupliquer(voir(a, 4)->valeur);
            a->i += 5;
            if (est_mot(cour(a), "devant")) { el->entier |= 128; a->i++; }
            return 1;
        }
        if (est_mot(x, "avec") && voir(a, 2)->type == J_ELISION && est_mot(voir(a, 3), "indication")) {
            if (el->indication) return erreur(a, x, grym_dupliquer("L'indication est déjà donnée.")), -1;
            if (voir(a, 4)->type != J_TEXTE || !*voir(a, 4)->valeur)
                return erreur(a, voir(a, 4), grym_dupliquer("Texte attendu : « , avec l'indication « 4 chiffres, sans espace » ».")), -1;
            el->indication = grym_dupliquer(voir(a, 4)->valeur);
            a->i += 5;
            return 1;
        }
    }
    {
        const int pl = place_element(a, el, g, vus_);   /* la place et la taille (§ 22.9) */
        if (pl) return pl;
        const Jeton *x = voir(a, 1);
        if (zone && (est_mot(x, "transcrit") || est_mot(x, "transcrite"))) {
            /* « , transcrite du mémo » : la zone reçoit le texte d'une zone (son) de l'écran (§ 15.8) */
            if (!el->texte2 || strcmp(el->texte2, "texte") != 0 || el->texte3)
                return erreur(a, x, grym_dupliquer("Seule une zone (texte) est transcrite : « une transcription (texte), transcrite du mémo »."))
                     , -1;
            if (el->transcrit_de) return erreur(a, x, grym_dupliquer("« transcrite » est déjà dit.")), -1;
            size_t d = a->i + 2;
            if (est_mot(&a->j[d], "du")) d++;
            else if (est_mot(&a->j[d], "de") && (est_mot(&a->j[d + 1], "la") || (a->j[d + 1].type == J_ELISION && strcmp(a->j[d + 1].valeur, "l") == 0))) d += 2;
            else if (a->j[d].type == J_ELISION && strcmp(a->j[d].valeur, "d") == 0) d++;
            else return erreur(a, &a->j[d], grym_dupliquer("« transcrite du mémo » : la zone (son) attendue après « du »."))
                       , -1;
            size_t k = d;
            while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN
                   && a->j[k].type != J_POINT_VIRGULE && a->j[k].type != J_DEUX_POINTS && !est_mot(&a->j[k], "et")) k++;
            if (k == d) return erreur(a, &a->j[d], grym_dupliquer("La zone (son) à transcrire est attendue.")), -1;
            el->transcrit_de = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, k);
            a->i = k;
            return 1;
        }
        if (zone && est_mot(x, "sur") && est_mot(voir(a, 2), "plusieurs") && est_mot(voir(a, 3), "lignes")) {
            if (el->texte3)
                return erreur(a, x, grym_dupliquer("Une zone à valeurs permises se choisit : pas sur plusieurs lignes.") ), -1;
            if (strcmp(el->texte2, "texte") != 0)
                return erreur(a, x, grym_dupliquer("Seule une zone (texte) s'écrit sur plusieurs lignes.") ), -1;
            if (*vus_ & 4) return erreur(a, x, grym_dupliquer("« sur plusieurs lignes » est déjà dit.") ), -1;
            vus |= 4;
            el->entier |= 2;
            a->i += 4;
            *vus_ = vus;
            return 1;
        }
        /* « , de 1 à 99 », « , au moins 16 », « , au plus 200 caractères », « , de 4 caractères » (§ 22.6) */
        const int de = est_mot(x, "de"), moins = est_mot(x, "au") && est_mot(voir(a, 2), "moins"),
                  plus = est_mot(x, "au") && est_mot(voir(a, 2), "plus");
        if (zone && (de || moins || plus) && el->texte2) {
            const int texte = type_textuel(el->texte2);
            const int nombre = strcmp(el->texte2, "nombre") == 0 || strcmp(el->texte2, "nombre entier") == 0;
            size_t q = a->i + (de ? 2 : 3);
            char *lu[2] = {NULL, NULL};
            int n = 0;
            for (;;) {   /* un nombre, peut-être négatif ; puis « à » et un second pour « de … à … » */
                int neg = a->j[q].type == J_MOINS;
                if (neg) q++;
                if (a->j[q].type != J_NOMBRE) break;
                lu[n++] = grym_formater("%s%s", neg ? "-" : "", a->j[q].valeur);
                q++;
                if (!(de && n == 1 && est_mot(&a->j[q], "à"))) break;
                q++;
            }
            const int caracteres = est_mot(&a->j[q], "caractères") || est_mot(&a->j[q], "caractère");
            const char *pb = !n ? "Nombre attendu : « , de 1 à 99 », « , au moins 16 », « , au plus 30 caractères »."
                           : !texte && !nombre ? "Seule une zone de texte ou de nombre a des bornes."
                           : texte && !caracteres ? "Une zone de texte se borne en caractères : « , au plus 30 caractères »."
                           : nombre && caracteres ? "Une zone de nombre se borne sans « caractères » : « , de 1 à 99 »."
                           : de && n == 1 && !caracteres ? "« de … à … » attendu : « , de 1 à 99 »."
                           : (de && el->borne_min) || (moins && el->borne_min) || (plus && el->borne_max) ? "Cette borne est déjà donnée."
                           : NULL;
            if (!pb && texte)
                for (int i = 0; i < n; i++)
                    if (lu[i][0] == '-' || strchr(lu[i], '.')) pb = "Un nombre de caractères est un entier positif.";
            if (!pb && n == 2) {
                Decimal d0 = dec_depuis_canonique(lu[0]), d1 = dec_depuis_canonique(lu[1]);
                if (dec_comparer(&d0, &d1) > 0) pb = "La première borne dépasse la seconde : « , de 1 à 99 ».";
                dec_liberer(&d0);
                dec_liberer(&d1);
            }
            if (pb) { free(lu[0]); free(lu[1]); return erreur(a, x, grym_dupliquer(pb)), -1; }
            if (de) { el->borne_min = lu[0]; el->borne_max = n == 2 ? lu[1] : grym_dupliquer(lu[0]); }
            else if (moins) el->borne_min = lu[0];
            else el->borne_max = lu[0];
            if (!de) free(lu[1]);
            a->i = q + (caracteres ? 1 : 0);
            return 1;
        }
        if (zone && (est_mot(x, "masqué") || est_mot(x, "masquée"))) {   /* « , masqué » : un mot de passe (§ 22.6) */
            if (!el->texte2 || strcmp(el->texte2, "texte") != 0 || el->texte3 || (el->entier & 2))
                return erreur(a, x, grym_dupliquer("Seule une zone de texte sur une ligne se masque : « un code (texte), masqué ».")), -1;
            if (el->entier & 64) return erreur(a, x, grym_dupliquer("« masqué » est déjà dit.")), -1;
            el->entier |= 64;
            a->i += 2;
            return 1;
        }
        if (zone && est_mot(x, "avec") && est_mot(voir(a, 2), "recherche")) {   /* « , avec recherche » (§ 22.6) */
            const Classe *lie = classe_de(a->portee, el->texte2);
            if (!lie || !lie->conserve)
                return erreur(a, x, grym_dupliquer("Seule une zone qui désigne un objet conservé se cherche : "
                                                   "« un membre (membre), avec recherche ».")), -1;
            if (el->entier & 32) return erreur(a, x, grym_dupliquer("« avec recherche » est déjà dit.")), -1;
            el->entier |= 32;
            a->i += 3;
            return 1;
        }
        if (zone && est_mot(x, "avec") && est_mot(voir(a, 2), "le") && est_mot(voir(a, 3), "choix") && voir(a, 4)->type == J_ELISION
            && est_mot(voir(a, 5), "un") && est_mot(voir(a, 6), "dossier")) {
            /* « , avec le choix d'un dossier » (2.32) : le chemin d'un dossier, choisi dans le sélecteur du système */
            if (strcmp(el->texte2, "texte") != 0)
                return erreur(a, x, grym_dupliquer("Seule une zone (texte) se remplit par le choix d'un dossier.")), -1;
            if (el->entier & 4096) return erreur(a, x, grym_dupliquer("« avec le choix d'un dossier » est déjà dit.")), -1;
            el->entier |= 4096;
            a->i += 7;
            return 1;
        }
        if (zone && est_mot(x, "en") && est_mot(voir(a, 2), "interrupteur")) {   /* « , en interrupteur » (§ 22.6) */
            if (strcmp(el->texte2, "vrai ou faux") != 0)
                return erreur(a, x, grym_dupliquer("Seule une zone (vrai ou faux) se montre en interrupteur.")), -1;
            if (el->entier & 8) return erreur(a, x, grym_dupliquer("« en interrupteur » est déjà dit.")), -1;
            el->entier |= 8;
            a->i += 3;
            return 1;
        }
        if (zone && est_mot(x, "en") && est_mot(voir(a, 2), "curseur")) {
            /* « , en curseur » (3.141) : une zone de nombre bornée des deux côtés, montrée en curseur ; les bornes avant */
            if (!el->texte2 || (strcmp(el->texte2, "nombre") != 0 && strcmp(el->texte2, "nombre entier") != 0))
                return erreur(a, x, grym_dupliquer("Seule une zone de nombre se montre en curseur.")), -1;
            if (el->entier & 131072) return erreur(a, x, grym_dupliquer("« en curseur » est déjà dit.")), -1;
            if (!el->borne_min || !el->borne_max)
                return erreur(a, x, grym_dupliquer("Un curseur va d'une borne à l'autre, dites avant lui : « , de 0 à 1, en curseur ».")), -1;
            el->entier |= 131072;
            a->i += 3;
            return 1;
        }
        if (zone && est_mot(x, "par")) {   /* « , par 0,05 » : le pas d'un curseur (3.141) */
            if (!(el->entier & 131072))
                return erreur(a, x, grym_dupliquer("« par … » suit « en curseur » : « , de 0 à 1, en curseur, par 0,05 ».")), -1;
            if (el->pas) return erreur(a, x, grym_dupliquer("Le pas est déjà donné.")), -1;
            const Jeton *v = voir(a, 2);
            int bon = v->type == J_NOMBRE;
            if (bon) {
                Decimal p = dec_depuis_canonique(v->valeur), zero = dec_zero(), b0 = dec_depuis_canonique(el->borne_min),
                        b1 = dec_depuis_canonique(el->borne_max), ecart;
                bon = dec_comparer(&p, &zero) > 0 && dec_soustraction(&b1, &b0, &ecart) == DEC_OK;
                if (bon) { bon = dec_comparer(&p, &ecart) <= 0; dec_liberer(&ecart); }
                if (bon) {   /* « 0,050 » s'écrit « 0,05 » : les zéros de queue ne changent pas le pas */
                    el->pas = dec_canonique(&p);
                    if (strchr(el->pas, '.')) {
                        size_t n = strlen(el->pas);
                        while (n && el->pas[n - 1] == '0') el->pas[--n] = '\0';
                        if (n && el->pas[n - 1] == '.') el->pas[--n] = '\0';
                    }
                }
                dec_liberer(&p); dec_liberer(&zero); dec_liberer(&b0); dec_liberer(&b1);
            }
            if (!bon)
                return erreur(a, x, grym_dupliquer("Le pas d'un curseur est un nombre plus grand que 0, qui ne dépasse pas "
                                                   "l'écart de ses bornes : « , par 0,05 ».")), -1;
            a->i += 3;
            return 1;
        }
        if (zone && est_mot(x, "en") && est_mot(voir(a, 2), "lecture") && est_mot(voir(a, 3), "seule")) {
            if (vus & 8) return erreur(a, x, grym_dupliquer("« en lecture seule » est déjà dit.") ), -1;
            vus |= 8;
            el->entier |= 4;
            a->i += 4;
            *vus_ = vus;
            return 1;
        }
        if (est_mot(x, "principal") || est_mot(x, "principale")) {   /* « , principal » : le bouton de l'action attendue (§ 22.6, 2.14) */
            if (el->type != N_BOUTON)
                return erreur(a, x, grym_dupliquer("Seul un bouton est principal : « un bouton « Nouvelle séance », principal ».")), -1;
            if (est_mot(x, "principale")) return erreur(a, x, grym_dupliquer("Accord : « principal » (le bouton).")), -1;
            if (el->entier & 256) return erreur(a, x, grym_dupliquer("« principal » est déjà dit.")), -1;
            if (el->destructif) return erreur(a, x, grym_dupliquer("Un bouton principal n'est pas destructif : l'action attendue ne détruit rien.")), -1;
            el->entier |= 256;
            a->i += 2;
            return 1;
        }
        const int actif = est_mot(x, "actif") || est_mot(x, "active");
        if (!(actif || est_mot(x, "visible")) || !est_mot(voir(a, 2), "si")) return 0;
        if (actif && !zone && el->type != N_BOUTON && el->type != N_CHOIX_LANGUE)   /* 3.143 : le choix de langue, comme un bouton */
            return erreur(a, x, grym_dupliquer(el->type == N_IMAGE_ECRAN ? "Une image ne se clique pas : « visible si » seulement."
                                                                         : "Un texte fixe ne se clique pas : « visible si » seulement.") ), -1;
        if (actif && est_mot(x, g == GENRE_FEMININ ? "actif" : "active"))
            return erreur(a, x, grym_formater("Accord : « %s si ».", g == GENRE_FEMININ ? "active" : "actif") ), -1;
        if (vus & (actif ? 1 : 2))
            return erreur(a, x, grym_formater("« %s si » est déjà dit pour cet élément.", x->valeur) ), -1;
        vus |= actif ? 1 : 2;
        a->i += 3;
        /* La condition se lit à la fin de la déclaration, quand toutes les zones et les listes de l'écran sont
         * connues : elle peut citer celles qui suivent. Ici, on repère seulement où elle s'arrête. */
        size_t k = a->i;
        int prof = 0;
        while (k < a->n && a->j[k].type != J_FIN && !(prof == 0 && (a->j[k].type == J_VIRGULE || a->j[k].type == J_POINT))) {
            if (a->j[k].type == J_PAR_OUV) prof++;
            else if (a->j[k].type == J_PAR_FERM && prof > 0) prof--;
            k++;
        }
        if (k == a->i) return erreur(a, cour(a), grym_formater("Condition attendue après « %s si ».", x->valeur)), -1;
        Noeud *n = noeud_creer(N_SI_ECRAN, x->ligne, x->colonne, x->debut);
        n->forme = actif ? 1 : 2;
        n->entier = (int)a->i;          /* début de la condition, en jetons ; lu plus tard (conditions_ecran) */
        n->local = (int)k;              /* sa fin */
        n->negation = g == GENRE_FEMININ;
        noeud_ajouter(el, n);
        a->i = k;
        *vus_ = vus;
        return 1;
    }
}

/* Le nom d'une zone écrit avec son article (« le dépôt de fichiers », « l'entrée ») : sans lui. */
static const char *sans_article(const char *nom) {
    static const char *const ARTICLES[] = { "le ", "la ", "les ", "un ", "une ", "l'" };
    for (size_t k = 0; k < sizeof ARTICLES / sizeof *ARTICLES; k++)
        if (strncmp(nom, ARTICLES[k], strlen(ARTICLES[k])) == 0) return nom + strlen(ARTICLES[k]);
    return nom;
}

/* « , qui choisit des fichiers pour le dépôt de fichiers » (3.112) : la zone nommée est une zone (texte) sur plusieurs
 * lignes de l'écran. Rend 0 sur erreur. */
static int choix_ecran(Analyse *a, Noeud *ecran) {
    for (size_t k = 0; k < ecran->nb_enfants; k++) {
        const Noeud *b = ecran->enfants[k];
        if (b->type != N_BOUTON || !b->coupe) continue;
        const char *nom = sans_article(b->coupe);
        const Noeud *zone = NULL;
        for (size_t q = 0; q < ecran->nb_enfants && !zone; q++)
            if (ecran->enfants[q]->type == N_NOM && ecran->enfants[q]->texte && strcmp(ecran->enfants[q]->texte, nom) == 0)
                zone = ecran->enfants[q];
        if (zone && zone->texte2 && strcmp(zone->texte2, "texte") == 0 && (zone->entier & 2) && !(zone->entier & 4)) continue;
        Jeton j = {0};
        j.ligne = b->ligne;
        j.colonne = b->colonne;
        j.debut = b->debut;
        if (!zone) erreur(a, &j, grym_formater("« qui choisit des fichiers pour %s » : l'écran n'a pas de zone « %s ».", b->coupe, nom));
        else erreur(a, &j, grym_formater("« qui choisit des fichiers pour %s » : il y faut une zone (texte) sur plusieurs lignes, "
                                         "qui reçoit un chemin par ligne : « un %s (texte), facultatif, sur plusieurs lignes ».",
                                         b->coupe, nom));
        return 0;
    }
    return 1;
}

/* « l'aperçu …, qui enregistre la voix dans la prise de voix » (3.115) : la zone nommée est une zone (son) de l'écran.
 * Rend 0 sur erreur. */
static int voix_ecran(Analyse *a, Noeud *ecran) {
    for (size_t k = 0; k < ecran->nb_enfants; k++) {
        const Noeud *b = ecran->enfants[k];
        if (b->type != N_CHERCHER || !b->apercu || !b->coupe) continue;
        const char *nom = sans_article(b->coupe);
        const Noeud *zone = NULL;
        for (size_t q = 0; q < ecran->nb_enfants && !zone; q++)
            if (ecran->enfants[q]->type == N_NOM && ecran->enfants[q]->texte && strcmp(ecran->enfants[q]->texte, nom) == 0)
                zone = ecran->enfants[q];
        if (zone && zone->texte2 && strcmp(zone->texte2, "son") == 0) continue;
        Jeton j = {0};
        j.ligne = b->ligne;
        j.colonne = b->colonne;
        j.debut = b->debut;
        if (!zone) erreur(a, &j, grym_formater("« qui enregistre la voix dans %s » : l'écran n'a pas de zone « %s ».", b->coupe, nom));
        else erreur(a, &j, grym_formater("« qui enregistre la voix dans %s » : il y faut une zone (son), qui reçoit la prise : "
                                         "« une prise de voix (son), facultative ».", b->coupe));
        return 0;
    }
    return 1;
}

/* « , la coupe par « Couper » » (3.106) : le bouton nommé est un bouton de l'écran. Rend 0 sur erreur. */
static int coupes_ecran(Analyse *a, Noeud *ecran) {
    for (size_t k = 0; k < ecran->nb_enfants; k++) {
        const Noeud *l = ecran->enfants[k];
        if (l->type != N_CHERCHER || !l->coupe || l->apercu) continue;   /* sur un aperçu, coupe nomme la zone de la voix (3.115) */
        int vu = 0;
        for (size_t q = 0; q < ecran->nb_enfants && !vu; q++)
            vu = ecran->enfants[q]->type == N_BOUTON && ecran->enfants[q]->texte && strcmp(ecran->enfants[q]->texte, l->coupe) == 0;
        if (vu) continue;
        Jeton j = {0};
        j.ligne = l->ligne;
        j.colonne = l->colonne;
        j.debut = l->debut;
        erreur(a, &j, grym_formater("« la coupe par « %s » » : l'écran n'a pas de bouton « %s ».", l->coupe, l->coupe));
        return 0;
    }
    return 1;
}

/* Deux boutons d'un même écran ne partagent pas une touche seule (3.103). Rend 0 sur erreur. */
static int touches_ecran(Analyse *a, Noeud *ecran) {
    for (size_t k = 0; k < ecran->nb_enfants; k++) {
        const Noeud *b = ecran->enfants[k];
        if (b->type != N_BOUTON || !b->touche) continue;
        for (size_t q = 0; q < k; q++)
            if (ecran->enfants[q]->type == N_BOUTON && ecran->enfants[q]->touche == b->touche) {
                Jeton j = {0};
                j.ligne = b->ligne;
                j.colonne = b->colonne;
                j.debut = b->debut;
                erreur(a, &j, grym_formater("« à la touche « %c » » est déjà la touche de « %s » dans cet écran.", b->touche,
                                            ecran->enfants[q]->texte ? ecran->enfants[q]->texte : "un autre bouton"));
                return 0;
            }
    }
    return 1;
}

/* Deux boutons d'un même écran ne partagent pas un raccourci (2.68). Rend 0 sur erreur. */
static int raccourcis_ecran(Analyse *a, Noeud *ecran) {
    for (size_t k = 0; k < ecran->nb_enfants; k++) {
        const Noeud *b = ecran->enfants[k];
        if (b->type != N_BOUTON || !b->raccourci) continue;
        for (size_t q = 0; q < k; q++)
            if (ecran->enfants[q]->type == N_BOUTON && ecran->enfants[q]->raccourci == b->raccourci) {
                Jeton j = {0};
                j.ligne = b->ligne;
                j.colonne = b->colonne;
                j.debut = b->debut;
                const char une[2] = {b->raccourci, 0};
                erreur(a, &j, grym_formater("« au clavier « %s » » est déjà le raccourci de « %s » dans cet écran.",
                                            b->raccourci == '\x7f' ? "Suppr" : une,   /* 3.94 */
                                            ecran->enfants[q]->texte ? ecran->enfants[q]->texte : "un autre bouton"));
                return 0;
            }
    }
    return 1;
}

/* Les conditions d'un écran (§ 22.6), une fois tous ses éléments connus. Rend 0 sur erreur. */
static int conditions_ecran(Analyse *a, Noeud *ecran) {
    const size_t reprise = a->i;
    for (size_t k = 0; k < ecran->nb_enfants; k++)
        for (size_t q = 0; q < ecran->enfants[k]->nb_enfants; q++) {
            Noeud *si = ecran->enfants[k]->enfants[q];
            if (si->type != N_SI_ECRAN || si->nb_enfants) continue;
            a->i = (size_t)si->entier;
            if (si->forme == 5) {   /* la grille d'un agenda (2.74) : une valeur, écrite comme Afficher */
                const Jeton *debut = cour(a);
                Noeud *c = valeur(a);
                if (!c) return 0;
                if (a->i != (size_t)si->local) {
                    noeud_liberer(c);
                    erreur(a, a->i < a->n ? cour(a) : debut,
                           grym_dupliquer("« en agenda selon » attend une valeur : « , en agenda selon la grille de l'agenda »."));
                    return 0;
                }
                noeud_ajouter(si, c);
                continue;
            }
            if (si->forme == 4) {   /* la valeur d'un texte calculé (2.24) : toute valeur, écrite comme Afficher */
                const Jeton *debut = cour(a);
                if (si->op == 'u') { a->article_force = ART_LE; a->jeton_force = &a->j[si->entier - 1]; }   /* 2.28 */
                Noeud *c = valeur(a);
                a->article_force = ART_AUCUN;
                if (!c) return 0;
                if (a->i != (size_t)si->local) {
                    noeud_liberer(c);
                    erreur(a, a->i < a->n ? cour(a) : debut,
                           grym_dupliquer(si->op == 'f' ? "« d'après » attend une valeur, le texte d'un montage : « l'aperçu du film, "
                                                          "d'après le montage écrit du projet de l'écran, à la tête de lecture »."
                                                        : "« le texte » attend une valeur : « le texte « Reçu de » suivi du nom de l'écran »."));
                    return 0;
                }
                noeud_ajouter(si, c);
                si->fin = c->fin;
                si->entier = 0;
                si->local = 0;
                continue;
            }
            if (si->forme == 3) {   /* la source d'une image calculée (§ 22.8) : « de », « du », « d' », puis une valeur */
                Jeton *de = cour(a);
                avancer(a);
                if (est_mot(de, "du")) { a->article_force = ART_LE; a->jeton_force = de; }
                else if (est_mot(de, "de") && est_mot(cour(a), "le")) {
                    erreur(a, de, grym_dupliquer("« de le » s'écrit « du »."));
                    return 0;
                }
                const Jeton *debut = cour(a);
                Noeud *c = valeur(a);
                a->article_force = ART_AUCUN;
                if (!c) return 0;
                const char *ts = type_statique(c);
                if (a->i != (size_t)si->local || (ts && strcmp(ts, "image") != 0 && strcmp(ts, "fichier") != 0)) {
                    noeud_liberer(c);
                    erreur(a, a->i != (size_t)si->local ? cour(a) : debut,
                           grym_dupliquer("« l'image de » attend une image : « l'image de la photo du compositeur choisi de l'écran »."));
                    return 0;
                }
                noeud_ajouter(si, c);
                si->fin = c->fin;
                si->entier = 0;
                si->local = 0;
                continue;
            }
            const char *mot = si->forme == 1 ? (si->negation ? "active" : "actif") : "visible";
            const Jeton *debut = cour(a);
            Noeud *c = valeur(a);
            if (!c) return 0;
            if (!peut_etre_condition(c) || a->i != (size_t)si->local) {
                noeud_liberer(c);
                erreur(a, a->i != (size_t)si->local ? cour(a) : debut,
                       grym_formater("« %s si » attend une condition : « %s si le nom de l'écran est présent ».", mot, mot));
                return 0;
            }
            noeud_ajouter(si, c);
            si->fin = c->fin;
            si->entier = 0;
            si->local = 0;
            si->negation = 0;
        }
    a->i = reprise;
    return 1;
}

/* Les zones d'un écran « pour un salarié » (3.25) : une zone qui porte le nom d'un champ du salarié s'y lie (entier
 * 65536), sauf « , non liée » (16384). Le champ et la zone ont le même type ; un champ facultatif demande une zone
 * facultative, sans quoi son absence ne s'y montrerait pas. Les champs multiples et les zones d'une partie ne se lient pas. */
static void lier_zones(Analyse *a, Noeud *ecran) {
    const Classe *ce = classe_de(a->portee, ecran->texte3);
    if (!ce) return;
    for (size_t k = 0; k < ecran->nb_enfants && !a->echec; k++) {
        Noeud *z = ecran->enfants[k];
        if (z->type != N_NOM || (z->entier & 16)) continue;
        const Classe *o = NULL;
        const int champ = classe_champ(a->portee, ce, z->texte, NULL, &o) && o->types;
        if (z->entier & 16384) {
            if (!champ) erreur_a(a, z->ligne, z->colonne, grym_formater("« non %s » : le %s n'a pas de champ « %s » ; retire « non %s ».",
                                                                        z->forme == 2 ? "liée" : "lié", ecran->texte3, z->texte,
                                                                        z->forme == 2 ? "liée" : "lié"));
            continue;
        }
        if (!champ) continue;
        size_t q = 0;
        while (q < o->nb && strcmp(o->champs[q], z->texte) != 0) q++;
        if (q == o->nb) continue;
        const char *tc = o->types[q];
        if (!tc || strcmp(tc, z->texte2) != 0) {
            erreur_a(a, z->ligne, z->colonne, grym_formater("La zone « %s » est (%s), le champ « %s » du %s est (%s) : écris la zone "
                                                            "comme le champ, ou ajoute « , non %s ».", z->texte, z->texte2,
                                                            z->texte, ecran->texte3, tc ? tc : "?",
                                                            z->forme == 2 ? "liée" : "lié"));
            continue;
        }
        if (o->facultatifs && o->facultatifs[q] && !(z->entier & 1)) {
            erreur_a(a, z->ligne, z->colonne, grym_formater("Le champ « %s » du %s est facultatif : sa zone aussi, « , %s ».",
                                                            z->texte, ecran->texte3, z->forme == 2 ? "facultative" : "facultatif"));
            continue;
        }
        z->entier |= 65536;
    }
}

/* « l'aperçu de la ligne de temps, avec …, à … » (3.76, § 22.32), à partir de « l' » : ses champs, sa tête. `temps` est la
 * ligne de temps de son écran, qu'il copie (mêmes objets, même filtre, même tri). NULL et l'erreur sinon. */
static Noeud *apercu_film_lire(Analyse *a, const Jeton *u, const Noeud *temps);

static Noeud *apercu_lire(Analyse *a, const Jeton *u, const Noeud *temps) {
    Noeud *el = NULL;
    if (est_mot(voir(a, 2), "du") && est_mot(voir(a, 3), "film")) return apercu_film_lire(a, u, temps);   /* 3.100 */
    const Classe *ct = classe_de(a->portee, temps->texte);
    a->i += 7;
    if (!ct || cour(a)->type != J_VIRGULE || !est_mot(voir(a, 1), "avec")) {
        erreur(a, cour(a), grym_dupliquer("L'aperçu nomme ses champs : « , avec le chemin du média et l'entrée »."));
        return NULL;
    }
    a->i += 2;
    Chaine cols = {0};
    int nb = 0, apres_et = 0;
    for (;;) {   /* « avec a, b, c et d » : la virgule qui suit le dernier passe à la tête */
        size_t dc = a->i, k = dc;
        while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN
               && !est_mot(&a->j[k], "et")) k++;
        char *chemin = chemin_colonne(a, dc, k, ct);
        if (!chemin) {
            char *x = k > dc ? nom_ecran(a, dc, k) : grym_dupliquer("");
            erreur(a, &a->j[dc], grym_formater("« %s » : un champ de « %s », ou le champ d'un objet qu'il désigne "
                                              "(« le chemin du média »).", x, ct->nom));
            free(x);
            break;
        }
        char *ecrit = nom_ecran(a, dc, k);
        chaine_ajouter(&cols, "");
        chaine_ajouter(&cols, ecrit);
        chaine_ajouter(&cols, "");
        chaine_ajouter(&cols, chemin);
        free(ecrit);
        free(chemin);
        nb++;
        a->i = k;
        if (est_mot(cour(a), "et") && !apres_et) { apres_et = 1; avancer(a); continue; }
        if (cour(a)->type == J_VIRGULE && !apres_et && !est_mot(voir(a, 1), "à")) { avancer(a); continue; }
        break;
    }
    if (a->echec) { free(chaine_rendre(&cols)); return NULL; }
    if (nb < 2 || nb > 4) {
        free(chaine_rendre(&cols));
        erreur(a, u, grym_dupliquer("L'aperçu lit de deux à quatre champs de chaque plan : le fichier, l'entrée, puis la "
                                    "vitesse et la cadence, s'il les faut. « , avec le chemin du média, l'entrée, la "
                                    "vitesse et la cadence du projet »."));
        return NULL;
    }
    if (cour(a)->type != J_VIRGULE || !est_mot(voir(a, 1), "à")) {
        free(chaine_rendre(&cols));
        erreur(a, cour(a), grym_dupliquer("L'aperçu se règle sur une zone de l'écran : « , à la tête de lecture »."));
        return NULL;
    }
    a->i += 2;
    size_t dz = a->i, kz = dz;
    while (kz < a->n && a->j[kz].type != J_VIRGULE && a->j[kz].type != J_POINT && a->j[kz].type != J_FIN) kz++;
    if (kz == dz) {
        free(chaine_rendre(&cols));
        erreur(a, cour(a), grym_dupliquer("L'aperçu se règle sur une zone de l'écran : « , à la tête de lecture »."));
        return NULL;
    }
    /* les trois premières colonnes de la ligne de temps (la piste, le début, la durée), puis les champs de l'aperçu */
    char *trois = NULL;
    {
        const char *q = temps->texte3;
        for (int c3 = 0; q && *q && c3 < 3; c3++) {
            const char *f3 = strchr(q, '');
            q = f3 ? f3 + 1 : q + strlen(q);
        }
        trois = grym_formater("%.*s", (int)(q && *q ? q - 1 - temps->texte3 : (long)strlen(temps->texte3)), temps->texte3);
    }
    char *champs = chaine_rendre(&cols);
    el = noeud_copier(temps);
    el->ligne = u->ligne;
    el->colonne = u->colonne;
    el->debut = u->debut;
    el->agenda = 0;
    el->entier &= ~2;
    el->apercu = 1;
    el->fondus = 0;   /* 3.124 : l'aperçu n'a pas de poignées */
    el->dessin = 0;   /* 3.136 */
    el->cles = 0;   /* 3.151 */
    free(el->texte3);
    el->texte3 = grym_formater("%s%s", trois, champs);
    free(trois);
    free(champs);
    free(el->indication);
    el->indication = nom_ecran(a, dz, kz);
    a->i = kz;
    el->fin = fin_jeton(&a->j[a->i - 1]);
    return el;
}

/* Où finit ce que nomme « d'après », dans « l'aperçu du film, d'après …, à … » (3.100) : la dernière virgule suivie de
 * « à », hors parenthèses, avant la fin de l'élément. Rend l'indice de cette virgule, ou 0. */
static size_t apercu_film_tete(const Analyse *a, size_t d) {
    size_t trouve = 0;
    int prof = 0;
    for (size_t k = d; k < a->n && a->j[k].type != J_POINT && a->j[k].type != J_FIN; k++) {
        if (a->j[k].type == J_PAR_OUV) prof++;
        else if (a->j[k].type == J_PAR_FERM && prof > 0) prof--;
        else if (prof == 0 && a->j[k].type == J_VIRGULE) {
            if (k + 1 < a->n && est_mot(&a->j[k + 1], "à")) { trouve = k; continue; }
            if (trouve) break;   /* la virgule qui suit la tête : l'élément est fini */
        }
    }
    return trouve;
}

/* « l'aperçu du film, d'après le montage écrit du projet de l'écran, à la tête de lecture » (3.100, § 22.32 ; décision du
 * 4 décembre 2026), à partir de « l' ». Il copie la ligne de temps de son écran, comme l'autre aperçu, sans champ de
 * plus : le montage entier lui arrive par la valeur que nomme « d'après », le texte d'un « .clap », relue à chaque tour
 * comme un texte calculé (N_SI_ECRAN de forme 4). NULL et l'erreur sinon. */
static Noeud *apercu_film_lire(Analyse *a, const Jeton *u, const Noeud *temps) {
    static const char *forme = "Forme attendue : « l'aperçu du film, d'après le montage écrit du projet de l'écran, à la tête de "
                               "lecture ».";
    a->i += 4;   /* l', aperçu, du, film */
    if (cour(a)->type != J_VIRGULE || voir(a, 1)->type != J_ELISION || strcmp(voir(a, 1)->valeur, "d") != 0
        || !est_mot(voir(a, 2), "après")) {
        erreur(a, cour(a), grym_dupliquer(forme));
        return NULL;
    }
    a->i += 3;
    const size_t dv = a->i, fv = apercu_film_tete(a, dv);
    if (!fv || fv == dv) {
        erreur(a, cour(a), grym_dupliquer(forme));
        return NULL;
    }
    size_t dz = fv + 2, kz = dz;
    while (kz < a->n && a->j[kz].type != J_VIRGULE && a->j[kz].type != J_POINT && a->j[kz].type != J_FIN) kz++;
    if (kz == dz) {
        erreur(a, &a->j[fv], grym_dupliquer("L'aperçu se règle sur une zone de l'écran : « , à la tête de lecture »."));
        return NULL;
    }
    char *trois = NULL;   /* les trois premières colonnes de la ligne de temps : la piste, le début, la durée */
    {
        const char *q = temps->texte3;
        for (int c3 = 0; q && *q && c3 < 3; c3++) {
            const char *f3 = strchr(q, '\x1e');
            q = f3 ? f3 + 1 : q + strlen(q);
        }
        trois = grym_formater("%.*s", (int)(q && *q ? q - 1 - temps->texte3 : (long)strlen(temps->texte3)), temps->texte3);
    }
    Noeud *el = noeud_copier(temps);
    el->ligne = u->ligne;
    el->colonne = u->colonne;
    el->debut = u->debut;
    el->agenda = 0;
    el->entier &= ~2;
    el->apercu = 2;
    el->pistes_nommees = 0;
    el->couleurs_selon = 0;
    el->fondus = 0;   /* 3.124 */
    el->dessin = 0;   /* 3.136 */
    el->cles = 0;   /* 3.151 */
    free(el->texte3);
    el->texte3 = trois;
    free(el->indication);
    el->indication = nom_ecran(a, dz, kz);
    Noeud *source = noeud_creer(N_SI_ECRAN, a->j[dv].ligne, a->j[dv].colonne, a->j[dv].debut);
    source->forme = 4;
    source->op = 'f';   /* pour le message d'une valeur mal écrite */
    source->entier = (int)dv;
    source->local = (int)fv;
    noeud_ajouter(el, source);
    a->i = kz;
    el->fin = fin_jeton(&a->j[a->i - 1]);
    return el;
}

static Noeud *definition_adjectif(Analyse *a, size_t k, size_t q);

static Noeud *declaration_ecran(Analyse *a, const Jeton *t) {
    if (!premier_niveau(a, t)) return NULL;
    size_t d = a->i + 2, f;
    /* « La partie « en-tête » montre : » (2.56) : des éléments à poser dans plusieurs écrans ; elle se lit comme un écran,
     * « partie en-tête », pour être vérifiée et réécrite, et se déplie là où « la partie « en-tête » » est écrite */
    const int partie = est_mot(t, "la") && est_mot(voir(a, 1), "partie");
    char *nom = partie ? (a->j[d].type == J_TEXTE ? grym_formater("partie %s", a->j[d].valeur) : NULL) : lire_nom_ecran(a, d, &f);
    if (partie) f = d + 1;
    if (!nom) return erreur(a, &a->j[d], grym_dupliquer("Nom d'écran attendu : « L'écran des compositeurs montre : »."));
    const int document = est_mot(t, "le");   /* « Le document de quittance montre : » (2.25) : un écran pour le papier */
    if (document) {
        char *x = grym_formater("document %s", nom);
        free(nom);
        nom = x;
    }
    if (ecran_connu(a->portee, nom)) {
        Noeud *r = erreur(a, &a->j[d], grym_formater("L'écran « %s » existe déjà.", nom));
        free(nom);
        return r;
    }
    char *titre = NULL;
    Noeud *titre_calcule = NULL;
    size_t titre_debut = 0;   /* l'index de la parenthèse d'un titre calculé, lu après la naissance de la classe */
    int taille_titre = 0;
    a->i = f;
    /* « , « Recherche », », « , « Recherche » en grand, », « , en petit, » : le titre donné, sa taille (§ 22.1, § 22.5) ;
     * « , ("Bonjour " suivi du prénom du cabinet conservé) en grand, » : un titre calculé, relu à chaque attente (2.33) */
    if (cour(a)->type == J_VIRGULE) {
        size_t q = a->i + 1;
        const char *t2 = NULL;
        if (a->j[q].type == J_TEXTE) t2 = a->j[q++].valeur;
        else if (a->j[q].type == J_PAR_OUV) {
            /* lu plus loin, une fois la classe de l'écran née (3.25) : « ("Barème " suivi de l'année du barème de l'écran) » */
            titre_debut = q;
            int prof = 0;
            do {
                if (a->j[q].type == J_PAR_OUV) prof++;
                else if (a->j[q].type == J_PAR_FERM) prof--;
                q++;
            } while (prof > 0 && q < a->n && a->j[q].type != J_FIN);
            if (prof > 0) { free(nom); return erreur(a, &a->j[titre_debut], grym_dupliquer("Parenthèse non fermée.")); }
        }
        int taille = 0;
        if (est_mot(&a->j[q], "en") && (est_mot(&a->j[q + 1], "petit") || est_mot(&a->j[q + 1], "grand"))) {
            taille = est_mot(&a->j[q + 1], "grand") ? 1 : -1;
            q += 2;
        }
        if ((t2 || taille || titre_debut) && a->j[q].type == J_VIRGULE) {
            if (t2) titre = grym_dupliquer(t2);
            taille_titre = taille;
            a->i = q + 1;
        } else if (titre_debut) {
            free(nom);
            return erreur(a, &a->j[q], grym_dupliquer("« , » attendu après le titre : « L'écran d'accueil, (\"Bonjour \" suivi du prénom) en grand, montre : »."));
        }
    }
    /* « , pour un salarié, » (3.25) : l'écran montre un objet de cette entité ; ses zones qui portent le nom d'un champ
     * s'y lient, « le salarié de l'écran » le désigne, « Enregistrer le salarié de l'écran. » l'écrit */
    char *objet = NULL;
    Genre genre_objet = GENRE_MASCULIN;
    /* après un titre, sa virgule est déjà lue : « L'écran x, « Titre », pour un … » ; sans titre : « L'écran x, pour un … » */
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "pour")) avancer(a);
    if (est_mot(cour(a), "pour") && a->i > 0 && a->j[a->i - 1].type == J_VIRGULE) {
        a->i--;   /* la virgule : les positions suivantes se comptent depuis elle */
        const Jeton *tp = voir(a, 1), *art = voir(a, 2);
        const char *refus = NULL;
        if (partie) refus = "Un écran ou un document montre un objet : une partie ne se déclare pas « pour un … ».";
        else if (!est_mot(art, "un") && !est_mot(art, "une")) refus = "« pour un … » attendu : « L'écran du salarié, pour un salarié, montre : ».";
        size_t d2 = a->i + 3, q = d2;
        const int crochets = !refus && a->j[d2].type == J_CROCHETS;   /* venu de la forme compacte : un nom entier */
        if (crochets) q = d2 + 1;
        else while (!refus && q < a->n && a->j[q].type == J_MOT && a->j[q].ligne == tp->ligne) q++;
        if (!refus && (q == d2 || a->j[q].type != J_VIRGULE))
            refus = "« , » attendu après l'entité : « L'écran du salarié, pour un salarié, montre : ».";
        const Classe *ce = NULL;
        if (!refus) {
            objet = crochets ? grym_dupliquer(a->j[d2].valeur) : cle(a, d2, q);
            ce = objet ? classe_de(a->portee, objet) : NULL;
            if (!ce || ce->aptitude || !ce->conserve) {
                Noeud *r = erreur(a, &a->j[d2], grym_formater("« %s » n'est pas une entité conservée : un écran montre un objet "
                                                              "conservé, « pour un salarié ».", objet ? objet : ""));
                free(objet); free(nom); free(titre); noeud_liberer(titre_calcule);
                return r;
            }
            if ((ce->genre == GENRE_FEMININ) != est_mot(art, "une")) {
                Noeud *r = erreur(a, art, grym_formater("Accord : « pour %s %s ».", ce->genre == GENRE_FEMININ ? "une" : "un", objet));
                free(objet); free(nom); free(titre); noeud_liberer(titre_calcule);
                return r;
            }
            genre_objet = ce->genre;
            a->i = q + 1;
        }
        if (refus) {
            free(nom); free(titre); noeud_liberer(titre_calcule);
            return erreur(a, est_mot(art, "un") || est_mot(art, "une") ? &a->j[q] : art, grym_dupliquer(refus));
        }
    }
    if (!est_mot(cour(a), "montre") || voir(a, 1)->type != J_DEUX_POINTS) {
        free(nom);
        free(titre);
        free(objet);
        noeud_liberer(titre_calcule);
        return erreur(a, cour(a), grym_dupliquer("« montre : » attendu : « L'écran des compositeurs montre : »."));
    }
    a->i += 2;
    Noeud *n = noeud_creer(P_ECRAN, t->ligne, t->colonne, t->debut);
    n->texte = nom;
    n->texte2 = titre;
    n->titre_calcule = titre_calcule;
    n->op = document ? 'D' : partie ? 'P' : 0;
    a->document = document || partie;   /* une partie se vérifie là où elle sert ; seule, elle a les libertés d'un document */
    n->taille_titre = taille_titre;
    EcranConnu e = { grym_dupliquer(nom), NULL, 0, NULL, 0, t->ligne, NULL, 0, NULL, 0, NULL, 0, NULL, 0, NULL, 0, NULL, 0, NULL, 0, 0 };
    /* Un écran est un objet : sa classe porte ses zones de saisie et la ligne choisie de chaque liste (§ 22.1) */
    char *classe = grym_formater("écran %s", nom);
    ajouter_classe(a->portee, classe, GENRE_MASCULIN, NULL);
    const size_t ic = a->portee->nb_classes - 1;
    a->portee->classes[ic].ligne = t->ligne;
    a->ecran = a->portee->classes[ic].nom;
    if (objet) {   /* « le salarié de l'écran » (3.25) : un champ de l'écran, absent pour un nouveau salarié */
        classe_ajouter_zone(&a->portee->classes[ic], objet, genre_objet, objet, 1, NULL);
        ajouter_nom(&e.zones, &e.nb_zones, objet);
        e.objet = grym_dupliquer(objet);
        n->texte3 = objet;
        n->forme = genre_objet == GENRE_FEMININ ? 2 : 1;
        a->ecran_objet = n->texte3;
    }
    if (titre_debut) {   /* le titre calculé : « l'écran » et l'objet de l'écran y sont connus */
        const size_t garde = a->i;
        a->i = titre_debut;
        n->titre_calcule = base(a);   /* en cas d'erreur, a->echec est posé : la déclaration continue, puis échoue */
        a->i = garde;
    }
    int blocs[16], nb_blocs = 0;   /* colonnes des blocs « côte à côte » et « l'un sous l'autre » ouverts (§ 22.1) */
    Noeud *apercu_attente = NULL;   /* 3.82 : un aperçu écrit avant sa ligne de temps, lu une fois l'écran connu */
    size_t apercu_attente_i = 0;
    char *apercu_voix = NULL;       /* 3.115 : la zone de sa voix, « , qui enregistre la voix dans … », en attendant qu'il soit lu */
    int formes[16];                /* la forme de chaque bloc ouvert : 4 en position libre (§ 22.9), 5 les onglets (§ 22.10) */
    for (;;) {
        const Jeton *u = cour(a);
        while (nb_blocs && u->retrait <= blocs[nb_blocs - 1]) {   /* un élément moins indenté ferme le bloc */
            noeud_ajouter(n, noeud_creer(N_DISPOSITION, u->ligne, u->colonne, u->debut));
            nb_blocs--;
        }
        a->libre = nb_blocs && formes[nb_blocs - 1] == 4;
        a->menu = nb_blocs && formes[nb_blocs - 1] == 7;
        attendre_elements_ecran(a, nb_blocs ? formes[nb_blocs - 1] : 0);   /* aide à la saisie (§ 8) */
        /* « les onglets : » ne contient que des onglets, et un onglet n'est que là (§ 22.10) */
        const int onglet = u->type == J_ELISION && est_mot(voir(a, 1), "onglet") && voir(a, 2)->type == J_TEXTE
                           && voir(a, 3)->type == J_DEUX_POINTS;
        const int dans_onglets = nb_blocs && formes[nb_blocs - 1] == 5;
        if (dans_onglets && !onglet) {
            erreur(a, u, grym_dupliquer("Dans « les onglets : », seulement des « l'onglet « … » : »."));
            break;
        }
        if (onglet && !dans_onglets) { erreur(a, u, grym_dupliquer("« l'onglet » se met dans « les onglets : ».")); break; }
        if (onglet && !*voir(a, 2)->valeur) { erreur(a, voir(a, 2), grym_dupliquer("Un onglet porte un titre : « l'onglet « Identité » : ».")); break; }
        Noeud *el = NULL;
        Noeud *liste_des_pistes = NULL;   /* 3.109 : « sur les pistes conservées… », ajoutée après sa ligne de temps */
        /* les blocs (§ 22.1, § 22.7, § 22.9) ; dans un bloc libre, une place avant les deux-points (§ 22.9) */
#define FIN_D_EN_TETE(x) ((x)->type == J_DEUX_POINTS || (x)->type == J_VIRGULE)
        const int cote = est_mot(u, "côte") && est_mot(voir(a, 1), "à") && est_mot(voir(a, 2), "côte") && FIN_D_EN_TETE(voir(a, 3));
        const int sous = u->type == J_ELISION && est_mot(voir(a, 1), "un") && est_mot(voir(a, 2), "sous")
                         && voir(a, 3)->type == J_ELISION && est_mot(voir(a, 4), "autre") && FIN_D_EN_TETE(voir(a, 5));
        /* « le groupe « Adresse » : » : un bloc l'un sous l'autre, encadré et titré (§ 22.7) */
        const int groupe = est_mot(u, "le") && est_mot(voir(a, 1), "groupe") && voir(a, 2)->type == J_TEXTE
                           && FIN_D_EN_TETE(voir(a, 3));
        if (groupe && !*voir(a, 2)->valeur) { erreur(a, voir(a, 2), grym_dupliquer("Un groupe porte un titre : « le groupe « Adresse » : ».")); break; }
        /* « en position libre : » : chaque élément y dit sa place au pixel (§ 22.9) */
        const int libre = est_mot(u, "en") && est_mot(voir(a, 1), "position") && est_mot(voir(a, 2), "libre")
                          && FIN_D_EN_TETE(voir(a, 3));
        const int onglets = est_mot(u, "les") && est_mot(voir(a, 1), "onglets") && FIN_D_EN_TETE(voir(a, 2));   /* § 22.10 */
        /* « le menu « Membres » : » : des boutons, dessinés dans la barre de menus (§ 22.12) */
        const int menu = est_mot(u, "le") && est_mot(voir(a, 1), "menu") && voir(a, 2)->type == J_TEXTE && FIN_D_EN_TETE(voir(a, 3));
#undef FIN_D_EN_TETE
        if (menu && !*voir(a, 2)->valeur) { erreur(a, voir(a, 2), grym_dupliquer("Un menu porte un titre : « le menu « Membres » : ».")); break; }
        if (menu && nb_blocs) { erreur(a, u, grym_dupliquer("Un menu s'écrit au premier niveau de l'écran, pas dans un bloc.")); break; }
        if (a->menu && (cote || sous || groupe || libre || onglets || onglet || menu)) {
            erreur(a, u, grym_dupliquer("Un menu ne contient que des boutons."));
            break;
        }
        if (cote || sous || groupe || libre || onglets || onglet || menu) {
            if (nb_blocs == 16) { erreur(a, u, grym_dupliquer("Trop de blocs emboîtés : 16 au plus.")); break; }
            Noeud *b = noeud_creer(N_DISPOSITION, u->ligne, u->colonne, u->debut);
            b->forme = cote ? 1 : sous ? 2 : groupe ? 3 : libre ? 4 : onglets ? 5 : menu ? 7 : 6;
            if (groupe || onglet || menu) b->texte = grym_dupliquer(voir(a, 2)->valeur);
            a->i += sous ? 5 : onglets ? 2 : 3;
            {   /* sa place dans le bloc libre qui le contient : « , à 16 de la gauche et 8 du haut, large de 320 » ;
                   pour un groupe, « , en couleur inversée » (2.18) : le fond à l'encre de l'accent, le texte clair */
                int vus = 0, lu = 1;
                while (lu > 0) {
                    lu = place_element(a, b, GENRE_MASCULIN, &vus);
                    if (lu == 0 && groupe && cour(a)->type == J_VIRGULE) {
                        if (!(b->entier & 1)) attendre_mot(a, a->i + 1, "en couleur inversée", strlen("en couleur inversée"));
                        if (est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "couleur")
                            && (est_mot(voir(a, 3), "inversée") || est_mot(voir(a, 3), "inversé"))) {
                            if (est_mot(voir(a, 3), "inversé")) { erreur(a, voir(a, 3), grym_dupliquer("Accord : « inversée » (la couleur).")); lu = -1; break; }
                            if (b->entier & 1) { erreur(a, voir(a, 1), grym_dupliquer("« en couleur inversée » est déjà dit.")); lu = -1; break; }
                            b->entier |= 1;
                            a->i += 4;
                            lu = 1;
                        }
                    }
                }
                if (lu < 0) { noeud_liberer(b); break; }
            }
            if (cour(a)->type != J_DEUX_POINTS) {
                erreur(a, cour(a), grym_dupliquer(cour(a)->type == J_VIRGULE ? "Dans un bloc, seule la place s'écrit avant « : » : "
                                                  "« le groupe « Adresse », à 16 de la gauche et 8 du haut : »."
                                                  : "« : » attendu après le nom du bloc."));
                noeud_liberer(b);
                break;
            }
            if (a->libre && !(b->place_dite & 1)) {
                erreur(a, u, grym_dupliquer("Un bloc en position libre dit sa place : « le groupe « Adresse », à 16 de la gauche "
                                            "et 8 du haut : »."));
                noeud_liberer(b);
                break;
            }
            avancer(a);
            noeud_ajouter(n, b);
            formes[nb_blocs] = b->forme;
            blocs[nb_blocs++] = u->retrait;
            attendre_elements_ecran(a, b->forme);   /* le premier élément du bloc (§ 8) */
            if (cour(a)->retrait <= u->retrait || cour(a)->type == J_FIN) {
                erreur(a, cour(a), grym_formater("Un bloc « %s : » contient des éléments, plus indentés.",
                                                 cote ? "côte à côte" : sous ? "l'un sous l'autre" : groupe ? "le groupe « … »"
                                                 : libre ? "en position libre" : onglets ? "les onglets" : menu ? "le menu « … »"
                                                 : "l'onglet « … »"));
                break;
            }
            continue;
        }
        if (u->type == J_ELISION && est_mot(voir(a, 1), "aperçu")) {
            /* « l'aperçu de la ligne de temps, avec le chemin du média, l'entrée, la vitesse et la cadence du projet, à la
             * tête de lecture » (3.76, § 22.32) : l'image du montage à la tête, et sa lecture. Il lit les plans de la ligne
             * de temps qui le précède, et nomme ce qu'il lui faut de plus : le fichier, l'entrée (en images du fichier), la
             * vitesse (1 sans elle), la cadence (« 30 », « 30000/1001 » ; 30 sans elle). Décision du 3 décembre 2026. */
            const Noeud *temps = NULL;
            for (size_t q = 0; q < n->nb_enfants; q++) {
                if (n->enfants[q]->type == N_CHERCHER && n->enfants[q]->agenda == 2) temps = n->enfants[q];
                if (n->enfants[q]->type == N_CHERCHER && n->enfants[q]->apercu) {
                    erreur(a, u, grym_dupliquer("Un écran n'a qu'un aperçu."));
                    break;
                }
            }
            if (!a->echec && apercu_attente) erreur(a, u, grym_dupliquer("Un écran n'a qu'un aperçu."));
            if (a->echec) break;
            const int du_film = est_mot(voir(a, 2), "du") && est_mot(voir(a, 3), "film");   /* 3.100 */
            if (!du_film && (!est_mot(voir(a, 2), "de") || !est_mot(voir(a, 3), "la") || !est_mot(voir(a, 4), "ligne") || !est_mot(voir(a, 5), "de")
                || !est_mot(voir(a, 6), "temps"))) {
                erreur(a, voir(a, 2), grym_dupliquer("Forme attendue : « l'aperçu de la ligne de temps, avec le chemin du média et "
                                                     "l'entrée, à la tête de lecture »."));
                break;
            }
            if (!temps) {
                /* 3.82 : l'aperçu écrit avant sa ligne de temps (il se montre au-dessus d'elle) se lit une fois l'écran
                 * entier connu ; d'ici là, un élément vide tient sa place. On passe ses champs et sa tête sans les lire. */
                size_t k = a->i + 7;
                if (du_film) {   /* 3.100 : la valeur de « d'après » peut porter des virgules entre parenthèses */
                    k = apercu_film_tete(a, a->i + 4);
                    if (!k) {
                        erreur(a, u, grym_dupliquer("Forme attendue : « l'aperçu du film, d'après le montage écrit du projet de "
                                                    "l'écran, à la tête de lecture »."));
                        break;
                    }
                } else
                while (k < a->n && a->j[k].type != J_POINT && a->j[k].type != J_FIN
                       && !(a->j[k].type == J_VIRGULE && k + 1 < a->n && est_mot(&a->j[k + 1], "à"))) k++;
                if (k >= a->n || a->j[k].type != J_VIRGULE) {
                    erreur(a, u, grym_dupliquer("Forme attendue : « l'aperçu de la ligne de temps, avec le chemin du média et "
                                                "l'entrée, à la tête de lecture »."));
                    break;
                }
                k += 2;
                while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN) k++;
                apercu_attente_i = a->i;
                a->i = k;
                el = noeud_creer(N_TEXTE_ECRAN, u->ligne, u->colonne, u->debut);
                el->texte = grym_dupliquer("");
                el->fin = fin_jeton(&a->j[a->i - 1]);
                apercu_attente = el;
            } else {
                el = apercu_lire(a, u, temps);
                if (!el) break;
            }
            /* « , qui enregistre la voix dans la prise de voix » (3.115) : le micro de la barre de lecture. Le film joue en
             * muet pendant la prise ; à l'arrêt, la zone (son) nommée reçoit la voix et la tête revient au départ de la
             * prise. La zone est vérifiée à la fin de l'écran (voix_ecran). */
            if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "qui") && est_mot(voir(a, 2), "enregistre")) {
                static const char *forme_voix = "Forme attendue : « , qui enregistre la voix dans la prise de voix » (une zone (son) "
                                                "de l'écran).";
                size_t d = a->i + 6, k = d;
                if (est_mot(voir(a, 3), "la") && est_mot(voir(a, 4), "voix") && est_mot(voir(a, 5), "dans")) {
                    if (a->j[k].type == J_ELISION) k++;
                    while (mot_de_nom(a, k)) k++;
                } else k = d = 0;
                if (!d || k <= d + (a->j[d].type == J_ELISION ? 1 : 0) || (a->j[d].type != J_ELISION && article_de(&a->j[d]) == ART_AUCUN)) {
                    erreur(a, voir(a, 2), grym_dupliquer(forme_voix));
                    if (el != apercu_attente) noeud_liberer(el);
                    el = NULL;
                    break;
                }
                char *zone = nom_ecran(a, d, k);
                a->i = k;
                if (el == apercu_attente) { free(apercu_voix); apercu_voix = zone; }
                else { free(el->coupe); el->coupe = zone; }
            }
        } else {
        const int graph = est_mot(u, "le") && est_mot(voir(a, 1), "graphique") && est_mot(voir(a, 2), "des");   /* § 22.11 */
        /* « les écoutes des postes conservés dont la veille est vraie, par nom » (2.70) : une écoute par objet */
        const int ecoutes = est_mot(u, "les") && est_mot(voir(a, 1), "écoutes") && est_mot(voir(a, 2), "des");
        if ((est_mot(u, "la") && est_mot(voir(a, 1), "liste") && est_mot(voir(a, 2), "des")) || graph || ecoutes) {
            size_t apres;
            Classe *c = entite_conservee(a, a->i + 3, 1, &apres);
            if (!c) {
                if (!a->echec) erreur(a, voir(a, 3), grym_dupliquer(graph ? "Graphique attendu : « le graphique des tâches conservées, par état »."
                                                                         : ecoutes ? "Écoutes attendues : « les écoutes des postes conservés »."
                                                                         : "Liste attendue : « la liste des compositeurs conservés »."));
                break;
            }
            for (size_t k = 0; k < e.nb_postes && ecoutes; k++)
                if (strcmp(e.postes[k], c->nom) == 0) {
                    erreur(a, u, grym_formater("Deux fois les écoutes des « %s » dans un même écran.", c->nom));
                    break;
                }
            for (size_t k = 0; k < e.nb_entites && !graph && !ecoutes; k++)
                if (strcmp(e.entites[k], c->nom) == 0) {
                    erreur(a, u, grym_formater("Deux listes de « %s » dans un même écran : « Quand on choisit » ne saurait "
                                               "laquelle. Une seule pour l'instant.", c->nom));
                    break;
                }
            if (a->echec) break;
            el = chercher(a, u, c, 0, apres, NULL);
            if (!el) break;
            if (cour(a)->type == J_VIRGULE) {   /* aide à la saisie (§ 8) : ce qui suit la virgule, et les champs après « par » */
                const size_t pos = a->i + 1;
                attendre_mot(a, pos, "par", 3);
                if (graph) {
                    attendre_mot(a, pos, "avec la somme de", strlen("avec la somme de"));
                    attendre_mot(a, pos, "en secteurs", strlen("en secteurs"));
                } else
                    attendre_mot(a, pos, "avec", 4);
                if (est_mot(voir(a, 1), "par"))
                    for (size_t q = 0; q < c->nb; q++) attendre_mot(a, pos + 1, c->champs[q], strlen(c->champs[q]));
            }
            if (graph) {
                /* « , par état », « , avec la somme du montant », « , en secteurs » (§ 22.11) : la clé et la valeur sont des
                 * chemins, comme les colonnes d'une liste */
                el->graphique = 1;
                Chaine cols = {0};
                int par_vu = 0, ok = 1;
                for (;;) {
                    if (cour(a)->type != J_VIRGULE) break;
                    const Jeton *x = voir(a, 1);
                    if (est_mot(x, "par") && !par_vu) {
                        size_t d = a->i + 2, k = d;
                        while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN) k++;
                        /* « , par mois de l'échéance », « par semaine de », « par année de » : une date, regroupée dans
                         * l'ordre du calendrier (§ 22.11) ; « 8 » mois, « 16 » semaine, « 32 » année */
                        size_t dc = d;
                        const int periode = est_mot(&a->j[d], "mois") ? 8 : est_mot(&a->j[d], "semaine") ? 16
                                          : est_mot(&a->j[d], "année") ? 32 : 0;
                        if (periode && d + 2 < k && (est_mot(&a->j[d + 1], "de") || est_mot(&a->j[d + 1], "du")
                                                     || (a->j[d + 1].type == J_ELISION && strcmp(a->j[d + 1].valeur, "d") == 0))) {
                            dc = d + 2;
                            if (est_mot(&a->j[dc], "la") || est_mot(&a->j[dc], "le")
                                || (a->j[dc].type == J_ELISION && strcmp(a->j[dc].valeur, "l") == 0)) dc++;
                            el->graphique |= periode;
                        }
                        char *chemin = chemin_colonne(a, dc, k, c);
                        if (!chemin) {
                            erreur(a, &a->j[d], grym_formater("Regroupement attendu : un champ de « %s », ou celui d'un objet "
                                                             "qu'il désigne (« , par catégorie du membre »).", c->nom));
                            ok = 0;
                            break;
                        }
                        char *ecrit = nom_ecran(a, d, k);
                        chaine_ajouter(&cols, ecrit);
                        chaine_ajouter(&cols, "\x1d");
                        chaine_ajouter(&cols, chemin);
                        free(ecrit);
                        free(chemin);
                        par_vu = 1;
                        a->i = k;
                    } else if (est_mot(x, "avec") && est_mot(voir(a, 2), "la") && est_mot(voir(a, 3), "somme") && par_vu
                               && !(el->graphique & 4)) {
                        const Jeton *de = voir(a, 4);
                        const int du = est_mot(de, "du");
                        if (!du && !est_mot(de, "de") && !(de->type == J_ELISION && strcmp(de->valeur, "d") == 0)) {
                            erreur(a, de, grym_dupliquer("« avec la somme du montant » attendu."));
                            ok = 0;
                            break;
                        }
                        size_t d = a->i + 5, k = d;
                        while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN) k++;
                        char *chemin = chemin_colonne(a, d, k, c);
                        if (!chemin) {
                            erreur(a, &a->j[d], grym_formater("Champ attendu après « la somme de » : un champ nombre de « %s ».", c->nom));
                            ok = 0;
                            break;
                        }
                        char *ecrit = nom_ecran(a, d, k);
                        chaine_ajouter(&cols, "\x1e");
                        if (du) chaine_ajouter(&cols, "le ");   /* « du montant » : écrit « le montant », recontracté à l'impression */
                        chaine_ajouter(&cols, ecrit);
                        chaine_ajouter(&cols, "\x1d");
                        chaine_ajouter(&cols, chemin);
                        free(ecrit);
                        free(chemin);
                        el->graphique |= 4;
                        a->i = k;
                    } else if (est_mot(x, "en") && (est_mot(voir(a, 2), "secteurs") || est_mot(voir(a, 2), "barres"))) {
                        if (est_mot(voir(a, 2), "secteurs")) el->graphique |= 2;
                        a->i += 3;
                    } else break;
                }
                if (ok && !par_vu) {
                    erreur(a, cour(a), grym_dupliquer("Un graphique dit son regroupement : « le graphique des tâches conservées, par état »."));
                    ok = 0;
                }
                if (!ok) { free(chaine_rendre(&cols)); noeud_liberer(el); break; }
                el->texte3 = chaine_rendre(&cols);
                el->fin = fin_jeton(&a->j[a->i - 1]);
            }
            if (!graph && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "par")) {   /* « , par nom [décroissant] [puis heure] » */
                avancer(a);
                avancer(a);
                size_t dd = a->i, k = dd;
                if (a->j[k].type == J_CROCHETS) k++;   /* forme compacte : « _par nom » */
                else while (mot_de_nom(a, k) && !est_mot(&a->j[k], "décroissant") && !est_mot(&a->j[k], "croissant")
                            && !est_mot(&a->j[k], "puis")) k++;
                if (k > dd && article_de(&a->j[dd]) != ART_AUCUN) dd++;
                char *champ = k > dd ? (a->j[dd].type == J_CROCHETS ? grym_dupliquer(a->j[dd].valeur) : cle(a, dd, k)) : NULL;
                const char *type = champ ? type_du_champ(a->portee, c, champ) : NULL;
                if (!type || type_fichier(type) || !type_de_base(type)) {
                    erreur(a, &a->j[dd], grym_dupliquer("Tri attendu sur un champ de texte, de nombre, de date ou vrai ou "
                                                         "faux : « , par nom »."));
                    free(champ);
                    noeud_liberer(el);
                    break;
                }
                el->texte2 = champ;
                a->i = k;
                if (est_mot(cour(a), "décroissant")) { el->entier = 1; avancer(a); }
                else if (est_mot(cour(a), "croissant")) avancer(a);
                if (est_mot(cour(a), "puis")) {   /* « , par date puis heure » : un second tri, croissant, à égalité (2.66) */
                    avancer(a);
                    size_t d2 = a->i, k2 = d2;
                    if (a->j[k2].type == J_CROCHETS) k2++;
                    else while (mot_de_nom(a, k2) && !est_mot(&a->j[k2], "décroissant") && !est_mot(&a->j[k2], "croissant")) k2++;
                    if (k2 > d2 && article_de(&a->j[d2]) != ART_AUCUN) d2++;
                    char *second = k2 > d2 ? (a->j[d2].type == J_CROCHETS ? grym_dupliquer(a->j[d2].valeur) : cle(a, d2, k2)) : NULL;
                    const char *type2 = second ? type_du_champ(a->portee, c, second) : NULL;
                    if (!type2 || type_fichier(type2) || !type_de_base(type2)) {
                        erreur(a, &a->j[d2], grym_dupliquer("Second tri attendu sur un champ de texte, de nombre, de date ou "
                                                             "vrai ou faux : « , par date puis heure »."));
                        free(second);
                        noeud_liberer(el);
                        break;
                    }
                    a->i = k2;
                    int inverse2 = 0;   /* « puis heure décroissant » (2.73) : le second tri à l'envers aussi, « date|-heure » */
                    if (est_mot(cour(a), "décroissant")) { inverse2 = 1; avancer(a); }
                    else if (est_mot(cour(a), "croissant")) avancer(a);
                    el->texte2 = grym_formater("%s|%s%s", champ, inverse2 ? "-" : "", second);
                    free(champ);
                    free(second);
                }
                el->fin = fin_jeton(&a->j[a->i - 1]);
            }
            if (ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "avec")) {
                noeud_liberer(el);
                erreur(a, voir(a, 1), grym_dupliquer("Une écoute se nomme par la clé de son poste : pas de colonnes."));
                break;
            }
            if (!graph && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "avec")) {
                /* « , avec le titre, le compositeur et la naissance du compositeur » : les colonnes (§ 22.1) */
                a->i += 2;
                Chaine cols = {0};
                int apres_et = 0;   /* « a, b et c » : après la colonne qui suit « et », une virgule passe à l'élément suivant (2.50) */
                for (int premiere = 1;; premiere = 0) {
                    size_t d = a->i, k = d;
                    while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN
                           && !est_mot(&a->j[k], "et")) k++;
                    if (est_mot(&a->j[d], "les") && est_mot(voir(a, 1), "couleurs") && est_mot(voir(a, 2), "selon")) {   /* 3.97 */
                        erreur(a, &a->j[d], grym_dupliquer("Les couleurs se disent sur une ligne de temps : « …, avec la piste, le "
                                                            "début, la durée et le nom, en ligne de temps, les couleurs selon la "
                                                            "nature »."));
                        break;
                    }
                    if (est_mot(&a->j[d], "les") && d + 2 < a->n && est_mot(&a->j[d + 1], "plans")
                        && est_mot(&a->j[d + 2], "dessinés")) {   /* 3.136 */
                        erreur(a, &a->j[d], grym_dupliquer(PLANS_DESSINES_HORS));
                        break;
                    }
                    if (est_mot(&a->j[d], "les") && d + 2 < a->n && est_mot(&a->j[d + 1], "images")
                        && est_mot(&a->j[d + 2], "clés")) {   /* 3.151 */
                        erreur(a, &a->j[d], grym_dupliquer(IMAGES_CLES_HORS));
                        break;
                    }
                    if (est_mot(&a->j[d], "les") && est_mot(voir(a, 1), "fondus") && est_mot(voir(a, 2), "par")) {   /* 3.124 */
                        erreur(a, &a->j[d], grym_dupliquer("Les fondus se disent sur une ligne de temps : « …, avec la piste, le "
                                                            "début, la durée et le nom, en ligne de temps, les fondus par "
                                                            "l'ouverture au noir et la fermeture au noir »."));
                        break;
                    }
                    if (est_mot(&a->j[d], "les") && est_mot(voir(a, 1), "pistes") && est_mot(voir(a, 2), "nommées")) {   /* 3.91 */
                        erreur(a, &a->j[d], grym_dupliquer("Les pistes se nomment sur une ligne de temps : « …, avec la piste, le "
                                                            "début, la durée et le nom, en ligne de temps, les pistes nommées par "
                                                            "le nom de la piste »."));
                        break;
                    }
                    char *chemin = chemin_colonne(a, d, k, c);
                    if (!chemin) {
                        char *x = k > d ? nom_ecran(a, d, k) : grym_dupliquer("");
                        erreur(a, &a->j[d], grym_formater("Colonne « %s » : un champ de « %s », ou le champ d'un objet qu'il "
                                                         "désigne (« la naissance du compositeur »).", x, c->nom));
                        free(x);
                        break;
                    }
                    char *ecrit = nom_ecran(a, d, k);
                    if (!premiere) chaine_ajouter(&cols, "\x1e");
                    chaine_ajouter(&cols, ecrit);
                    chaine_ajouter(&cols, "\x1d");
                    chaine_ajouter(&cols, chemin);
                    free(ecrit);
                    free(chemin);
                    a->i = k;
                    if (est_mot(cour(a), "et") && !apres_et) { apres_et = 1; avancer(a); continue; }
                    /* « , le compositeur » continue les colonnes ; « , un bouton … » ou « , la liste … » passe à l'élément suivant */
                    if (cour(a)->type == J_VIRGULE && !apres_et && !est_mot(voir(a, 1), "un") && !est_mot(voir(a, 1), "une")
                        && !est_mot(voir(a, 1), "côte") && voir(a, 1)->type != J_FIN
                        && !est_mot(voir(a, 1), "à") && !est_mot(voir(a, 1), "large") && !est_mot(voir(a, 1), "haut")
                        && !est_mot(voir(a, 1), "haute")
                        && !(est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "position"))
                        && !(est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "cartes"))
                        && !(est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "agenda"))
                        && !(est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "ligne"))   /* 3.69 */
                        && !(est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "liste"))
                        && !(est_mot(voir(a, 1), "le") && est_mot(voir(a, 2), "texte") && voir(a, 3)->type == J_TEXTE)
                        && !(voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "un") && est_mot(voir(a, 3), "sous"))
                        && !(voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "image"))
                        && !(est_mot(voir(a, 1), "le") && est_mot(voir(a, 2), "groupe") && voir(a, 3)->type == J_TEXTE)) {
                        avancer(a);
                        continue;
                    }
                    break;
                }
                if (a->echec) { free(chaine_rendre(&cols)); noeud_liberer(el); break; }
                el->texte3 = chaine_rendre(&cols);
                el->fin = fin_jeton(&a->j[a->i - 1]);
            }
            if (ecoutes) {   /* la clé nomme chaque écoute ; « , coupées après 3 secondes de silence » (2.70) */
                const char *cle_e = NULL;
                for (size_t q = 0; q < c->nb && !cle_e; q++)
                    if (c->uniques && c->uniques[q] && c->types && c->types[q] && strcmp(c->types[q], "texte") == 0) cle_e = c->champs[q];
                if (!cle_e) {
                    noeud_liberer(el);
                    erreur(a, u, grym_formater("« %s » n'a pas de champ texte unique pour nommer ses écoutes : "
                                                        "« un nom (texte), unique ».", c->nom));
                    break;
                }
                el->texte3 = grym_formater("%s\x1d%s", cle_e, cle_e);
                el->ecoutes = 1;
                if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "coupées")) {
                    const Jeton *nb = voir(a, 3);
                    long sec = nb->type == J_NOMBRE ? strtol(nb->valeur, NULL, 10) : 0;
                    if (!est_mot(voir(a, 2), "après") || nb->type != J_NOMBRE || strspn(nb->valeur, "0123456789") != strlen(nb->valeur)
                        || !(est_mot(voir(a, 4), "secondes") || est_mot(voir(a, 4), "seconde")) || !est_mot(voir(a, 5), "de")
                        || !est_mot(voir(a, 6), "silence")) {
                        noeud_liberer(el);
                        erreur(a, voir(a, 1), grym_dupliquer("Forme attendue : « , coupées après 3 secondes de silence »."));
                        break;
                    }
                    if (sec < 1 || sec > 60) {
                        noeud_liberer(el);
                        erreur(a, nb, grym_dupliquer("Le silence qui coupe un passage dure de 1 à 60 secondes."));
                        break;
                    }
                    el->ecoutes = 1 + (int)sec;
                    a->i += 7;
                }
                el->fin = fin_jeton(&a->j[a->i - 1]);
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE) attendre_mot(a, a->i + 1, "en cartes", strlen("en cartes"));
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "cartes")) {
                /* « , en cartes » (2.19) : chaque objet une carte, la première colonne en grand, les étiquettes en haut à
                   droite, la deuxième colonne dessous, les autres jointes par « · » ; un clic choisit la carte */
                el->entier |= 2;
                a->i += 3;
                el->fin = fin_jeton(&a->j[a->i - 1]);
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE) attendre_mot(a, a->i + 1, "en agenda selon", strlen("en agenda selon"));
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "agenda")) {
                /* « , en agenda selon la grille de l'agenda » (2.74) : une grille horaire ; les trois premières colonnes
                   sont la date, l'heure et la durée en minutes ; la grille, un texte relu avant chaque attente, dit les
                   jours montrés et les horaires (§ 22.24) */
                if (el->entier & 2) {
                    noeud_liberer(el);
                    erreur(a, voir(a, 2), grym_dupliquer("Une liste est en cartes ou en agenda, pas les deux."));
                    break;
                }
                if (!est_mot(voir(a, 3), "selon")) {
                    noeud_liberer(el);
                    erreur(a, voir(a, 3), grym_dupliquer("Forme attendue : « , en agenda selon la grille de l'agenda »."));
                    break;
                }
                a->i += 4;
                size_t k = a->i;
                int prof = 0;
                while (k < a->n && a->j[k].type != J_FIN && !(prof == 0 && (a->j[k].type == J_VIRGULE || a->j[k].type == J_POINT))) {
                    if (a->j[k].type == J_PAR_OUV) prof++;
                    else if (a->j[k].type == J_PAR_FERM && prof > 0) prof--;
                    k++;
                }
                if (k == a->i) {
                    noeud_liberer(el);
                    erreur(a, cour(a), grym_dupliquer("La grille attendue : « , en agenda selon la grille de l'agenda »."));
                    break;
                }
                Noeud *grille = noeud_creer(N_SI_ECRAN, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
                grille->forme = 5;
                grille->entier = (int)a->i;
                grille->local = (int)k;
                noeud_ajouter(el, grille);
                el->agenda = 1;
                a->i = k;
                el->fin = fin_jeton(&a->j[a->i - 1]);
                /* là où une séance a été déposée : « la date d'arrivée de l'écran », « l'heure d'arrivée de l'écran » */
                classe_ajouter_zone(&a->portee->classes[ic], "date d'arrivée", GENRE_FEMININ, "date", 1, NULL);
                classe_ajouter_zone(&a->portee->classes[ic], "heure d'arrivée", GENRE_FEMININ, "heure", 1, NULL);
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "coupe")
                && est_mot(voir(a, 3), "par")) {   /* 3.106 */
                noeud_liberer(el);
                erreur(a, voir(a, 1), grym_dupliquer("La coupe se dit sur une ligne de temps : « …, avec la piste, le début, la "
                                                     "durée et le nom, en ligne de temps, la coupe par « Couper » »."));
                break;
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "couleurs")
                && est_mot(voir(a, 3), "selon")) {   /* 3.97 */
                noeud_liberer(el);
                erreur(a, voir(a, 1), grym_dupliquer("Les couleurs se disent sur une ligne de temps : « …, avec la piste, le début, la "
                                                     "durée et le nom, en ligne de temps, les couleurs selon la nature »."));
                break;
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "plans")
                && est_mot(voir(a, 3), "dessinés")) {   /* 3.136 */
                noeud_liberer(el);
                erreur(a, voir(a, 1), grym_dupliquer(PLANS_DESSINES_HORS));
                break;
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "images")
                && est_mot(voir(a, 3), "clés")) {   /* 3.151 */
                noeud_liberer(el);
                erreur(a, voir(a, 1), grym_dupliquer(IMAGES_CLES_HORS));
                break;
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "fondus")
                && est_mot(voir(a, 3), "par")) {   /* 3.124 */
                noeud_liberer(el);
                erreur(a, voir(a, 1), grym_dupliquer("Les fondus se disent sur une ligne de temps : « …, avec la piste, le début, la "
                                                     "durée et le nom, en ligne de temps, les fondus par l'ouverture au noir et la "
                                                     "fermeture au noir »."));
                break;
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "pistes")
                && est_mot(voir(a, 3), "nommées")) {   /* 3.91 : nommer les pistes d'une liste qui n'est pas en ligne de temps */
                noeud_liberer(el);
                erreur(a, voir(a, 1), grym_dupliquer("Les pistes se nomment sur une ligne de temps : « …, avec la piste, le début, la "
                                                     "durée et le nom, en ligne de temps, les pistes nommées par le nom de la piste »."));
                break;
            }
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE) attendre_mot(a, a->i + 1, "en ligne de temps", strlen("en ligne de temps"));
            if (!graph && !ecoutes && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "ligne")
                && est_mot(voir(a, 3), "de") && est_mot(voir(a, 4), "temps")) {
                /* « , en ligne de temps » (3.69, § 22.31) : chaque objet sur sa piste, à son début, sur sa durée, en images ;
                   les trois premières colonnes le placent */
                if ((el->entier & 2) || el->agenda) {
                    noeud_liberer(el);
                    erreur(a, voir(a, 2), grym_dupliquer("Une liste n'a qu'une présentation : en cartes, en agenda ou en ligne de temps."));
                    break;
                }
                size_t colonnes = el->texte3 && *el->texte3 ? 1 : 0;
                for (const char *q = el->texte3; q && *q; q++) colonnes += *q == '\x1e';
                if (colonnes < 3) {
                    noeud_liberer(el);
                    erreur(a, voir(a, 2), grym_dupliquer("Une ligne de temps place par ses trois premières colonnes : la piste, le début et la "
                                                         "durée. « , avec la piste, le début, la durée et le nom, en ligne de temps »."));
                    break;
                }
                el->agenda = 2;
                a->i += 5;
                el->fin = fin_jeton(&a->j[a->i - 1]);
                /* « , les pistes nommées par le nom de la piste » (3.91) : un champ, écrit comme une colonne, ajouté en
                   dernière colonne ; la ligne de temps l'écrit en tête de chaque piste qui a un objet */
                int nommees_ko = 0;
                /* « sur les pistes conservées dont le projet est le projet de l'écran, par rang » (3.109, décision du
                   4 décembre 2026) : la liste de toutes les pistes, que la ligne de temps dessine même vides. C'est une
                   liste de plus, qui suit celle-ci dans l'écran et ne se montre pas ; ses colonnes (le rang, puis le nom
                   si les pistes sont nommées) se déduisent de celles de la ligne de temps, plus bas */
                Noeud *sur = NULL;
                const Classe *classe_sur = NULL;
                char *chemin_noms = NULL;
                if (est_mot(cour(a), "sur")) {
                    size_t apres_sur = 0;
                    Classe *cs = est_mot(voir(a, 1), "les") ? entite_conservee(a, a->i + 2, 1, &apres_sur) : NULL;
                    if (!cs) {
                        if (!a->echec)
                            erreur(a, cour(a), grym_dupliquer("Forme attendue : « , en ligne de temps sur les pistes conservées dont le "
                                                              "projet est le projet de l'écran, par rang »."));
                        noeud_liberer(el);
                        break;
                    }
                    const Jeton *ts = cour(a);
                    sur = chercher(a, ts, cs, 0, apres_sur, NULL);
                    if (!sur) { noeud_liberer(el); break; }
                    classe_sur = cs;
                    sur->support = 1;
                    sur->ligne = el->ligne;
                    sur->colonne = el->colonne;
                    sur->debut = el->debut;
                    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "par")) {   /* « , par rang » : le tri des pistes */
                        size_t dd = a->i + 2, k = dd;
                        if (a->j[k].type == J_CROCHETS) k++;   /* forme compacte : « _par rang » */
                        else while (mot_de_nom(a, k) && !est_mot(&a->j[k], "décroissant") && !est_mot(&a->j[k], "croissant")
                                    && !est_mot(&a->j[k], "puis")) k++;
                        if (k > dd && article_de(&a->j[dd]) != ART_AUCUN) dd++;
                        char *champ = k > dd ? (a->j[dd].type == J_CROCHETS ? grym_dupliquer(a->j[dd].valeur) : cle(a, dd, k)) : NULL;
                        const char *type = champ ? type_du_champ(a->portee, cs, champ) : NULL;
                        if (!type || type_fichier(type) || !type_de_base(type)) {
                            erreur(a, &a->j[dd], grym_dupliquer("Tri attendu sur un champ de texte, de nombre, de date ou vrai ou "
                                                                 "faux : « , par rang »."));
                            free(champ);
                            noeud_liberer(sur);
                            noeud_liberer(el);
                            break;
                        }
                        sur->texte2 = champ;
                        a->i = k;
                    }
                    el->fin = fin_jeton(&a->j[a->i - 1]);
                }
                /* « , les couleurs selon la nature » (3.97) : de même, un champ à valeurs colorées (§ 16.15), ajouté en toute
                   dernière colonne ; chaque objet prend la couleur de sa valeur */
                for (;;) {
                    if (cour(a)->type != J_VIRGULE || !est_mot(voir(a, 1), "les")) break;
                    const int pistes = est_mot(voir(a, 2), "pistes") && est_mot(voir(a, 3), "nommées");
                    const int couleurs = est_mot(voir(a, 2), "couleurs");
                    /* « , les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant et le fondu
                       sortant » (3.124, décision du 6 décembre 2026) : deux champs entiers, des images, ajoutés en colonnes
                       de fin après celle des couleurs ; chaque objet porte deux poignées, l'entrée et la sortie. La seconde
                       paire, facultative, sert aux objets qui n'ont rien dans la première */
                    const int fondus = est_mot(voir(a, 2), "fondus");
                    /* « , les plans dessinés d'après le chemin du média, l'entrée et la vitesse » (3.136, décision du 6 décembre
                       2026) : trois colonnes de fin, les toutes dernières, après celles des fondus ; la ligne de temps dessine
                       sur chaque objet les vignettes et la forme d'onde de son fichier, comme Le Clap */
                    const int dessin = est_mot(voir(a, 2), "plans") && est_mot(voir(a, 3), "dessinés");
                    /* « , les images clés par le relevé des clés » (3.151, décision du 7 décembre 2026) : un champ texte, la
                       toute dernière colonne, après celles du dessin ; la ligne de temps montre chaque clé en losange */
                    const int cles = est_mot(voir(a, 2), "images") && est_mot(voir(a, 3), "clés");
                    if (!pistes && !couleurs && !fondus && !dessin && !cles) break;
                    if (cles && el->cles) {
                        erreur(a, voir(a, 1), grym_dupliquer("Les images clés se disent une seule fois."));
                        nommees_ko = 1;
                        break;
                    }
                    if (!cles && el->cles) {
                        erreur(a, voir(a, 1), grym_dupliquer(IMAGES_CLES_PLACE));
                        nommees_ko = 1;
                        break;
                    }
                    if (cles) {
                        size_t k = 0;
                        if (!images_cles(a, el, c, &k)) { nommees_ko = 1; break; }
                        a->i = k;
                        el->cles = 1;
                        el->fin = fin_jeton(&a->j[a->i - 1]);
                        continue;
                    }
                    if (dessin && el->dessin) {
                        erreur(a, voir(a, 1), grym_dupliquer("Les plans se dessinent une seule fois."));
                        nommees_ko = 1;
                        break;
                    }
                    if (!dessin && el->dessin) {
                        erreur(a, voir(a, 1), grym_dupliquer(PLANS_DESSINES_PLACE));
                        nommees_ko = 1;
                        break;
                    }
                    if (dessin) {
                        size_t k = 0;
                        if (!plans_dessines(a, el, c, &k)) { nommees_ko = 1; break; }
                        a->i = k;
                        el->dessin = 3;
                        el->fin = fin_jeton(&a->j[a->i - 1]);
                        continue;
                    }
                    static const char *place_fondus = "Les fondus se disent après les couleurs et avant la coupe : « …, en ligne de "
                                                      "temps, les couleurs selon la nature, les fondus par l'ouverture au noir et la "
                                                      "fermeture au noir, la coupe par « Couper » ».";
                    if (fondus && el->fondus) {
                        erreur(a, voir(a, 1), grym_dupliquer("Les fondus se disent une seule fois."));
                        nommees_ko = 1;
                        break;
                    }
                    if (!fondus && el->fondus) {
                        erreur(a, voir(a, 1), grym_dupliquer(place_fondus));
                        nommees_ko = 1;
                        break;
                    }
                    if (fondus) {
                        static const char *forme1 = "Forme attendue : « , les fondus par l'ouverture au noir et la fermeture au noir ».";
                        static const char *forme2 = "Forme attendue : « , ou par le fondu entrant et le fondu sortant ».";
                        size_t k = 0;
                        if (!est_mot(voir(a, 3), "par")) {
                            erreur(a, voir(a, 3), grym_dupliquer(forme1));
                            nommees_ko = 1;
                            break;
                        }
                        if (!paire_de_fondus(a, el, c, a->i + 4, &k, voir(a, 3), forme1)) { nommees_ko = 1; break; }
                        a->i = k;
                        el->fondus = 2;
                        if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "ou")) {
                            if (!est_mot(voir(a, 2), "par")) {
                                erreur(a, voir(a, 1), grym_dupliquer(forme2));
                                nommees_ko = 1;
                                break;
                            }
                            if (!paire_de_fondus(a, el, c, a->i + 3, &k, voir(a, 1), forme2)) { nommees_ko = 1; break; }
                            a->i = k;
                            el->fondus = 4;
                        }
                        el->fin = fin_jeton(&a->j[a->i - 1]);
                        continue;
                    }
                    if (pistes && el->pistes_nommees) {
                        erreur(a, voir(a, 1), grym_dupliquer("Les pistes se nomment une seule fois."));
                        nommees_ko = 1;
                        break;
                    }
                    if (pistes && el->couleurs_selon) {
                        erreur(a, voir(a, 1), grym_dupliquer("Les pistes se nomment avant les couleurs : « …, en ligne de temps, les pistes "
                                                             "nommées par le nom de la piste, les couleurs selon la nature »."));
                        nommees_ko = 1;
                        break;
                    }
                    if (couleurs && el->couleurs_selon) {
                        erreur(a, voir(a, 1), grym_dupliquer("Les couleurs se disent une seule fois."));
                        nommees_ko = 1;
                        break;
                    }
                    const size_t lien = pistes ? 4 : 3;   /* « par », « selon » */
                    const size_t d = a->i + lien + 1;
                    size_t k = d;
                    while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN) k++;
                    if (!est_mot(voir(a, lien), pistes ? "par" : "selon") || k == d) {
                        erreur(a, voir(a, lien), grym_dupliquer(pistes ? "Forme attendue : « , les pistes nommées par le nom de la piste »."
                                                                       : "Forme attendue : « , les couleurs selon la nature »."));
                        nommees_ko = 1;
                        break;
                    }
                    char *chemin = chemin_colonne(a, d, k, c);
                    if (!chemin) {
                        char *x = nom_ecran(a, d, k);
                        erreur(a, &a->j[d], grym_formater("Colonne « %s » : un champ de « %s », ou le champ d'un objet qu'il "
                                                         "désigne (« le nom de la piste »).", x, c->nom));
                        free(x);
                        nommees_ko = 1;
                        break;
                    }
                    if (pistes) chemin_noms = grym_dupliquer(chemin);   /* 3.109 : le nom d'une piste, pour la liste des pistes */
                    char *ecrit = nom_ecran(a, d, k);
                    char *t3 = grym_formater("%s\x1e%s\x1d%s", el->texte3, ecrit, chemin);
                    free(el->texte3);
                    el->texte3 = t3;
                    free(ecrit);
                    free(chemin);
                    if (pistes) el->pistes_nommees = 1; else el->couleurs_selon = 1;
                    a->i = k;
                    el->fin = fin_jeton(&a->j[a->i - 1]);
                }
                /* « , la coupe par « Couper » » (3.106, décision du 4 décembre 2026) : l'onglet de la tête de lecture fait le
                   clic de ce bouton de l'écran ; en dernier */
                if (!nommees_ko && cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "coupe")) {
                    if (!est_mot(voir(a, 3), "par") || voir(a, 4)->type != J_TEXTE) {
                        erreur(a, voir(a, 2), grym_dupliquer("Forme attendue : « , la coupe par « Couper » » (le bouton de l'écran que "
                                                             "clique l'onglet de la tête de lecture)."));
                        nommees_ko = 1;
                    } else {
                        el->coupe = grym_dupliquer(voir(a, 4)->valeur);
                        a->i += 5;
                        el->fin = fin_jeton(&a->j[a->i - 1]);
                        if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "coupe")) {
                            erreur(a, voir(a, 1), grym_dupliquer("La coupe se dit une seule fois."));
                            nommees_ko = 1;
                        } else if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "plans")
                                   && est_mot(voir(a, 3), "dessinés")) {
                            erreur(a, voir(a, 1), grym_dupliquer(PLANS_DESSINES_PLACE));   /* 3.136 */
                            nommees_ko = 1;
                        } else if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "images")
                                   && est_mot(voir(a, 3), "clés")) {
                            erreur(a, voir(a, 1), grym_dupliquer(IMAGES_CLES_PLACE));   /* 3.151 */
                            nommees_ko = 1;
                        } else if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les") && est_mot(voir(a, 2), "fondus")) {
                            erreur(a, voir(a, 1), grym_dupliquer("Les fondus se disent après les couleurs et avant la coupe : « …, en "   /* 3.124 */
                                                                 "ligne de temps, les couleurs selon la nature, les fondus par "
                                                                 "l'ouverture au noir et la fermeture au noir, la coupe par "
                                                                 "« Couper » »."));
                            nommees_ko = 1;
                        } else if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "les")
                                   && (est_mot(voir(a, 2), "couleurs") || est_mot(voir(a, 2), "pistes"))) {
                            erreur(a, voir(a, 1), grym_dupliquer("La coupe se dit en dernier : « …, en ligne de temps, les pistes nommées "
                                                                 "par le nom de la piste, les couleurs selon la nature, la coupe par "
                                                                 "« Couper » »."));
                            nommees_ko = 1;
                        }
                    }
                }
                /* 3.109 : les colonnes de la liste des pistes. La première colonne de la ligne de temps est un champ d'une
                   piste (« le rang de la piste ») : sans la piste, c'est le rang ; de même le nom */
                if (sur && !nommees_ko) {
                    const char *fin0 = strchr(el->texte3, '\x1e');
                    const char *sep0 = memchr(el->texte3, '\x1d', fin0 ? (size_t)(fin0 - el->texte3) : strlen(el->texte3));
                    const char *ch0 = sep0 ? sep0 + 1 : NULL;
                    const char *suite0 = ch0 ? memchr(ch0, '\x1f', fin0 ? (size_t)(fin0 - ch0) : strlen(ch0)) : NULL;
                    char *tete0 = suite0 ? grym_formater("%.*s", (int)(suite0 - ch0), ch0) : NULL;
                    const char *type0 = tete0 ? type_du_champ(a->portee, c, tete0) : NULL;
                    const char *suite_noms = chemin_noms ? strchr(chemin_noms, '\x1f') : NULL;
                    if (!type0 || strcmp(type0, classe_sur->nom) != 0
                        || (chemin_noms && (!suite_noms || strncmp(chemin_noms, tete0, strlen(tete0)) != 0))) {
                        Jeton j = {0};
                        j.ligne = el->ligne;
                        j.colonne = el->colonne;
                        j.debut = el->debut;
                        erreur(a, &j, grym_formater("« sur les %s » : la première colonne de la ligne de temps, et le nom des pistes, "
                                                    "se lisent sur un objet de cette liste (« le rang de la piste », « le nom de la "
                                                    "piste »).", classe_sur->pluriel ? classe_sur->pluriel : classe_sur->nom));
                        nommees_ko = 1;
                    } else {
                        char *rang = grym_formater("%.*s", (int)((fin0 ? fin0 : ch0 + strlen(ch0)) - suite0 - 1), suite0 + 1);
                        sur->texte3 = suite_noms ? grym_formater("rang\x1d%s\x1enom\x1d%s", rang, suite_noms + 1)
                                                 : grym_formater("rang\x1d%s", rang);
                        free(rang);
                    }
                    free(tete0);
                }
                free(chemin_noms);
                if (nommees_ko) { noeud_liberer(sur); noeud_liberer(el); break; }
                if (sur) { sur->fin = el->fin; liste_des_pistes = sur; }
                /* là où un plan a été déposé ou retaillé : la piste, le début et la durée d'arrivée de l'écran */
                classe_ajouter_zone(&a->portee->classes[ic], "piste d'arrivée", GENRE_FEMININ, "nombre entier", 1, NULL);
                classe_ajouter_zone(&a->portee->classes[ic], "début d'arrivée", GENRE_MASCULIN, "nombre entier", 1, NULL);
                classe_ajouter_zone(&a->portee->classes[ic], "durée d'arrivée", GENRE_FEMININ, "nombre entier", 1, NULL);
                /* 3.146 : les touches tenues pendant le geste, « Alt », « Ctrl+Maj »… ; « » sans touche */
                classe_ajouter_zone(&a->portee->classes[ic], "touche d'arrivée", GENRE_FEMININ, "texte", 1, NULL);
                if (el->fondus) {   /* 3.124 : ce qu'une poignée de fondu propose, lu dans « Quand on fond un plan » */
                    classe_ajouter_zone(&a->portee->classes[ic], "fondu d'entrée d'arrivée", GENRE_MASCULIN, "nombre entier", 1, NULL);
                    classe_ajouter_zone(&a->portee->classes[ic], "fondu de sortie d'arrivée", GENRE_MASCULIN, "nombre entier", 1, NULL);
                }
                if (el->cles) {   /* 3.151 : la clé tirée et là où on la lâche, lues dans « Quand on déplace une image clé » */
                    classe_ajouter_zone(&a->portee->classes[ic], "image clé de départ", GENRE_FEMININ, "nombre entier", 1, NULL);
                    classe_ajouter_zone(&a->portee->classes[ic], "image clé d'arrivée", GENRE_FEMININ, "nombre entier", 1, NULL);
                }
                if ((cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "en") && (est_mot(voir(a, 2), "cartes") || est_mot(voir(a, 2), "agenda")))) {
                    noeud_liberer(el);
                    erreur(a, voir(a, 2), grym_dupliquer("Une liste n'a qu'une présentation : en cartes, en agenda ou en ligne de temps."));
                    break;
                }
            }
            {   /* la place d'une liste en position libre (§ 22.9) */
                int vus = 0, lu;
                while ((lu = place_element(a, el, GENRE_FEMININ, &vus)) > 0) el->fin = fin_jeton(&a->j[a->i - 1]);
                if (lu < 0) { noeud_liberer(el); break; }
            }
            if (ecoutes) {   /* « le poste capté » : l'objet du dernier passage, lu par « Quand un poste capte un son » (2.70) */
                ajouter_nom(&e.postes, &e.nb_postes, c->nom);
                char *capte = grym_formater("%s %s", c->nom, c->genre == GENRE_FEMININ ? "captée" : "capté");
                classe_ajouter_zone(&a->portee->classes[ic], capte, c->genre, c->nom, 1, NULL);
                free(capte);
            } else if (!graph) {   /* un graphique ne se choisit pas : ni « Quand on choisit », ni « … choisi » (§ 22.11) */
                ajouter_nom(&e.entites, &e.nb_entites, c->nom);
                if (el->agenda == 2) ajouter_nom(&e.temps, &e.nb_temps, c->nom);   /* 3.69 */
                if (el->agenda == 2 && el->fondus) ajouter_nom(&e.fondus, &e.nb_fondus, c->nom);   /* 3.124 */
                if (el->agenda == 2 && el->cles) ajouter_nom(&e.cles, &e.nb_cles, c->nom);   /* 3.151 */
                char *choisi = grym_formater("%s %s", c->nom, c->genre == GENRE_FEMININ ? "choisie" : "choisi");
                classe_ajouter_zone(&a->portee->classes[ic], choisi, c->genre, c->nom, 1, NULL);   /* « le compositeur choisi de l'écran » */
                free(choisi);
            }
        } else if (est_mot(u, "des") && (voir(a, 1)->type == J_MOT || voir(a, 1)->type == J_CROCHETS)) {   /* la forme compacte : « [genres] » (2.51) */
            /* « des genres (genre) » : des choix multiples parmi les objets conservés d'une entité, comme le champ multiple
             * d'une entité (§ 16.13) ; il se lit par « Pour chaque genre de l'écran », « le nombre de genres de l'écran » */
            size_t k = a->i + 1;
            while (k < a->n && a->j[k].type != J_PAR_OUV && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT
                   && a->j[k].type != J_FIN) k++;
            if (a->j[k].type != J_PAR_OUV) {
                erreur(a, &a->j[k], grym_dupliquer("Type attendu entre parenthèses : « des genres (genre) »."));
                break;
            }
            size_t q = k + 1;
            while (q < a->n && a->j[q].type != J_PAR_FERM && a->j[q].type != J_FIN) q++;
            char *nomz = cle(a, a->i + 1, k);
            char *type = q == k + 2 && a->j[k + 1].type == J_CROCHETS ? grym_dupliquer(a->j[k + 1].valeur) : cle(a, k + 1, q);
            const Classe *lie = classe_de(a->portee, type);
            if (!lie || !lie->conserve) {
                erreur(a, &a->j[k + 1], grym_formater("Des choix multiples se font parmi les objets d'une entité conservée : "
                                                      "« des genres (genre) » ; « %s » n'en est pas une.", type));
                free(nomz); free(type);
                break;
            }
            el = noeud_creer(N_NOM, u->ligne, u->colonne, u->debut);
            el->texte = nomz;
            el->texte2 = type;
            el->entier = 16;   /* multiple */
            a->i = q + 1;
            int vus = 0, lu;
            while ((lu = etat_element(a, el, GENRE_MASCULIN, 0, &vus)) > 0) {}
            if (lu < 0) { noeud_liberer(el); break; }
            el->fin = fin_jeton(&a->j[a->i - 1]);
            {   /* inscrite parmi les champs multiples de la classe de l'écran : les tournures du § 16.13 la trouvent */
                Classe *ce = &a->portee->classes[ic];
                const size_t n = ce->nb_multiples + 1;
                ce->multiples = realloc(ce->multiples, n * sizeof *ce->multiples);
                ce->singuliers = realloc(ce->singuliers, n * sizeof *ce->singuliers);
                ce->types_multiples = realloc(ce->types_multiples, n * sizeof *ce->types_multiples);
                ce->multiples[ce->nb_multiples] = grym_dupliquer(nomz);
                ce->singuliers[ce->nb_multiples] = singulier_regulier(nomz);
                ce->types_multiples[ce->nb_multiples] = grym_dupliquer(type);
                ce->nb_multiples++;
            }
        } else if (est_mot(u, "une") && est_mot(voir(a, 1), "écoute") && voir(a, 2)->type == J_TEXTE) {
            /* « une écoute « Stryker », coupée après 3 secondes de silence » (2.69) : une entrée son de l'ordinateur,
             * découpée en passages ; chacun déclenche « Quand une écoute capte un son » */
            const char *nom_e = voir(a, 2)->valeur;
            if (!*nom_e) { erreur(a, voir(a, 2), grym_dupliquer("Une écoute a un nom : « une écoute « Stryker » ».")); break; }
            for (size_t k = 0; k < e.nb_ecoutes; k++)
                if (strcmp(e.ecoutes[k], nom_e) == 0) {
                    erreur(a, voir(a, 2), grym_formater("L'écoute « %s » existe déjà dans cet écran.", nom_e));
                    break;
                }
            if (a->echec) break;
            el = noeud_creer(N_ECOUTE, u->ligne, u->colonne, u->debut);
            el->texte = grym_dupliquer(nom_e);
            a->i += 3;
            if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "coupée")) {
                const Jeton *nb = voir(a, 3);
                long sec = nb->type == J_NOMBRE ? strtol(nb->valeur, NULL, 10) : 0;
                const int unite = est_mot(voir(a, 4), "secondes") || est_mot(voir(a, 4), "seconde");
                if (!est_mot(voir(a, 2), "après") || nb->type != J_NOMBRE || strspn(nb->valeur, "0123456789") != strlen(nb->valeur)
                    || !unite || !est_mot(voir(a, 5), "de") || !est_mot(voir(a, 6), "silence")) {
                    noeud_liberer(el);
                    erreur(a, voir(a, 1), grym_dupliquer("Forme attendue : « , coupée après 3 secondes de silence »."));
                    break;
                }
                if (sec < 1 || sec > 60) {
                    noeud_liberer(el);
                    erreur(a, nb, grym_dupliquer("Le silence qui coupe un passage dure de 1 à 60 secondes."));
                    break;
                }
                el->entier = (int)sec;
                a->i += 7;
            }
            int vus = 0, lu;
            while ((lu = etat_element(a, el, GENRE_FEMININ, 0, &vus)) > 0) {}
            if (lu < 0) { noeud_liberer(el); break; }
            ajouter_nom(&e.ecoutes, &e.nb_ecoutes, nom_e);
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else if (est_mot(u, "un") && est_mot(voir(a, 1), "choix") && est_mot(voir(a, 2), "de") && est_mot(voir(a, 3), "langue")
                   && voir(a, 4)->type != J_PAR_OUV) {
            /* « un choix de langue » (3.143, conception 7, § 9.2) : les langues de « L'application parle … », chacune écrite
             * dans sa langue ; il se place et se range comme un bouton, aussi dans un menu. Une zone « un choix de langue
             * (texte) » garde son sens : la parenthèse la dit. */
            if (!a->langues_declarees) {
                erreur(a, u, grym_dupliquer("« un choix de langue » demande « L'application parle … » en tête du programme."));
                break;
            }
            if (a->nb_langues_parlees < 2) {
                erreur(a, u, grym_dupliquer("« un choix de langue » n'a rien à choisir : l'application ne parle qu'une langue."));
                break;
            }
            el = noeud_creer(N_CHOIX_LANGUE, u->ligne, u->colonne, u->debut);
            a->i += 4;
            int vus = 0, lu;
            while ((lu = etat_element(a, el, GENRE_MASCULIN, 0, &vus)) > 0) {}
            if (lu < 0) { noeud_liberer(el); break; }
            e.choix_langue = 1;
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else if ((est_mot(u, "un") || est_mot(u, "une")) && !est_mot(voir(a, 1), "bouton")) {
            /* zone de saisie : « un pays (texte), « Suisse » au départ, facultatif » (§ 22.1) */
            Genre g = est_mot(u, "une") ? GENRE_FEMININ : GENRE_MASCULIN;
            size_t k = a->i + 1;
            while (k < a->n && a->j[k].type != J_PAR_OUV && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT
                   && a->j[k].type != J_FIN) k++;
            if (k == a->i + 1 || a->j[k].type != J_PAR_OUV) {
                erreur(a, &a->j[k], grym_dupliquer("Type attendu entre parenthèses : « un pays (texte) »."));
                break;
            }
            size_t q = k + 1;
            size_t pos_dont = 0;   /* « (patient dont l'archivage est absent) » (2.48) : un filtre des choix */
            for (int prof = 0; q < a->n && a->j[q].type != J_FIN; q++) {
                if (a->j[q].type == J_PAR_OUV) prof++;
                else if (a->j[q].type == J_PAR_FERM) { if (!prof) break; prof--; }
                else if (!prof && !pos_dont && est_mot(&a->j[q], "dont")) pos_dont = q;
            }
            const size_t fin_type = pos_dont ? pos_dont : q;
            char *nomz = a->j[a->i + 1].type == J_CROCHETS ? grym_dupliquer(a->j[a->i + 1].valeur) : cle(a, a->i + 1, k);
            char *valeurs = NULL;
            char *type;
            if (a->j[k + 1].type == J_TEXTE) {   /* « un état (« actif » ou « retiré ») » : valeurs permises (§ 22.7) */
                const size_t garde = a->i;
                a->i = k;
                type = lire_type(a, NULL);
                if (!type) { free(nomz); break; }
                q = a->i - 1;
                a->i = garde;
                valeurs = a->valeurs_lues;
                a->valeurs_lues = NULL;
            } else
                type = fin_type == k + 2 && a->j[k + 1].type == J_CROCHETS ? grym_dupliquer(a->j[k + 1].valeur) : cle(a, k + 1, fin_type);
            const Classe *lie = classe_de(a->portee, type);
            Noeud *filtre = NULL;
            if (pos_dont) {   /* la condition, comme dans « la liste des patients conservés dont … » (§ 16.4) */
                if (!lie || !lie->conserve) {
                    erreur(a, &a->j[pos_dont], grym_dupliquer("« dont » filtre les choix d'une zone qui désigne une entité "
                                                              "conservée : « un patient (patient dont l'archivage est absent) »."));
                    free(nomz); free(type);
                    break;
                }
                const size_t garde = a->i;
                a->i = pos_dont;
                Noeud *cond = NULL;
                if (!clause_dont(a, lie, &cond)) { free(nomz); free(type); break; }
                if (a->i != q) {
                    noeud_liberer(cond);
                    erreur(a, cour(a), grym_dupliquer("« ) » attendu après la condition des choix."));
                    free(nomz); free(type);
                    break;
                }
                a->i = garde;
                filtre = noeud_creer(N_CHERCHER, a->j[pos_dont].ligne, a->j[pos_dont].colonne, a->j[pos_dont].debut);
                filtre->texte = grym_dupliquer(lie->nom);
                if (cond) noeud_ajouter(filtre, cond);
            }
            if (!type_de_base(type) && !(lie && lie->conserve)) {
                erreur(a, &a->j[k + 1], grym_formater("« %s » n'est ni un type (texte, nombre, date, vrai ou faux…) ni une "
                                                      "entité.", type));
                free(nomz); free(type);
                break;
            }
            if (e.objet && strcmp(e.objet, nomz) == 0)   /* 3.25 */
                erreur(a, u, grym_formater("La zone « %s » porte le nom de l'objet de l'écran (« pour %s %s ») : « le %s de "
                                           "l'écran » le désigne déjà. Nomme la zone autrement.", nomz,
                                           n->forme == 2 ? "une" : "un", e.objet, e.objet));
            else for (size_t z = 0; z < e.nb_zones; z++)
                if (strcmp(e.zones[z], nomz) == 0) { erreur(a, u, grym_formater("La zone « %s » existe déjà.", nomz)); break; }
            if (a->echec) { free(nomz); free(type); free(valeurs); break; }
            el = noeud_creer(N_NOM, u->ligne, u->colonne, u->debut);
            el->texte = nomz;
            el->texte2 = type;
            el->texte3 = valeurs;
            el->titre_calcule = filtre;   /* le filtre des choix d'une zone (2.48) */
            el->forme = g == GENRE_FEMININ ? 2 : 1;
            a->i = q + 1;
            int vus = 0;
            while (cour(a)->type == J_VIRGULE) {
                const Jeton *x = voir(a, 1);
                if (est_mot(x, "facultatif") || est_mot(x, "facultative")) { el->entier |= 1; a->i += 2; continue; }
                if (e.objet) attendre_mot(a, a->i + 1, g == GENRE_FEMININ ? "non liée" : "non lié", strlen(g == GENRE_FEMININ ? "non liée" : "non lié"));
                if (est_mot(x, "non") && (est_mot(voir(a, 2), "lié") || est_mot(voir(a, 2), "liée"))) {
                    /* « , non liée » (3.25) : une zone qui porte le nom d'un champ de l'objet sans s'y lier */
                    if (!e.objet) {
                        erreur(a, x, grym_formater("« non %s » ne sert que dans un écran « pour un … » (3.25).",
                                                   g == GENRE_FEMININ ? "liée" : "lié"));
                        break;
                    }
                    if (est_mot(voir(a, 2), "liée") != (g == GENRE_FEMININ)) {
                        erreur(a, voir(a, 2), grym_formater("Accord : « non %s ».", g == GENRE_FEMININ ? "liée" : "lié"));
                        break;
                    }
                    if (el->entier & 16384) { erreur(a, x, grym_dupliquer("« non liée » est déjà dit.")); break; }
                    el->entier |= 16384;
                    a->i += 3;
                    continue;
                }
                const int lu = etat_element(a, el, g, 1, &vus);   /* « sur plusieurs lignes », « actif si … » (§ 22.6) */
                if (lu < 0) break;
                if (lu) continue;
                int moins = x->type == J_MOINS;
                const Jeton *v = moins ? voir(a, 2) : x;
                size_t apres_v = a->i + (moins ? 3 : 2);
                if (!(a->j[apres_v].type == J_MOT && est_mot(&a->j[apres_v], "au") && est_mot(&a->j[apres_v + 1], "départ"))) break;
                Noeud *dv = NULL;
                const int ok_type = (v->type == J_TEXTE && type_textuel(type))
                                 || (v->type == J_NOMBRE && (strcmp(type, "nombre") == 0 || strcmp(type, "nombre entier") == 0
                                                             || strcmp(type, "année") == 0))
                                 || (v->type == J_DATE && !moins && strcmp(type, "date") == 0)
                                 || (v->type == J_HEURE && !moins && strcmp(type, "heure") == 0)   /* « 08:00 au départ » (§ 14.7) */
                                 || ((est_mot(v, "vrai") || est_mot(v, "faux")) && !moins && strcmp(type, "vrai ou faux") == 0);
                if (!ok_type) { erreur(a, v, grym_formater("Valeur de départ attendue pour une zone (%s).", type)); break; }
                if (v->type == J_TEXTE && el->texte3) {   /* une zone à valeurs permises part de l'une d'elles (§ 22.7) */
                    int trouve = 0;
                    for (const char *p = el->texte3; p && !trouve;) {
                        const char *f2 = strchr(p, '\x1e');
                        const size_t l = f2 ? (size_t)(f2 - p) : strlen(p);
                        trouve = strlen(v->valeur) == l && strncmp(p, v->valeur, l) == 0;
                        p = f2 ? f2 + 1 : NULL;
                    }
                    if (!trouve) {
                        Chaine c = {0};
                        size_t nb = 1;
                        for (const char *p = el->texte3; *p; p++) nb += *p == '\x1e';
                        size_t q2 = 0;
                        for (const char *p = el->texte3;; q2++) {
                            const char *f2 = strchr(p, '\x1e');
                            if (q2) chaine_ajouter(&c, q2 + 1 == nb ? " ou " : ", ");
                            char *y = f2 ? grym_formater("« %.*s »", (int)(f2 - p), p) : grym_formater("« %s »", p);
                            chaine_ajouter(&c, y);
                            free(y);
                            if (!f2) break;
                            p = f2 + 1;
                        }
                        char *l = chaine_rendre(&c);
                        erreur(a, v, grym_formater("« %s » n'est pas une valeur permise de « %s » : %s.", v->valeur, el->texte, l));
                        free(l);
                        break;
                    }
                }
                dv = noeud_creer(v->type == J_TEXTE ? N_TEXTE : v->type == J_NOMBRE ? N_NOMBRE : v->type == J_DATE ? N_DATE
                                 : v->type == J_HEURE ? N_HEURE : N_BOOLEEN, v->ligne, v->colonne, v->debut);
                dv->texte = grym_dupliquer(v->valeur);
                if (v->type == J_HEURE) dv->entier = atoi(v->valeur) * 60 + atoi(v->valeur + 3);   /* en minutes, comme une heure écrite */
                if (moins) {
                    Noeud *ng = noeud_creer(N_NEGATION, x->ligne, x->colonne, x->debut);
                    noeud_ajouter(ng, dv);
                    dv = ng;
                }
                noeud_ajouter(el, dv);
                for (size_t z = el->nb_enfants - 1; z > 0; z--) {   /* la valeur de départ reste le premier enfant */
                    Noeud *x = el->enfants[z];
                    el->enfants[z] = el->enfants[z - 1];
                    el->enfants[z - 1] = x;
                }
                a->i = apres_v + 2;
            }
            if (a->echec) { noeud_liberer(el); break; }
            classe_ajouter_zone(&a->portee->classes[ic], el->texte, g, type, el->entier & 1, el->texte3);
            ajouter_nom(&e.zones, &e.nb_zones, el->texte);
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else if (u->type == J_ELISION && est_mot(voir(a, 1), "image")
                   && (est_mot(voir(a, 2), "de") || est_mot(voir(a, 2), "du") || (voir(a, 2)->type == J_ELISION
                                                                                 && strcmp(voir(a, 2)->valeur, "d") == 0))) {
            /* « l'image du portrait du compositeur choisi de l'écran » (§ 22.8) : une valeur, lue en fin de déclaration
             * comme une condition (§ 22.6), relue avant chaque attente. On repère ici où elle s'arrête. */
            el = noeud_creer(N_IMAGE_ECRAN, u->ligne, u->colonne, u->debut);
            el->forme = 1;
            a->i += 2;
            size_t k = a->i + 1;
            int prof = 0;
            while (k < a->n && a->j[k].type != J_FIN && !(prof == 0 && (a->j[k].type == J_VIRGULE || a->j[k].type == J_POINT))) {
                if (a->j[k].type == J_PAR_OUV) prof++;
                else if (a->j[k].type == J_PAR_FERM && prof > 0) prof--;
                k++;
            }
            if (k == a->i + 1) { noeud_liberer(el); erreur(a, cour(a), grym_dupliquer("Valeur attendue : « l'image de la photo du compositeur choisi de l'écran ».")); break; }
            Noeud *source = noeud_creer(N_SI_ECRAN, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
            source->forme = 3;
            source->entier = (int)a->i;
            source->local = (int)k;
            noeud_ajouter(el, source);
            a->i = k;
            int vus = 0, lu;
            while ((lu = etat_element(a, el, GENRE_FEMININ, 0, &vus)) > 0) {}
            if (lu < 0) { noeud_liberer(el); break; }
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else if (u->type == J_ELISION && est_mot(voir(a, 1), "image") && voir(a, 2)->type == J_TEXTE) {
            /* « l'image « plan.png » » (§ 22.8) : un fichier image, vérifié dès l'analyse comme le logo (§ 22.5) */
            const Jeton *tc = voir(a, 2);
            const char *ecrit = tc->valeur;
            if (!*ecrit) { erreur(a, tc, grym_dupliquer("Nom de fichier vide.")); break; }
            char *dossier = dossier_de(a->portee->fichier);
            char *chemin = ecrit_absolu(ecrit) ? grym_dupliquer(ecrit) : grym_formater("%s%s", dossier, ecrit);
            const int image = fichier_image(chemin);
            free(dossier);
            free(chemin);
            if (image < 0) { erreur(a, tc, grym_formater("Fichier « %s » introuvable ou illisible.", ecrit)); break; }
            if (image == 0) { erreur(a, tc, grym_formater("« %s » n'est pas une image (PNG, JPEG, GIF ou WebP).", ecrit)); break; }
            el = noeud_creer(N_IMAGE_ECRAN, u->ligne, u->colonne, u->debut);
            el->texte = grym_dupliquer(ecrit);
            a->i += 3;
            int vus = 0, lu;
            while ((lu = etat_element(a, el, GENRE_FEMININ, 0, &vus)) > 0) {}
            if (lu < 0) { noeud_liberer(el); break; }
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else if (est_mot(u, "la") && est_mot(voir(a, 1), "section") && est_mot(voir(a, 2), "paiement")
                   && (est_mot(voir(a, 3), "de") || est_mot(voir(a, 3), "du") || voir(a, 3)->type == J_ELISION)) {
            /* « la section paiement de la charge QR » (2.28) : dans un document, la section paiement d'une QR-facture,
             * en bas de la dernière page, avec son récépissé, d'après les lignes de son Swiss QR Code */
            el = noeud_creer(N_TEXTE_ECRAN, u->ligne, u->colonne, u->debut);
            el->texte = grym_dupliquer("…");
            el->entier |= 4096;
            a->i += 3;
            const int du = est_mot(cour(a), "du");
            avancer(a);
            size_t k = a->i;
            int prof = 0;
            while (k < a->n && a->j[k].type != J_FIN && !(prof == 0 && (a->j[k].type == J_VIRGULE || a->j[k].type == J_POINT))) {
                if (a->j[k].type == J_PAR_OUV) prof++;
                else if (a->j[k].type == J_PAR_FERM && prof > 0) prof--;
                k++;
            }
            Noeud *source = noeud_creer(N_SI_ECRAN, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
            source->forme = 4;
            source->entier = (int)a->i;
            source->local = (int)k;
            source->op = du ? 'u' : 0;   /* « du » : l'article « le » est dans la contraction */
            noeud_ajouter(el, source);
            a->i = k;
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else if (est_mot(u, "le") && est_mot(voir(a, 1), "texte")
                   && !(voir(a, 2)->type == J_TEXTE && (voir(a, 3)->type == J_VIRGULE || voir(a, 3)->type == J_POINT
                                                       || voir(a, 3)->type == J_FIN))
                   && voir(a, 2)->type != J_VIRGULE && voir(a, 2)->type != J_POINT && voir(a, 2)->type != J_FIN) {
            /* « le texte « Reçu de » suivi du nom du patient choisi de l'écran » (§ 22.1, 2.24) : un texte calculé,
             * relu avant chaque attente. Sa valeur se lit en fin de déclaration, comme une condition (§ 22.6). */
            el = noeud_creer(N_TEXTE_ECRAN, u->ligne, u->colonne, u->debut);
            el->texte = grym_dupliquer("…");   /* ce que montre l'aperçu, avant la première relecture */
            a->i += 2;
            size_t k = a->i;
            int prof = 0;
            while (k < a->n && a->j[k].type != J_FIN && !(prof == 0 && (a->j[k].type == J_VIRGULE || a->j[k].type == J_POINT))) {
                if (a->j[k].type == J_PAR_OUV) prof++;
                else if (a->j[k].type == J_PAR_FERM && prof > 0) prof--;
                k++;
            }
            Noeud *source = noeud_creer(N_SI_ECRAN, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
            source->forme = 4;
            source->entier = (int)a->i;
            source->local = (int)k;
            noeud_ajouter(el, source);
            a->i = k;
            int vus = 0, lu;
            while ((lu = etat_element(a, el, GENRE_MASCULIN, 0, &vus)) > 0) {}
            if (lu < 0) { noeud_liberer(el); break; }
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else if ((est_mot(u, "un") && est_mot(voir(a, 1), "bouton") && voir(a, 2)->type == J_TEXTE)
                   || (est_mot(u, "le") && est_mot(voir(a, 1), "texte") && voir(a, 2)->type == J_TEXTE)) {
            const int bouton = est_mot(voir(a, 1), "bouton");
            const char *libelle = voir(a, 2)->valeur;
            for (size_t k = 0; bouton && k < e.nb_boutons; k++)
                if (strcmp(e.boutons[k], libelle) == 0) {
                    erreur(a, voir(a, 2), grym_formater("Le bouton « %s » existe déjà dans cet écran.", libelle));
                    break;
                }
            if (a->echec) break;
            el = noeud_creer(bouton ? N_BOUTON : N_TEXTE_ECRAN, u->ligne, u->colonne, u->debut);
            el->texte = grym_dupliquer(libelle);
            if (bouton) ajouter_nom(&e.boutons, &e.nb_boutons, libelle);
            a->i += 3;
            int vus = 0, lu;
            while ((lu = etat_element(a, el, GENRE_MASCULIN, 0, &vus)) > 0) {}
            if (lu < 0) { noeud_liberer(el); break; }
            if (bouton && (el->indication || el->texte2) && !(el->entier & 512)) {   /* 2.15 */
                erreur(a, u, grym_dupliquer("Une description ou une image va sur une tuile : « un bouton « Clients », en tuile, "
                                            "avec la description « … » »."));
                noeud_liberer(el);
                break;
            }
            el->fin = fin_jeton(&a->j[a->i - 1]);
        } else {
            erreur(a, u, grym_dupliquer("Élément d'écran attendu : « la liste des … conservés », « un bouton « … » », "
                                        "« le texte « … » », « l'image « … » », « une écoute « … » » ou une zone de saisie, "
                                        "« un pays (texte) »."));
            break;
        }
        }   /* fin de « l'aperçu » (3.76) */
        if (a->menu && el->type != N_BOUTON && el->type != N_CHOIX_LANGUE) {   /* § 22.12 ; le choix de langue aussi (3.143) */
            noeud_liberer(el);
            erreur(a, u, grym_dupliquer("Un menu ne contient que des boutons."));
            break;
        }
        if (a->libre && !(el->place_dite & 1)) {
            noeud_liberer(el);
            erreur(a, u, grym_dupliquer("Un élément en position libre dit sa place : « , à 16 de la gauche et 8 du haut »."));
            break;
        }
        if (n->op != 'D' && el->type == N_TEXTE_ECRAN && (el->entier & 4096)) {   /* 2.28 */
            noeud_liberer(el);
            erreur(a, u, grym_dupliquer("La section paiement d'une QR-facture va dans un document, pas dans un écran."));
            break;
        }
        if (n->op == 'D' && (el->type == N_BOUTON || el->type == N_NOM || el->type == N_ECOUTE || el->ecoutes
                             || el->type == N_CHOIX_LANGUE)) {   /* 2.25 : le papier ne se clique pas */
            noeud_liberer(el);
            erreur(a, u, grym_dupliquer("Un document se lit sur papier : des textes, des images et des listes, ni bouton ni zone."));
            break;
        }
        noeud_ajouter(n, el);
        if (liste_des_pistes) {   /* 3.109 : la liste des pistes suit sa ligne de temps */
            noeud_ajouter(n, liste_des_pistes);
            liste_des_pistes = NULL;
        }
        if (cour(a)->type == J_POINT) {
            avancer(a);
            while (nb_blocs) {   /* le point ferme les blocs encore ouverts */
                noeud_ajouter(n, noeud_creer(N_DISPOSITION, u->ligne, u->colonne, u->debut));
                nb_blocs--;
            }
            break;
        }
        if (cour(a)->type != J_VIRGULE) {
            erreur(a, cour(a), grym_dupliquer("« , » ou « . » attendu après un élément d'écran."));
            break;
        }
        avancer(a);
    }
    if (!a->echec && apercu_attente) {   /* 3.82 : l'écran est connu ; l'aperçu écrit avant sa ligne de temps se lit maintenant */
        const Noeud *temps = NULL;
        size_t place = n->nb_enfants;
        for (size_t q = 0; q < n->nb_enfants; q++) {
            if (n->enfants[q]->type == N_CHERCHER && n->enfants[q]->agenda == 2) temps = n->enfants[q];
            if (n->enfants[q] == apercu_attente) place = q;
        }
        /* 3.141 (décision du 6 décembre 2026) : sans ligne de temps, l'aperçu du film se pose seul sur un écran « pour un … ».
         * Il ne suit aucun plan : son montage lui vient de « d'après ». Il garde la forme d'une liste, celle des objets de
         * l'écran, sans colonne, dont il ne lit rien (sa fin est celle du film). */
        Noeud *seul = NULL;
        const int du_film_seul = !temps && est_mot(&a->j[apercu_attente_i + 2], "du") && est_mot(&a->j[apercu_attente_i + 3], "film");
        if (du_film_seul && e.objet) {
            seul = noeud_creer(N_CHERCHER, apercu_attente->ligne, apercu_attente->colonne, apercu_attente->debut);
            seul->texte = grym_dupliquer(e.objet);
            seul->texte3 = grym_dupliquer("");
            temps = seul;
        }
        if (!temps || place == n->nb_enfants)
            erreur_a(a, apercu_attente->ligne, apercu_attente->colonne,
                     grym_dupliquer(du_film_seul
                                    ? "L'aperçu montre la ligne de temps de son écran : il lui en faut une, « la liste des plans "
                                      "conservés, avec la piste, le début et la durée, en ligne de temps » ; ou, seul, sur un écran "
                                      "« pour un … », l'aperçu du film montre le montage à sa tête."
                                    : "L'aperçu montre la ligne de temps de son écran : il lui en faut une, « la liste des plans "
                                      "conservés, avec la piste, le début et la durée, en ligne de temps »."));
        else {
            const size_t ici = a->i;
            a->i = apercu_attente_i;
            Noeud *vrai = apercu_lire(a, &a->j[apercu_attente_i], temps);
            a->i = ici;
            if (vrai) {
                noeud_liberer(n->enfants[place]);
                n->enfants[place] = vrai;
                vrai->coupe = apercu_voix;   /* 3.115 */
                apercu_voix = NULL;
            }
        }
        noeud_liberer(seul);
    }
    free(apercu_voix);
    a->libre = 0;
    a->document = 0;
    a->menu = 0;
    a->ecran_objet = NULL;
    if (!a->echec && e.objet) lier_zones(a, n);   /* 3.25 */
    if (!a->echec) conditions_ecran(a, n);   /* « actif si », « visible si » : tout l'écran est connu (§ 22.6) */
    if (!a->echec) raccourcis_ecran(a, n);
    if (!a->echec) touches_ecran(a, n);
    if (!a->echec) choix_ecran(a, n);   /* la zone d'un bouton qui choisit des fichiers (3.112) */
    if (!a->echec) voix_ecran(a, n);    /* la zone de la voix d'un aperçu (3.115) */
    if (!a->echec) coupes_ecran(a, n);   /* le bouton de la coupe existe dans l'écran (3.106) */   /* une touche par bouton, distincte dans l'écran (3.103) */   /* un raccourci par bouton, distinct dans l'écran (2.68) */
    for (size_t q = 0; !a->echec && q < n->nb_enfants; q++) {   /* la tête de l'aperçu (3.76) : une zone de l'écran, en nombre entier */
        const Noeud *ap = n->enfants[q];
        if (ap->type != N_CHERCHER || !ap->apercu || !ap->indication) continue;
        const char *nomz = ap->indication;
        if (!strncmp(nomz, "le ", 3) || !strncmp(nomz, "la ", 3)) nomz += 3;
        else if (!strncmp(nomz, "l'", 2)) nomz += 2;
        else if (!strncmp(nomz, "l’", strlen("l’"))) nomz += strlen("l’");
        int trouvee = 0;
        for (size_t z = 0; z < n->nb_enfants; z++)
            if (n->enfants[z]->type == N_NOM && n->enfants[z]->texte && strcmp(n->enfants[z]->texte, nomz) == 0 && n->enfants[z]->texte2
                && strcmp(n->enfants[z]->texte2, "nombre entier") == 0) trouvee = 1;
        if (!trouvee)
            erreur_a(a, ap->ligne, ap->colonne, grym_formater("L'aperçu se règle sur une zone de son écran en nombre entier : « %s » "
                                                               "n'en est pas une. « une tête de lecture (nombre entier) ».", ap->indication));
    }
    a->ecran = NULL;
    free(classe);
    if (a->echec) {
        ecran_liberer(&e);
        noeud_liberer(n);
        return NULL;
    }
    for (size_t k = 0; k < n->nb_enfants; k++) {   /* « transcrite du mémo » : une zone (son) déclarée avant (§ 15.8) */
        const Noeud *z = n->enfants[k];
        if (z->type != N_NOM || !z->transcrit_de) continue;
        const Noeud *src = NULL;
        for (size_t q = 0; q < k; q++)
            if (n->enfants[q]->type == N_NOM && n->enfants[q]->texte && strcmp(n->enfants[q]->texte, z->transcrit_de) == 0) src = n->enfants[q];
        if (!src || !src->texte2 || strcmp(src->texte2, "son") != 0) {
            erreur_a(a, z->ligne, z->colonne, grym_formater("« %s » : une zone (son) de l'écran, déclarée avant celle-ci.", z->transcrit_de));
            ecran_liberer(&e);
            noeud_liberer(n);
            return NULL;
        }
    }
    n->fin = fin_jeton(&a->j[a->i - 1]);
    Portee *p = a->portee;
    EcranConnu *t2 = grym_allouer((p->nb_ecrans + 1) * sizeof *t2);
    for (size_t k = 0; k < p->nb_ecrans; k++) t2[k] = p->ecrans[k];
    t2[p->nb_ecrans] = e;
    free(p->ecrans);
    p->ecrans = t2;
    p->nb_ecrans++;
    return n;
}

/* « l'écran X » à partir de l'index k ; *f reçoit la fin du nom. NULL, avec l'erreur, si l'écran est inconnu. */
static EcranConnu *ecran_nomme(Analyse *a, size_t k, size_t *f, char **nom) {
    *nom = NULL;
    if (!(a->j[k].type == J_ELISION && est_mot(&a->j[k + 1], "écran"))) {
        erreur(a, &a->j[k], grym_dupliquer("« l'écran … » attendu."));
        return NULL;
    }
    *nom = lire_nom_ecran(a, k + 2, f);
    if (!*nom) {
        erreur(a, &a->j[k + 2], grym_dupliquer("Nom d'écran attendu."));
        return NULL;
    }
    EcranConnu *e = ecran_connu(a->portee, *nom);
    if (!e) erreur(a, &a->j[k + 2], grym_formater("Écran « %s » inconnu : déclare-le avant, avec « L'écran %s montre : ».",
                                                  *nom, *nom));
    return e;
}

/* Les échéances (3.50, § 23) : « Chaque jour à 7:00 : », « Chaque jour ouvrable à 7:00 : », « Chaque lundi à 8:00 : »,
 * « Chaque heure : », « Toutes les 2 heures : », « Toutes les 15 minutes : », « Le 1er de chaque mois à 6:00 : ». Au premier
 * niveau, suivies d'un bloc qui se lit comme une action sans paramètre ; ce bloc voit les déclarations et la base, jamais
 * les variables du programme (comme un scénario), ne pose pas de question et n'ouvre rien. Rien ne le joue encore : le
 * compilateur en fait une action que le programme n'appelle pas. Aucun mot réservé : ces mots ne comptent qu'ainsi placés. */
/* le source est français : l'analyse prend la table française des jours */
#define JOURS_SEMAINE_FR(k) langue_jour(LANGUE_FRANCAIS, (k))

static int jour_de_semaine(const Jeton *t) {
    for (int k = 0; k < 7; k++) if (est_mot(t, JOURS_SEMAINE_FR(k))) return k + 1;
    return 0;
}

/* Le mot qui suit « Chaque » dans une échéance : « jour », « heure », « lundi » … « dimanche ». */
static int mot_d_echeance(const Jeton *t) {
    return est_mot(t, "jour") || est_mot(t, "heure") || jour_de_semaine(t) > 0;
}

/* L'en-tête lu, le deux-points en k : le bloc, puis le nœud. Une échéance ne se déclare qu'une fois : son nom réservé,
 * « \x01échéance » suivi de sa clé, va dans la portée comme celui d'une action ; aucune source ne peut l'écrire, et l'aide à
 * la saisie ne le propose pas. */
/* Les champs de courriel qu'une relève lit (§ 22.27) ; l'adresse ne sert qu'à envoyer. */
static const char *const CHAMPS_RELEVE[] = { "serveur de courriel", "compte de courriel", "clé de courriel" };

/* L'expression de la messagerie, en a->i, jusqu'au deux-points en k (3.65) : un objet d'une entité conservée qui a les
 * champs d'une relève. */
static Noeud *messagerie_lue(Analyse *a, size_t k) {
    const Jeton *d = cour(a);
    if (est_mot(d, "du")) { a->article_force = ART_LE; a->jeton_force = d; avancer(a); }
    else if (est_mot(d, "de") || (d->type == J_ELISION && strcmp(d->valeur, "d") == 0)) avancer(a);
    const Jeton *e = cour(a);
    Noeud *m = expression(a);
    if (!m) return NULL;
    if (a->i != k) {
        noeud_liberer(m);
        return erreur(a, &a->j[a->i], grym_dupliquer("« : » attendu : « Quand un courriel arrive dans la messagerie du cabinet "
                                                     "conservé : »."));
    }
    const char *ty = type_deduit(a, m);
    const Classe *c = ty ? classe_de(a->portee, ty) : NULL;
    if (!c || !c->conserve) {
        noeud_liberer(m);
        return erreur(a, e, grym_dupliquer("La messagerie est un objet conservé, avec ses champs de courriel (§ 22.27) : « … dans "
                                           "la messagerie du cabinet conservé : »."));
    }
    for (size_t q = 0; q < sizeof CHAMPS_RELEVE / sizeof *CHAMPS_RELEVE; q++) {
        Genre g;
        if (!classe_champ(a->portee, c, CHAMPS_RELEVE[q], &g, NULL)) {
            noeud_liberer(m);
            return erreur(a, e, grym_formater("La messagerie n'a pas de champ « %s ».", CHAMPS_RELEVE[q]));
        }
    }
    return m;
}

/* Les jetons de d à f, réécrits comme la forme littéraire les écrit (« « B » », « 3,5 », « 21.09.2026 ») : la clé
 * provisoire d'une messagerie (3.65), pour les doublons écrits de la même façon ; cles_des_releves la remplace par la
 * forme canonique, une fois le programme lu. */
static char *cle_ecrite(Analyse *a, size_t d, size_t f) {
    Chaine c = {0};
    for (size_t k = d; k < f; k++) {
        const Jeton *j = &a->j[k];
        if (k > d && a->j[k - 1].type != J_ELISION && a->j[k - 1].type != J_PAR_OUV && j->type != J_PAR_FERM
            && j->type != J_VIRGULE)
            chaine_ajouter(&c, " ");
        char *x;
        if (j->type == J_DATE && j->valeur && strlen(j->valeur) == 10)
            x = grym_formater("%.2s.%.2s.%.4s", j->valeur + 8, j->valeur + 5, j->valeur);
        else if (j->type == J_HEURE && j->valeur) x = grym_dupliquer(j->valeur);
        else x = texte_jeton(j);
        chaine_ajouter(&c, x);
        free(x);
    }
    return chaine_rendre(&c);
}

/* La phrase d'une échéance : celle de l'heure, du dossier surveillé (3.54) ou de la messagerie (3.65). */
static char *echeance_phrase_de(int forme, int minute, int valeur, const char *dossier, int cle_) {
    if (forme == 9) return echeance_phrase_courriel(dossier, cle_);
    return dossier ? echeance_phrase_arrivee(dossier, cle_) : echeance_phrase(forme, minute, valeur, cle_);
}

/* expr : pour une messagerie (forme 9, 3.65), le premier jeton de son expression, lue ici, dans le contexte de l'échéance
 * (les variables du programme n'y sont pas visibles), jusqu'au deux-points en k ; 0 sinon. */
static Noeud *echeance_bloc_x(Analyse *a, const Jeton *t, int colonne, int forme, int minute, int valeur, const char *dossier,
                              size_t k, size_t expr) {
    if (a->j[k].type != J_DEUX_POINTS) return erreur(a, &a->j[k], grym_dupliquer("« : » attendu : une échéance s'écrit en bloc."));
    /* un dossier surveillé (3.54) : sa clé porte le dossier, normalisé */
    char *cle_ = echeance_phrase_de(forme, minute, valeur, dossier, 1);
    char *interne = grym_formater("\x01échéance %s", cle_);
    for (size_t q = 0; q < a->portee->n; q++)
        if (strcmp(a->portee->s[q].nom, interne) == 0) {
            char *ecrite = echeance_phrase_de(forme, minute, valeur, dossier, 0);
            erreur(a, t, grym_formater("« %s » existe déjà (ligne %d) : réunis les deux blocs.", ecrite, a->portee->s[q].ligne_decl));
            free(ecrite);
            free(interne);
            free(cle_);
            return NULL;
        }
    Noeud *params = noeud_creer(N_BLOC, t->ligne, t->colonne, t->debut);
    portee_declarer(a->portee, interne, GENRE_LIBRE, t->ligne);
    a->portee->s[a->portee->n - 1].sorte = S_ACTION;
    a->portee->s[a->portee->n - 1].nb_parametres = 0;
    free(interne);
    Contexte ctx = entrer_formule(a, 2, params);
    Noeud *mess = NULL;
    if (expr) {
        a->echeance = -1;   /* l'en-tête : ni le courriel reçu ni l'occurrence */
        a->i = expr;
        mess = messagerie_lue(a, k);
        if (!mess) {
            a->echeance = 0;
            sortir_formule(a, ctx);
            free(cle_);
            noeud_liberer(params);
            return NULL;
        }
    }
    a->echeance = forme;
    a->i = k + 1;
    Noeud *corps = corps_en_bloc(a, &a->j[k], colonne);
    a->echeance = 0;
    const int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    if (!corps) { free(cle_); noeud_liberer(params); noeud_liberer(mess); return NULL; }
    Noeud *n = noeud_creer(P_ECHEANCE, t->ligne, t->colonne, t->debut);
    n->texte = cle_;
    n->texte3 = dossier ? grym_dupliquer(dossier) : NULL;
    n->forme = forme;
    n->temps[0] = minute;
    n->temps[1] = valeur;
    n->entier = locaux;
    noeud_ajouter(n, params);
    noeud_ajouter(n, corps);
    if (mess) noeud_ajouter(n, mess);
    n->fin = corps->fin;
    return n;
}

static Noeud *echeance_bloc(Analyse *a, const Jeton *t, int colonne, int forme, int minute, int valeur, const char *dossier,
                            size_t k) {
    return echeance_bloc_x(a, t, colonne, forme, minute, valeur, dossier, k, 0);
}

/* « à 7:00 » en k : la minute du jour ; sinon −1, et le message donne la forme juste, avec l'en-tête écrit. */
static int echeance_heure(Analyse *a, size_t k, const char *ecrit, const char *exemple) {
    if (est_mot(&a->j[k], "à") && a->j[k + 1].type == J_HEURE)
        return atoi(a->j[k + 1].valeur) * 60 + atoi(a->j[k + 1].valeur + 3);
    erreur(a, &a->j[k], grym_formater("%s à quelle heure ? « %s à %s : ».", ecrit, ecrit, exemple));
    return -1;
}

/* « Chaque jour à 7:00 : », « Chaque jour ouvrable à 7:00 : », « Chaque lundi à 8:00 : », « Chaque heure : ». */
static Noeud *echeance_chaque(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    if (!premier_niveau(a, t)) return NULL;
    const Jeton *u = voir(a, 1);
    size_t k = a->i + 2;
    if (est_mot(u, "heure")) {
        if (est_mot(&a->j[k], "à"))
            return erreur(a, &a->j[k], grym_dupliquer("« Chaque heure » bat à l'heure pile, sans « à » ; pour une heure fixe : "
                                                      "« Chaque jour à 7:00 : »."));
        return echeance_bloc(a, t, colonne, 4, -1, 0, NULL, k);
    }
    int forme = 1, valeur = 0;
    if (est_mot(u, "jour") && est_mot(&a->j[k], "ouvrable")) { forme = 2; k++; }
    else if (!est_mot(u, "jour")) { forme = 3; valeur = jour_de_semaine(u); }
    char *ecrit = forme == 3 ? grym_formater("Chaque %s", JOURS_SEMAINE_FR(valeur - 1))
                             : grym_dupliquer(forme == 2 ? "Chaque jour ouvrable" : "Chaque jour");
    const int minute = echeance_heure(a, k, ecrit, forme == 3 ? "8:00" : "7:00");
    free(ecrit);
    if (minute < 0) return NULL;
    return echeance_bloc(a, t, colonne, forme, minute, valeur, NULL, k + 2);
}

/* « Le 1er de chaque mois à 6:00 : », « Le 15 de chaque mois à 6:00 : » ; « Le 1 » s'accepte, la forme canonique écrit
 * « Le 1er ». Le 29, le 30 et le 31 tombent le dernier jour des mois plus courts (§ 14.2), ce que compte le calendrier. */
static Noeud *echeance_mois(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    if (!premier_niveau(a, t)) return NULL;
    const Jeton *nb = voir(a, 1);
    char *f = NULL;
    const long jour = strtol(nb->valeur, &f, 10);
    const int rang_juste = nb->type == J_ORDINAL ? f && (!strcmp(f, "er") || !strcmp(f, "re") || !strcmp(f, "e")) : f && !*f;
    if (!rang_juste || jour < 1 || jour > 31)
        return erreur(a, nb, grym_dupliquer("Un jour du mois va de 1 à 31 ; le 29, le 30 et le 31 tombent le dernier jour des "
                                            "mois plus courts."));
    char *ecrit = echeance_phrase(7, 0, (int)jour, 0);   /* « Le 1er de chaque mois à 0:00 » : l'heure se retire */
    char *heure = strstr(ecrit, " à ");
    if (heure) *heure = '\0';
    const int minute = echeance_heure(a, a->i + 5, ecrit, "6:00");
    free(ecrit);
    if (minute < 0) return NULL;
    return echeance_bloc(a, t, colonne, 7, minute, (int)jour, NULL, a->i + 7);
}

/* « Toutes les 15 minutes : », « Toutes les 2 heures : », appelée par minuterie(), qui a lu le nombre et l'unité (en k) :
 * l'intervalle part de minuit et tombe juste dans l'heure ou dans le jour ; la seconde reste aux écrans. */
static Noeud *echeance_intervalle(Analyse *a, const Jeton *tq, int colonne, long nb, int nombre_ecrit, size_t k) {
    const Jeton *tl = &a->j[k];
    const Jeton *tn = nombre_ecrit ? &a->j[k - 1] : tl;
    if (est_mot(tl, "secondes") || est_mot(tl, "seconde")) {
        char *ecrit = nombre_ecrit ? grym_formater("%ld %s", nb, tl->valeur) : grym_dupliquer("secondes");
        Noeud *r = erreur(a, tl, grym_formater("Une échéance se compte en minutes : « Toutes les %s » ne vaut que dans un écran "
                                               "ouvert (« Toutes les %s dans l'écran de veille : »).", ecrit, ecrit));
        free(ecrit);
        return r;
    }
    if (est_mot(tl, "minutes") || est_mot(tl, "minute")) {
        if (60 % nb != 0 || nb == 60)
            return erreur(a, tn, grym_formater("%ld minutes ne tombent pas juste dans une heure : 1, 2, 3, 4, 5, 6, 10, 12, 15, 20 "
                                               "ou 30 minutes.", nb));
        return echeance_bloc(a, tq, colonne, 5, -1, (int)nb, NULL, k + 1);
    }
    if (24 % nb != 0 || nb == 24)
        return erreur(a, tn, grym_formater("%ld heures ne tombent pas juste dans un jour : 1, 2, 3, 4, 6, 8 ou 12 heures.", nb));
    if (nb == 1) return echeance_bloc(a, tq, colonne, 4, -1, 0, NULL, k + 1);   /* « Toutes les heures » : « Chaque heure » */
    return echeance_bloc(a, tq, colonne, 6, -1, (int)nb, NULL, k + 1);
}

/* « Quand un fichier arrive dans « à traiter » : » (3.54, § 23.8), appelée par quand() : le dossier surveillé, une échéance
 * de la sorte 8. Le dossier s'écrit entre guillemets, tel quel : il est la clé de l'échéance, connue à l'analyse ; « ./ »
 * en tête et la barre finale ne font pas un autre dossier. */
static Noeud *echeance_arrivee(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    if (!est_mot(voir(a, 3), "arrive"))
        return erreur(a, voir(a, 3), grym_dupliquer("« Quand un fichier arrive dans « à traiter » : » attendu."));
    if (!est_mot(voir(a, 4), "dans"))
        return erreur(a, voir(a, 4), grym_dupliquer("« dans » attendu : « Quand un fichier arrive dans « à traiter » : »."));
    const Jeton *d = voir(a, 5);
    if (d->type != J_TEXTE)
        return erreur(a, d, grym_dupliquer("Le dossier s'écrit entre guillemets, tel quel : « Quand un fichier arrive dans « à "
                                           "traiter » : »."));
    if (!d->valeur || !*d->valeur)
        return erreur(a, d, grym_dupliquer("Le dossier surveillé a un nom : « Quand un fichier arrive dans « à traiter » : »."));
    char *dossier = echeance_dossier_normal(d->valeur);
    Noeud *n = echeance_bloc(a, t, colonne, 8, -1, 0, dossier, a->i + 6);
    free(dossier);
    return n;
}

/* « Quand un courriel arrive dans la messagerie du cabinet conservé : » (3.65, § 25.3), appelée par quand() : une échéance de
 * la sorte 9. La messagerie est une expression, relue à chaque relève ; la clé, la phrase telle qu'écrite. */
static Noeud *echeance_courriel(Analyse *a, int colonne) {
    static const char *const FORME = "« Quand un courriel arrive dans la messagerie du cabinet conservé : » attendu.";
    Jeton *t = cour(a);
    if (!est_mot(voir(a, 3), "arrive")) return erreur(a, voir(a, 3), grym_dupliquer(FORME));
    if (!est_mot(voir(a, 4), "dans"))
        return erreur(a, voir(a, 4), grym_dupliquer("« dans la messagerie de … » attendu : « Quand un courriel arrive dans la "
                                                    "messagerie du cabinet conservé : »."));
    if (!est_mot(voir(a, 5), "la") || !est_mot(voir(a, 6), "messagerie")) return erreur(a, voir(a, 5), grym_dupliquer(FORME));
    const Jeton *p = voir(a, 7);
    if (!est_mot(p, "du") && !est_mot(p, "de") && !(p->type == J_ELISION && strcmp(p->valeur, "d") == 0))
        return erreur(a, p, grym_dupliquer(FORME));
    size_t k = a->i + 8;
    while (k < a->n && a->j[k].type != J_DEUX_POINTS && a->j[k].type != J_FIN && a->j[k].ligne == t->ligne) k++;
    if (k >= a->n || a->j[k].type != J_DEUX_POINTS || k == a->i + 8)
        return erreur(a, k < a->n && k > a->i + 8 ? &a->j[k] : voir(a, 8), grym_dupliquer(FORME));
    char *ecrit = cle_ecrite(a, a->i + 7, k);
    Noeud *n = echeance_bloc_x(a, t, colonne, 9, -1, 0, ecrit, k, a->i + 7);
    free(ecrit);
    return n;
}

/* Une action déclarée dont le nom est ces mots, ou commence par eux (« on attend ») : son appel l'emporte sur le geste du
 * même nom, qu'une version plus ancienne acceptait (art. 13 ; 3.54). */
static int action_commence_par(const Analyse *a, const char *debut) {
    const size_t l = strlen(debut);
    for (size_t q = 0; q < a->portee->n; q++) {
        const char *x = a->portee->s[q].nom;
        if (a->portee->s[q].sorte == S_ACTION && strncmp(x, debut, l) == 0 && (x[l] == '\0' || x[l] == ' ')) return 1;
    }
    return 0;
}

/* « Quand on clique sur « B » dans l'écran X : », « Quand on choisit un c dans l'écran X : » (§ 22.2). */
/* « Toutes les 10 secondes dans l'écran X : », « Toutes les secondes … », « Toutes les 5 minutes … » (3.03, § 22.2) : un
 * événement d'écran sans paramètre, une minuterie par écran. Le P_QUAND de forme 10 ; son objet (N_TEXTE) : « 10 secondes »,
 * l'écrit, et entier : l'intervalle en secondes. */
static Noeud *minuterie(Analyse *a, int colonne) {
    Jeton *tq = cour(a);
    if (!premier_niveau(a, tq)) return NULL;
    size_t k = a->i + 2;
    long nb = 1;
    const int nombre_ecrit = a->j[k].type == J_NOMBRE;
    if (nombre_ecrit) {
        char *f = NULL;
        nb = strtol(a->j[k].valeur, &f, 10);
        if (!f || *f || nb < 1 || nb > 86400)
            return erreur(a, &a->j[k], grym_dupliquer("Un nombre entier de 1 à 86400 : « Toutes les 10 secondes … »."));
        k++;
    }
    const int sec = est_mot(&a->j[k], "secondes") || (nb == 1 && est_mot(&a->j[k], "seconde"));
    const int min = est_mot(&a->j[k], "minutes") || (nb == 1 && est_mot(&a->j[k], "minute"));
    const int hr = est_mot(&a->j[k], "heures") || (nb == 1 && est_mot(&a->j[k], "heure"));
    if ((sec || min || hr) && a->j[k + 1].type == J_DEUX_POINTS)   /* sans écran : une échéance (3.50, § 23) */
        return echeance_intervalle(a, tq, colonne, nb, nombre_ecrit, k);
    if (!sec && !min)
        return erreur(a, &a->j[k], grym_dupliquer("« secondes » ou « minutes » attendu : « Toutes les 10 secondes dans l'écran … : »."));
    const Jeton *tl = &a->j[k];
    const long secondes = nb * (min ? 60 : 1);
    if (secondes > 86400) return erreur(a, tl, grym_dupliquer("Une minuterie bat au plus une fois par jour : 1440 minutes au plus."));
    const size_t dans = k + 1;
    if (!est_mot(&a->j[dans], "dans")) return erreur(a, &a->j[dans], grym_dupliquer("« dans l'écran … » attendu."));
    size_t f;
    char *nom = NULL;
    EcranConnu *e = ecran_nomme(a, dans + 1, &f, &nom);
    if (!e) { free(nom); return NULL; }
    if (a->j[f].type != J_DEUX_POINTS) {
        free(nom);
        return erreur(a, &a->j[f], grym_dupliquer("« : » attendu : un événement s'écrit en bloc."));
    }
    char *interne = grym_formater("quand minuterie dans l'écran %s", nom);   /* une seule par écran */
    for (size_t q = 0; q < a->portee->n; q++)
        if (strcmp(a->portee->s[q].nom, interne) == 0) {
            erreur(a, tq, grym_formater("L'écran %s a déjà sa minuterie (ligne %d).", nom, a->portee->s[q].ligne_decl));
            free(interne);
            free(nom);
            return NULL;
        }
    Noeud *params = noeud_creer(N_BLOC, tq->ligne, tq->colonne, tq->debut);
    portee_declarer(a->portee, interne, GENRE_LIBRE, tq->ligne);
    a->portee->s[a->portee->n - 1].sorte = S_ACTION;
    a->portee->s[a->portee->n - 1].nb_parametres = 0;
    Contexte ctx = entrer_formule(a, 2, params);
    a->evenement = 1;
    char *classe = grym_formater("écran %s", nom);
    a->ecran = classe;
    a->i = f + 1;
    Noeud *corps = corps_en_bloc(a, &a->j[f], colonne);
    a->evenement = 0;
    a->ecran = NULL;
    free(classe);
    int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    if (!corps) { free(interne); free(nom); noeud_liberer(params); return NULL; }
    Noeud *n = noeud_creer(P_QUAND, tq->ligne, tq->colonne, tq->debut);
    n->texte = interne;
    n->texte3 = nom;
    n->forme = 10;
    n->entier = locaux;
    noeud_ajouter(n, params);
    noeud_ajouter(n, corps);
    Noeud *lib = noeud_creer(N_TEXTE, tl->ligne, tl->colonne, tl->debut);
    lib->texte = nombre_ecrit ? grym_formater("%ld %s", nb, min ? (nb == 1 ? "minute" : "minutes") : (nb == 1 ? "seconde" : "secondes"))
                              : grym_dupliquer(min ? "minutes" : "secondes");   /* « Toutes les secondes » */
    lib->entier = (int)secondes;
    noeud_ajouter(n, lib);
    n->fin = corps->fin;
    return n;
}

static Noeud *quand(Analyse *a, int colonne) {
    Jeton *tq = cour(a);
    if (!premier_niveau(a, tq)) return NULL;
    /* « Quand une écoute capte un son dans l'écran X : », « Quand l'écoute « S » capte un son dans l'écran X : » (2.69) */
    const int une_ecoute = est_mot(voir(a, 1), "une") && est_mot(voir(a, 2), "écoute");
    const int l_ecoute = voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "écoute") && voir(a, 3)->type == J_TEXTE;
    /* « Quand un poste capte un son dans l'écran X : » (2.70) : le poste d'une écoute « les écoutes des postes … » */
    size_t capte_en = 0;
    if (!une_ecoute && !l_ecoute && (est_mot(voir(a, 1), "un") || est_mot(voir(a, 1), "une")))
        for (size_t q = a->i + 2; q < a->n && q < a->i + 10 && a->j[q].type != J_DEUX_POINTS && a->j[q].type != J_FIN; q++)
            if (est_mot(&a->j[q], "capte")) { capte_en = q; break; }
    /* « Quand un fichier arrive dans « à traiter » : » (3.54) : refusé jusque-là, aucun programme ne change de sens */
    if (!une_ecoute && !l_ecoute && !capte_en && est_mot(voir(a, 1), "un") && est_mot(voir(a, 2), "fichier"))
        return echeance_arrivee(a, colonne);
    /* « Quand un courriel arrive dans la messagerie … : » (3.65) : refusé jusque-là */
    if (!une_ecoute && !l_ecoute && !capte_en && est_mot(voir(a, 1), "un") && est_mot(voir(a, 2), "courriel"))
        return echeance_courriel(a, colonne);
    if (!une_ecoute && !l_ecoute && !capte_en && !est_mot(voir(a, 1), "on"))
        return erreur(a, voir(a, 1), grym_dupliquer("« Quand on … » attendu : « Quand on clique sur « Nouveau » dans l'écran … : »."));
    int forme;
    size_t k = a->i + 2, dans;
    const Jeton *tl = NULL;
    Noeud *params = NULL;
    if (capte_en) {
        forme = 7;
        tl = voir(a, 2);
        if (!est_mot(&a->j[capte_en + 1], "un") || !est_mot(&a->j[capte_en + 2], "son"))
            return erreur(a, &a->j[capte_en], grym_dupliquer("« capte un son » attendu : « Quand un poste capte un son dans l'écran … : »."));
        params = parametres(a, a->i + 1, capte_en, 0);
        if (!params) return NULL;
        if (params->nb_enfants != 1) {
            noeud_liberer(params);
            return erreur(a, voir(a, 1), grym_dupliquer("Un seul objet : « Quand un poste capte un son dans … »."));
        }
        Noeud *ps = noeud_creer(N_NOM, tq->ligne, tq->colonne, tq->debut);
        ps->texte = grym_dupliquer("son capté");
        ps->forme = 1;
        noeud_ajouter(params, ps);
        dans = capte_en + 3;
    } else if (une_ecoute || l_ecoute) {
        forme = 6;
        k = a->i + (l_ecoute ? 4 : 3);
        tl = l_ecoute ? voir(a, 3) : voir(a, 2);
        if (!est_mot(&a->j[k], "capte") || !est_mot(&a->j[k + 1], "un") || !est_mot(&a->j[k + 2], "son"))
            return erreur(a, &a->j[k], grym_dupliquer("« capte un son » attendu : « Quand une écoute capte un son dans l'écran … : »."));
        dans = k + 3;
        /* deux paramètres : « le son capté », un (son), et « l'écoute », son nom */
        params = noeud_creer(N_BLOC, tq->ligne, tq->colonne, tq->debut);
        Noeud *ps = noeud_creer(N_NOM, tq->ligne, tq->colonne, tq->debut);
        ps->texte = grym_dupliquer("son capté");
        ps->forme = 1;
        noeud_ajouter(params, ps);
        Noeud *pe = noeud_creer(N_NOM, tq->ligne, tq->colonne, tq->debut);
        pe->texte = grym_dupliquer("écoute");
        pe->forme = 2;
        noeud_ajouter(params, pe);
    } else if (est_mot(&a->j[k], "clique") && est_mot(&a->j[k + 1], "sur") && a->j[k + 2].type == J_TEXTE) {
        forme = 1;
        tl = &a->j[k + 2];
        dans = k + 3;
        params = noeud_creer(N_BLOC, tq->ligne, tq->colonne, tq->debut);
    } else if (est_mot(&a->j[k], "déplace") || est_mot(&a->j[k], "retaille") || est_mot(&a->j[k], "fond")) {
        /* « Quand on déplace une séance dans l'écran X : » (2.74) : déposée ailleurs dans un agenda, ou sur une ligne de
           temps ; « Quand on retaille un plan dans l'écran X : » (3.69) : un bord tiré, sur une ligne de temps ;
           « Quand on fond un plan dans l'écran X : » (3.124) : une poignée de fondu tirée, sur une ligne de temps */
        forme = est_mot(&a->j[k], "fond") ? 12 : est_mot(&a->j[k], "retaille") ? 11 : 8;   /* 10 est la minuterie */
        /* « Quand on déplace une image clé d'un plan dans l'écran X : » (3.151) : une clé tirée, sur une ligne de temps ;
           l'objet suit « d' » */
        const int cle = forme == 8 && k + 5 < a->n && est_mot(&a->j[k + 1], "une") && est_mot(&a->j[k + 2], "image")
                        && est_mot(&a->j[k + 3], "clé") && a->j[k + 4].type == J_ELISION && strcmp(a->j[k + 4].valeur, "d") == 0;
        if (cle) forme = 13;
        const size_t d0 = cle ? k + 5 : k + 1;
        dans = d0;
        while (dans < a->n && !est_mot(&a->j[dans], "dans") && a->j[dans].type != J_DEUX_POINTS && a->j[dans].type != J_FIN) dans++;
        params = parametres(a, d0, dans, 0);
        if (!params) return NULL;
        if (params->nb_enfants != 1) {
            noeud_liberer(params);
            return erreur(a, &a->j[d0], grym_dupliquer(forme == 13 ? "Un seul objet : « Quand on déplace une image clé d'un plan dans … »."
                                                       : forme == 12 ? "Un seul objet : « Quand on fond un plan dans … »."
                                                       : forme == 11 ? "Un seul objet : « Quand on retaille un plan dans … »."
                                                                     : "Un seul objet : « Quand on déplace une séance dans … »."));
        }
        tl = &a->j[d0];
    } else if (est_mot(&a->j[k], "choisit") && est_mot(&a->j[k + 1], "un")
               && (est_mot(&a->j[k + 2], "créneau")   /* de la forme compacte, un nom : « _un créneau » (2.75) */
                   || (a->j[k + 2].type == J_CROCHETS && strcmp(a->j[k + 2].valeur, "créneau") == 0))
               && !classe_de(a->portee, "créneau")) {
        /* « Quand on choisit un créneau dans l'écran X : » (2.75) : un clic dans un agenda, hors des objets ; « la date
           d'arrivée » et « l'heure d'arrivée » de l'écran disent où */
        forme = 9;
        tl = &a->j[k + 2];
        dans = k + 3;
        params = noeud_creer(N_BLOC, tq->ligne, tq->colonne, tq->debut);
    } else if (est_mot(&a->j[k], "choisit")) {
        forme = 2;
        dans = k + 1;
        while (dans < a->n && !est_mot(&a->j[dans], "dans") && a->j[dans].type != J_DEUX_POINTS && a->j[dans].type != J_FIN) dans++;
        params = parametres(a, k + 1, dans, 0);
        if (!params) return NULL;
        if (params->nb_enfants != 1) {
            noeud_liberer(params);
            return erreur(a, &a->j[k + 1], grym_dupliquer("Un seul objet : « Quand on choisit un compositeur dans … »."));
        }
        tl = &a->j[k + 1];
    } else if (est_mot(&a->j[k], "change")) {
        /* « Quand on change le pays dans l'écran X : » */
        forme = 3;
        size_t z = k + 1;
        if (article_de(&a->j[z]) != ART_AUCUN && article_de(&a->j[z]) != ART_IMPLICITE) z++;
        dans = z;
        while (dans < a->n && !est_mot(&a->j[dans], "dans") && a->j[dans].type != J_DEUX_POINTS && a->j[dans].type != J_FIN) dans++;
        if (dans == z) return erreur(a, &a->j[z], grym_dupliquer("Zone attendue : « Quand on change le pays dans l'écran … : »."));
        tl = &a->j[z];
        params = noeud_creer(N_BLOC, tq->ligne, tq->colonne, tq->debut);
        params->texte = a->j[z].type == J_CROCHETS ? grym_dupliquer(a->j[z].valeur) : cle(a, z, dans);   /* la zone */
    } else if (est_mot(&a->j[k], "ouvre") || est_mot(&a->j[k], "ferme")) {
        /* « Quand on ouvre l'écran X : », « Quand on ferme l'écran X : » : pas de « dans » */
        forme = est_mot(&a->j[k], "ouvre") ? 4 : 5;
        tl = &a->j[k];
        dans = k;   /* « l'écran » suit le verbe */
        params = noeud_creer(N_BLOC, tq->ligne, tq->colonne, tq->debut);
    } else {
        return erreur(a, &a->j[k], grym_dupliquer("Événement attendu : « clique sur « … » », « choisit un … », « déplace un … », "
                                                  "« change la zone … », « ouvre l'écran … » ou « ferme l'écran … »."));
    }
    if ((forme < 4 || forme >= 6) && !est_mot(&a->j[dans], "dans")) {
        noeud_liberer(params);
        return erreur(a, &a->j[dans], grym_dupliquer("« dans l'écran … » attendu."));
    }
    size_t f;
    char *nom = NULL;
    EcranConnu *e = ecran_nomme(a, dans + 1, &f, &nom);
    if (!e) { free(nom); noeud_liberer(params); return NULL; }
    if (a->j[f].type != J_DEUX_POINTS) {
        free(nom);
        noeud_liberer(params);
        return erreur(a, &a->j[f], grym_dupliquer("« : » attendu : un événement s'écrit en bloc."));
    }
    char *objet = NULL;
    if (forme == 7) {   /* l'entité des écoutes de l'écran (2.70) */
        const Classe *c = classe_de(a->portee, params->enfants[0]->texte);
        int trouve = 0;
        for (size_t q = 0; c && q < e->nb_postes; q++) trouve |= strcmp(e->postes[q], c->nom) == 0;
        if (!trouve) {
            erreur(a, tl, grym_formater("L'écran « %s » n'a pas d'écoutes de « %s » : « les écoutes des %ss conservés ».", nom,
                                        params->enfants[0]->texte, params->enfants[0]->texte));
            free(nom);
            noeud_liberer(params);
            return NULL;
        }
        objet = grym_dupliquer(c->nom);
    } else if (forme == 6) {
        /* l'écoute nommée, ou « » pour toutes (« une écoute ») : la nommée l'emporte sur toutes (2.69) */
        if (!e->nb_ecoutes) {
            erreur(a, tl, grym_formater("L'écran « %s » n'a pas d'écoute : « une écoute « Stryker » ».", nom));
            free(nom);
            noeud_liberer(params);
            return NULL;
        }
        if (l_ecoute) {
            int trouve = 0;
            for (size_t q = 0; q < e->nb_ecoutes; q++) trouve |= strcmp(e->ecoutes[q], tl->valeur) == 0;
            if (!trouve) {
                erreur(a, tl, grym_formater("L'écran « %s » n'a pas d'écoute « %s ».", nom, tl->valeur));
                free(nom);
                noeud_liberer(params);
                return NULL;
            }
        }
        objet = grym_dupliquer(l_ecoute ? tl->valeur : "");
    } else if (forme == 9) {
        objet = grym_dupliquer("créneau");
    } else if (forme >= 4 && forme != 8 && forme != 11 && forme != 12 && forme != 13) {
        objet = grym_dupliquer(forme == 4 ? "ouverture" : "fermeture");
    } else if (forme == 3) {
        int trouve = 0;
        for (size_t q = 0; q < e->nb_zones; q++) trouve |= strcmp(e->zones[q], params->texte) == 0;
        if (!trouve) {
            erreur(a, tl, grym_formater("L'écran « %s » n'a pas de zone « %s ».", nom, params->texte));
            free(nom);
            noeud_liberer(params);
            return NULL;
        }
        objet = grym_dupliquer(params->texte);
        free(params->texte);
        params->texte = NULL;
    } else if (forme == 1) {
        int trouve = 0;
        for (size_t q = 0; q < e->nb_boutons; q++) trouve |= strcmp(e->boutons[q], tl->valeur) == 0;
        if (!trouve) {
            Chaine liste = {0};
            for (size_t q = 0; q < e->nb_boutons; q++) {
                chaine_ajouter(&liste, q ? ", « " : "« ");
                chaine_ajouter(&liste, e->boutons[q]);
                chaine_ajouter(&liste, " »");
            }
            char *l = chaine_rendre(&liste);
            erreur(a, tl, grym_formater("L'écran « %s » n'a pas de bouton « %s »%s%s.", nom, tl->valeur,
                                        e->nb_boutons ? " : " : "", l ? l : ""));
            free(l);
            free(nom);
            noeud_liberer(params);
            return NULL;
        }
        objet = grym_dupliquer(tl->valeur);
    } else {
        /* le type du paramètre : l'entité de la liste */
        const Noeud *prm = params->enfants[0];
        const Classe *c = classe_de(a->portee, prm->texte);
        int trouve = 0;
        for (size_t q = 0; c && q < e->nb_entites; q++) trouve |= strcmp(e->entites[q], c->nom) == 0;
        if (!trouve) {
            erreur(a, tl, grym_formater("L'écran « %s » n'a pas de liste de « %s ».", nom, prm->texte));
            free(nom);
            noeud_liberer(params);
            return NULL;
        }
        if (forme == 11 || forme == 12 || forme == 13) {   /* 3.69 : retailler ne se fait que sur une ligne de temps ; fondre non plus (3.124), ni déplacer une clé (3.151) */
            int en_temps = 0;
            for (size_t q = 0; q < e->nb_temps; q++) en_temps |= strcmp(e->temps[q], c->nom) == 0;
            if (!en_temps) {
                erreur(a, tl, grym_formater("L'écran « %s » n'a pas de ligne de temps de « %s ».", nom, prm->texte));
                free(nom);
                noeud_liberer(params);
                return NULL;
            }
        }
        if (forme == 12) {   /* 3.124 : fondre demande que la ligne de temps dise ses fondus */
            int a_fondus = 0;
            for (size_t q = 0; q < e->nb_fondus; q++) a_fondus |= strcmp(e->fondus[q], c->nom) == 0;
            if (!a_fondus) {
                erreur(a, tl, grym_formater("L'écran « %s » n'a pas de fondus sur sa ligne de temps de « %s » : « …, en ligne de "
                                            "temps, les fondus par l'ouverture au noir et la fermeture au noir ».", nom, prm->texte));
                free(nom);
                noeud_liberer(params);
                return NULL;
            }
        }
        if (forme == 13) {   /* 3.151 : déplacer une clé demande que la ligne de temps dise ses images clés */
            int a_cles = 0;
            for (size_t q = 0; q < e->nb_cles; q++) a_cles |= strcmp(e->cles[q], c->nom) == 0;
            if (!a_cles) {
                erreur(a, tl, grym_formater("L'écran « %s » n'a pas d'images clés sur sa ligne de temps de « %s » : « …, en ligne "
                                            "de temps, les images clés par le relevé des clés ».", nom, prm->texte));
                free(nom);
                noeud_liberer(params);
                return NULL;
            }
        }
        objet = grym_dupliquer(c->nom);
    }
    static const char *const sortes[] = { "", "clic", "choix", "changement", "ouverture", "fermeture", "capture", "capture par",
                                          "déplacement", "créneau", "minuterie", "retaille", "fondu", "clé" };
    char *interne = grym_formater("quand %s « %s » dans l'écran %s", sortes[forme], objet, nom);
    for (size_t q = 0; q < a->portee->n; q++)
        if (strcmp(a->portee->s[q].nom, interne) == 0) {
            erreur(a, tq, grym_formater("Cet événement existe déjà (ligne %d).", a->portee->s[q].ligne_decl));
            free(interne);
            free(objet);
            free(nom);
            noeud_liberer(params);
            return NULL;
        }
    portee_declarer(a->portee, interne, GENRE_LIBRE, tq->ligne);   /* un seul événement par bouton ou par liste */
    a->portee->s[a->portee->n - 1].sorte = S_ACTION;
    a->portee->s[a->portee->n - 1].nb_parametres = (int)params->nb_enfants;
    Contexte ctx = entrer_formule(a, 2, params);
    a->evenement = 1;
    char *classe = grym_formater("écran %s", nom);
    a->ecran = classe;   /* « l'écran » désigne celui-ci dans le corps (§ 22.2) */
    a->i = f + 1;
    Noeud *corps = corps_en_bloc(a, &a->j[f], colonne);
    a->evenement = 0;
    a->ecran = NULL;
    free(classe);
    int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    if (!corps) { free(interne); free(objet); free(nom); noeud_liberer(params); return NULL; }
    Noeud *n = noeud_creer(P_QUAND, tq->ligne, tq->colonne, tq->debut);
    n->texte = interne;
    n->texte3 = nom;
    n->forme = forme;
    n->entier = locaux;
    noeud_ajouter(n, params);
    noeud_ajouter(n, corps);
    Noeud *lib = noeud_creer(N_TEXTE, tl->ligne, tl->colonne, tl->debut);
    lib->texte = objet;
    noeud_ajouter(n, lib);
    n->fin = corps->fin;
    return n;
}

/* « Ouvrir l'écran X. » (§ 22.3) */
/* « de quittance » à partir de d : le document déclaré au nom le plus long qui commence là (2.25) ; *f reçoit sa fin,
 * *nom son nom rangé (« document de quittance »). NULL si aucun. */
static EcranConnu *document_nomme(Analyse *a, size_t d, size_t *f, char **nom) {
    EcranConnu *trouve = NULL;
    for (size_t k = d + 1; k <= a->n && k <= d + 12; k++) {
        if (a->j[k - 1].type == J_FIN || a->j[k - 1].type == J_POINT || a->j[k - 1].type == J_VIRGULE) break;
        char *n = nom_ecran(a, d, k);
        char *x = grym_formater("document %s", n);
        free(n);
        EcranConnu *e = ecran_connu(a->portee, x);
        if (e) { trouve = e; *f = k; free(*nom); *nom = x; }
        else free(x);
    }
    return trouve;
}

/* « , en allemand », « , dans la langue de x » (3.158, conception 7, § 3.3) : la langue de rendu d'un document (valeur,
 * « Ouvrir », « Enregistrer »), d'un courriel, d'un export, écrite à la fin, par position (aucun mot réservé). Le nom
 * d'une langue en toutes lettres, comme dans « Passer l'application en … » ; une langue connue que l'application ne
 * parle pas s'analyse, et échoue à l'exécution (sorte langue). x : un texte qui nomme une langue (son nom ou son code),
 * ou un objet qui a un champ « langue » (« dans la langue du patient de la séance »). Rend 0 sans portée (rien de lu),
 * 1 si lue (pl rempli), −1 sur une erreur. Demande « L'application parle … » plus haut. */
static int portee_lire(Analyse *a, PorteeLue *pl) {
    const Jeton *v = cour(a);
    if (v->type != J_VIRGULE) return 0;
    const int en = est_mot(voir(a, 1), "en") && voir(a, 2)->type == J_MOT;
    const int dans = est_mot(voir(a, 1), "dans") && est_mot(voir(a, 2), "la") && est_mot(voir(a, 3), "langue")
                     && (de_ou_d(voir(a, 4)) || est_mot(voir(a, 4), "du"));
    if (!en && !dans) return 0;
    if (!a->langues_declarees) {
        erreur(a, v, grym_dupliquer(en ? "« , en allemand » demande « L'application parle … » en tête du programme."
                                       : "« , dans la langue de … » demande « L'application parle … » en tête du programme."));
        return -1;
    }
    pl->x = NULL;
    pl->langue = LANGUE_AUCUNE;
    if (en) {
        const Jeton *tl = voir(a, 2);
        Langue l = langue_par_nom(tl->valeur);
        if (l != LANGUE_AUCUNE && strcmp(langue_nom(l), tl->valeur) != 0) l = LANGUE_AUCUNE;   /* les codes (« de ») ne s'écrivent pas ici */
        if (l == LANGUE_AUCUNE) {
            erreur(a, tl, grym_formater("« %s » n'est pas une langue connue (français, allemand, italien ou anglais).", tl->valeur));
            return -1;
        }
        pl->forme = 0;
        pl->langue = l;
        a->i += 3;
        pl->fin = fin_jeton(&a->j[a->i - 1]);
        return 1;
    }
    const Jeton *de = voir(a, 4);
    a->i += 5;
    if (est_mot(de, "du")) { a->article_force = ART_LE; a->jeton_force = de; }
    pl->x = expression(a);
    a->article_force = ART_AUCUN;
    if (!pl->x) return -1;
    pl->forme = 1;
    pl->fin = fin_jeton(&a->j[a->i - 1]);
    return 1;
}

/* « Dans la langue de x : » (3.163, conception 7, § 3.5, étape 8) : le bloc, une portée de langue autour d'une suite de
 * phrases, avec les mêmes règles que « , dans la langue de x » (registre de l'étape 8, ruling 7) ; x comme dans portee_lire.
 * Un N_PORTEE_LANGUE de forme 1 dont la phrase est le N_BLOC. Fin par retrait, comme les autres blocs. */
static Noeud *bloc_langue(Analyse *a, int colonne) {
    const Jeton *t = cour(a);
    if (!a->langues_declarees)
        return erreur(a, t, grym_dupliquer("« Dans la langue de … » demande « L'application parle … » en tête du programme."));
    const Jeton *de = voir(a, 3);
    a->i += 4;
    if (est_mot(de, "du")) { a->article_force = ART_LE; a->jeton_force = de; }
    Noeud *x = expression(a);
    a->article_force = ART_AUCUN;
    if (!x) return NULL;
    if (cour(a)->type != J_DEUX_POINTS) {
        noeud_liberer(x);
        return erreur(a, cour(a), grym_dupliquer("« Dans la langue de x » ouvre un bloc : écris « Dans la langue du patient : », "
                                                 "puis les phrases sur les lignes suivantes, indentées."));
    }
    int forme = 0;
    Noeud *corps = branche(a, colonne, "Dans la langue de …", &forme);
    if (!corps) { noeud_liberer(x); return NULL; }
    Noeud *n = noeud_creer(N_PORTEE_LANGUE, t->ligne, t->colonne, t->debut);
    n->forme = 1;
    noeud_ajouter(n, corps);
    noeud_ajouter(n, x);
    n->fin = corps->fin;
    return n;
}

/* La portée lue autour de n (une valeur ou une phrase) : un N_PORTEE_LANGUE, qui finit avec le dernier des deux. */
static Noeud *portee_envelopper(Noeud *n, PorteeLue *pl) {
    Noeud *p = noeud_creer(N_PORTEE_LANGUE, n->ligne, n->colonne, n->debut);
    p->forme = pl->forme;
    if (pl->forme == 0) { p->langues[0] = pl->langue; p->nb_langues = 1; }
    noeud_ajouter(p, n);
    if (pl->forme == 1) noeud_ajouter(p, pl->x);
    pl->x = NULL;
    p->fin = n->fin > pl->fin ? n->fin : pl->fin;
    return p;
}

/* « x » est la classe « y » ou en hérite (3.25). */
static int est_sous_classe(Portee *p, const char *x, const char *y) {
    for (const Classe *c = classe_de(p, x); c; c = c->parent ? classe_de(p, c->parent) : NULL)
        if (strcmp(c->nom, y) == 0) return 1;
    return 0;
}

static Noeud *ouvrir_ecran(Analyse *a, const Jeton *t) {
    if (a->echeance)   /* 3.50 : personne n'est devant l'écran quand une échéance se joue */
        return erreur(a, t, grym_dupliquer("Une échéance n'ouvre rien : personne ne le verrait. Fabrique le document et range-le : "
                                           "« L'exemplaire du r devient le document de rappel. »"));
    if (a->scenario && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "fiche"))   /* 3.09 : écrans et documents, oui ; la fiche, non */
        return erreur(a, t, grym_dupliquer("Un scénario n'ouvre pas de fiche : ses gestes ne se simulent pas. Il ouvre des écrans et des documents."));
    a->ouvrir_vu = 1;
    if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul n'ouvre pas d'écran : ouvre-le dans une action."));
    if (a->essais) return erreur(a, t, grym_dupliquer("Un écran ne s'ouvre pas dans « Essayer » : chaque événement a déjà "
                                                       "sa propre reprise."));
    /* « Ouvrir la fiche de c. », « Ouvrir la fiche du compositeur. » : l'écran déduit de l'entité (§ 22.3) */
    if (est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "fiche") && (de_ou_d(voir(a, 3)) || est_mot(voir(a, 3), "du"))) {
        Jeton *p = voir(a, 3);
        a->i += 4;
        if (est_mot(p, "du")) { a->article_force = ART_LE; a->jeton_force = p; }
        Noeud *objet = expression(a);
        a->article_force = ART_AUCUN;
        if (!objet) return NULL;
        if (!fin_phrase(a, 0)) { noeud_liberer(objet); return NULL; }
        Noeud *n = noeud_creer(P_OUVRIR, t->ligne, t->colonne, t->debut);
        n->forme = 1;
        noeud_ajouter(n, objet);
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (est_mot(voir(a, 1), "le") && est_mot(voir(a, 2), "document")) {
        /* « Ouvrir le document de quittance. » (2.25) : l'aperçu du PDF, d'où l'on imprime */
        size_t f2;
        char *nd = NULL;
        EcranConnu *ed = document_nomme(a, a->i + 3, &f2, &nd);
        if (!ed)
            return erreur(a, voir(a, 3), grym_dupliquer("Document inconnu : déclare-le avec « Le document de quittance montre : »."));
        a->i = f2;
        Noeud *pour_objet = NULL;
        if (est_mot(cour(a), "pour")) {   /* « Ouvrir le document de feuille pour la feuille de l'écran. » (3.32) */
            const Jeton *tp = cour(a);
            if (!ed->objet) {
                Noeud *r = erreur(a, tp, grym_formater("Le document « %s » ne montre pas d'objet : déclare-le « Le %s, pour une …, "
                                                       "montre : » (3.32).", nd + 9, nd));
                free(nd);
                return r;
            }
            avancer(a);
            pour_objet = expression(a);
            if (!pour_objet) { free(nd); return NULL; }
            const char *ty = type_statique(pour_objet);
            if (ty && (type_de_base(ty) || (classe_de(a->portee, ty) && !est_sous_classe(a->portee, ty, ed->objet)))) {
                Noeud *r = erreur(a, tp, grym_formater("Le document « %s » montre un objet « %s » : « pour » ne reçoit pas une valeur (%s).",
                                                       nd + 9, ed->objet, ty));
                noeud_liberer(pour_objet); free(nd);
                return r;
            }
        }
        PorteeLue pl;   /* « Ouvrir le document de quittance, en allemand. » (3.158) */
        const int lu = portee_lire(a, &pl);
        if (lu < 0) { free(nd); noeud_liberer(pour_objet); return NULL; }
        if (!fin_phrase(a, 0)) { free(nd); noeud_liberer(pour_objet); if (lu) noeud_liberer(pl.x); return NULL; }
        Noeud *n = noeud_creer(P_OUVRIR, t->ligne, t->colonne, t->debut);
        n->forme = 2;
        n->texte = nd;
        if (pour_objet) { noeud_ajouter(n, pour_objet); n->local = a->nb_locaux++; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return lu ? portee_envelopper(n, &pl) : n;
    }
    if (!(voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "écran"))) {
        /* « Ouvrir le justificatif du frais. » (2.26) : un fichier, montré par le système (Aperçu, une visionneuse) */
        a->i++;
        Noeud *x = expression(a);
        if (!x) return NULL;
        const char *ty = type_statique(x);
        if (ty && strcmp(ty, "fichier") != 0 && strcmp(ty, "adresse web") != 0 && strcmp(ty, "texte") != 0) {
            noeud_liberer(x);
            return erreur(a, t, grym_dupliquer("« Ouvrir » montre un fichier : « Ouvrir le justificatif du frais. », une adresse "
                                               "web : « Ouvrir le site du cabinet. », ou un écran : « Ouvrir l'écran d'accueil. »."));
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(x); return NULL; }
        Noeud *n = noeud_creer(P_OUVRIR, t->ligne, t->colonne, t->debut);
        n->forme = 3;
        noeud_ajouter(n, x);
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    /* « Ouvrir l'écran du salarié pour le salarié choisi de l'écran. » (3.25) : le premier « pour » qui suit un nom
     * d'écran connu ; un écran dont le nom contient « pour » (« l'écran pour la caisse ») garde son nom entier */
    size_t pour = 0;
    {
        const size_t d3 = a->i + 3;
        for (size_t k = d3 + 1; !pour && k < a->n && a->j[k].type != J_POINT && a->j[k].type != J_FIN
                                && a->j[k].ligne == a->j[d3].ligne; k++) {
            if (!est_mot(&a->j[k], "pour") || a->j[k - 1].type == J_VIRGULE) continue;
            char *avant = nom_ecran(a, d3, k);
            if (avant && ecran_connu(a->portee, avant)) pour = k;
            free(avant);
        }
        if (pour) {   /* le nom entier, s'il est celui d'un écran, l'emporte */
            size_t ff;
            char *entier = lire_nom_ecran(a, d3, &ff);
            if (entier && ecran_connu(a->portee, entier)) pour = 0;
            free(entier);
        }
    }
    size_t f;
    char *nom = NULL;
    EcranConnu *e;
    if (pour) {
        nom = nom_ecran(a, a->i + 3, pour);
        e = ecran_connu(a->portee, nom);
        f = pour;
    } else e = ecran_nomme(a, a->i + 1, &f, &nom);
    if (!e) { free(nom); return NULL; }
    a->i = f;
    Noeud *pour_objet = NULL;
    if (pour) {
        if (!e->objet) {
            Noeud *r = erreur(a, &a->j[pour], grym_formater("L'écran « %s » ne montre pas d'objet : déclare-le « L'écran %s, pour un …, "
                                                            "montre : » (3.25).", nom, nom));
            free(nom);
            return r;
        }
        a->i = pour + 1;
        pour_objet = expression(a);
        if (!pour_objet) { free(nom); return NULL; }
        /* « pour un nouvel acte : Le soin vaut … » (3.30) : un nouveau qui reçoit ce que l'écran ne montre pas */
        if (pour_objet->type == N_NOUVEAU && cour(a)->type == J_DEUX_POINTS) {
            if (pour_objet->op == 'S') {
                Noeud *r = erreur(a, t, grym_dupliquer("Un objet « saisi » se remplit par un formulaire, pas par un écran."));
                noeud_liberer(pour_objet); free(nom);
                return r;
            }
            if (strcmp(pour_objet->texte, e->objet) != 0 && !est_sous_classe(a->portee, pour_objet->texte, e->objet)) {
                Noeud *r = erreur(a, &a->j[pour + 1], grym_formater("L'écran « %s » montre un objet « %s » : « pour » ne reçoit pas un %s.",
                                                                    nom, e->objet, pour_objet->texte));
                noeud_liberer(pour_objet); free(nom);
                return r;
            }
            if (!bloc_initialisation(a, pour_objet, t)) { noeud_liberer(pour_objet); free(nom); return NULL; }
            Noeud *n = noeud_creer(P_OUVRIR, t->ligne, t->colonne, t->debut);
            n->texte = nom;
            n->forme = 4;
            noeud_ajouter(n, pour_objet);
            n->local = a->nb_locaux;
            a->nb_locaux += 2;
            n->fin = fin_jeton(&a->j[a->i - 1]);
            return n;
        }
        const char *ty = type_statique(pour_objet);
        if (ty && (type_de_base(ty) || (classe_de(a->portee, ty) && !est_sous_classe(a->portee, ty, e->objet)))) {
            Noeud *r = erreur(a, &a->j[pour + 1], grym_formater("L'écran « %s » montre un objet « %s » : « pour » ne reçoit pas une valeur (%s).",
                                                                nom, e->objet, ty));
            noeud_liberer(pour_objet);
            free(nom);
            return r;
        }
    }
    if (!fin_phrase(a, 0)) { free(nom); noeud_liberer(pour_objet); return NULL; }
    Noeud *n = noeud_creer(P_OUVRIR, t->ligne, t->colonne, t->debut);
    n->texte = nom;
    if (pour_objet) { n->forme = 4; noeud_ajouter(n, pour_objet); }   /* 3.25 */
    n->local = a->nb_locaux;
    a->nb_locaux += 2;   /* l'événement reçu, et l'objet qu'il désigne */
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Le site montre l'écran des œuvres. » (3.55, § 24) : l'écran d'accueil d'un site publié. Une déclaration du premier niveau
 * du programme principal, une seule fois ; l'écran peut se déclarer avant ou après (il se cherche une fois tout lu, voir
 * analyser_interne). Aucun mot réservé : « site » ne compte qu'à cette place, suivi de « montre ». La phrase n'exécute rien et
 * ne compile rien. */
static Noeud *site_montre(Analyse *a, const Jeton *t) {
    if (a->formule || a->niveau)
        return erreur(a, t, grym_dupliquer("« Le site montre l'écran … » se déclare au premier niveau du programme."));
    if (a->portee->fichier_index != 0)
        return erreur(a, t, grym_dupliquer("« Le site montre l'écran … » se déclare au premier niveau du programme principal : "
                                           "un fichier utilisé ne le dit pas."));
    if (a->site_vu)
        return erreur(a, t, grym_formater("Le site montre déjà l'écran « %s » (ligne %d).", a->site_nom, a->site_ligne));
    a->i += 3;   /* le site montre */
    attendre_ici(a, "l'écran");
    const Jeton *debut = cour(a);
    int document = 0;
    if (debut->type == J_ELISION && debut->valeur && strcmp(debut->valeur, "l") == 0)
        attendre_mot(a, a->i + 1, "écran", strlen("écran"));   /* aide à la saisie : « l' » puis « écran » */
    if (est_mot(debut, "le") && est_mot(voir(a, 1), "document")) {   /* « Le site montre le document de reçu. » */
        document = 1;
        a->i += 2;
    } else if (debut->type == J_ELISION && debut->valeur && strcmp(debut->valeur, "l") == 0 && est_mot(voir(a, 1), "écran")) {
        a->i += 2;
    } else {
        return erreur(a, debut, grym_dupliquer("Écris « Le site montre l'écran des œuvres. »"));
    }
    const Jeton *nom_t = cour(a);
    size_t f;
    char *nom = lire_nom_ecran(a, a->i, &f);
    if (!nom) {
        if (a->echec) return NULL;
        return erreur(a, nom_t, grym_dupliquer("Écris « Le site montre l'écran des œuvres. »"));
    }
    a->i = f;
    if (!fin_phrase(a, 0)) { free(nom); return NULL; }
    a->site_vu = 1;
    a->site_ligne = t->ligne;
    a->site_l = (document ? debut : nom_t)->ligne;
    a->site_c = (document ? debut : nom_t)->colonne;
    a->site_document = document;
    free(a->site_nom);
    a->site_nom = grym_dupliquer(nom);
    Noeud *n = noeud_creer(P_SITE, t->ligne, t->colonne, t->debut);
    n->texte = nom;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* Les découpes de « courriel du membre », « numéro de suivi de la ligne de commande » (les jetons [d, f), sans l'article du
 * champ) : à chaque « du », « de », « de la », « de l' », « d' », le champ avant, l'entité après. Rend leur nombre. */
static size_t decoupes_site(Analyse *a, size_t d, size_t f, char ***champs, char ***entites) {
    size_t nb = 0;
    *champs = grym_allouer((f - d + 1) * sizeof **champs);
    *entites = grym_allouer((f - d + 1) * sizeof **entites);
    for (size_t k = d + 1; k + 1 < f; k++) {
        const Jeton *j = &a->j[k];
        size_t e = 0;
        if (est_mot(j, "du")) e = k + 1;
        else if (j->type == J_ELISION && j->valeur && strcmp(j->valeur, "d") == 0) e = k + 1;
        else if (est_mot(j, "de")) {
            const Jeton *x = &a->j[k + 1];
            e = est_mot(x, "la") || (x->type == J_ELISION && x->valeur && strcmp(x->valeur, "l") == 0) ? k + 2 : k + 1;
        }
        if (!e || e >= f) continue;
        (*champs)[nb] = nom_ecran(a, d, k);
        (*entites)[nb] = nom_ecran(a, e, f);
        nb++;
    }
    return nb;
}

/* Une découpe qui désigne un champ simple d'une entité connue, ou −1. */
static long decoupe_connue(Portee *p, char *const *champs, char *const *entites, size_t nb) {
    for (size_t k = 0; k < nb; k++) {
        const Classe *c = classe_de(p, entites[k]);
        if (c && classe_champ(p, c, champs[k], NULL, NULL)) return (long)k;
    }
    return -1;
}

/* « Le site montre le document du dossier. » : un champ « document » d'une entité déjà déclarée, et non le document (qui
 * s'imprime) que la 3.55 refusait. d : le jeton de « le ». */
static int site_champ_document(Analyse *a, size_t d) {
    size_t f = d + 1;
    while (f < a->n && a->j[f].type != J_POINT && a->j[f].type != J_FIN && a->j[f].ligne == a->j[d].ligne) f++;
    char **champs, **entites;
    const size_t nb = decoupes_site(a, d + 1, f, &champs, &entites);
    const long k = decoupe_connue(a->portee, champs, entites, nb);
    for (size_t q = 0; q < nb; q++) { free(champs[q]); free(entites[q]); }
    free(champs);
    free(entites);
    return k >= 0;
}

/* « Le site ne montre pas le courriel du membre. » (montre 0 : le champ est omis de toute page) et « Le site montre le
 * courriel du membre. » (montre 1 : il est publié, en connaissance de cause) (3.57, § 24.5). Une déclaration du premier
 * niveau du programme principal ; l'entité et le champ se cherchent une fois tout lu (analyser_interne), comme l'écran du
 * site. Aucun mot réservé : « site » ne compte qu'à cette place. La phrase n'exécute rien et ne compile rien. */
static Noeud *site_champ(Analyse *a, const Jeton *t, int montre) {
    const char *tournure = montre ? "« Le site montre … »" : "« Le site ne montre pas … »";
    if (a->formule || a->niveau)
        return erreur(a, t, grym_formater("%s se déclare au premier niveau du programme.", tournure));
    if (a->portee->fichier_index != 0)
        return erreur(a, t, grym_formater("%s se déclare au premier niveau du programme principal : un fichier utilisé ne le dit "
                                          "pas.", tournure));
    a->i += montre ? 3 : 5;   /* le site [ne] montre [pas] */
    const char *exemple = montre ? "Écris « Le site montre le courriel du membre. » ou « Le site montre l'écran des œuvres. »"
                                 : "Écris « Le site ne montre pas le courriel du membre. »";
    const Jeton *art = cour(a);
    const int article = est_mot(art, "le") || est_mot(art, "la") || est_mot(art, "les")
                        || (art->type == J_ELISION && art->valeur && strcmp(art->valeur, "l") == 0);
    if (!article) return erreur(a, art, grym_dupliquer(exemple));
    const size_t d = a->i + 1;
    size_t f = d;
    while (f < a->n && a->j[f].type != J_POINT && a->j[f].type != J_FIN && a->j[f].type != J_DEUX_POINTS
           && a->j[f].ligne == art->ligne) f++;
    char **champs, **entites;
    const size_t nb = decoupes_site(a, d, f, &champs, &entites);
    if (!nb) {
        free(champs);
        free(entites);
        return erreur(a, art, grym_dupliquer(exemple));
    }
    a->i = f;
    if (!fin_phrase(a, 0)) {
        for (size_t q = 0; q < nb; q++) { free(champs[q]); free(entites[q]); }
        free(champs);
        free(entites);
        return NULL;
    }
    Noeud *n = noeud_creer(P_SITE, t->ligne, t->colonne, t->debut);
    n->forme = montre ? 2 : 1;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    SiteChamp *x = grym_allouer((a->nb_site_champs + 1) * sizeof *x);
    if (a->nb_site_champs) memcpy(x, a->site_champs, a->nb_site_champs * sizeof *x);
    free(a->site_champs);
    a->site_champs = x;
    SiteChamp *c = &a->site_champs[a->nb_site_champs++];
    c->n = n;
    c->champs = champs;
    c->entites = entites;
    c->nb = nb;
    c->ligne = art->ligne;
    c->colonne = art->colonne;
    return n;
}

/* « le courriel du membre », « l'adresse de la personne » : l'article du champ et la préposition de l'entité, accordés.
 * À libérer. */
static char *dire_champ_site(Portee *p, const Classe *c, const char *champ) {
    Genre g = GENRE_LIBRE;
    classe_champ(p, c, champ, &g, NULL);
    const char *art = voyelle_initiale(champ) ? "l'" : g == GENRE_FEMININ ? "la " : "le ";
    const char *de = voyelle_initiale(c->nom) ? "de l'" : c->genre == GENRE_FEMININ ? "de la " : "du ";
    return grym_formater("%s%s %s%s", art, champ, de, c->nom);
}

/* Les phrases « Le site (ne) montre (pas) le … du … », une fois tout lu : l'entité, le champ, une seule phrase par champ,
 * la phrase « Le site montre l'écran … » ; jamais un mot de passe ni un secret montrés. 0 et un diagnostic sur un refus. */
static int resoudre_site_champs(Analyse *a, Diagnostic *diag) {
    for (size_t k = 0; k < a->nb_site_champs; k++) {
        SiteChamp *sc = &a->site_champs[k];
        const long q = decoupe_connue(a->portee, sc->champs, sc->entites, sc->nb);
        char *m = NULL;
        int ligne = sc->ligne, colonne = sc->colonne;
        if (q < 0) {
            /* l'entité de la dernière découpe (« ligne de commande », pas « suivi de la ligne de commande ») qui existe, sinon
             * celle de la dernière découpe */
            long e = -1;
            for (size_t r = 0; r < sc->nb; r++) if (classe_de(a->portee, sc->entites[r])) e = (long)r;
            if (e < 0) m = grym_formater("L'entité « %s » n'existe pas : le site ne peut rien en cacher ni en montrer.",
                                         sc->entites[sc->nb - 1]);
            else {
                const Classe *c = classe_de(a->portee, sc->entites[e]);
                const char *art = voyelle_initiale(c->nom) ? "L'" : c->genre == GENRE_FEMININ ? "La " : "Le ";
                m = grym_formater("%s%s n'a pas de champ « %s ».", art, c->nom, sc->champs[e]);
            }
        } else {
            const Classe *c = classe_de(a->portee, sc->entites[q]);
            const char *champ = sc->champs[q];
            const char *type = NULL;   /* le type du champ : déclaré par la classe, une aptitude ou un ancêtre */
            const Classe *origine = NULL;
            if (classe_champ(a->portee, c, champ, NULL, &origine) && origine)
                for (size_t r = 0; r < origine->nb && !type; r++)
                    if (strcmp(origine->champs[r], champ) == 0) type = origine->types ? origine->types[r] : NULL;
            char *dit = dire_champ_site(a->portee, c, champ);
            if (!c->conserve)
                m = grym_formater("« %s » n'est pas une entité conservée : seul l'objet d'une entité paraît sur le site.", c->nom);
            else if (sc->n->forme == 2 && type && (strcmp(type, "mot de passe") == 0 || strcmp(type, "secret") == 0)) {
                dit[0] = (char)(dit[0] - 32);
                m = grym_formater("%s est un %s : il n'est jamais publié, aucune phrase ne le montre.", dit, type);
            }
            for (size_t r = 0; r < k && !m; r++) {   /* une seule phrase par champ */
                const SiteChamp *av = &a->site_champs[r];
                if (av->n->texte && strcmp(av->n->texte, c->nom) == 0 && strcmp(av->n->texte2, champ) == 0) {
                    dit[0] = (char)(dit[0] - 32);
                    m = grym_formater("%s a déjà sa phrase (ligne %d) : une seule par champ.", dit, av->n->ligne);
                    ligne = sc->n->ligne;
                    colonne = sc->n->colonne;
                }
            }
            if (!m && !a->site_vu) {
                m = grym_formater("« Le site %s %s. » parle d'un site que rien ne déclare : écris aussi « Le site montre l'écran … ».",
                                  sc->n->forme == 2 ? "montre" : "ne montre pas", dit);
                ligne = sc->n->ligne;
                colonne = sc->n->colonne;
            }
            if (!m) {
                sc->n->texte = grym_dupliquer(c->nom);
                sc->n->texte2 = grym_dupliquer(champ);
                sc->n->texte3 = dit;
                dit = NULL;
            }
            free(dit);
        }
        if (m) {
            diag->message = m;
            diag->ligne = ligne;
            diag->colonne = colonne;
            return 0;
        }
    }
    return 1;
}

static void liberer_site_champs(Analyse *a) {
    for (size_t k = 0; k < a->nb_site_champs; k++) {
        for (size_t q = 0; q < a->site_champs[k].nb; q++) { free(a->site_champs[k].champs[q]); free(a->site_champs[k].entites[q]); }
        free(a->site_champs[k].champs);
        free(a->site_champs[k].entites);
    }
    free(a->site_champs);
    a->site_champs = NULL;
    a->nb_site_champs = 0;
}

/* « Fermer l'écran. » (§ 22.3) */
static Noeud *fermer_ecran(Analyse *a, const Jeton *t) {
    if (!(voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "écran")))
        return erreur(a, voir(a, 1), grym_dupliquer("« Fermer l'écran. » attendu."));
    if (!a->evenement)
        return erreur(a, t, grym_dupliquer("« Fermer l'écran. » ne s'emploie que dans un événement « Quand on … »."));
    a->i += 3;
    if (!fin_phrase(a, 0)) return NULL;
    Noeud *n = noeud_creer(P_FERMER, t->ligne, t->colonne, t->debut);
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* Un bouton sans événement est un oubli (§ 22.2) : vérifié sur tout le programme, fichiers utilisés compris. */
static void chercher_quand(Noeud *const *ph, size_t nb, const char *ecran, const char *bouton, int *trouve) {
    for (size_t k = 0; k < nb && !*trouve; k++) {
        const Noeud *n = ph[k];
        if (n->type == P_UTILISER) chercher_quand(n->enfants, n->nb_enfants, ecran, bouton, trouve);
        else if (n->type == P_QUAND && n->forme == 1 && strcmp(n->texte3, ecran) == 0
                 && strcmp(n->enfants[2]->texte, bouton) == 0) *trouve = 1;
    }
}

/* Un bouton sans événement, ou (*double) un bouton « qui ferme l'écran » qui en a un quand même (3.22). */
static const Noeud *bouton_orphelin(Noeud *const *tout, size_t nb_tout, Noeud *const *ph, size_t nb, const char **ecran, int *double_) {
    for (size_t k = 0; k < nb; k++) {
        const Noeud *n = ph[k];
        if (n->type == P_UTILISER) {
            const Noeud *r = bouton_orphelin(tout, nb_tout, n->enfants, n->nb_enfants, ecran, double_);
            if (r) return r;
        }
        if (n->type != P_ECRAN) continue;
        for (size_t q = 0; q < n->nb_enfants; q++) {
            if (n->enfants[q]->type != N_BOUTON) continue;
            int trouve = 0;
            chercher_quand(tout, nb_tout, n->texte, n->enfants[q]->texte, &trouve);
            const int ferme = (n->enfants[q]->entier & 8192) != 0;
            if (trouve == ferme) { *ecran = n->texte; *double_ = ferme; return n->enfants[q]; }
        }
    }
    return NULL;
}

/* ---------------------------------------------------------------- */
/* Utiliser un fichier de déclarations (§ 21)                        */
/* ---------------------------------------------------------------- */

struct Capture;
static void cles_des_releves(Analyse *a, Noeud *racine, Diagnostic *diag);
static int analyser_interne(const char *source, size_t taille, Portee *portee, int interactif,
                            Programme *programme, Diagnostic *diag, struct Capture *capture, int compact);

/* Les phrases permises dans un fichier utilisé : des déclarations, rien qui s'exécute. */
static int phrase_de_declaration(const Noeud *n) {
    return n->type == P_REMARQUE || n->type == P_CLASSE || n->type == P_APTITUDE || n->type == P_CALCUL
        || n->type == P_ACTION || n->type == P_UTILISER || n->type == P_REGLE || n->type == P_BIBLIOTHEQUE
        || n->type == P_INTERNE;
}

/* Dossier d'un chemin, barre finale comprise (« exemples/ »), ou chaîne vide. */
static char *dossier_de(const char *chemin) {
    if (!chemin) return grym_dupliquer("");
    const char *barre = strrchr(chemin, '/');
#ifdef _WIN32
    const char *contre = strrchr(chemin, '\\');
    if (contre && (!barre || contre > barre)) barre = contre;
#endif
    return barre ? grym_formater("%.*s", (int)(barre - chemin + 1), chemin) : grym_dupliquer("");
}

/* Un numéro de version : un entier écrit en chiffres, sans zéro en tête (2.61). */
static int version_valide(const Jeton *t) {
    if (t->type != J_NOMBRE || !t->valeur || !*t->valeur || t->valeur[0] == '0') return 0;
    for (const char *c = t->valeur; *c; c++)
        if (*c < '0' || *c > '9') return 0;
    return 1;
}

/* Barres obliques partout, pour comparer deux chemins absolus (Windows en donne déjà, 2.61). */
static char *chemin_de_comparaison(const char *chemin) {
    char *c = chemin_absolu(chemin);
    if (!c) return NULL;
    for (char *q = c; *q; q++)
        if (*q == '\\') *q = '/';
    return c;
}

/* Vrai si le chemin absolu `cle` est dans le dossier absolu `dossier`. */
static int dans_dossier(const char *cle, const char *dossier) {
    size_t l = strlen(dossier);
    return strncmp(cle, dossier, l) == 0 && (cle[l] == '/' || (l > 0 && dossier[l - 1] == '/'));
}

/* « Cette bibliothèque est « Suisse santé », version 2. » (2.61, § 21.9) : la première phrase du fichier
 * « bibliothèque.grym » d'une bibliothèque, après les remarques. La vérification du nom et de la version se fait
 * quand un programme l'utilise. */
static Noeud *declaration_bibliotheque(Analyse *a, const Jeton *t) {
    if (a->niveau > 0 || a->formule || a->phrase_vue)
        return erreur(a, t, grym_dupliquer("« Cette bibliothèque est … » se place en tête du fichier, avant toute autre "
                                           "phrase."));
    if (a->bibliotheque_vue) return erreur(a, t, grym_dupliquer("« Cette bibliothèque est … » s'écrit une seule fois."));
    a->bibliotheque_vue = 1;
    a->i += 3;
    const Jeton *tn = cour(a);
    if (tn->type != J_TEXTE || !*tn->valeur)
        return erreur(a, tn, grym_dupliquer("Le nom s'écrit entre guillemets : « Cette bibliothèque est « Suisse santé », "
                                            "version 1. »"));
    avancer(a);
    if (cour(a)->type != J_VIRGULE || !est_mot(voir(a, 1), "version") || !version_valide(voir(a, 2)))
        return erreur(a, cour(a), grym_formater("La version suit le nom : « Cette bibliothèque est « %s », version 1. » "
                                                "(un nombre entier, à partir de 1).", tn->valeur));
    a->i += 3;
    if (!fin_phrase(a, 0)) return NULL;
    Noeud *n = noeud_creer(P_BIBLIOTHEQUE, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(tn->valeur);
    n->texte2 = grym_dupliquer(a->j[a->i - 2].valeur);
    n->fin = fin_jeton(&a->j[a->i - 1]);
    /* ouverte seule (dans l'atelier, par grym lsp), elle cherche les autres bibliothèques à côté d'elle :
     * « bibliothèques/X/bibliothèque.grym » → le dossier qui contient « bibliothèques/ » */
    Portee *p = a->portee;
    if (p->fichier_index == 0 && !p->racine && !p->bib_principale) {
        char *d = dossier_de(p->fichier);
        p->racine = grym_formater("%s../../", d);
        char *abs = chemin_de_comparaison(*d ? d : ".");
        free(d);
        if (abs) {   /* elle-même, la première bibliothèque : ses phrases « Utiliser » restent dans son dossier */
            size_t l = strlen(abs);
            if (l > 1 && abs[l - 1] == '/') abs[l - 1] = 0;
            p->bib_noms = grym_allouer(sizeof *p->bib_noms);
            p->bib_dossiers = grym_allouer(sizeof *p->bib_dossiers);
            p->bib_versions = grym_allouer(sizeof *p->bib_versions);
            p->bib_noms[0] = grym_dupliquer(n->texte);
            p->bib_dossiers[0] = abs;
            p->bib_versions[0] = grym_dupliquer(n->texte2);
            p->nb_bibs = 1;
            p->bib_principale = 1;
        }
    }
    return n;
}

/* Le rang (à partir de 1) de la bibliothèque à laquelle appartient le fichier qu'on analyse, ou 0. */
static int bibliotheque_courante(const Portee *p) {
    int b = p->fichier_index > 0 && p->bib_de ? p->bib_de[p->fichier_index - 1]
                                              : p->fichier_index == 0 ? p->bib_principale : 0;
    return b < 0 ? -b : b;   /* un fichier interne appartient à sa bibliothèque (2.62) */
}

/* « Utiliser « données ». » : en tête du fichier, avant toute autre phrase (les remarques mises à part).
 * Le fichier utilisé s'analyse dans la même portée, une seule fois par projet ; ses déclarations deviennent
 * les enfants de la phrase, et le compilateur les compile comme si elles étaient écrites là.
 * « Utiliser la bibliothèque « Suisse santé », version 2. » (2.61, § 21.9) : le fichier
 * « bibliothèques/Suisse santé/bibliothèque.grym », à côté du programme principal, de même. */
static Noeud *utiliser(Analyse *a, const Jeton *t) {
    /* « Ces scénarios éprouvent « Praxis ». » (3.10, § 9.7) : un programme, lu comme un fichier utilisé, ses phrases qui
     * s'exécutent comprises ; seules ses déclarations servent, et seulement à « grym scenarios » */
    const int eprouve = est_mot(t, "ces");
    if (a->niveau > 0 || a->formule || a->phrase_vue)
        return erreur(a, t, grym_dupliquer(eprouve ? "« Ces scénarios éprouvent … » se place en tête du fichier, avant toute autre phrase."
                                                   : "« Utiliser » se place en tête du fichier, avant toute autre phrase."));
    if (eprouve) a->i += 2;   /* « ces scénarios » ; « éprouvent » ci-dessous */
    avancer(a);
    int biblio = !eprouve && est_mot(cour(a), "la") && est_mot(voir(a, 1), "bibliothèque");
    if (biblio) a->i += 2;
    const Jeton *tc = cour(a);
    if (tc->type != J_TEXTE)
        return erreur(a, tc, grym_dupliquer(biblio ? "Le nom s'écrit entre guillemets : « Utiliser la bibliothèque "
                                                     "« Suisse santé », version 1. »"
                                                   : "Le fichier s'écrit entre guillemets : « Utiliser « données ». »"));
    avancer(a);
    const Jeton *tv = NULL;
    if (biblio) {
        if (cour(a)->type != J_VIRGULE || !est_mot(voir(a, 1), "version") || !version_valide(voir(a, 2)))
            return erreur(a, cour(a), grym_formater("La version suit le nom : « Utiliser la bibliothèque « %s », "
                                                    "version 1. » (un nombre entier, à partir de 1).", tc->valeur));
        tv = voir(a, 2);
        a->i += 3;
    }
    if (!fin_phrase(a, 0)) return NULL;
    const char *ecrit = tc->valeur;
    size_t l = strlen(ecrit);
    if (l == 0) return erreur(a, tc, grym_dupliquer(biblio ? "Nom de bibliothèque vide." : "Nom de fichier vide."));
    if (!biblio && ((l > 5 && strcmp(ecrit + l - 5, ".grym") == 0) || (l > 6 && strcmp(ecrit + l - 6, ".grymc") == 0))) {
        size_t c = strcmp(ecrit + l - 5, ".grym") == 0 ? l - 5 : l - 6;
        return erreur(a, tc, grym_formater("Écris le fichier sans extension : « Utiliser « %.*s ». » trouve lui-même "
                                           "la forme littéraire ou compacte.", (int)c, ecrit));
    }
    if (biblio && (strchr(ecrit, '/') || strchr(ecrit, '\\') || strcmp(ecrit, ".") == 0 || strcmp(ecrit, "..") == 0))
        return erreur(a, tc, grym_formater("« %s » : le nom d'une bibliothèque est celui de son dossier, dans "
                                           "« bibliothèques/ », sans barre oblique.", ecrit));
    Noeud *n = noeud_creer(P_UTILISER, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(ecrit);
    if (biblio) {
        n->forme = 1;
        n->texte2 = grym_dupliquer(tv->valeur);
    }
    if (eprouve) n->forme = 2;   /* éprouvé par des scénarios (3.10) */
    n->fin = fin_jeton(&a->j[a->i - 1]);
    if (a->echec) return n;

    Portee *p = a->portee;
    /* le dossier du programme principal : celui où l'on cherche « bibliothèques/ » (2.61) */
    if (p->fichier_index == 0 && !p->racine) p->racine = dossier_de(p->fichier);
    const char *racine = p->racine ? p->racine : "";
    int courante = bibliotheque_courante(p);
    int nouvelle = 0;   /* rang de la bibliothèque que ce fichier ouvre, s'il en ouvre une */

    char *chemin = NULL;
    if (biblio) {
        for (size_t k = 0; k < p->nb_bibs; k++) {
            if (strcmp(p->bib_noms[k], ecrit) != 0) continue;
            if (strcmp(p->bib_versions[k], tv->valeur) != 0)
                return erreur(a, tv, grym_formater("La bibliothèque « %s » est déjà utilisée en version %s : une "
                                                   "application n'en utilise qu'une version.", ecrit,
                                                   p->bib_versions[k])), n;
            nouvelle = (int)k + 1;
        }
        char *litteral = grym_formater("%sbibliothèques/%s/bibliothèque.grym", racine, ecrit);
        char *compacte = grym_formater("%sbibliothèques/%s/bibliothèque.grymc", racine, ecrit);
        int il = chemin_existe(litteral), ic = chemin_existe(compacte);
        if (il && ic)
            erreur(a, tc, grym_formater("La bibliothèque « %s » a deux entrées, « %s » et « %s » : gardes-en une seule.",
                                        ecrit, litteral, compacte));
        else if (!il && !ic)
            erreur(a, tc, grym_formater("La bibliothèque « %s » est introuvable : il manque « %s ».", ecrit, litteral));
        else
            chemin = grym_dupliquer(il ? litteral : compacte);
        free(litteral);
        free(compacte);
        if (!chemin) return n;
        if (!nouvelle) {   /* elle prend sa place dans la liste avant d'être lue : ses fichiers portent son rang */
            char *dossier = grym_formater("%sbibliothèques/%s", racine, ecrit);
            char *abs = chemin_de_comparaison(dossier);
            free(dossier);
            if (!abs) {
                free(chemin);
                return erreur(a, tc, grym_formater("La bibliothèque « %s » ne s'ouvre pas.", ecrit)), n;
            }
            size_t r = p->nb_bibs + 1;
            char **nm = grym_allouer(r * sizeof *nm), **dd = grym_allouer(r * sizeof *dd), **vv = grym_allouer(r * sizeof *vv);
            for (size_t k = 0; k + 1 < r; k++) { nm[k] = p->bib_noms[k]; dd[k] = p->bib_dossiers[k]; vv[k] = p->bib_versions[k]; }
            nm[r - 1] = grym_dupliquer(ecrit);
            dd[r - 1] = abs;
            vv[r - 1] = grym_dupliquer(tv->valeur);
            free(p->bib_noms);
            free(p->bib_dossiers);
            free(p->bib_versions);
            p->bib_noms = nm;
            p->bib_dossiers = dd;
            p->bib_versions = vv;
            p->nb_bibs = r;
            nouvelle = (int)r;
        }
    } else {
        /* Le fichier se cherche dans le dossier du fichier qui l'utilise. */
        char *dossier = dossier_de(p->fichier);
        char *litteral = grym_formater("%s%s.grym", dossier, ecrit);
        char *compacte = grym_formater("%s%s.grymc", dossier, ecrit);
        int il = chemin_existe(litteral), ic = chemin_existe(compacte);
        if (il && ic) {
            erreur(a, tc, grym_formater("« %s » désigne à la fois « %s » et « %s » : gardes-en un seul.", ecrit, litteral, compacte));
        } else if (!il && !ic) {
            erreur(a, tc, grym_formater("« %s » introuvable : ni « %s » ni « %s ».", ecrit, litteral, compacte));
        } else {
            chemin = grym_dupliquer(il ? litteral : compacte);
        }
        free(dossier);
        free(litteral);
        free(compacte);
        if (!chemin) return n;
        /* une bibliothèque n'utilise que ses propres fichiers ; un programme n'entre pas dans une bibliothèque par
         * un chemin, ce qui sauterait sa version (2.61) */
        char *cmp = chemin_de_comparaison(chemin);
        if (cmp && courante) {
            if (!dans_dossier(cmp, p->bib_dossiers[courante - 1])) {
                free(cmp);
                free(chemin);
                return erreur(a, tc, grym_formater("Une bibliothèque n'utilise que ses propres fichiers : « %s » sort du "
                                                   "dossier de « %s ».", ecrit, p->bib_noms[courante - 1])), n;
            }
        } else if (cmp) {
            char *b = grym_formater("%sbibliothèques", racine);
            char *babs = chemin_de_comparaison(b);
            free(b);
            int dedans = babs && dans_dossier(cmp, babs);
            free(babs);
            if (dedans) {
                free(cmp);
                free(chemin);
                return erreur(a, tc, grym_formater("« %s » appartient à une bibliothèque : écris « Utiliser la "
                                                   "bibliothèque « … », version … ».", ecrit)), n;
            }
        }
        free(cmp);
    }

    char *cle = chemin_absolu(chemin);
    if (!cle) {
        erreur(a, tc, grym_formater("« %s » ne s'ouvre pas.", chemin));
        free(chemin);
        return n;
    }
    for (size_t k = 0; k < p->nb_fichiers; k++) {
        if (strcmp(p->cles[k], cle) != 0) continue;
        free(cle);
        free(chemin);
        if (!p->lus[k])   /* en cours d'analyse : on est revenu sur ses pas */
            return erreur(a, tc, grym_formater("Utilisation circulaire : « %s » s'utilise lui-même, directement "
                                               "ou par un autre fichier.", p->fichiers[k])), n;
        return n;   /* déjà lu : ses déclarations sont déjà là */
    }
    if (cle && p->fichier) {   /* le fichier principal ne s'utilise pas lui-même */
        char *moi = chemin_absolu(p->fichier);
        int soi = moi && strcmp(moi, cle) == 0;
        free(moi);
        if (soi) {
            free(cle);
            free(chemin);
            return erreur(a, tc, grym_dupliquer("Un fichier ne s'utilise pas lui-même.")), n;
        }
    }

    size_t taille = 0;
    char *source = chemin_lire(chemin, &taille);
    if (!source) {
        erreur(a, tc, grym_formater("« %s » ne s'ouvre pas.", chemin));
        free(cle);
        free(chemin);
        return n;
    }
    /* Le fichier prend sa place dans la liste avant d'être analysé : ses déclarations portent son rang,
     * et une utilisation circulaire le trouve « en cours ». */
    size_t rang = p->nb_fichiers + 1;
    char **f = grym_allouer(rang * sizeof *f), **c = grym_allouer(rang * sizeof *c);
    int *lus = grym_allouer(rang * sizeof *lus), *bd = grym_allouer(rang * sizeof *bd);
    for (size_t k = 0; k + 1 < rang; k++) { f[k] = p->fichiers[k]; c[k] = p->cles[k]; lus[k] = p->lus[k]; bd[k] = p->bib_de[k]; }
    f[rang - 1] = chemin;
    c[rang - 1] = cle;
    lus[rang - 1] = 0;
    bd[rang - 1] = biblio ? nouvelle : courante;
    free(p->fichiers);
    free(p->cles);
    free(p->lus);
    free(p->bib_de);
    p->fichiers = f;
    p->cles = c;
    p->lus = lus;
    p->bib_de = bd;
    p->nb_fichiers = rang;

    char *fichier_prec = p->fichier;
    int index_prec = p->fichier_index;
    p->fichier = grym_dupliquer(chemin);
    p->fichier_index = (int)rang;
    Programme prog;
    Diagnostic d;
    size_t lc = strlen(chemin);
    int compact = lc > 6 && strcmp(chemin + lc - 6, ".grymc") == 0;
    profondeur_utilise++;   /* 3.33 : ses avertissements sont les siens, dits quand il est analysé seul */
    int ok = analyser_interne(source, taille, p, 0, &prog, &d, NULL, compact);
    profondeur_utilise--;
    free(source);
    /* analyser_interne a remplacé la portée par sa copie validée : on y retrouve nos champs */
    free(p->fichier);
    p->fichier = fichier_prec;
    p->fichier_index = index_prec;
    if (!ok) {
        /* l'erreur désigne le fichier fautif, le plus profond s'il y en a plusieurs */
        if (!a->echec) {
            a->echec = 1;
            a->diag->message = d.message;
            a->diag->ligne = d.ligne;
            a->diag->colonne = d.colonne;
            a->diag->fichier = d.fichier ? d.fichier : grym_dupliquer(p->fichiers[rang - 1]);
            a->diag->origine_ligne = t->ligne;     /* chaque niveau la remplace : le plus haut l'emporte */
            a->diag->origine_colonne = t->colonne;
        } else {
            diagnostic_liberer(&d);
        }
        return n;
    }
    const char *montre = p->fichiers[rang - 1];
    int dans_bib = p->bib_de[rang - 1];
    int premiere = 1;   /* la première phrase qui n'est pas une remarque */
    int interne = 0;    /* « Ce fichier est interne à sa bibliothèque. » (2.62) */
    for (size_t k = 0; k < prog.nb; k++)
        if (prog.phrases[k]->type == P_INTERNE) interne = 1;
    for (size_t k = 0; k < prog.nb; k++) {
        const Noeud *ph = prog.phrases[k];
        char *m = NULL;
        if (interne && ph->type == P_INTERNE && biblio)
            m = grym_formater("L'entrée d'une bibliothèque n'est pas interne : range ces formules dans un autre fichier "
                              "de « %s », qui dit « Ce fichier est interne à sa bibliothèque. »", ecrit);
        else if (interne && ph->type == P_INTERNE && !dans_bib)
            m = grym_formater("« %s » se dit interne, mais n'appartient à aucune bibliothèque.", montre);
        else if (interne && (ph->type == P_CLASSE || ph->type == P_APTITUDE))
            m = grym_formater("Un fichier interne ne déclare que des calculs et des actions (« %s », ligne %d) : déclare "
                              "la classe ou l'aptitude dans un autre fichier de la bibliothèque.", montre, ph->ligne);
        else if (!eprouve && !phrase_de_declaration(ph))
            m = grym_formater("« %s » contient une phrase qui s'exécute (ligne %d) : seul un fichier de déclarations "
                              "s'utilise.", montre, ph->ligne);
        else if (dans_bib && ph->type == P_CLASSE && (ph->forme & 32))
            m = grym_formater("Une bibliothèque ne déclare pas d'entité (« %s », dans « %s », ligne %d) : déclare une "
                              "aptitude, que l'entité du programme adopte.", ph->texte, montre, ph->ligne);
        else if (dans_bib && ph->type == P_REGLE)
            m = grym_formater("Une bibliothèque ne déclare pas de règle d'entité (« %s », ligne %d) : la règle s'écrit "
                              "dans le programme.", montre, ph->ligne);
        else if (ph->type == P_BIBLIOTHEQUE && !(biblio && premiere))
            m = biblio ? grym_formater("« Cette bibliothèque est … » se place en tête de « %s ».", montre)
                       : grym_formater("« %s » se déclare bibliothèque : écris « Utiliser la bibliothèque « %s », version "
                                       "%s. », et range-la dans « bibliothèques/ ».", montre, ph->texte, ph->texte2);
        else if (biblio && premiere && ph->type != P_REMARQUE && ph->type != P_BIBLIOTHEQUE)
            m = grym_formater("« %s » doit commencer par « Cette bibliothèque est « %s », version %s. »", montre, ecrit, tv->valeur);
        else if (biblio && premiere && ph->type == P_BIBLIOTHEQUE && strcmp(ph->texte, ecrit) != 0)
            m = grym_formater("Le dossier se nomme « %s », mais la bibliothèque s'y déclare « %s » : les deux noms "
                              "s'écrivent pareil.", ecrit, ph->texte);
        else if (biblio && premiere && ph->type == P_BIBLIOTHEQUE && strcmp(ph->texte2, tv->valeur) != 0)
            m = grym_formater("La bibliothèque « %s » est en version %s ; le programme demande la version %s : relis ce "
                              "qui a changé, puis écris « version %s ».", ecrit, ph->texte2, tv->valeur, ph->texte2);
        if (ph->type != P_REMARQUE) premiere = 0;
        if (!m) continue;
        erreur(a, tc, m);
        programme_liberer(&prog);
        return n;
    }
    if (biblio && premiere) {   /* rien que des remarques */
        erreur(a, tc, grym_formater("« %s » doit commencer par « Cette bibliothèque est « %s », version %s. »", montre, ecrit,
                                    tv->valeur));
        programme_liberer(&prog);
        return n;
    }
    p->lus[rang - 1] = 1;
    if (interne) p->bib_de[rang - 1] = -p->bib_de[rang - 1];   /* ses formules se cachent hors de la bibliothèque (2.62) */
    n->entier = (int)rang;
    for (size_t k = 0; eprouve && k < prog.nb; k++)   /* 3.143 : les langues du programme éprouvé valent pour ses scénarios */
        if (prog.phrases[k]->type == P_LANGUES && !a->langues_declarees) {
            a->langues_declarees = 1;
            memcpy(a->langues_parlees, prog.phrases[k]->langues, sizeof a->langues_parlees);
            a->nb_langues_parlees = prog.phrases[k]->nb_langues;
        }
    for (size_t k = 0; k < prog.nb; k++) noeud_ajouter(n, prog.phrases[k]);
    free(prog.phrases);
    prog.phrases = NULL;
    prog.nb = 0;
    programme_liberer(&prog);
    return n;
}

/* « Exporter les membres conservés [dont …] [, par nom [décroissant]] [, avec le nom, le prénom et la cotisation]
 * dans « membres.csv ». » (§ 15.4) : un tableau, écrit à la fin de l'exécution réussie, jamais par-dessus un fichier. */
static Noeud *exporter(Analyse *a, const Jeton *t) {
    if (a->formule == 1)
        return erreur(a, t, grym_dupliquer("Un calcul n'écrit pas sur le disque : exporte dans une action."));
    avancer(a);
    const Jeton *tl = cour(a);
    size_t apres;
    Classe *c = est_mot(tl, "les") ? entite_conservee(a, a->i + 1, 1, &apres) : NULL;
    if (!c) {
        if (!a->echec) erreur(a, tl, grym_dupliquer("Objets à exporter attendus : « Exporter les membres conservés dans "
                                                    "« membres.csv ». »"));
        return NULL;
    }
    Noeud *el = chercher(a, tl, c, 0, apres, NULL);
    if (!el) return NULL;
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "par")) {   /* « , par nom [décroissant] » */
        a->i += 2;
        size_t dd = a->i, k = dd;
        if (a->j[k].type == J_CROCHETS) k++;
        else while (mot_de_nom(a, k) && !est_mot(&a->j[k], "décroissant") && !est_mot(&a->j[k], "croissant")
                    && !est_mot(&a->j[k], "dans")) k++;
        if (k > dd && article_de(&a->j[dd]) != ART_AUCUN) dd++;
        char *champ = k > dd ? (a->j[dd].type == J_CROCHETS ? grym_dupliquer(a->j[dd].valeur) : cle(a, dd, k)) : NULL;
        const char *type = champ ? type_du_champ(a->portee, c, champ) : NULL;
        if (!type || type_fichier(type) || !type_de_base(type)) {
            free(champ);
            noeud_liberer(el);
            return erreur(a, &a->j[dd], grym_dupliquer("Tri attendu sur un champ de texte, de nombre, de date ou vrai ou "
                                                       "faux : « , par nom »."));
        }
        el->texte2 = champ;
        a->i = k;
        if (est_mot(cour(a), "décroissant")) { el->entier = 1; avancer(a); }
        else if (est_mot(cour(a), "croissant")) avancer(a);
    }
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "avec")
        && !(est_mot(voir(a, 2), "le") && (est_mot(voir(a, 3), "titre") || est_mot(voir(a, 3), "total")))) {
        /* les colonnes, comme une liste d'écran (§ 22.1) */
        a->i += 2;
        Chaine cols = {0};
        for (int premiere = 1;; premiere = 0) {
            size_t d = a->i, k = d;
            while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN
                   && !est_mot(&a->j[k], "et") && !est_mot(&a->j[k], "dans")) k++;
            char *chemin = chemin_colonne(a, d, k, c);
            if (!chemin) {
                char *x = k > d ? nom_ecran(a, d, k) : grym_dupliquer("");
                erreur(a, &a->j[d], grym_formater("Colonne « %s » : un champ de « %s », ou le champ d'un objet qu'il "
                                                 "désigne (« la naissance du compositeur »).", x, c->nom));
                free(x);
                break;
            }
            char *ecrit = nom_ecran(a, d, k);
            if (!premiere) chaine_ajouter(&cols, "\x1e");
            chaine_ajouter(&cols, ecrit);
            chaine_ajouter(&cols, "\x1d");
            chaine_ajouter(&cols, chemin);
            free(ecrit);
            free(chemin);
            a->i = k;
            if (est_mot(cour(a), "et")) { avancer(a); continue; }
            if (cour(a)->type == J_VIRGULE && !est_mot(voir(a, 1), "dans") && !est_mot(voir(a, 1), "avec")) { avancer(a); continue; }
            break;
        }
        if (a->echec) { free(chaine_rendre(&cols)); noeud_liberer(el); return NULL; }
        el->texte3 = chaine_rendre(&cols);
    }
    /* un rapport (§ 15.6) : « , avec le titre « Cotisations 2026 » », « , avec le total de la cotisation [et du montant] » */
    char *titre_rapport = NULL;
    Chaine totaux = {0};
    while (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "avec") && est_mot(voir(a, 2), "le")) {
        if (est_mot(voir(a, 3), "titre") && !titre_rapport) {
            if (voir(a, 4)->type != J_TEXTE || !voir(a, 4)->valeur || !*voir(a, 4)->valeur) {
                erreur(a, voir(a, 4), grym_dupliquer("Titre attendu : « , avec le titre « Cotisations 2026 » »."));
                break;
            }
            titre_rapport = grym_dupliquer(voir(a, 4)->valeur);
            a->i += 5;
        } else if (est_mot(voir(a, 3), "total") && !totaux.n) {
            a->i += 4;
            for (;;) {
                const Jeton *de = cour(a);
                const int du = est_mot(de, "du");
                if (!du && !est_mot(de, "de") && !(de->type == J_ELISION && strcmp(de->valeur, "d") == 0)) {
                    erreur(a, de, grym_dupliquer("« avec le total de la cotisation » attendu."));
                    break;
                }
                size_t d = a->i + 1, k = d;
                while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_POINT && a->j[k].type != J_FIN
                       && !est_mot(&a->j[k], "et") && !est_mot(&a->j[k], "dans")) k++;
                char *chemin = chemin_colonne(a, d, k, c);
                int dans_colonnes = !el->texte3;
                for (const char *q = el->texte3; chemin && q && *q && !dans_colonnes;) {   /* une colonne exportée */
                    const char *fin = strchr(q, '\x1e');
                    if (!fin) fin = q + strlen(q);
                    const char *sep = memchr(q, '\x1d', (size_t)(fin - q));
                    dans_colonnes = sep && strlen(chemin) == (size_t)(fin - sep - 1) && strncmp(sep + 1, chemin, strlen(chemin)) == 0;
                    q = *fin ? fin + 1 : fin;
                }
                if (!chemin || !dans_colonnes) {
                    char *x = k > d ? nom_ecran(a, d, k) : grym_dupliquer("");
                    erreur(a, &a->j[d], grym_formater(chemin ? "Le total porte sur une colonne exportée : ajoute « %s » aux colonnes."
                                                             : "Total attendu : un champ nombre de « %s ».", chemin ? x : c->nom));
                    free(x);
                    free(chemin);
                    break;
                }
                char *ecrit = nom_ecran(a, d, k);
                if (totaux.n) chaine_ajouter(&totaux, "\x1e");
                if (du) chaine_ajouter(&totaux, "le ");   /* « du montant » : écrit « le montant », recontracté à l'impression */
                chaine_ajouter(&totaux, ecrit);
                chaine_ajouter(&totaux, "\x1d");
                chaine_ajouter(&totaux, chemin);
                free(ecrit);
                free(chemin);
                a->i = k;
                if (est_mot(cour(a), "et")) { avancer(a); continue; }
                break;
            }
        } else break;
        if (a->echec) break;
    }
    if (a->echec) { free(titre_rapport); free(chaine_rendre(&totaux)); noeud_liberer(el); return NULL; }
    if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "dans")) avancer(a);
    attendre_mot(a, a->i, "dans", 4);
    if (!est_mot(cour(a), "dans")) {
        free(titre_rapport);
        free(chaine_rendre(&totaux));
        noeud_liberer(el);
        return erreur(a, cour(a), grym_dupliquer("Fichier attendu : « … dans « membres.csv ». »"));
    }
    avancer(a);
    Noeud *chemin = valeur(a);
    if (!chemin) { free(titre_rapport); free(chaine_rendre(&totaux)); noeud_liberer(el); return NULL; }
    PorteeLue pl;   /* « Exporter … dans « s.csv », dans la langue du patient. » (3.158) */
    const int lu = portee_lire(a, &pl);
    if (lu < 0) { free(titre_rapport); free(chaine_rendre(&totaux)); noeud_liberer(el); noeud_liberer(chemin); return NULL; }
    if (!fin_phrase(a, 0)) {
        free(titre_rapport); free(chaine_rendre(&totaux)); noeud_liberer(el); noeud_liberer(chemin);
        if (lu) noeud_liberer(pl.x);
        return NULL;
    }
    Noeud *n = noeud_creer(P_EXPORTER, t->ligne, t->colonne, t->debut);
    n->texte = titre_rapport;
    n->texte2 = totaux.n ? chaine_rendre(&totaux) : (free(chaine_rendre(&totaux)), NULL);
    noeud_ajouter(n, el);
    noeud_ajouter(n, chemin);
    n->fin = chemin->fin;
    return lu ? portee_envelopper(n, &pl) : n;
}

/* « Envoyer un courriel à a, avec l'objet o, depuis m, et le texte t. », ou « et le texte suivant : » et son bloc
 * (§ 22.27). */
static Noeud *phrase_courriel(Analyse *a, const Jeton *t) {
    if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul n'envoie rien : envoie le courriel dans une action."));
    static const char *const FORME = "Forme attendue : « Envoyer un courriel à a, avec l'objet o, depuis m, et le texte t. »";
    a->i += 4;
    Noeud *n = noeud_creer(P_COURRIEL, t->ligne, t->colonne, t->debut);
    Noeud *x = expression(a);
    if (!x) { noeud_liberer(n); return NULL; }
    noeud_ajouter(n, x);
    if (!(cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "avec") && voir(a, 2)->type == J_ELISION
          && strcmp(voir(a, 2)->valeur, "l") == 0 && est_mot(voir(a, 3), "objet"))) {
        noeud_liberer(n);
        return erreur(a, cour(a), grym_dupliquer(FORME));
    }
    a->i += 4;
    if (!(x = expression(a))) { noeud_liberer(n); return NULL; }
    noeud_ajouter(n, x);
    if (!(cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "depuis"))) {
        noeud_liberer(n);
        return erreur(a, cour(a), grym_dupliquer(FORME));
    }
    a->i += 2;
    if (!(x = expression(a))) { noeud_liberer(n); return NULL; }
    noeud_ajouter(n, x);
    /* 3.158 : « , dans la langue du patient » avant « , et le texte suivant : » ; avec « et le texte t », à la fin */
    PorteeLue pl;
    int lu = portee_lire(a, &pl);
    if (lu < 0) { noeud_liberer(n); return NULL; }
    if (!(cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "et") && est_mot(voir(a, 2), "le") && est_mot(voir(a, 3), "texte"))) {
        noeud_liberer(n);
        if (lu) noeud_liberer(pl.x);
        return erreur(a, cour(a), grym_dupliquer(FORME));
    }
    a->i += 2;   /* « , et » : « le texte suivant : » se lit en entier ; sinon « le texte » puis la valeur */
    const int suivant = est_mot(voir(a, 2), "suivant") && voir(a, 3)->type == J_DEUX_POINTS;
    if (suivant) x = base(a);
    else { a->i += 2; x = expression(a); }
    if (!x) { noeud_liberer(n); if (lu) noeud_liberer(pl.x); return NULL; }
    noeud_ajouter(n, x);
    n->fin = x->fin;
    if (!suivant && !lu && (lu = portee_lire(a, &pl)) < 0) { noeud_liberer(n); return NULL; }
    if (!fin_phrase(a, 0)) { noeud_liberer(n); if (lu) noeud_liberer(pl.x); return NULL; }
    return lu ? portee_envelopper(n, &pl) : n;
}

/* « Dans les compteurs, « CQ » vaut 0. » crée une clé ; « devient » modifie sa valeur (§ 13.11). */
static Noeud *phrase_dans(Analyse *a, const Jeton *t) {
    size_t fe;
    Symbole *s = est_mot(voir(a, 1), "les") ? table_en(a, a->i + 2, &fe) : NULL;
    if (!s) return erreur(a, voir(a, 1), grym_dupliquer("« Dans » ouvre « Dans les tarifs, « a » vaut 1. » : une table attendue (§ 13.11)."));
    if (s->lecture_seule) return erreur(a, t, grym_dupliquer("Un compteur de boucle ne se modifie pas."));
    char *nom = a->j[a->i + 2].type == J_CROCHETS ? grym_dupliquer(a->j[a->i + 2].valeur) : cle(a, a->i + 2, fe);
    a->i = fe;
    if (cour(a)->type != J_VIRGULE) {
        free(nom);
        return erreur(a, cour(a), grym_dupliquer("Virgule attendue : « Dans les tarifs, « a » vaut 1. »"));
    }
    avancer(a);
    Noeud *k = expression_avant(a, "vaut", "devient");
    if (!k) { free(nom); return NULL; }
    if (!est_mot(cour(a), "vaut") && !est_mot(cour(a), "devient")) {
        noeud_liberer(k);
        free(nom);
        return erreur(a, cour(a), grym_dupliquer("« vaut » (une clé nouvelle) ou « devient » (une clé présente) attendu."));
    }
    const int devient = est_mot(cour(a), "devient");
    avancer(a);
    Noeud *v = valeur(a);
    if (!v) { noeud_liberer(k); free(nom); return NULL; }
    if (!fin_phrase(a, 0)) { noeud_liberer(k); noeud_liberer(v); free(nom); return NULL; }
    Noeud *tn = noeud_creer(N_NOM, t->ligne, t->colonne, t->debut);
    tn->texte = grym_dupliquer(nom);
    tn->local = s->local;
    tn->article = ART_LES;
    Noeud *e = noeud_creer(N_TABLE_ECRIRE, t->ligne, t->colonne, t->debut);
    e->forme = devient;
    noeud_ajouter(e, tn);
    noeud_ajouter(e, k);
    noeud_ajouter(e, v);
    e->fin = v->fin;
    Noeud *n = noeud_creer(P_MODIFICATION, t->ligne, t->colonne, t->debut);
    n->local = s->local;
    n->texte = nom;
    n->article = ART_LES;
    noeud_ajouter(n, e);
    n->fin = e->fin;
    return n;
}

/* « Les tarifs valent la table où « a » vaut 1 et « b » vaut 2. », « une table vide », « Les autres valent les tarifs. »,
 * « Les tarifs deviennent … », « Les tarifs perdent « a ». » (§ 13.11). NULL sans erreur si la phrase ne concerne pas une
 * table, et nom reste à l'appelant ; sinon nom est pris. d : le premier mot du nom, v : le verbe. */
static Noeud *phrase_table(Analyse *a, const Jeton *t, size_t d, size_t v, char *nom, Symbole *s) {
    const Jeton *verbe = &a->j[v];
    const int creer = est_mot(verbe, "valent"), changer = est_mot(verbe, "deviennent");
    const int gagner = est_mot(verbe, "gagnent"), perdre = est_mot(verbe, "perdent");
    const Jeton *x0 = v + 1 < a->n ? &a->j[v + 1] : verbe;
    const int litteral = v + 3 < a->n && ((est_mot(x0, "une") && est_mot(&a->j[v + 2], "table") && est_mot(&a->j[v + 3], "vide"))
                         || (est_mot(x0, "la") && est_mot(&a->j[v + 2], "table") && est_mot(&a->j[v + 3], "où")));
    size_t fe = 0;
    const int avec_les = est_mot(x0, "les");   /* « les tarifs », ou « tarifs » relu de la forme compacte */
    Symbole *copie = table_en(a, v + 1 + (size_t)avec_les, &fe);
    if (copie && !(fe < a->n && a->j[fe].type == J_POINT)) copie = NULL;
    int lue = 0;   /* « Les réglages valent le champ « x » de r en table. » : un JSON lu (3.70) ; la phrase finit par « en table » */
    if (creer || changer) {
        size_t p = v + 1;
        while (p < a->n && a->j[p].type != J_POINT && a->j[p].type != J_FIN) p++;
        lue = p >= v + 4 && p < a->n && a->j[p].type == J_POINT && est_mot(&a->j[p - 2], "en") && est_mot(&a->j[p - 1], "table");
    }
    if (!(s && s->table) && !((creer || changer) && (litteral || copie || lue))) return NULL;
    if (creer && s) return NULL;   /* « … existe déjà » : phrase_ensemble le dit */
    if (changer && !(s && s->table)) {
        Noeud *x = erreur(a, &a->j[d], s ? grym_formater("« %s » n'est pas une table : il ne devient pas une table.", nom)
                                         : grym_formater("« %s » n'existe pas. Pour le créer, écris : Les %s valent …", nom, nom));
        free(nom);
        return x;
    }
    if (s && s->lecture_seule) { free(nom); return erreur(a, &a->j[d], grym_dupliquer("Un compteur de boucle ne se modifie pas.")); }
    if (gagner) {
        Noeud *x = erreur(a, verbe, grym_formater("Une table ne gagne pas : écris « Dans les %s, … vaut … ».", nom));
        free(nom);
        return x;
    }
    a->i = v + 1;
    Noeud *valeur_n;
    if (perdre) {   /* « Les tarifs perdent « a ». » : la clé et sa valeur */
        Noeud *k = valeur(a);
        if (!k) { free(nom); return NULL; }
        Noeud *tn = noeud_creer(N_NOM, t->ligne, t->colonne, t->debut);
        tn->texte = grym_dupliquer(nom);
        tn->local = s->local;
        tn->article = ART_LES;
        valeur_n = noeud_creer(N_TABLE_ECRIRE, t->ligne, t->colonne, t->debut);
        valeur_n->forme = 2;
        noeud_ajouter(valeur_n, tn);
        noeud_ajouter(valeur_n, k);
        valeur_n->fin = k->fin;
    } else if (lue && !litteral) {   /* « … en table » (3.70) : la conversion, lue à l'exécution */
        valeur_n = expression(a);
        if (!valeur_n) { free(nom); return NULL; }
        if (valeur_n->type != N_CONVERSION || valeur_n->entier != 16) {
            Noeud *x = erreur_a(a, valeur_n->ligne, valeur_n->colonne,
                                grym_formater("« %s » est une table : « … en table » lit un JSON entier.", nom));
            noeud_liberer(valeur_n);
            free(nom);
            return x;
        }
    } else if (copie) {   /* « Les autres valent les tarifs. » : une copie */
        if (!avec_les) a->i--;   /* nom_ensemble saute un « les » */
        valeur_n = nom_ensemble(a);
        if (!valeur_n) { free(nom); return NULL; }
    } else if (!litteral) {
        Noeud *x = erreur(a, x0, grym_formater("« %s » est une table : « une table vide » ou « la table où … vaut … ».", nom));
        free(nom);
        return x;
    } else {
        valeur_n = noeud_creer(N_TABLE, x0->ligne, x0->colonne, x0->debut);
        valeur_n->texte = grym_dupliquer(nom);
        if (est_mot(x0, "une")) {
            valeur_n->fin = fin_jeton(&a->j[v + 3]);
            a->i += 3;
        } else {
            a->i += 3;   /* la table où */
            for (;;) {
                Noeud *k = expression_avant(a, "vaut", NULL);
                if (!k) { noeud_liberer(valeur_n); free(nom); return NULL; }
                if (!est_mot(cour(a), "vaut")) {
                    noeud_liberer(k);
                    noeud_liberer(valeur_n);
                    free(nom);
                    return erreur(a, cour(a), grym_dupliquer("« vaut » attendu : « la table où « a » vaut 1 et « b » vaut 2 »."));
                }
                avancer(a);
                Noeud *y = expression(a);
                if (!y) { noeud_liberer(k); noeud_liberer(valeur_n); free(nom); return NULL; }
                noeud_ajouter(valeur_n, k);
                noeud_ajouter(valeur_n, y);
                valeur_n->fin = y->fin;
                if (cour(a)->type == J_VIRGULE || est_mot(cour(a), "et")) { avancer(a); continue; }
                break;
            }
        }
    }
    if (!fin_phrase(a, 0)) { noeud_liberer(valeur_n); free(nom); return NULL; }
    int local = -1;
    if (creer) {
        portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
        Symbole *ns = &a->portee->s[a->portee->n - 1];
        ns->table = 1;
        if (a->formule) ns->local = local = a->nb_locaux++;
    } else local = s->local;
    Noeud *n = noeud_creer(creer ? P_CREATION : P_MODIFICATION, t->ligne, t->colonne, t->debut);
    n->local = local;
    n->texte = nom;
    n->article = ART_LES;
    noeud_ajouter(n, valeur_n);
    n->fin = valeur_n->fin;
    return n;
}

/* Phrases d'un ensemble (§ 13.9) : « Les couleurs valent « rouge » et « vert ». », « Les élus valent un ensemble
 * vide. », « Les élus deviennent les inscrits. », « Les élus gagnent m. », « Les élus perdent m. ». NULL sans erreur
 * si la phrase n'en est pas une (un champ multiple, § 16.13). */
static Noeud *phrase_ensemble(Analyse *a, const Jeton *t) {
    size_t d = a->i + 1, v = d;
    if (v < a->n && a->j[v].type == J_CROCHETS) v++;
    else while (v < a->n && mot_de_nom(a, v) && !est_mot(&a->j[v], "valent") && !est_mot(&a->j[v], "deviennent")
                && !est_mot(&a->j[v], "gagnent") && !est_mot(&a->j[v], "perdent")) v++;
    if (v == d || v >= a->n) return NULL;
    const Jeton *verbe = &a->j[v];
    int creer = est_mot(verbe, "valent"), changer = est_mot(verbe, "deviennent");
    int gagner = est_mot(verbe, "gagnent"), perdre = est_mot(verbe, "perdent");
    if (!creer && !changer && !gagner && !perdre) return NULL;
    char *nom = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, v);
    Symbole *s = visible(a, nom);
    {
        const size_t avant = a->i;
        Noeud *tb = phrase_table(a, t, d, v, nom, s);   /* § 13.11 ; prend nom s'il traite la phrase */
        if (tb || a->echec) return tb;
        a->i = avant;
    }
    if ((gagner || perdre) && !(s && s->ensemble)) { free(nom); return NULL; }   /* un champ multiple */
    if (creer && s) {
        Noeud *x = erreur(a, &a->j[d], grym_formater("« %s » existe déjà (ligne %d). Pour le modifier, écris : Les %s "
                                                     "deviennent …", nom, s->ligne_decl, nom));
        free(nom);
        return x;
    }
    if (changer && !(s && s->ensemble)) {
        Noeud *x = erreur(a, &a->j[d], s ? grym_formater("« %s » n'est pas un ensemble.", nom)
                                         : grym_formater("« %s » n'existe pas. Pour le créer, écris : Les %s valent …", nom, nom));
        free(nom);
        return x;
    }
    if ((changer || gagner || perdre) && s->lecture_seule) {
        free(nom);
        return erreur(a, &a->j[d], grym_dupliquer("Un compteur de boucle ne se modifie pas."));
    }
    a->i = v + 1;
    Noeud *valeur_n = NULL;
    int devient_liste = 0;   /* la valeur est une liste (§ 13.10) */
    if (gagner || perdre) {
        Noeud *x = valeur(a);
        if (!x) { free(nom); return NULL; }
        Noeud *ens = noeud_creer(N_NOM, t->ligne, t->colonne, t->debut);
        ens->texte = grym_dupliquer(nom);
        ens->local = s->local;
        ens->article = ART_LES;
        valeur_n = noeud_creer(N_AJOUT, t->ligne, t->colonne, t->debut);
        valeur_n->op = gagner ? 'g' : 'p';
        noeud_ajouter(valeur_n, ens);
        noeud_ajouter(valeur_n, x);
        valeur_n->fin = x->fin;
    } else if (est_mot(cour(a), "un") && est_mot(voir(a, 1), "ensemble") && est_mot(voir(a, 2), "vide")) {
        if (changer && s->liste) {
            Noeud *x = erreur(a, cour(a), grym_formater("« %s » est une liste : « une liste vide ».", nom));
            free(nom);
            return x;
        }
        valeur_n = noeud_creer(N_ENSEMBLE, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
        valeur_n->fin = fin_jeton(voir(a, 2));
        a->i += 3;
    } else if (est_mot(cour(a), "une") && est_mot(voir(a, 1), "liste") && est_mot(voir(a, 2), "vide")) {
        if (changer && !s->liste) {   /* « une liste vide » (§ 13.10) */
            Noeud *x = erreur(a, cour(a), grym_formater("« %s » est un ensemble : il ne devient pas une liste.", nom));
            free(nom);
            return x;
        }
        valeur_n = noeud_creer(N_ENSEMBLE, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
        valeur_n->forme = 1;
        valeur_n->fin = fin_jeton(voir(a, 2));
        a->i += 3;
    } else if (est_mot(cour(a), "les") && est_mot(voir(a, 1), "mots") && (de_ou_d(voir(a, 2)) || est_mot(voir(a, 2), "du"))
               && !ensemble_en(a, a->i + 1, &(size_t){0})) {
        /* « Les morceaux valent les mots de t. » : une liste (§ 13.10, 2.81) */
        if (changer && !s->liste) {
            Noeud *x = erreur(a, cour(a), grym_formater("« %s » est un ensemble : il ne devient pas une liste.", nom));
            free(nom);
            return x;
        }
        const Jeton *tl = cour(a);
        a->i += 2;
        Noeud *texte = mots_de(a);
        if (!texte) { free(nom); return NULL; }
        valeur_n = noeud_creer(N_MOTS, tl->ligne, tl->colonne, tl->debut);
        noeud_ajouter(valeur_n, texte);
        valeur_n->fin = texte->fin;
        devient_liste = 1;
    } else if (est_mot(cour(a), "les") && est_mot(voir(a, 1), "éléments") && est_mot(voir(a, 2), "du")
               && est_mot(voir(a, 3), "champ") && voir(a, 4)->type == J_TEXTE) {
        /* « Les réservations valent les éléments du champ « collection » de r. » (§ 13.10, 2.60) */
        if (changer && !s->liste) {
            Noeud *x = erreur(a, cour(a), grym_formater("« %s » est un ensemble : il ne devient pas une liste.", nom));
            free(nom);
            return x;
        }
        const Jeton *tl = cour(a), *du = voir(a, 2);
        a->i += 3;
        a->article_force = ART_LE;
        a->jeton_force = du;
        Noeud *x = base(a);
        a->article_force = ART_AUCUN;
        if (!x) { free(nom); return NULL; }
        if (x->type != N_CHAMP_JSON) {
            noeud_liberer(x);
            free(nom);
            return erreur(a, tl, grym_dupliquer("« les éléments du champ « … » de r »."));
        }
        x->type = N_JSON_LISTE;
        x->forme = 0;
        x->ligne = tl->ligne;
        x->colonne = tl->colonne;
        x->debut = tl->debut;
        valeur_n = x;
        devient_liste = 1;
    } else {
        /* des éléments, séparés par des virgules et un « et » ; un seul ensemble : sa copie ; « la liste » d'abord, une
         * liste (§ 13.10) */
        int ecrit_liste = 0;
        if (est_mot(cour(a), "la") && est_mot(voir(a, 1), "liste") && !visible(a, "liste")) {
            if (changer && !s->liste) {
                Noeud *x = erreur(a, cour(a), grym_formater("« %s » est un ensemble : il ne devient pas une liste.", nom));
                free(nom);
                return x;
            }
            ecrit_liste = 1;
            a->i += 2;
        }
        valeur_n = noeud_creer(N_ENSEMBLE, cour(a)->ligne, cour(a)->colonne, cour(a)->debut);
        valeur_n->forme = ecrit_liste || (changer && s->liste);
        for (;;) {
            Noeud *x;
            const Jeton *apres = voir(a, 1);
            if ((est_mot(cour(a), "vrai") || est_mot(cour(a), "faux"))   /* « Les réponses valent vrai, faux et vrai. » */
                && (apres->type == J_VIRGULE || apres->type == J_POINT || est_mot(apres, "et"))) {
                x = feuille(N_BOOLEEN, cour(a));
                avancer(a);
            } else x = expression(a);
            if (!x) { noeud_liberer(valeur_n); free(nom); return NULL; }
            noeud_ajouter(valeur_n, x);
            valeur_n->fin = x->fin;
            if (cour(a)->type == J_VIRGULE || est_mot(cour(a), "et")) { avancer(a); continue; }
            break;
        }
        Symbole *seul = valeur_n->nb_enfants == 1 && valeur_n->enfants[0]->type == N_NOM ? visible(a, valeur_n->enfants[0]->texte) : NULL;
        if (seul && !seul->ensemble && seul->sorte == S_VARIABLE && seul->rend_liste)
            /* 3.72 : « Les sorties deviennent la récolte. », où la récolte a reçu la liste que rend une action : elle entre
             * comme un seul élément (§ 13.10), ce qu'on veut rarement. Un avertissement, rien de refusé. */
        {
            const Article ar = valeur_n->enfants[0]->article;
            const char *le = ar == ART_LA ? "la " : ar == ART_L ? "l'" : "le ";
            avertir(a, valeur_n->enfants[0]->ligne, valeur_n->enfants[0]->colonne,
                    grym_formater("« %s%s » contient une liste, rendue par une action : rangée ainsi, elle compte pour un seul "
                                  "élément des %s. Pour ses éléments : « %s%s en liste ».",
                                  le, valeur_n->enfants[0]->texte, nom, le, valeur_n->enfants[0]->texte));
        }
        if (seul && seul->ensemble && !ecrit_liste) {   /* « Les autres valent les couleurs. » : une copie */
            if (changer && seul->liste != s->liste) {
                Noeud *x = erreur_a(a, valeur_n->enfants[0]->ligne, valeur_n->enfants[0]->colonne, grym_formater("« %s » est %s et « %s » %s : l'un ne devient pas l'autre.",
                                  nom, s->liste ? "une liste" : "un ensemble", valeur_n->enfants[0]->texte,
                                  seul->liste ? "une liste" : "un ensemble"));
                noeud_liberer(valeur_n);
                free(nom);
                return x;
            }
            devient_liste = seul->liste;
            valeur_n->enfants[0]->article = ART_LES;
            Noeud *x = valeur_n->enfants[0];
            valeur_n->nb_enfants = 0;
            noeud_liberer(valeur_n);
            valeur_n = x;
        } else if (valeur_n->nb_enfants == 1 && !ecrit_liste
                   && (valeur_n->enfants[0]->type == N_WSJTX || valeur_n->enfants[0]->type == N_TABLE_LISTE
                       || valeur_n->enfants[0]->type == N_TRI || valeur_n->enfants[0]->type == N_LIGNES
                       || (valeur_n->enfants[0]->type == N_RANG && valeur_n->enfants[0]->forme >= 4)   /* une tranche (3.48) */
                       || valeur_n->enfants[0]->type == N_DOCUMENTS_SORTIS
                       || (valeur_n->enfants[0]->type == N_CONVERSION && valeur_n->enfants[0]->entier == 17)   /* « … en liste » (3.70) */
                       || (valeur_n->enfants[0]->type == N_EXTRAIRE && valeur_n->enfants[0]->forme == 10))) {
            /* « Les décodages valent les décodages WSJT. », « les morceaux de t séparés par « ; » » : la liste elle-même
             * (§ 13.10, 2.88, § 4.6) */
            if (changer && !s->liste) {
                Noeud *x = erreur_a(a, valeur_n->enfants[0]->ligne, valeur_n->enfants[0]->colonne,
                                   grym_formater("« %s » est un ensemble : il ne devient pas une liste.", nom));
                noeud_liberer(valeur_n);
                free(nom);
                return x;
            }
            Noeud *x = valeur_n->enfants[0];
            valeur_n->nb_enfants = 0;
            noeud_liberer(valeur_n);
            valeur_n = x;
            devient_liste = 1;
        } else if (valeur_n->forme == 1) devient_liste = 1;
    }
    if (!fin_phrase(a, 0)) { noeud_liberer(valeur_n); free(nom); return NULL; }
    int local = -1;
    if (creer) {
        portee_declarer(a->portee, nom, GENRE_LIBRE, t->ligne);
        Symbole *ns = &a->portee->s[a->portee->n - 1];
        ns->ensemble = 1;
        ns->liste = devient_liste || (valeur_n->type == N_ENSEMBLE && valeur_n->forme == 1);
        if (a->formule) ns->local = local = a->nb_locaux++;
    } else local = s->local;
    Noeud *n = noeud_creer(creer ? P_CREATION : P_MODIFICATION, t->ligne, t->colonne, t->debut);
    n->local = local;
    n->texte = nom;
    n->article = ART_LES;
    noeud_ajouter(n, valeur_n);
    n->fin = valeur_n->fin;
    return n;
}

/* « Exemple : le carré de 7 vaut 49. » (§ 9.6) : au premier niveau ; l'expression se lit comme dans un calcul
 * (pure, sans les variables du programme), et ne s'évalue qu'avec « grym exemples ». */
/* « Scénario « une relance se crée » : » et son bloc (§ 9.7) : une action sans paramètre, ses noms à elle ; les variables
 * du programme y sont invisibles, puisque « grym scenarios » n'exécute pas le programme. */
static Noeud *scenario(Analyse *a, const Jeton *t, int colonne) {
    if (a->formule || t->colonne != 1)
        return erreur(a, t, grym_dupliquer("Un scénario se place au premier niveau du fichier, hors d'une formule."));
    const Jeton *titre = voir(a, 1);
    for (size_t q = 0; q < a->nb_scenarios; q++)
        if (strcmp(a->scenarios[q], titre->valeur) == 0)
            return erreur(a, titre, grym_formater("Le scénario « %s » existe déjà : chacun a son titre.", titre->valeur));
    Noeud *params = noeud_creer(N_BLOC, t->ligne, t->colonne, t->debut);
    Contexte ctx = entrer_formule(a, 2, params);
    a->scenario = 1;
    a->i += 3;
    Noeud *corps = corps_en_bloc(a, &a->j[a->i - 1], colonne);
    a->scenario = 0;
    const int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    if (!corps) { noeud_liberer(params); return NULL; }
    noeud_liberer(params);
    const char **s = grym_allouer((a->nb_scenarios + 1) * sizeof *s);
    if (a->nb_scenarios) memcpy(s, a->scenarios, a->nb_scenarios * sizeof *s);
    free(a->scenarios);
    a->scenarios = s;
    a->scenarios[a->nb_scenarios++] = titre->valeur;   /* le jeton vit autant que l'analyse */
    Noeud *n = noeud_creer(P_SCENARIO, t->ligne, t->colonne, t->debut);
    n->texte = grym_dupliquer(titre->valeur);
    n->entier = locaux;
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

/* Un geste d'un scénario (3.08) : « On écrit « Ana » dans le nom de l'écran de saisie. », « On choisit « Suisse » dans le
 * pays de l'écran de saisie. », « On choisit le p dans l'écran de saisie. », « On clique sur « OK » dans l'écran de
 * saisie. », « On ferme l'écran de saisie. » Préparé avant « Ouvrir », joué par l'écran simulé. */
/* « On choisit l'allemand dans le choix de langue de l'écran d'accueil. » (3.143, conception 7, § 9.2) : un P_GESTE de forme
 * 21, texte : le nom de la langue. Une langue que l'application parle, un écran qui a un choix de langue. */
static Noeud *geste_langue(Analyse *a, const Jeton *t) {
    const Jeton *tl = voir(a, 3);
    Langue l = tl->type == J_MOT ? langue_par_nom(tl->valeur) : LANGUE_AUCUNE;
    if (l != LANGUE_AUCUNE && strcmp(langue_nom(l), tl->valeur) != 0) l = LANGUE_AUCUNE;   /* les noms, pas les codes */
    if (l == LANGUE_AUCUNE)
        return erreur(a, tl, grym_formater("« %s » n'est pas une langue connue (français, allemand, italien ou anglais).", tl->valeur));
    int parlee = 0;
    for (int k = 0; k < a->nb_langues_parlees; k++) parlee |= a->langues_parlees[k] == l;
    if (!parlee) {
        if (!a->langues_declarees)
            return erreur(a, t, grym_dupliquer("« un choix de langue » demande « L'application parle … » en tête du programme."));
        Chaine noms = {0};
        for (int k = 0; k < a->nb_langues_parlees; k++) {
            if (k) chaine_ajouter(&noms, k == a->nb_langues_parlees - 1 ? " et " : ", ");
            chaine_ajouter(&noms, langue_nom(a->langues_parlees[k]));
        }
        char *liste = chaine_rendre(&noms);
        Noeud *x = erreur(a, tl, grym_formater("L'application ne parle pas %s : elle parle %s.", langue_nom(l), liste));
        free(liste);
        return x;
    }
    a->i += 10;   /* on choisit l' allemand dans le choix de langue de */
    size_t f;
    char *nom = NULL;
    EcranConnu *e = ecran_nomme(a, a->i, &f, &nom);
    if (!e) { free(nom); return NULL; }
    if (!e->choix_langue) {
        Noeud *x = erreur(a, t, grym_formater("L'écran %s n'a pas de choix de langue.", nom));
        free(nom);
        return x;
    }
    Noeud *n = noeud_creer(P_GESTE, t->ligne, t->colonne, t->debut);
    n->forme = 22;
    n->texte = grym_dupliquer(langue_nom(l));
    n->texte3 = nom;
    a->i = f;
    if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

static Noeud *geste(Analyse *a, const Jeton *t) {
    if (!a->scenario) return erreur(a, t, grym_dupliquer("Un geste (« On clique sur … ») s'écrit dans un scénario (§ 9.7)."));
    const Jeton *verbe = voir(a, 1);
    const int creneau = est_mot(verbe, "choisit") && est_mot(voir(a, 2), "le") && est_mot(voir(a, 3), "créneau");
    const int echec = est_mot(verbe, "voit") && est_mot(voir(a, 3), "échec");
    /* « On déplace X de l'image clé 12 à l'image clé 40 dans l'écran E. » (3.151) : « de l'image clé » avant la fin */
    int de_cle = 0;
    if (est_mot(verbe, "déplace"))
        for (size_t q = a->i + 2; q + 3 < a->n && a->j[q].type != J_POINT && a->j[q].type != J_FIN && !de_cle; q++)
            de_cle = est_mot(&a->j[q], "de") && a->j[q + 1].type == J_ELISION && strcmp(a->j[q + 1].valeur, "l") == 0
                  && est_mot(&a->j[q + 2], "image") && est_mot(&a->j[q + 3], "clé");
    const int forme = creneau ? 7 : est_mot(verbe, "est") ? 10 : de_cle ? 21 : est_mot(verbe, "déplace") ? 8 : est_mot(verbe, "retaille") ? 19 : est_mot(verbe, "fond") ? 20 : echec ? 13 : est_mot(verbe, "voit") ? 9
                    : est_mot(verbe, "attend") ? 11 : est_mot(verbe, "rallume") ? 12 : est_mot(verbe, "dépose") ? 14
                    : est_mot(verbe, "annule") ? 16 : est_mot(verbe, "refait") ? 17   /* 3.67 ; 15 est pris par la machine */
                    : est_mot(verbe, "écrit") ? 1
                    : est_mot(verbe, "choisit") ? 2 : est_mot(verbe, "clique") ? 3 : est_mot(verbe, "ferme") ? 4
                    : est_mot(verbe, "confirme") ? 5 : 6;
    if (forme == 2 && (voir(a, 2)->type == J_ELISION || est_mot(voir(a, 2), "le")) && est_mot(voir(a, 4), "dans")
        && est_mot(voir(a, 5), "le") && est_mot(voir(a, 6), "choix") && est_mot(voir(a, 7), "de") && est_mot(voir(a, 8), "langue")
        && est_mot(voir(a, 9), "de"))
        return geste_langue(a, t);
    Noeud *n = noeud_creer(P_GESTE, t->ligne, t->colonne, t->debut);
    n->forme = forme;
    a->i += 2;
    if (forme == 10) {   /* « On est le 15.03.2027. » (3.21) : la date du jour, pour la suite du scénario */
        if (!est_mot(cour(a), "le")) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« On est le 15.03.2027. » attendu : la date du jour du scénario."));
        }
        avancer(a);
        arrets(a, "à", NULL);
        Noeud *d = valeur(a);
        arrets(a, NULL, NULL);
        if (!d) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, d);
        if (est_mot(cour(a), "à")) {   /* « On est le 15.03.2027 à 6:00. » (3.52) : l'heure aussi */
            avancer(a);
            Noeud *h = valeur(a);
            if (!h) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, h);
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 11 || forme == 12) {
        /* « On attend jusqu'au 15.03.2027 à 7:05. », « On rallume l'ordinateur le 19.03.2027 à 9:00. » (3.52) : le temps
         * du scénario avance, et les échéances dues se jouent */
        const int attend = forme == 11;
        const int juste = attend ? cour(a)->type == J_ELISION && strcmp(cour(a)->valeur, "jusqu") == 0 && est_mot(voir(a, 1), "au")
                                 : cour(a)->type == J_ELISION && strcmp(cour(a)->valeur, "l") == 0 && est_mot(voir(a, 1), "ordinateur")
                                   && est_mot(voir(a, 2), "le");
        if (!juste) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer(attend
                ? "« On attend jusqu'au 15.03.2027 à 7:05. » attendu : le jour et l'heure où l'attente s'arrête."
                : "« On rallume l'ordinateur le 19.03.2027 à 9:00. » attendu : le jour et l'heure où il se rallume."));
        }
        a->i += attend ? 2 : 3;
        Noeud *d = expression_avant(a, "à", NULL);
        if (!d) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, d);
        if (!est_mot(cour(a), "à")) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer(attend ? "« à 7:05 » attendu : l'heure où l'attente s'arrête."
                                                            : "« à 9:00 » attendu : l'heure où l'ordinateur se rallume."));
        }
        avancer(a);
        Noeud *h = valeur(a);
        if (!h) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, h);
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 14) {   /* « On dépose le fichier « essais/court.wav » dans « à traiter ». » (3.54) : l'arrivée, jouée tout de
                            suite, sans toucher au disque ; le dossier doit être celui d'une échéance (vérifié à la compilation) */
        const Jeton *x[5] = { cour(a), voir(a, 1), voir(a, 2), voir(a, 3), voir(a, 4) };
        const int juste[5] = { est_mot(x[0], "le"), est_mot(x[1], "fichier"), x[2]->type == J_TEXTE, est_mot(x[3], "dans"),
                               x[4]->type == J_TEXTE && x[4]->valeur && *x[4]->valeur };
        for (int q = 0; q < 5; q++)
            if (!juste[q]) {
                noeud_liberer(n);
                return erreur(a, x[q], grym_dupliquer("« On dépose le fichier « essais/court.wav » dans « à traiter ». » attendu : "
                                                      "le fichier et le dossier, entre guillemets."));
            }
        n->texte = grym_dupliquer(x[2]->valeur);
        n->texte3 = echeance_dossier_normal(x[4]->valeur);
        a->i += 5;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 13) {   /* « On voit l'échec « … ». » (3.52) : l'échec attendu de l'échéance que le geste précédent a jouée */
        if (voir(a, 2)->type != J_TEXTE) {
            noeud_liberer(n);
            return erreur(a, voir(a, 2), grym_dupliquer("« On voit l'échec « … ». » attendu : le texte que l'échec doit contenir."));
        }
        n->texte = grym_dupliquer(voir(a, 2)->valeur);
        a->i += 3;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 20) {
        /* la ligne de temps (3.124, § 22.31) : « On fond X de N images en entrée et de M en sortie dans l'écran E. » ; les
           deux nombres sont des expressions ; « images » (ou « image ») peut suivre chacun */
        static const char *const attendu = "« de 30 images en entrée et de 0 en sortie » attendu : les deux fondus de l'objet.";
        Noeud *x = expression_avant(a, "de", "dans");
        if (!x) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        for (int r = 0; r < 2; r++) {
            if (r == 1) {
                if (!est_mot(cour(a), "et") || !est_mot(voir(a, 1), "de")) {
                    noeud_liberer(n);
                    return erreur(a, cour(a), grym_dupliquer("« et de 0 en sortie » attendu : le fondu de sortie."));
                }
                avancer(a);
            }
            if (!est_mot(cour(a), "de")) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer(attendu)); }
            avancer(a);
            arrets(a, "images", "image");
            a->arrets[a->nb_arrets++] = "en";
            Noeud *v = expression(a);
            arrets(a, NULL, NULL);
            if (!v) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, v);
            if (est_mot(cour(a), "images") || est_mot(cour(a), "image")) avancer(a);
            if (!est_mot(cour(a), "en") || !est_mot(voir(a, 1), r == 0 ? "entrée" : "sortie")) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer(r == 0 ? "« en entrée » attendu : « de 30 images en entrée et de 0 en sortie »."
                                                                : "« en sortie » attendu : « de 30 images en entrée et de 0 en sortie »."));
            }
            a->i += 2;
        }
        if (!est_mot(cour(a), "dans")) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("« dans l'écran … » attendu.")); }
        avancer(a);
        size_t ff;
        char *nomf = NULL;
        EcranConnu *ef = ecran_nomme(a, a->i, &ff, &nomf);
        if (!ef) { free(nomf); noeud_liberer(n); return NULL; }
        n->texte3 = nomf;
        a->i = ff;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 21) {
        /* une image clé (3.151, § 22.31) : « On déplace X de l'image clé 12 à l'image clé 40 dans l'écran E. » ; les deux
           images sont des expressions */
        static const char *const attendu = "« de l'image clé 12 à l'image clé 40 » attendu : la clé tirée, et là où on la lâche.";
        Noeud *x = expression_avant(a, "de", "dans");
        if (!x) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        for (int r = 0; r < 2; r++) {
            if (!est_mot(cour(a), r == 0 ? "de" : "à") || voir(a, 1)->type != J_ELISION || strcmp(voir(a, 1)->valeur, "l") != 0
                || !est_mot(voir(a, 2), "image") || !est_mot(voir(a, 3), "clé")) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer(attendu));
            }
            a->i += 4;
            Noeud *v = expression_avant(a, r == 0 ? "à" : "dans", NULL);
            if (!v) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, v);
        }
        if (!est_mot(cour(a), "dans")) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("« dans l'écran … » attendu.")); }
        avancer(a);
        size_t ff;
        char *nomf = NULL;
        EcranConnu *ef = ecran_nomme(a, a->i, &ff, &nomf);
        if (!ef) { free(nomf); noeud_liberer(n); return NULL; }
        n->texte3 = nomf;
        a->i = ff;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 7 || forme == 8 || forme == 19) {   /* « le créneau du D à H », « X au D à H », puis « dans l'écran E » (3.12) */
        if (forme == 8 || forme == 19) {
            Noeud *x = expression_avant(a, "au", "à");
            if (!x) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, x);
            /* « à l'image » : la ligne de temps, sauf si « image » est un nom du programme (une date nommée ainsi, pour
               un agenda : la phrase garde alors son sens d'avant la 3.69) */
            const int image = est_mot(cour(a), "à") && voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "image")
                              && (forme == 19 || !visible(a, "image"));
            if (forme == 19 && !image) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("« à l'image 10 pour 50 images » attendu : le début et la durée du plan retaillé."));
            }
            if (image) {
                /* la ligne de temps (3.69, § 22.31) : « On déplace X à l'image D de la piste P dans l'écran E. » (18) ;
                   « On retaille X à l'image D pour N images dans l'écran E. » (19) */
                a->i += 3;
                Noeud *deb = expression_avant(a, forme == 19 ? "pour" : "de", NULL);
                if (!deb) { noeud_liberer(n); return NULL; }
                noeud_ajouter(n, deb);
                Noeud *second = NULL;
                if (forme == 19) {
                    if (!est_mot(cour(a), "pour")) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("« pour 50 images » attendu : la durée.")); }
                    avancer(a);
                    second = expression_avant(a, "images", "image");
                    if (!second) { noeud_liberer(n); return NULL; }
                    noeud_ajouter(n, second);
                    if (!est_mot(cour(a), "images") && !est_mot(cour(a), "image")) {
                        noeud_liberer(n);
                        return erreur(a, cour(a), grym_dupliquer("« images » attendu : « pour 50 images »."));
                    }
                    avancer(a);
                } else {
                    if (!est_mot(cour(a), "de") || !est_mot(voir(a, 1), "la") || !est_mot(voir(a, 2), "piste")) {
                        noeud_liberer(n);
                        return erreur(a, cour(a), grym_dupliquer("« de la piste 2 » attendu : la piste où l'on dépose."));
                    }
                    a->i += 3;
                    second = expression_avant(a, "dans", NULL);
                    if (!second) { noeud_liberer(n); return NULL; }
                    noeud_ajouter(n, second);
                    n->forme = 18;
                }
                if (!est_mot(cour(a), "dans")) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("« dans l'écran … » attendu.")); }
                avancer(a);
                size_t ft;
                char *nomt = NULL;
                EcranConnu *et = ecran_nomme(a, a->i, &ft, &nomt);
                if (!et) { free(nomt); noeud_liberer(n); return NULL; }
                n->texte3 = nomt;
                a->i = ft;
                if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
                n->fin = fin_jeton(&a->j[a->i - 1]);
                return n;
            }
            if (!est_mot(cour(a), "au") && !est_mot(cour(a), "à")) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("« au 05.11.2026 à 14:15 » attendu : où l'on dépose l'objet."));
            }
        } else {
            a->i += 2;   /* « le créneau » */
            if (!est_mot(cour(a), "du") && !de_ou_d(cour(a))) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("« du 05.11.2026 à 10:30 » attendu : le jour et l'heure du créneau."));
            }
        }
        avancer(a);   /* « au », « à », « du », « de » */
        Noeud *d = expression_avant(a, "à", NULL);
        if (!d) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, d);
        if (!est_mot(cour(a), "à")) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("« à 10:30 » attendu : l'heure.")); }
        avancer(a);
        Noeud *h = expression_avant(a, "dans", NULL);
        if (!h) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, h);
        if (!est_mot(cour(a), "dans")) { noeud_liberer(n); return erreur(a, cour(a), grym_dupliquer("« dans l'écran … » attendu.")); }
        avancer(a);
        size_t f;
        char *nom = NULL;
        EcranConnu *e = ecran_nomme(a, a->i, &f, &nom);
        if (!e) { free(nom); noeud_liberer(n); return NULL; }
        n->texte3 = nom;
        a->i = f;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 9) {   /* « On voit l'erreur « … » dans l'écran E. » (3.19) : le refus attendu du geste qui précède */
        if (voir(a, 2)->type != J_TEXTE || !est_mot(voir(a, 3), "dans")) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« On voit l'erreur « … » dans l'écran … » attendu."));
        }
        n->texte = grym_dupliquer(voir(a, 2)->valeur);
        a->i += 4;
        size_t fe;
        char *ne = NULL;
        EcranConnu *ec = ecran_nomme(a, a->i, &fe, &ne);
        if (!ec) { free(ne); noeud_liberer(n); return NULL; }
        n->texte3 = ne;
        a->i = fe;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 16 || forme == 17) {   /* « On annule dans l'écran E. », « On refait dans l'écran E. » (3.67) */
        avancer(a);   /* « dans » */
        size_t fe;
        char *ne = NULL;
        EcranConnu *ec = ecran_nomme(a, a->i, &fe, &ne);
        if (!ec) { free(ne); noeud_liberer(n); return NULL; }
        n->texte3 = ne;
        a->i = fe;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme >= 5) {   /* « On confirme. », « On renonce. » : la réponse à la question du clic qui précède (3.09) */
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (forme == 3) {   /* « sur « B » dans l'écran E » */
        if (!est_mot(cour(a), "sur") || voir(a, 1)->type != J_TEXTE || !est_mot(voir(a, 2), "dans")) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« On clique sur « Enregistrer » dans l'écran … » attendu."));
        }
        n->texte = grym_dupliquer(voir(a, 1)->valeur);
        a->i += 3;
    } else if (forme == 1 || forme == 2) {   /* la valeur, jusqu'à « dans » */
        Noeud *v = expression_avant(a, "dans", NULL);
        if (!v) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, v);
        if (!est_mot(cour(a), "dans")) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("« dans le nom de l'écran … » attendu."));
        }
        avancer(a);
        if (!(cour(a)->type == J_ELISION && est_mot(voir(a, 1), "écran"))) {   /* une zone : « le nom de l'écran … » */
            const Article art = article_de(cour(a));
            if (art != ART_LE && art != ART_LA && art != ART_L && art != ART_IMPLICITE) {   /* implicite : la forme compacte */
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("La zone s'écrit avec son article : « dans le nom de l'écran … »."));
            }
            n->article = art;
            avancer(a);
            size_t d = a->i, f = d;
            while (f + 2 < a->n && !(est_mot(&a->j[f], "de") && a->j[f + 1].type == J_ELISION && est_mot(&a->j[f + 2], "écran"))) f++;
            if (f == d || f + 2 >= a->n) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("« de l'écran … » attendu après la zone."));
            }
            n->texte = a->j[d].type == J_CROCHETS && f == d + 1 ? grym_dupliquer(a->j[d].valeur) : cle(a, d, f);
            a->i = f + 1;
        } else if (forme == 1) {
            noeud_liberer(n);
            return erreur(a, cour(a), grym_dupliquer("On écrit dans une zone : « dans le nom de l'écran … »."));
        }
    }
    size_t f;
    char *nom = NULL;
    EcranConnu *e = ecran_nomme(a, a->i, &f, &nom);
    if (!e) { free(nom); noeud_liberer(n); return NULL; }
    if (forme == 3) {   /* le bouton existe-t-il ? */
        int vu = 0;
        for (size_t k = 0; k < e->nb_boutons && !vu; k++) vu = strcmp(e->boutons[k], n->texte) == 0;
        if (!vu) {
            Noeud *x = erreur(a, voir(a, -1), grym_formater("« %s » n'est pas un bouton de l'écran %s.", n->texte, nom));
            free(nom);
            noeud_liberer(n);
            return x;
        }
    }
    n->texte3 = nom;
    a->i = f;
    if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

static Noeud *exemple(Analyse *a, const Jeton *t) {
    if (a->formule || t->colonne != 1)
        return erreur(a, t, grym_dupliquer("Un exemple se place au premier niveau du fichier, hors d'une formule."));
    a->i += 2;
    int formule = a->formule;
    size_t barriere = a->barriere;
    a->formule = 1;
    a->barriere = a->portee->n;
    arrets(a, "vaut", NULL);
    Noeud *x = valeur(a);
    arrets(a, NULL, NULL);
    Noeud *y = NULL;
    if (x) {
        attendre_mot(a, a->i, "vaut", 4);
        if (!est_mot(cour(a), "vaut")) {
            erreur(a, cour(a), grym_dupliquer("Un exemple dit ce que vaut une expression : « Exemple : le carré de 7 vaut 49. »"));
        } else {
            avancer(a);
            y = valeur(a);
        }
    }
    a->formule = formule;
    a->barriere = barriere;
    if (!x || !y || !fin_phrase(a, 0)) { noeud_liberer(x); noeud_liberer(y); return NULL; }
    Noeud *n = noeud_creer(P_EXEMPLE, t->ligne, t->colonne, t->debut);
    noeud_ajouter(n, x);
    noeud_ajouter(n, y);
    n->fin = y->fin;
    return n;
}

/* ---------------------------------------------------------------- */
/* XML déclaré (2.46)                                               */
/* ---------------------------------------------------------------- */

/* Un nom d'élément ou d'attribut XML : une lettre, « _ » ou un caractère non ASCII d'abord, puis aussi chiffres, « - »,
 * « . », « : ». */
static int nom_xml_valide(const char *n) {
    if (!n || !*n) return 0;
    const unsigned char *p = (const unsigned char *)n;
    if (!(isalpha(*p) || *p == '_' || *p >= 0x80)) return 0;
    for (; *p; p++)
        if (!(isalnum(*p) || *p == '_' || *p == '-' || *p == '.' || *p == ':' || *p >= 0x80)) return 0;
    return 1;
}

static int fin_d_element(Analyse *a) {   /* « , » ou « . » après un élément simple ; le retour à la ligne suffit sinon */
    if (cour(a)->type == J_VIRGULE || cour(a)->type == J_POINT) { avancer(a); return 1; }
    erreur(a, cour(a), grym_dupliquer("« , » ou « . » attendu après un élément du XML."));
    return 0;
}

/* « l'attribut « n » : v, », « le contenu : v, », « l'élément « n » », « l'élément « n » : v, », « l'élément « n » : » et son bloc */
static Noeud *element_xml(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    const int attribut = t->type == J_ELISION && est_mot(voir(a, 1), "attribut");
    const int element = t->type == J_ELISION && (est_mot(voir(a, 1), "élément") || est_mot(voir(a, 1), "element"));
    const int contenu = est_mot(t, "le") && est_mot(voir(a, 1), "contenu");
    if (!attribut && !element && !contenu) return NULL;
    Noeud *n = noeud_creer(P_XML, t->ligne, t->colonne, t->debut);
    avancer(a);
    avancer(a);
    if (attribut || element) {
        Jeton *tn = cour(a);
        if (tn->type != J_TEXTE || !nom_xml_valide(tn->valeur)) {
            noeud_liberer(n);
            return erreur(a, tn, grym_formater("Un nom XML entre guillemets : une lettre d'abord, puis lettres, chiffres, « - », "
                                               "« _ », « . » ou « : » (« invoice:body »)."));
        }
        n->texte = grym_dupliquer(tn->valeur);
        avancer(a);
    }
    n->op = attribut ? 'a' : contenu ? 'c' : 'e';
    if (element && cour(a)->type != J_DEUX_POINTS) {   /* vide */
        if (!fin_d_element(a)) { noeud_liberer(n); return NULL; }
        return n;
    }
    Jeton *dp = cour(a);
    if (dp->type != J_DEUX_POINTS) { noeud_liberer(n); return erreur(a, dp, grym_dupliquer("« : » attendu, puis la valeur.")); }
    if (element && (voir(a, 1)->type == J_FIN || voir(a, 1)->ligne > dp->ligne)) {   /* ses enfants, en bloc */
        n->op = 'b';
        (void)colonne;
        avancer(a);
        Noeud *b = corps_en_bloc(a, dp, t->retrait);
        if (!b) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, b);
        n->fin = b->fin;
        return n;
    }
    avancer(a);
    Noeud *v = expression(a);
    if (!v) { noeud_liberer(n); return NULL; }
    noeud_ajouter(n, v);
    n->fin = v->fin;
    if (!fin_d_element(a)) { noeud_liberer(n); return NULL; }
    return n;
}

/* « Le XML de facture, « invoice:request », montre : » (2.46) : une action sans paramètre, qui écrit ses éléments.
 * « Le XML de quittance d'une chose tarifée, « quittance », montre : » (2.63) : avec des paramètres, comme un calcul. */
static Noeud *declaration_xml(Analyse *a, int colonne, Jeton *tle) {
    size_t d = a->i + 3, k = d;
    if (a->j[d].type == J_CROCHETS) k = d + 1;   /* la forme compacte : « [facture] » */
    else while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_DEUX_POINTS && a->j[k].type != J_FIN
                && !marque_parametre(a, k) && mot_de_nom(a, k)) k++;
    const size_t fin_nom = k;
    if (k > d && marque_parametre(a, k)) {   /* « d'une chose tarifée [et d'un …] » jusqu'à la virgule */
        while (k < a->n && a->j[k].type != J_VIRGULE && a->j[k].type != J_DEUX_POINTS && a->j[k].type != J_FIN) k++;
    }
    if (k == d || a->j[k].type != J_VIRGULE || a->j[k + 1].type != J_TEXTE || a->j[k + 2].type != J_VIRGULE
        || !est_mot(&a->j[k + 3], "montre") || a->j[k + 4].type != J_DEUX_POINTS)
        return erreur(a, tle, grym_dupliquer("Un XML se déclare ainsi : « Le XML de facture, « invoice:request », montre : »."));
    char *nom_court = a->j[d].type == J_CROCHETS ? grym_dupliquer(a->j[d].valeur) : cle(a, d, fin_nom);
    const char *racine = a->j[k + 1].valeur;
    if (!nom_xml_valide(racine)) {
        free(nom_court);
        return erreur(a, &a->j[k + 1], grym_dupliquer("La racine d'un XML est un nom XML : « invoice:request »."));
    }
    Portee *px = a->portee;
    for (size_t q = 0; q < px->nb_xml; q++)
        if (!strcmp(px->xml_noms[q], nom_court)) {
            Noeud *e = erreur(a, &a->j[d], grym_formater("Le XML de %s est déjà déclaré.", nom_court));
            free(nom_court);
            return e;
        }
    Noeud *params = fin_nom < k ? parametres(a, fin_nom, k, 1)
                                : noeud_creer(N_BLOC, tle->ligne, tle->colonne, tle->debut);
    if (!params) { free(nom_court); return NULL; }
    char *nom = grym_formater("xml de %s", nom_court);
    char **noms = grym_allouer((px->nb_xml + 1) * sizeof *noms), **racines = grym_allouer((px->nb_xml + 1) * sizeof *racines);
    for (size_t q = 0; q < px->nb_xml; q++) { noms[q] = px->xml_noms[q]; racines[q] = px->xml_racines[q]; }
    free(px->xml_noms);
    free(px->xml_racines);
    px->xml_noms = noms;
    px->xml_racines = racines;
    px->xml_noms[px->nb_xml] = nom_court;
    px->xml_racines[px->nb_xml++] = grym_dupliquer(racine);
    portee_declarer(a->portee, nom, GENRE_LIBRE, tle->ligne);
    Symbole *s = &a->portee->s[a->portee->n - 1];
    s->sorte = S_ACTION;
    s->nb_parametres = (int)params->nb_enfants;
    s->types_params = types_des_parametres(params);   /* 3.00 */
    Contexte ctx = entrer_formule(a, 2, params);
    a->i = k + 5;
    a->dans_xml++;
    Noeud *corps = corps_en_bloc(a, &a->j[k + 4], colonne);
    a->dans_xml--;
    int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    if (!corps) { noeud_liberer(params); free(nom); return NULL; }
    Noeud *n = noeud_creer(P_ACTION, tle->ligne, tle->colonne, tle->debut);
    n->texte = nom;
    n->texte3 = grym_dupliquer(racine);
    n->op = 'X';
    n->forme = 1;
    n->entier = locaux;
    noeud_ajouter(n, params);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

/* ---------------------------------------------------------------- */
/* Calendrier déclaré (3.63)                                        */
/* ---------------------------------------------------------------- */

/* « l'événement : » et son bloc ; dans ce bloc, « l'identifiant : v, », « le début : d [à h], », « la durée : n, »,
 * « la fin : d [à h], », « le titre : v, », « le lieu : v, », « la description : v, ». Une ligne n'est reconnue que
 * suivie de « : » : « Le titre vaut … » reste une phrase. P_XML, op 'v' (l'événement, enfant : son bloc) ou 'p' (une
 * ligne ; texte : son nom ; un enfant, deux pour un début ou une fin avec son heure). */
static Noeud *element_calendrier(Analyse *a, int colonne) {
    static const char *const ARTICLES[] = { "l", "le", "la", "la", "le", "le", "la" };
    static const char *const NOMS[] = { "identifiant", "début", "durée", "fin", "titre", "lieu", "description" };
    Jeton *t = cour(a);
    (void)colonne;
    if (t->type == J_ELISION && (est_mot(voir(a, 1), "événement") || est_mot(voir(a, 1), "evenement"))
        && voir(a, 2)->type == J_DEUX_POINTS) {
        Jeton *dp = voir(a, 2);
        if (a->dans_evenement) return erreur(a, t, grym_dupliquer("Un événement ne contient pas d'événement."));
        if (voir(a, 3)->type != J_FIN && voir(a, 3)->ligne == dp->ligne)
            return erreur(a, voir(a, 3), grym_dupliquer("Après « l'événement : », ses lignes viennent en dessous, indentées : "
                                                         "« l'identifiant : … », « le début : … »."));
        Noeud *n = noeud_creer(P_XML, t->ligne, t->colonne, t->debut);
        n->op = 'v';
        a->i += 3;
        a->dans_evenement++;
        Noeud *b = corps_en_bloc(a, dp, t->retrait);
        a->dans_evenement--;
        if (!b) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, b);
        n->fin = b->fin;
        return n;
    }
    int quoi = -1;
    for (int q = 0; q < 7 && quoi < 0; q++) {
        const int article = q == 0 ? t->type == J_ELISION && strcmp(t->valeur, "l") == 0 : est_mot(t, ARTICLES[q]);
        if (article && est_mot(voir(a, 1), NOMS[q]) && voir(a, 2)->type == J_DEUX_POINTS) quoi = q;
    }
    if (quoi < 0) return NULL;
    if (!a->dans_evenement)
        return erreur(a, t, grym_formater("« %s%s%s » s'écrit dans un événement : « l'événement : ».", ARTICLES[quoi],
                                          quoi == 0 ? "'" : " ", NOMS[quoi]));
    Noeud *n = noeud_creer(P_XML, t->ligne, t->colonne, t->debut);
    n->op = 'p';
    n->texte = grym_dupliquer(NOMS[quoi]);
    a->i += 3;
    const int moment = quoi == 1 || quoi == 3;
    Noeud *v = moment ? expression_avant(a, "à", NULL) : expression(a);
    if (!v) { noeud_liberer(n); return NULL; }
    noeud_ajouter(n, v);
    n->fin = v->fin;
    if (moment && est_mot(cour(a), "à")) {   /* « le début : la date de la séance à l'heure de la séance » */
        avancer(a);
        Noeud *h = expression(a);
        if (!h) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, h);
        n->fin = h->fin;
    }
    if (cour(a)->type == J_VIRGULE || cour(a)->type == J_POINT) { avancer(a); return n; }
    noeud_liberer(n);
    return erreur(a, cour(a), grym_dupliquer("« , » ou « . » attendu après une ligne d'un événement."));
}

/* « L'écran du montage permet d'annuler. » (3.67, § 22.30) : sur la ligne, après le nom, « permet d'annuler » puis le
 * point. Rend l'index de « permet », ou 0 : toute autre phrase garde son sens. */
static size_t permet_d_annuler(Analyse *a) {
    for (size_t k = a->i + 2; k + 3 < a->n && a->j[k].type != J_FIN && a->j[k].type != J_POINT; k++) {
        if (a->j[k].ligne != a->j[a->i].ligne) return 0;
        if (k > a->i + 2 && est_mot(&a->j[k], "permet") && a->j[k + 1].type == J_ELISION && a->j[k + 1].valeur
            && strcmp(a->j[k + 1].valeur, "d") == 0 && est_mot(&a->j[k + 2], "annuler") && a->j[k + 3].type == J_POINT)
            return k;
    }
    return 0;
}

/* Une déclaration du premier niveau, après l'écran : chacun de ses événements validés devient un geste qu'on défait et
 * qu'on refait. Rien ne s'exécute à sa place : la description de l'écran porte la marque (compilateur). */
static Noeud *declaration_annulable(Analyse *a, const Jeton *t, size_t permet) {
    if (a->formule || a->niveau)
        return erreur(a, t, grym_dupliquer("« L'écran … permet d'annuler. » se déclare au premier niveau, après l'écran."));
    const size_t d = a->i + 2;
    for (size_t q = d; q < permet; q++)
        if (a->j[q].type == J_MOINS) return erreur(a, &a->j[q], grym_dupliquer("Un nom d'écran ne prend pas de trait d'union."));
    char *nom = a->j[d].type == J_CROCHETS && permet == d + 1 ? grym_dupliquer(a->j[d].valeur) : nom_ecran(a, d, permet);
    EcranConnu *e = ecran_connu(a->portee, nom);
    if (!e || strncmp(nom, "document ", 9) == 0) {
        Noeud *r = erreur(a, &a->j[d], grym_formater("« %s » n'est pas un écran : déclare-le avant, avec « L'écran %s montre : ».",
                                                     nom, nom));
        free(nom);
        return r;
    }
    if (e->annulable) {
        Noeud *r = erreur(a, t, grym_formater("« L'écran %s permet d'annuler. » se déclare une seule fois : c'est déjà dit, ligne %d.",
                                              nom, e->annulable));
        free(nom);
        return r;
    }
    e->annulable = t->ligne;
    a->i = permet + 3;
    if (!fin_phrase(a, 0)) { free(nom); return NULL; }
    Noeud *n = noeud_creer(P_ANNULABLE, t->ligne, t->colonne, t->debut);
    n->texte = nom;
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}

/* « Le calendrier des séances, « Praxis », montre : » : la phrase est-elle cette déclaration ? Sur la ligne, après le nom
 * (et ses paramètres) : une virgule, un texte, une virgule, « montre », « : ». Sinon la phrase garde son sens d'avant. */
static size_t virgule_de_calendrier(Analyse *a) {
    for (size_t k = a->i + 3; k + 4 < a->n && a->j[k].type != J_FIN && a->j[k].ligne == a->j[a->i].ligne; k++) {
        if (a->j[k].type == J_DEUX_POINTS || a->j[k].type == J_POINT) return 0;
        if (a->j[k].type == J_VIRGULE)
            return a->j[k + 1].type == J_TEXTE && a->j[k + 2].type == J_VIRGULE && est_mot(&a->j[k + 3], "montre")
                   && a->j[k + 4].type == J_DEUX_POINTS ? k : 0;
    }
    return 0;
}

/* Une action sans paramètre, ou avec (« Le calendrier des séances d'un thérapeute, « … », montre : »), comme un XML (2.46,
 * 2.63). Son nom garde le mot qui le lie (« des séances ») ; sa « racine », le nom du calendrier précédé de la marque
 * \x1f, que nul nom XML ne porte : la machine y reconnaît un calendrier (I_XML_DEBUT). */
static Noeud *declaration_calendrier(Analyse *a, int colonne, Jeton *tle, size_t virgule) {
    const size_t d = a->i + 2;
    size_t fin_nom = a->j[d].type == J_CROCHETS ? d + 1 : d + 1;
    if (a->j[d].type != J_CROCHETS)
        while (fin_nom < virgule && !marque_parametre(a, fin_nom) && mot_de_nom(a, fin_nom)) fin_nom++;
    if (fin_nom == d + 1 && a->j[d].type != J_CROCHETS)
        return erreur(a, tle, grym_dupliquer("Un calendrier se déclare ainsi : « Le calendrier des séances, « Praxis », montre : »."));
    if (fin_nom < virgule && !marque_parametre(a, fin_nom))
        return erreur(a, &a->j[fin_nom], grym_dupliquer("Un calendrier se déclare ainsi : « Le calendrier des séances, « Praxis », montre : »."));
    const char *titre = a->j[virgule + 1].valeur;
    int bon = *titre && strlen(titre) <= 60 && titre[0] != '.';
    for (const unsigned char *p = (const unsigned char *)titre; *p; p++)
        if (*p < 0x20 || *p == '/' || *p == '\\' || *p == ':' || *p == '"' || *p == '<' || *p == '>' || *p == '|' || *p == '?' || *p == '*') bon = 0;
    if (!bon)
        return erreur(a, &a->j[virgule + 1], grym_dupliquer("Le nom d'un calendrier devient un nom de fichier : un texte court, sans "
                                                            "« / », « \\ » ni « : »."));
    char *nom_court = cle(a, d, fin_nom);
    if (a->j[d].type == J_CROCHETS) {   /* la forme compacte : « [d agenda] » rend « d'agenda » */
        if (!strncmp(nom_court, "d ", 2)) nom_court[1] = '\'';
    }
    Portee *px = a->portee;
    for (size_t q = 0; q < px->nb_xml; q++)
        if (px->xml_racines[q][0] == '\x1f' && !strcmp(px->xml_noms[q], nom_court)) {
            Noeud *e = erreur(a, &a->j[d], grym_formater("Le calendrier %s est déjà déclaré.", nom_court));
            free(nom_court);
            return e;
        }
    Noeud *params = fin_nom < virgule ? parametres(a, fin_nom, virgule, 1)
                                      : noeud_creer(N_BLOC, tle->ligne, tle->colonne, tle->debut);
    if (!params) { free(nom_court); return NULL; }
    char *nom = grym_formater("calendrier %s", nom_court);
    char **noms = grym_allouer((px->nb_xml + 1) * sizeof *noms), **racines = grym_allouer((px->nb_xml + 1) * sizeof *racines);
    for (size_t q = 0; q < px->nb_xml; q++) { noms[q] = px->xml_noms[q]; racines[q] = px->xml_racines[q]; }
    free(px->xml_noms);
    free(px->xml_racines);
    px->xml_noms = noms;
    px->xml_racines = racines;
    px->xml_noms[px->nb_xml] = nom_court;
    px->xml_racines[px->nb_xml++] = grym_formater("\x1f%s", titre);
    portee_declarer(a->portee, nom, GENRE_LIBRE, tle->ligne);
    Symbole *s = &a->portee->s[a->portee->n - 1];
    s->sorte = S_ACTION;
    s->nb_parametres = (int)params->nb_enfants;
    s->types_params = types_des_parametres(params);
    Contexte ctx = entrer_formule(a, 2, params);
    a->i = virgule + 5;
    a->dans_calendrier++;
    Noeud *corps = corps_en_bloc(a, &a->j[virgule + 4], colonne);
    a->dans_calendrier--;
    int locaux = a->nb_locaux;
    sortir_formule(a, ctx);
    if (!corps) { noeud_liberer(params); free(nom); return NULL; }
    Noeud *n = noeud_creer(P_ACTION, tle->ligne, tle->colonne, tle->debut);
    n->texte = nom;
    n->texte3 = grym_formater("\x1f%s", titre);
    n->op = 'X';
    n->forme = 1;
    n->entier = locaux;
    noeud_ajouter(n, params);
    noeud_ajouter(n, corps);
    n->fin = corps->fin;
    return n;
}

static Noeud *phrase(Analyse *a, int colonne) {
    Jeton *t = cour(a);
    attendre(a, A_DEBUT | (a->interactif ? A_VALEUR | A_BOOLEEN : 0) | (a->boucle ? A_BOUCLE : 0));

    if (t->type == J_REMARQUE) {
        Noeud *n = feuille(P_REMARQUE, t);
        avancer(a);
        return n;
    }
    if (est_mot(t, "utiliser")) return utiliser(a, t);
    if (est_mot(t, "ces") && est_mot(voir(a, 1), "scénarios") && est_mot(voir(a, 2), "éprouvent") && voir(a, 3)->type == J_TEXTE)
        return utiliser(a, t);   /* 3.10 */
    if (est_mot(t, "cette") && est_mot(voir(a, 1), "bibliothèque") && est_mot(voir(a, 2), "est"))
        return declaration_bibliotheque(a, t);   /* 2.61 */
    if (est_mot(t, "ce") && est_mot(voir(a, 1), "fichier") && est_mot(voir(a, 2), "est") && est_mot(voir(a, 3), "interne")) {
        /* « Ce fichier est interne à sa bibliothèque. » (2.62) : en tête du fichier, une fois ; utiliser() le vérifie */
        if (a->niveau > 0 || a->formule || a->phrase_vue)
            return erreur(a, t, grym_dupliquer("« Ce fichier est interne … » se place en tête du fichier, avant toute "
                                               "autre phrase."));
        if (!est_mot(voir(a, 4), "à") || !est_mot(voir(a, 5), "sa") || !est_mot(voir(a, 6), "bibliothèque"))
            return erreur(a, voir(a, 4), grym_dupliquer("Écris : « Ce fichier est interne à sa bibliothèque. »"));
        if (a->interne_vu) return erreur(a, t, grym_dupliquer("« Ce fichier est interne … » s'écrit une seule fois."));
        a->interne_vu = 1;
        a->i += 7;
        if (!fin_phrase(a, 0)) return NULL;
        Noeud *n = noeud_creer(P_INTERNE, t->ligne, t->colonne, t->debut);
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (a->dans_xml) {   /* le corps d'un XML : ses éléments, ou une phrase (« Pour chaque », « Si ») qui en écrit (2.46) */
        Noeud *x = element_xml(a, colonne);
        if (x || a->echec) return x;
    }
    if (a->dans_calendrier) {   /* le corps d'un calendrier : ses événements, ou une phrase qui en écrit (3.63) */
        Noeud *x = element_calendrier(a, colonne);
        if (x || a->echec) return x;
    }
    if (est_mot(t, "le") && est_mot(voir(a, 1), "calendrier") && !a->formule && !a->dans_calendrier
        && (lien_de_calendrier(voir(a, 2)) || voir(a, 2)->type == J_CROCHETS)) {
        const size_t virgule = virgule_de_calendrier(a);
        if (virgule) return declaration_calendrier(a, colonne, t, virgule);
    }
    if (est_mot(t, "le") && est_mot(voir(a, 1), "xml") && de_ou_d(voir(a, 2)) && !a->formule) return declaration_xml(a, colonne, t);
    if (t->type == J_ELISION && est_mot(voir(a, 1), "écran") && ecran_suit(a)) return declaration_ecran(a, t);
    if (t->type == J_ELISION && est_mot(voir(a, 1), "écran")) {   /* 3.67 */
        const size_t permet = permet_d_annuler(a);
        if (permet) return declaration_annulable(a, t, permet);
    }
    if (est_mot(t, "le") && est_mot(voir(a, 1), "document") && ecran_suit(a)) return declaration_ecran(a, t);   /* 2.25 */
    if (est_mot(t, "la") && est_mot(voir(a, 1), "partie") && voir(a, 2)->type == J_TEXTE && est_mot(voir(a, 3), "montre")
        && voir(a, 4)->type == J_DEUX_POINTS) return declaration_ecran(a, t);   /* 2.56 */
    if (est_mot(t, "quand")) return quand(a, colonne);
    if (est_mot(t, "toutes") && est_mot(voir(a, 1), "les")) return minuterie(a, colonne);   /* § 22.2, 3.03 ; 3.50 */
    if (est_mot(t, "le") && (voir(a, 1)->type == J_ORDINAL || voir(a, 1)->type == J_NOMBRE) && est_mot(voir(a, 2), "de")
        && est_mot(voir(a, 3), "chaque") && est_mot(voir(a, 4), "mois"))
        return echeance_mois(a, colonne);   /* « Le 1er de chaque mois à 6:00 : » (3.50, § 23) */
    if (est_mot(t, "ouvrir")) return ouvrir_ecran(a, t);
    if (est_mot(t, "fermer")) return fermer_ecran(a, t);
    if (est_mot(t, "afficher")) {
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul n'affiche rien : il rend une valeur. "
                                               "Pour afficher, écris une action."));
        return affichage(a);
    }
    if (est_mot(t, "conserver") || est_mot(t, "supprimer") || est_mot(t, "rétablir")) {
        /* « Conserver le client. », « Supprimer le client [définitivement]. », « Rétablir le client. » (§ 16.3, 16.12) */
        int conserver = est_mot(t, "conserver"), retablir = est_mot(t, "rétablir");
        if (a->formule == 1)
            return erreur(a, t, grym_formater("Un calcul ne %s pas : faites-le dans une action.",
                                              conserver ? "conserve" : retablir ? "rétablit" : "supprime"));
        avancer(a);
        Noeud *v = valeur(a);
        if (!v) return NULL;
        int definitif = 0;
        if (!conserver && !retablir && est_mot(cour(a), "définitivement")) { definitif = 1; avancer(a); }
        if (!fin_phrase(a, 0)) { noeud_liberer(v); return NULL; }
        Noeud *n = noeud_creer(conserver ? P_CONSERVER : P_SUPPRIMER, t->ligne, t->colonne, t->debut);
        n->entier = retablir ? 2 : definitif;   /* 0 : mise de côté ; 1 : définitive ; 2 : rétablir */
        noeud_ajouter(n, v);
        n->fin = v->fin;
        return n;
    }
    if (est_mot(t, "les")) {   /* aide à la saisie : les deux réglages qui commencent par « Les » (§ 4.1, § 22.5) */
        a->i++;
        attendre_ici(a, "écrans ont");
        attendre_ici(a, "nombres s'affichent");
        a->i++;
        if (est_mot(&a->j[a->i - 1], "écrans")) attendre_ici(a, "ont");
        a->i -= 2;
    }
    if (est_mot(t, "les") && est_mot(voir(a, 1), "utilisateurs") && est_mot(voir(a, 2), "se")
        && est_mot(voir(a, 3), "connectent")) {
        /* « Les utilisateurs se connectent. » (3.17, § 16.20) : au premier niveau du programme principal, une fois */
        if (a->formule || a->niveau || a->portee->fichier_index != 0)
            return erreur(a, t, grym_dupliquer("« Les utilisateurs se connectent. » se déclare au premier niveau du "
                                               "programme principal."));
        if (a->connexion_vue) return erreur(a, t, grym_dupliquer("« Les utilisateurs se connectent. » se déclare une seule fois."));
        a->connexion_vue = 1;
        a->i += 4;
        if (!fin_phrase(a, 0)) return NULL;
        Noeud *n = noeud_creer(P_CONNEXION, t->ligne, t->colonne, t->debut);
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (est_mot(t, "le") && est_mot(voir(a, 1), "site")) {
        /* « Le site montre l'écran des œuvres. » (3.55) : aucun mot réservé, « site » ne compte que suivi de « montre » ; un
         * nom « site » (variable, entité, écran, action) garde son sens pour toute autre phrase, « Le site vaut … » comprise */
        const int ne_pas = est_mot(voir(a, 2), "ne") && est_mot(voir(a, 3), "montre") && est_mot(voir(a, 4), "pas");   /* 3.57 */
        if (est_mot(voir(a, 2), "montre") || ne_pas) {
            /* sauf si la phrase crée ou modifie une variable « site montre … » (« Le site montre vaut 3. », acceptée avant
             * la 3.55) : « vaut » ou « devient » avant le point, et la phrase garde son sens (art. 13) */
            int affectation = 0;
            for (int q = 3; q < 40 && !affectation; q++) {
                const Jeton *j = voir(a, q);
                if (j->type == J_POINT || j->type == J_FIN || j->type == J_DEUX_POINTS) break;
                if (est_mot(j, "vaut") || est_mot(j, "devient")) affectation = 1;
            }
            if (!affectation && ne_pas) return site_champ(a, t, 0);
            if (!affectation) {
                /* 3.57 : « Le site montre le courriel du membre. », un champ ; « l'écran … » et « le document … » (refusé)
                 * gardent leur sens de la 3.55, sauf un champ « document » d'une entité déjà déclarée */
                const Jeton *x = voir(a, 3), *y = voir(a, 4);
                const int elision = x->type == J_ELISION && x->valeur && strcmp(x->valeur, "l") == 0;
                const int champ = (est_mot(x, "le") || est_mot(x, "la") || est_mot(x, "les") || (elision && !est_mot(y, "écran") && y->type != J_FIN && y->type != J_POINT))
                                  && !(est_mot(x, "le") && est_mot(y, "document") && !site_champ_document(a, a->i + 3));
                return champ ? site_champ(a, t, 1) : site_montre(a, t);
            }
        }
        if (!a->formule && !a->niveau && a->portee->fichier_index == 0) {   /* aide à la saisie : la tournure, après « Le site » */
            a->i += 2;
            attendre_ici(a, "montre l'écran");
            a->i -= 2;
        }
    }
    if (t->type == J_ELISION && strcmp(t->valeur, "l") == 0 && est_mot(voir(a, 1), "application") && est_mot(voir(a, 2), "parle"))
        return application_parle(a, t);   /* conception 7 : par la position, sans mot réservé */
    if (est_mot(t, "en") && voir(a, 1)->type == J_MOT && voir(a, 2)->type == J_VIRGULE
        && (langue_par_nom(voir(a, 1)->valeur) != LANGUE_AUCUNE || (voir(a, 3)->type == J_TEXTE && est_mot(voir(a, 4), "se"))))
        return traduction(a, t);   /* 3.133 */
    if (est_mot(t, "les") && est_mot(voir(a, 1), "traductions") && est_mot(voir(a, 2), "se") && est_mot(voir(a, 3), "lisent")
        && est_mot(voir(a, 4), "dans"))
        return catalogue(a, t);   /* 3.133 */
    if (est_mot(t, "les") && est_mot(voir(a, 1), "nombres")) return style_des_nombres(a, t);
    if (est_mot(t, "les") && est_mot(voir(a, 1), "écrans") && est_mot(voir(a, 2), "ont")) return apparence(a, t);
    if (est_mot(t, "les") && est_mot(voir(a, 1), "écrans") && est_mot(voir(a, 2), "sont")) return ecrans_sombres(a, t);   /* 3.85 */
    if (est_mot(t, "les") && est_mot(voir(a, 1), "boutons") && !est_mot(voir(a, 2), "de") && !est_mot(voir(a, 2), "du")
        && !est_mot(voir(a, 2), "des") && voir(a, 2)->type != J_ELISION && !classe_de(a->portee, "bouton"))
        return boutons_mobiles(a, t);   /* 3.118 */
    if (est_mot(t, "exemple") && voir(a, 1)->type == J_DEUX_POINTS) return exemple(a, t);   /* § 9.6 */
    if (est_mot(t, "scénario") && voir(a, 1)->type == J_TEXTE && voir(a, 2)->type == J_DEUX_POINTS) return scenario(a, t, colonne);   /* § 9.7 */
    if (est_mot(t, "on") && (est_mot(voir(a, 1), "écrit") || est_mot(voir(a, 1), "choisit") || est_mot(voir(a, 1), "clique")
                             || est_mot(voir(a, 1), "ferme") || est_mot(voir(a, 1), "confirme") || est_mot(voir(a, 1), "renonce")
                             || est_mot(voir(a, 1), "déplace") || (est_mot(voir(a, 1), "est") && est_mot(voir(a, 2), "le"))
                             || (est_mot(voir(a, 1), "retaille") && !action_commence_par(a, "on retaille"))   /* 3.69 */
                             || (est_mot(voir(a, 1), "fond") && !action_commence_par(a, "on fond"))   /* 3.124 */
                             || (est_mot(voir(a, 1), "voit") && voir(a, 2)->type == J_ELISION && est_mot(voir(a, 3), "erreur"))
                             || (est_mot(voir(a, 1), "voit") && voir(a, 2)->type == J_ELISION && est_mot(voir(a, 3), "échec"))
                             || (est_mot(voir(a, 1), "attend") && !action_commence_par(a, "on attend"))
                             || (est_mot(voir(a, 1), "rallume") && !action_commence_par(a, "on rallume"))
                             || (est_mot(voir(a, 1), "dépose") && !action_commence_par(a, "on dépose"))
                             /* 3.67 : « On annule dans l'écran X. », « On refait dans l'écran X. » */
                             || ((est_mot(voir(a, 1), "annule") || est_mot(voir(a, 1), "refait")) && est_mot(voir(a, 2), "dans")
                                 && voir(a, 3)->type == J_ELISION && est_mot(voir(a, 4), "écran")
                                 && !action_commence_par(a, "on annule") && !action_commence_par(a, "on refait"))))
        return geste(a, t);   /* 3.08 ; « On voit l'erreur « … » » (3.19) ; le temps qui passe (3.52) ; le dépôt (3.54) */
    if (est_mot(t, "vérifier") && est_mot(voir(a, 1), "que") && !visible(a, "vérifier que")) {   /* § 9.7 */
        if (!a->scenario) return erreur(a, t, grym_dupliquer("« Vérifier que … » s'écrit dans un scénario (§ 9.7)."));
        a->i += 2;
        Noeud *c = valeur(a);
        if (!c) return NULL;
        if (!fin_phrase(a, 0)) { noeud_liberer(c); return NULL; }
        Noeud *n = noeud_creer(P_VERIFIER, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, c);
        n->fin = c->fin;
        return n;
    }
    if (est_mot(t, "dans") && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "langue")
        && (de_ou_d(voir(a, 3)) || est_mot(voir(a, 3), "du")))
        return bloc_langue(a, colonne);   /* 3.163 */
    if (est_mot(t, "dans")) return phrase_dans(a, t);   /* § 13.11 */
    if (est_mot(t, "envoyer") && est_mot(voir(a, 1), "un") && est_mot(voir(a, 2), "courriel") && est_mot(voir(a, 3), "à")
        && !visible(a, "envoyer un courriel"))
        return phrase_courriel(a, t);   /* § 22.27 */
    if (est_mot(t, "les")) {
        Noeud *n = phrase_ensemble(a, t);   /* § 13.9 */
        if (n || a->echec) return n;
        return gagner_perdre(a, t);
    }
    if (est_mot(t, "effacer") && voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "écran")) {
        /* « Effacer l'écran. » (§ 4.3) */
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul n'affiche rien : il rend une valeur. "
                                               "Pour effacer l'écran, écris une action."));
        a->i += 3;
        Noeud *n = noeud_creer(P_EFFACER, t->ligne, t->colonne, t->debut);
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (est_mot(t, "effacer"))
        return erreur(a, t, grym_dupliquer("Écris « Effacer l'écran. »."));
    if (est_mot(t, "exporter") && est_mot(voir(a, 1), "les")) {   /* sans réserver « exporter » : suivi d'une entité */
        size_t apres;
        int ok = entite_conservee(a, a->i + 2, 1, &apres) != NULL;
        if (a->echec) return NULL;
        if (ok) return exporter(a, t);
    }
    if (est_mot(t, "vérifier") && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "sauvegarde") && !de_ou_d(voir(a, 3))
        && !est_mot(voir(a, 3), "du") && !est_mot(voir(a, 3), "des") && voir(a, 3)->type != J_POINT) {
        /* « Vérifier la sauvegarde f [avec le mot de passe m]. » (2.85) : la copie s'ouvre et se vérifie comme pour la
         * restaurer, sans rien remplacer ; sinon, l'échec rattrapable dit pourquoi. « Vérifier la sauvegarde du cabinet »
         * reste une action du programme. */
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne lit pas le disque : vérifie la sauvegarde dans une action."));
        a->i += 3;
        Noeud *chemin = expression_avant(a, "avec", NULL);
        if (!chemin) return NULL;
        Noeud *mdp = NULL;
        attendre_ici(a, "avec le mot de passe");
        if (est_mot(cour(a), "avec")) {
            static const char *const MDP[] = { "avec", "le", "mot", "de", "passe" };
            if (!mots_fixes(a, MDP, 5)) { noeud_liberer(chemin); return NULL; }
            mdp = valeur(a);
            if (!mdp) { noeud_liberer(chemin); return NULL; }
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(chemin); noeud_liberer(mdp); return NULL; }
        Noeud *n = noeud_creer(P_RESTAURER, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, chemin);
        n->fin = chemin->fin;
        if (mdp) { noeud_ajouter(n, mdp); n->fin = mdp->fin; n->forme = 1; }
        n->entier = 1;
        return n;
    }
    if ((est_mot(t, "sauvegarder") && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "base") && est_mot(voir(a, 3), "dans"))
        || (est_mot(t, "restaurer") && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "base") && est_mot(voir(a, 3), "depuis"))) {
        /* « Sauvegarder la base dans « chemin » [avec le mot de passe m]. » (2.29, 2.30) ; « Restaurer la base depuis f
         * [avec le mot de passe m]. » (2.30) : sans réserver ces verbes, seulement suivis de « la base dans / depuis » */
        const int restaurer = est_mot(t, "restaurer");
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer(restaurer ? "Un calcul ne restaure pas la base : restaure-la dans une action."
                                                         : "Un calcul n'écrit pas sur le disque : sauvegarde la base dans une action."));
        a->i += 4;
        /* « , une par jour passé » (2.53) : le chemin est un préfixe ; la machine y ajoute la date et l'heure, et ne garde des
         * jours passés que la dernière copie de chacun ; la virgule est masquée le temps de lire le chemin */
        size_t vq = a->i;
        while (vq + 4 < a->n && a->j[vq].ligne == t->ligne && !(a->j[vq].type == J_VIRGULE && est_mot(&a->j[vq + 1], "une")
               && est_mot(&a->j[vq + 2], "par") && est_mot(&a->j[vq + 3], "jour") && est_mot(&a->j[vq + 4], "passé"))) vq++;
        const int par_jour = !restaurer && vq + 4 < a->n && a->j[vq].type == J_VIRGULE && est_mot(&a->j[vq + 4], "passé");
        if (par_jour) a->j[vq].type = J_POINT;
        Noeud *chemin = expression_avant(a, "avec", NULL);
        if (par_jour) a->j[vq].type = J_VIRGULE;
        if (!chemin) return NULL;
        if (par_jour) {
            if (a->i != vq) { noeud_liberer(chemin); return erreur(a, cour(a), grym_dupliquer("« , une par jour passé » suit le chemin.")); }
            a->i += 5;
        }
        Noeud *mdp = NULL;
        attendre_ici(a, "avec le mot de passe");
        if (est_mot(cour(a), "avec")) {
            static const char *const MDP[] = { "avec", "le", "mot", "de", "passe" };
            if (!mots_fixes(a, MDP, 5)) { noeud_liberer(chemin); return NULL; }
            mdp = valeur(a);
            if (!mdp) { noeud_liberer(chemin); return NULL; }
        }
        if (par_jour && mdp) {
            noeud_liberer(chemin); noeud_liberer(mdp);
            return erreur(a, t, grym_dupliquer("« , une par jour passé » ne se combine pas avec un mot de passe : la base chiffrée "
                                               "se sauvegarde d'office en coffre."));
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(chemin); noeud_liberer(mdp); return NULL; }
        Noeud *n = noeud_creer(restaurer ? P_RESTAURER : P_SAUVEGARDER, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, chemin);
        n->fin = chemin->fin;
        if (mdp) { noeud_ajouter(n, mdp); n->fin = mdp->fin; n->forme = 1; }
        n->entier = par_jour;
        return n;
    }
    if (est_mot(t, "la") && est_mot(voir(a, 1), "base") && est_mot(voir(a, 2), "est") && est_mot(voir(a, 3), "chiffrée")) {
        /* « La base est chiffrée. » (2.37, § 16.18) : au premier niveau du programme principal, une seule fois */
        if (a->formule || a->niveau)
            return erreur(a, t, grym_dupliquer("« La base est chiffrée. » se déclare au premier niveau du programme."));
        if (a->base_chiffree_vue) return erreur(a, t, grym_dupliquer("« La base est chiffrée. » se déclare une seule fois."));
        a->base_chiffree_vue = 1;
        a->i += 4;
        if (!fin_phrase(a, 0)) return NULL;
        Noeud *n = noeud_creer(P_BASE_CHIFFREE, t->ligne, t->colonne, t->debut);
        n->fin = fin_jeton(&a->j[a->i - 1]);
        return n;
    }
    if (est_mot(t, "changer") && est_mot(voir(a, 1), "le") && est_mot(voir(a, 2), "mot") && est_mot(voir(a, 3), "de")
        && est_mot(voir(a, 4), "passe") && est_mot(voir(a, 5), "de") && est_mot(voir(a, 6), "la") && est_mot(voir(a, 7), "base")) {
        /* « Changer le mot de passe de la base pour n, l'ancien étant a. » (2.37) : sans réserver « changer » */
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne change pas le mot de passe de la base : change-le dans une action."));
        a->i += 8;
        static const char *const POUR[] = { "pour" };
        if (!mots_fixes(a, POUR, 1)) return NULL;
        Noeud *nouveau = valeur(a);
        if (!nouveau) return NULL;
        const Jeton *l = voir(a, 1);
        if (cour(a)->type != J_VIRGULE || l->type != J_ELISION || !l->valeur || strcmp(l->valeur, "l") != 0
            || !est_mot(voir(a, 2), "ancien") || !est_mot(voir(a, 3), "étant")) {
            noeud_liberer(nouveau);
            return erreur(a, cour(a), grym_dupliquer("Écris « Changer le mot de passe de la base pour n, l'ancien étant a. »."));
        }
        a->i += 4;
        Noeud *ancien = valeur(a);
        if (!ancien) { noeud_liberer(nouveau); return NULL; }
        if (!fin_phrase(a, 0)) { noeud_liberer(nouveau); noeud_liberer(ancien); return NULL; }
        Noeud *n = noeud_creer(P_CHANGER_MDP, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, nouveau);
        noeud_ajouter(n, ancien);
        n->fin = ancien->fin;
        return n;
    }
    if (est_mot(t, "enregistrer")) {
        /* « Enregistrer … dans « chemin ». » (§ 15.2) */
        if (a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul n'écrit pas sur le disque : enregistre dans une action."));
        avancer(a);
        Noeud *v = expression_avant(a, "dans", NULL);
        if (!v) return NULL;
        if (cour(a)->type == J_POINT) {
            /* « Enregistrer le salarié de l'écran. » (3.25) : les zones liées dans l'objet de l'écran, qui naît s'il est absent */
            const EcranConnu *ec = a->ecran && strncmp(a->ecran, "écran ", 7) == 0 ? ecran_connu(a->portee, a->ecran + 7) : NULL;
            const int objet = v->type == N_CHAMP && v->nb_enfants == 1 && v->enfants[0]->type == N_ECRAN && ec && ec->objet
                              && strcmp(v->texte, ec->objet) == 0;
            if (!objet) {
                Noeud *r = erreur(a, t, ec && ec->objet
                    ? grym_formater("« Enregistrer » attend l'objet de l'écran, « Enregistrer le %s de l'écran. », ou un fichier : "
                                    "« Enregistrer la photo dans « copie.jpg ». ».", ec->objet)
                    : grym_dupliquer("« dans » attendu : « Enregistrer la photo dans « copie.jpg ». » ; ou, dans un écran « pour un "
                                     "salarié », « Enregistrer le salarié de l'écran. » (3.25)."));
                noeud_liberer(v);
                return r;
            }
            if (!fin_phrase(a, 0)) { noeud_liberer(v); return NULL; }
            Noeud *n = noeud_creer(P_ENREGISTRER, t->ligne, t->colonne, t->debut);
            n->forme = 1;
            n->texte = grym_dupliquer(ec->nom);
            noeud_ajouter(n, v);
            n->fin = v->fin;
            return n;
        }
        static const char *const DANS[] = { "dans" };
        if (!mots_fixes(a, DANS, 1)) { noeud_liberer(v); return NULL; }
        Noeud *chemin = valeur(a);
        if (!chemin) { noeud_liberer(v); return NULL; }
        int sur_le_champ = 0;   /* « , sur-le-champ » (3.115) : écrit à cette phrase, pas à la fin de l'exécution */
        if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "sur") && voir(a, 2)->type == J_MOINS && est_mot(voir(a, 3), "le")
            && voir(a, 4)->type == J_MOINS && est_mot(voir(a, 5), "champ")) {
            for (int q = 0; q < 6; q++) avancer(a);
            sur_le_champ = 1;
        }
        PorteeLue pl;   /* « Enregistrer le document de quittance dans « q.pdf », en allemand. » (3.158) */
        const int lu = v->type == N_DOCUMENT ? portee_lire(a, &pl) : 0;
        if (lu < 0) { noeud_liberer(v); noeud_liberer(chemin); return NULL; }
        if (cour(a)->type == J_VIRGULE) {
            Noeud *r = erreur(a, voir(a, 1), grym_dupliquer("Après le chemin, seul « , sur-le-champ » se dit : « Enregistrer la "
                "photo dans « copie.jpg », sur-le-champ. » écrit le fichier à cette phrase, pas à la fin de l'exécution."));
            noeud_liberer(v);
            noeud_liberer(chemin);
            if (lu) noeud_liberer(pl.x);
            return r;
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(v); noeud_liberer(chemin); if (lu) noeud_liberer(pl.x); return NULL; }
        Noeud *n = noeud_creer(P_ENREGISTRER, t->ligne, t->colonne, t->debut);
        if (sur_le_champ) n->forme = 2;
        noeud_ajouter(n, v);
        noeud_ajouter(n, chemin);
        n->fin = chemin->fin;
        return lu ? portee_envelopper(n, &pl) : n;
    }
    if (est_mot(t, "si") || s_il(a, a->i)) return si(a, colonne, 0);
    if (est_mot(t, "essayer")) return essayer(a, colonne);
    if (est_mot(t, "chaque")) {
        /* « Chaque jour à 7:00 : » (3.50, § 23) ; mais « Chaque jour conservé vérifie : » reste une règle (§ 16.14), car la
         * règle exige « conservé » après le nom de l'entité */
        if (mot_d_echeance(voir(a, 1)) && !est_conserve_mot(voir(a, 2))
            && !(est_mot(voir(a, 1), "jour") && est_mot(voir(a, 2), "ouvrable") && est_conserve_mot(voir(a, 3)))) {
            size_t apres;
            const int entite = entite_conservee(a, a->i + 1, 0, &apres) != NULL;
            if (a->echec) return NULL;
            if (!entite) return echeance_chaque(a, colonne);
        }
        if (voir(a, 1)->type == J_FIN) {   /* aide à la saisie (§ 8) : les échéances, à côté des entités des règles */
            attendre_mot(a, a->i + 1, "jour à", strlen("jour à"));
            attendre_mot(a, a->i + 1, "jour ouvrable à", strlen("jour ouvrable à"));
            attendre_mot(a, a->i + 1, "heure :", strlen("heure :"));
            attendre_mot(a, a->i + 1, "lundi à", strlen("lundi à"));
        }
        return regle(a, colonne);   /* § 16.14 */
    }
    if (est_mot(t, "faire") && est_mot(voir(a, 1), "comme") && est_mot(voir(a, 2), "un") && est_mot(voir(a, 3), "clic")
        && est_mot(voir(a, 4), "sur") && voir(a, 5)->type == J_TEXTE) {
        /* « Faire comme un clic sur « Enregistrer ». » (2.36) : dans un événement d'un écran, le corps de son autre
         * événement de clic, déjà déclaré, s'exécute ici, dans la même transaction ; sans réserver « faire » */
        const Jeton *b = voir(a, 5);
        if (!a->evenement || !a->ecran || strncmp(a->ecran, "écran ", strlen("écran ")) != 0)
            return erreur(a, t, grym_dupliquer("« Faire comme un clic » ne vaut que dans un événement d'écran : « Quand on clique … : »."));
        const char *ecran = a->ecran + strlen("écran ");
        char *interne = grym_formater("quand clic « %s » dans l'écran %s", b->valeur, ecran);
        int trouve = 0;
        for (size_t q = 0; q < a->portee->n && !trouve; q++) trouve = strcmp(a->portee->s[q].nom, interne) == 0;
        if (!trouve) {
            free(interne);
            return erreur(a, b, grym_formater("L'écran « %s » n'a pas encore d'événement « Quand on clique sur « %s » » : "
                                              "déclare-le plus haut.", ecran, b->valeur));
        }
        a->i += 6;
        if (!fin_phrase(a, 0)) { free(interne); return NULL; }
        Noeud *n = noeud_creer(P_APPEL, t->ligne, t->colonne, t->debut);
        n->texte = interne;
        n->indication = grym_dupliquer(b->valeur);   /* le libellé du bouton (texte2 dirait une classe, § 13.8) */
        n->forme = 9;   /* « Faire comme un clic sur « B ». » : imprimé ainsi, pas par son nom interne */
        n->fin = fin_jeton(b);
        return n;
    }
    if (est_mot(t, "arrêter") && voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "écoute") && voir(a, 3)->type == J_POINT) {
        /* « Arrêter l'écoute. » (3.41) : le son qu'« Écouter » joue s'arrête */
        if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul n'arrête rien : arrête l'écoute dans une action."));
        a->i += 3;
        Noeud *n = noeud_creer(P_ECOUTER, t->ligne, t->colonne, t->debut);
        n->forme = 2;
        n->fin = fin_jeton(&a->j[a->i - 1]);
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        return n;
    }
    if (est_mot(t, "écouter") && !(voir(a, 1)->type == J_POINT)) {
        /* « Écouter x. », « Écouter x, de d à f. » (3.41) : x, un son, joué sur l'ordinateur, en entier ou de la seconde d
         * à la seconde f ; la suite du programme n'attend pas la fin du son ; une nouvelle écoute remplace la précédente */
        if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul n'écoute rien : écoute dans une action."));
        a->i += 1;
        Noeud *n = noeud_creer(P_ECOUTER, t->ligne, t->colonne, t->debut);
        Noeud *x = valeur(a);
        if (!x) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, x);
        n->fin = x->fin;
        if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "de")) {
            a->i += 2;
            Noeud *d = valeur(a);
            if (!d) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, d);
            if (!est_mot(cour(a), "à")) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("« à » attendu : « Écouter le son, de 4,5 à 7. » (en secondes)."));
            }
            avancer(a);
            Noeud *f = valeur(a);
            if (!f) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, f);
            n->forme = 1;
            n->fin = f->fin;
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        return n;
    }
    if (est_mot(t, "copier")) {
        /* « Copier t dans le presse-papiers. » (3.73) : t, un texte, dans le presse-papiers de l'ordinateur. La phrase doit
         * finir par « dans le presse-papiers » : une action à soi qui commence par « Copier » (« Copier la base dans un
         * dossier. ») reste un appel d'action. Le texte se lit jusqu'à ce « dans », pris un instant pour la fin de la phrase. */
        size_t k = a->i + 1;
        while (k < a->n && a->j[k].type != J_POINT && a->j[k].type != J_FIN) k++;
        if (k < a->n && a->j[k].type == J_POINT && k >= a->i + 6 && est_mot(&a->j[k - 5], "dans") && est_mot(&a->j[k - 4], "le") &&
            est_mot(&a->j[k - 3], "presse") && a->j[k - 2].type == J_MOINS && est_mot(&a->j[k - 1], "papiers")) {
            if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul ne copie rien : copie dans une action."));
            const size_t dans = k - 5;
            const Jeton garde = a->j[dans];
            a->j[dans].type = J_POINT;
            avancer(a);
            Noeud *n = noeud_creer(P_COPIER, t->ligne, t->colonne, t->debut);
            attendre(a, A_TEXTE);
            Noeud *v = valeur(a);
            const int au_bout = a->i == dans;
            a->j[dans] = garde;
            if (!v) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, v);
            if (!au_bout) {
                noeud_liberer(n);
                return erreur(a, cour(a), grym_dupliquer("« Copier t dans le presse-papiers. » : un seul texte, puis « dans le presse-papiers »."));
            }
            a->i = k - 1;
            n->fin = fin_jeton(&a->j[k - 1]);
            avancer(a);
            if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
            return n;
        }
    }
    if (est_mot(t, "amorcer") && est_mot(voir(a, 1), "la") && est_mot(voir(a, 2), "transcription") && est_mot(voir(a, 3), "avec")) {
        /* « Amorcer la transcription avec t. » (2.80) : t, un texte (ou absent), donne au transcripteur le vocabulaire
         * attendu (indicatifs, codes, noms propres) pour les transcriptions suivantes de l'exécution */
        if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul n'amorce rien : amorce dans une action."));
        a->i += 4;
        Noeud *n = noeud_creer(P_AMORCER, t->ligne, t->colonne, t->debut);
        attendre(a, A_TEXTE);
        Noeud *v = valeur(a);
        if (!v) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, v);
        n->fin = v->fin;
        /* « , en toute langue » (2.86) : le transcripteur reconnaît la langue parlée et l'écrit telle quelle, au lieu du
         * français imposé */
        if (cour(a)->type == J_VIRGULE && est_mot(voir(a, 1), "en") && est_mot(voir(a, 2), "toute") && est_mot(voir(a, 3), "langue")) {
            a->i += 4;
            n->forme = 1;
            n->fin = fin_jeton(&a->j[a->i - 1]);
            /* « , en toute langue parmi « fr, tr » » (3.42) : les langues attendues, par leur code ISO 639-1 ; un passage
             * reconnu dans une autre langue est repris dans la plus probable de celles-ci */
            if (est_mot(cour(a), "parmi")) {
                avancer(a);
                attendre(a, A_TEXTE);
                Noeud *l = valeur(a);
                if (!l) { noeud_liberer(n); return NULL; }
                noeud_ajouter(n, l);
                n->forme = 2;
                n->fin = l->fin;
            }
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        return n;
    }
    if (est_mot(t, "amorcer"))
        return erreur(a, t, grym_dupliquer("« Amorcer la transcription avec « … ». » : le vocabulaire qu'attend le transcripteur."));
    if (est_mot(t, "signer") && est_mot(voir(a, 1), "le") && est_mot(voir(a, 2), "journal") && est_mot(voir(a, 3), "avec")) {
        /* « Signer le journal avec t. » (2.87) : t (un texte, ou absent) signe les lignes suivantes du journal des entités
         * journalisées, jusqu'à la prochaine signature ou la fin de l'exécution */
        if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul ne signe rien : signe le journal dans une action."));
        a->i += 4;
        Noeud *n = noeud_creer(P_SIGNER, t->ligne, t->colonne, t->debut);
        Noeud *v = valeur(a);
        if (!v) { noeud_liberer(n); return NULL; }
        noeud_ajouter(n, v);
        n->fin = v->fin;
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        return n;
    }
    if (est_mot(t, "refuser") || est_mot(t, "signaler")) {
        /* « Refuser « … ». » (§ 18.1) : l'exécution échoue avec ce message ; « Signaler « … ». » (§ 22.22) : le message
         * s'affiche sans bloquer, si ce qui l'a dit réussit */
        const int signal = est_mot(t, "signaler");
        if (signal && a->formule == 1)
            return erreur(a, t, grym_dupliquer("Un calcul ne signale rien : signale dans une action."));
        avancer(a);
        Noeud *n = noeud_creer(signal ? P_SIGNALER : P_REFUSER, t->ligne, t->colonne, t->debut);
        for (;;) {   /* les éléments du message, reliés par « puis », comme pour « Afficher » (§ 4) */
            attendre(a, A_TEXTE);
            Noeud *v = valeur(a);
            if (!v) { noeud_liberer(n); return NULL; }
            noeud_ajouter(n, v);
            n->fin = v->fin;
            attendre(a, A_PUIS);
            if (!est_mot(cour(a), "puis")) break;
            avancer(a);
        }
        if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
        return n;
    }
    if (est_mot(t, "saisir")) {   /* « Saisir à nouveau p. » (§ 19) */
        static const char *const A_NOUVEAU[] = { "saisir", "à", "nouveau" };
        if (!mots_fixes(a, A_NOUVEAU, 3)) return NULL;
        if (a->formule == 1) return erreur(a, t, grym_dupliquer("Un calcul ne pose pas de question : demande dans une action."));
        if (a->echeance) return erreur(a, t, grym_dupliquer("Une échéance ne pose pas de question : personne n'est devant l'écran."));   /* 3.50 */
        if (a->interactif)
            return erreur(a, t, grym_dupliquer("La question se pose dans un programme lancé, pas dans la boucle interactive."));
        Noeud *x = expression(a);
        if (!x) return NULL;
        if (!fin_phrase(a, 1)) { noeud_liberer(x); return NULL; }
        Noeud *n = noeud_creer(P_RESAISIR, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, x);
        n->fin = x->fin;
        return n;
    }
    if (en_cas_d_echec(a, a->i))
        return erreur(a, t, grym_dupliquer("« En cas d'échec » sans « Essayer » correspondant : il s'aligne sur "
                                           "son « Essayer », juste après le bloc essayé."));
    if (est_mot(t, "tant") && est_mot(voir(a, 1), "que")) return tant_que(a, colonne);
    if (est_mot(t, "répéter")) return repeter(a, colonne);
    if (est_mot(t, "pour") && est_mot(voir(a, 1), "chaque")) return pour_chaque(a, colonne);
    if (est_mot(t, "passer") && voir(a, 1)->type == J_ELISION && voir(a, 1)->valeur && strcmp(voir(a, 1)->valeur, "l") == 0
        && est_mot(voir(a, 2), "application"))
        return passer_application(a, t);   /* 3.128 */
    if (est_mot(t, "sortir") || est_mot(t, "passer")) return sortie_de_boucle(a);
    if (est_mot(t, "selon")) return selon(a, colonne);
    if (est_mot(t, "cas") || est_mot(t, "autrement"))
        return erreur(a, t, grym_formater("« %s » hors d'un « Selon ».", est_mot(t, "cas") ? "Cas" : "Autrement"));
    if (est_mot(t, "pour")) return definition_action(a, colonne);
    if ((est_mot(t, "un") || est_mot(t, "une")) && !est_nouveau(voir(a, 1))) {
        /* « Un état est « à faire » ou « fini ». » : un type nommé (§ 16.16) ; sinon une classe */
        size_t k = a->i + 1;
        while (k < a->n && (mot_de_nom(a, k) || a->j[k].type == J_CROCHETS) && !est_mot(&a->j[k], "est")) k++;
        if (k > a->i + 1 && k + 1 < a->n && est_mot(&a->j[k], "est") && a->j[k + 1].type == J_TEXTE) return definition_type(a, k);
        /* « Une facture est impayée si … » : un adjectif défini (3.28) ; « est un » reste l'héritage */
        if (k > a->i + 1 && k + 2 < a->n && est_mot(&a->j[k], "est") && !est_mot(&a->j[k + 1], "un") && !est_mot(&a->j[k + 1], "une")
            && (a->j[k + 1].type == J_MOT || a->j[k + 1].type == J_CROCHETS)) {
            size_t q = k + 1;
            while (q < a->n && a->j[q].ligne == a->j[k].ligne && !est_mot(&a->j[q], "si") && a->j[q].type != J_POINT) q++;
            if (q < a->n && est_mot(&a->j[q], "si")) return definition_adjectif(a, k, q);
        }
        /* « Une chose payable doit savoir : … » : un contrat d'aptitude (§ 13.7 bis) */
        size_t kd = a->i + 2;
        if (kd < a->n && a->j[kd].type == J_CROCHETS) kd++;   /* « [payable] », de la forme compacte */
        else while (kd < a->n && mot_de_nom(a, kd) && !est_mot(&a->j[kd], "doit")) kd++;
        if (est_mot(voir(a, 1), "chose") && kd > a->i + 2 && kd + 2 < a->n && est_mot(&a->j[kd], "doit")
            && est_mot(&a->j[kd + 1], "savoir") && a->j[kd + 2].type == J_DEUX_POINTS)
            return definition_contrat(a, kd);
        return definition_classe(a);
    }
    if (est_mot(t, "rendre")) {
        if (a->formule != 1 && a->formule != 2)
            return erreur(a, t, grym_dupliquer("« Rendre » ne s'emploie que dans un calcul ou une action."));
        if (a->formule == 2) a->action_rend = 1;   /* 2.57 : une action qui rend, appelée « , qui donne … » */
        avancer(a);
        Noeud *v = valeur(a);
        if (!v) return NULL;
        if (!fin_phrase(a, 0)) { noeud_liberer(v); return NULL; }
        noter_rendu(a, v);   /* 3.35 */
        if (a->formule == 2 && v->type == N_NOM && v->texte) {   /* 3.72 : « Rendre les autres. », une liste ou un ensemble */
            const Symbole *sv = visible(a, v->texte);
            if (sv && sv->sorte == S_VARIABLE && (sv->ensemble || sv->rend_liste)) a->action_rend_liste = 1;
        }
        Noeud *n = noeud_creer(P_RENDRE, t->ligne, t->colonne, t->debut);
        noeud_ajouter(n, v);
        n->fin = v->fin;
        return n;
    }
    if (est_mot(t, "sinon"))
        return erreur(a, t, grym_dupliquer("« Sinon » sans « Si » correspondant."));
    if (est_mot(t, "remarque") && voir(a, 1)->type == J_DEUX_POINTS)
        return erreur(a, t, grym_dupliquer(
            "Une remarque doit commencer une ligne : passe à la ligne avant « Remarque : »."));

    Article art = article_de(t);
    if (art != ART_AUCUN) {
        size_t k = a->i + 1, marque = 0;
        while (a->j[k].type != J_POINT && a->j[k].type != J_FIN && a->j[k].type != J_REMARQUE
               && a->j[k].type != J_DEUX_POINTS
               && !est_mot(&a->j[k], "vaut") && !est_mot(&a->j[k], "devient")) {
            if (!marque && marque_parametre(a, k)) marque = k;
            k++;
        }
        if (marque && (est_mot(&a->j[k], "vaut") || a->j[k].type == J_DEUX_POINTS))
            return definition_calcul(a, marque, k, colonne);
        if (marque && est_mot(&a->j[k], "devient"))
            return erreur(a, &a->j[k], grym_dupliquer("Un calcul ne se modifie pas : il se définit avec « vaut »."));
        if (est_mot(&a->j[k], "vaut") || est_mot(&a->j[k], "devient"))
            return declaration(a, k);

        /* Aide à la saisie (§ 8) : après l'article, un nom ; après le nom, le verbe. */
        size_t d = a->i + 1;
        int que_des_mots = 1;
        for (size_t q = d; q < k; q++) if (!mot_de_nom(a, q)) que_des_mots = 0;
        if (k == d) {
            attendre_en(a, k, A_NOM | A_NOUVEAU);
        } else if (k == d + 1 && a->j[d].type == J_CROCHETS) {
            attendre_en(a, k, A_VERBE);
        } else if (que_des_mots) {
            attendre_en(a, k, A_VERBE);
            char *debut = cle(a, d, k);
            attendre_suites_nom(a, k, debut);
            free(debut);
        }
        if (a->interactif) return phrase_expression(a);
        char *x = texte_jeton(t);
        char *m = grym_formater("Verbe manquant : une phrase qui commence par « %s » attend "
                                "« vaut » (créer) ou « devient » (modifier).", x);
        free(x);
        return erreur(a, t, m);
    }

    size_t fin_action;
    Symbole *action = action_en_tete(a, &fin_action);
    if (t->type == J_CROCHETS) {
        Symbole *s = visible(a, t->valeur);
        if (s && s->sorte == S_ACTION) { action = s; fin_action = a->i + 1; a->article_force = ART_AUCUN; }
    }
    if (action) return appel_action(a, action, fin_action);

    if (a->interactif) return phrase_expression(a);
    {   /* une action interne d'une bibliothèque (2.62) : le dire, plutôt qu'une phrase mal commencée */
        size_t k = a->i;
        while (k < a->n && (a->j[k].type == J_MOT || a->j[k].type == J_ELISION)) k++;
        if (k > a->i) {
            char *nom = cle(a, a->i, k);
            char *mi = message_interne(a, nom);
            free(nom);
            if (mi) return erreur(a, t, mi);
        }
    }
    char *x = texte_jeton(t);
    char *m = grym_formater("« %s » ne peut pas commencer une phrase : une phrase commence par "
                            "Le, La, L', Afficher, Si, Pour ou le nom d'une action.", x);
    free(x);
    return erreur(a, t, m);
}

/* Suite de phrases alignées sur une même colonne (§ 5.4). À la racine, les noms
 * restent déclarés ; dans un bloc, ils disparaissent à la fin du bloc. */
static Noeud *bloc(Analyse *a, int colonne, int racine) {
    Jeton *t0 = cour(a);
    Noeud *b = noeud_creer(N_BLOC, t0->ligne, t0->colonne, t0->debut);
    size_t sauve = a->portee->n;
    if (!racine) a->niveau++;
    for (;;) {
        attendre(a, A_DEBUT | (a->interactif ? A_VALEUR | A_BOOLEEN : 0) | (a->boucle ? A_BOUCLE : 0));
        Jeton *t = cour(a);
        if (t->type == J_FIN) break;
        if (t->type == J_REMARQUE && !racine && premier_de_ligne(a, a->i) && t->retrait < colonne) {
            /* une remarque moins indentée, suivie d'une phrase moins indentée aussi, appartient au bloc
             * englobant : le bloc s'arrête avant elle (sinon, elle resterait dans le bloc qui se ferme) */
            size_t k = a->i;
            while (a->j[k].type == J_REMARQUE) k++;
            if (a->j[k].type == J_FIN || (premier_de_ligne(a, k) && a->j[k].retrait < colonne)) break;
        }
        if (t->type != J_REMARQUE && premier_de_ligne(a, a->i)) {
            if (t->retrait < colonne) {
                if (!racine) break;
                noeud_liberer(b);
                return erreur(a, t, grym_dupliquer(
                    "Indentation incohérente : cette ligne est moins indentée que le début du programme."));
            }
            if (t->retrait > colonne) {
                noeud_liberer(b);
                return erreur(a, t, grym_dupliquer(
                    "Indentation inattendue : seul un bloc ouvert par « : » s'indente."));
            }
        }
        if (est_mot(t, "sinon") && !racine) break;
        Noeud *p = phrase(a, colonne);
        if (!p) { noeud_liberer(b); if (!racine) a->niveau--; return NULL; }
        p->ligne_fin = a->i > 0 ? a->j[a->i - 1].ligne_fin : p->ligne;
        int champs = 0;
        for (size_t q = 0; p->type == P_CLASSE && q < p->nb_enfants; q++) champs += p->enfants[q]->type == N_NOM;
        if (!(p->type == P_CLASSE && (p->forme & 16) && champs == 0)) {
            free(a->a_completer);
            a->a_completer = NULL;
        }
        if (p->type == P_CLASSE && (p->forme & 4) && b->nb_enfants) {
            /* « Un membre a : … » complète « Un membre est une personne. » : une seule déclaration */
            Noeud *h = b->enfants[b->nb_enfants - 1];
            for (size_t q = 0; q < p->nb_enfants; q++) noeud_ajouter(h, p->enfants[q]);
            p->nb_enfants = 0;
            h->ligne_fin = p->ligne_fin;
            h->forme |= 8;   /* champs écrits dans une seconde phrase */
            noeud_liberer(p);
            continue;
        }
        if (racine && p->type != P_REMARQUE && p->type != P_UTILISER && p->type != P_BIBLIOTHEQUE
            && p->type != P_INTERNE) a->phrase_vue = 1;
        noeud_ajouter(b, p);
        b->fin = p->fin;
    }
    if (!racine) {
        portee_tronquer(a->portee, sauve);
        a->niveau--;
    }
    return b;
}

/* ---------------------------------------------------------------- */
/* Point d'entrée                                                   */
/* ---------------------------------------------------------------- */

/* Charte, art. 6 : si deux aptitudes d'une classe définissent la même formule, la classe tranche
 * avec sa propre version ; sinon, l'analyse échoue (§ 13.7). */
/* « Une chose payable doit savoir : le montant dû d'une chose payable. » ; « … : encaisser une chose payable et un mode. »
 * (§ 13.7 bis) : la formule, déclarée pour l'aptitude, sans corps ; chaque classe qui adopte l'aptitude en aura une version. */
static Noeud *definition_contrat(Analyse *a, size_t kdoit) {
    Jeton *tun = cour(a);
    if (!premier_niveau(a, tun)) return NULL;
    char *apt = a->j[a->i + 2].type == J_CROCHETS ? grym_dupliquer(a->j[a->i + 2].valeur) : cle(a, a->i + 2, kdoit);
    Classe *ap = NULL;
    for (size_t q = 0; q < a->portee->nb_classes && !ap; q++)
        if (a->portee->classes[q].aptitude && strcmp(a->portee->classes[q].nom, apt) == 0) ap = &a->portee->classes[q];
    if (!ap) {
        Noeud *x = erreur(a, &a->j[a->i + 2], grym_formater("L'aptitude « %s » n'est pas déclarée (avant ce contrat) : « Une chose %s a : … ».", apt, apt));
        free(apt);
        return x;
    }
    size_t fin = kdoit + 3;
    while (fin < a->n && a->j[fin].type != J_POINT && a->j[fin].type != J_FIN) fin++;
    const size_t d = kdoit + 3;
    const Jeton *tart = &a->j[d];
    const Article art = article_de(tart);
    const int calcul = art == ART_LE || art == ART_LA || art == ART_L;
    const size_t debut = calcul ? d + 1 : d;
    size_t k = debut;
    Genre g;
    if (calcul) while (k < fin && !marque_parametre(a, k)) k++;
    else if (k < fin && a->j[k].type == J_CROCHETS) k++;   /* « [encaisser] », de la forme compacte */
    else while (k < fin && mot_de_nom(a, k) && !est_un(&a->j[k], &g)) k++;
    if (k == debut || k >= fin) {
        free(apt);
        return erreur(a, &a->j[d], grym_dupliquer("Formule attendue : « le montant dû d'une chose payable » (un calcul) ou « encaisser une chose payable » (une action)."));
    }
    char *nom = a->j[debut].type == J_CROCHETS && k == debut + 1 ? grym_dupliquer(a->j[debut].valeur) : cle(a, debut, k);
    Noeud *params = parametres(a, k, fin, calcul);
    if (!params) { free(apt); free(nom); return NULL; }
    if (!params->nb_enfants || !params->enfants[0]->texte2 || strcmp(params->enfants[0]->texte2, ap->nom) != 0) {
        Noeud *x = erreur(a, &a->j[k], grym_formater("Le premier paramètre d'un contrat est l'aptitude elle-même : « une chose %s ».", ap->nom));
        noeud_liberer(params);
        free(apt);
        free(nom);
        return x;
    }
    int refus;
    char *classe = version_de_formule(a, nom, calcul ? S_CALCUL : S_ACTION, params, &a->j[debut], &refus);
    if (refus) { noeud_liberer(params); free(apt); free(nom); free(classe); return NULL; }
    a->i = fin;
    if (!fin_phrase(a, 0)) { noeud_liberer(params); free(apt); free(nom); free(classe); return NULL; }
    portee_declarer(a->portee, nom, calcul ? (art == ART_LA ? GENRE_FEMININ : art == ART_LE ? GENRE_MASCULIN : GENRE_LIBRE) : GENRE_LIBRE,
                    tun->ligne);
    Symbole *s = &a->portee->s[a->portee->n - 1];
    s->sorte = calcul ? S_CALCUL : S_ACTION;
    s->nb_parametres = (int)params->nb_enfants;
    s->classe = classe;
    s->abstrait = 1;
    s->types_params = types_des_parametres(params);
    Noeud *n = noeud_creer(P_CONTRAT, tun->ligne, tun->colonne, tun->debut);
    n->texte = nom;
    n->texte2 = apt;
    n->forme = calcul ? 1 : 2;
    n->article = calcul ? art : ART_AUCUN;
    noeud_ajouter(n, params);
    n->fin = fin_jeton(&a->j[fin]);
    return n;
}

/* La classe de ce nom, ou NULL. */
static const Classe *classe_nommee(const Portee *p, const char *nom) {
    for (size_t q = 0; nom && q < p->nb_classes; q++) if (strcmp(p->classes[q].nom, nom) == 0) return &p->classes[q];
    return NULL;
}

/* Fin d'analyse (§ 13.7 bis) : chaque classe qui adopte une aptitude à contrat, elle-même ou par sa lignée, a une version
 * concrète de chaque formule exigée : la sienne, celle d'un ancêtre, ou celle d'une aptitude de sa lignée. */
static void verifier_contrats(Analyse *a) {
    const Portee *p = a->portee;
    for (size_t sv = 0; sv < p->n && !a->echec; sv++) {
        const Symbole *v = &p->s[sv];
        if (!v->abstrait || !v->classe) continue;
        for (size_t q = 0; q < p->nb_classes && !a->echec; q++) {
            const Classe *c = &p->classes[q];
            if (c->aptitude) continue;
            int adopte = 0;   /* la classe ou un ancêtre adopte l'aptitude */
            for (const Classe *l = c; l && !adopte; l = classe_nommee(p, l->parent))
                for (size_t r = 0; r < l->nb_aptitudes && !adopte; r++) adopte = strcmp(l->aptitudes[r], v->classe) == 0;
            if (!adopte) continue;
            int couvert = 0;
            for (size_t sw = 0; sw < p->n && !couvert; sw++) {
                const Symbole *w = &p->s[sw];
                if (w->abstrait || !w->classe || w->sorte != v->sorte || strcmp(w->nom, v->nom) != 0) continue;
                for (const Classe *l = c; l && !couvert; l = classe_nommee(p, l->parent)) {
                    couvert = strcmp(w->classe, l->nom) == 0;
                    for (size_t r = 0; r < l->nb_aptitudes && !couvert; r++) couvert = strcmp(l->aptitudes[r], w->classe) == 0;
                }
            }
            if (couvert) continue;
            const char *un = c->genre == GENRE_FEMININ ? "une" : "un";
            if (v->sorte == S_CALCUL)
                erreur_a(a, c->ligne, 1, grym_formater("« %s » est une chose %s : il lui faut sa version de « %s », que l'aptitude exige. "
                                                       "Écris : %s%s d'%s %s …", c->nom, v->classe, v->nom,
                                                       v->genre == GENRE_FEMININ ? "La " : "Le ", v->nom, un, c->nom));
            else
                erreur_a(a, c->ligne, 1, grym_formater("« %s » est une chose %s : il lui faut sa version de « %s », que l'aptitude exige. "
                                                       "Écris : Pour %s %s %s …", c->nom, v->classe, v->nom, v->nom, un, c->nom));
        }
    }
}

static void verifier_conflits(Analyse *a) {
    Portee *p = a->portee;
    for (size_t i = 0; i < p->nb_classes && !a->echec; i++) {
        const Classe *c = &p->classes[i];
        if (c->aptitude || c->nb_aptitudes < 2) continue;
        for (size_t s1 = 0; s1 < p->n && !a->echec; s1++) {
            const Symbole *v = &p->s[s1];
            if (v->sorte == S_VARIABLE || !v->classe) continue;
            size_t k1 = 0;
            while (k1 < c->nb_aptitudes && strcmp(c->aptitudes[k1], v->classe) != 0) k1++;
            if (k1 == c->nb_aptitudes) continue;
            for (size_t s2 = s1 + 1; s2 < p->n; s2++) {
                const Symbole *w = &p->s[s2];
                if (w->sorte == S_VARIABLE || !w->classe || strcmp(w->nom, v->nom) != 0) continue;
                size_t k2 = 0;
                while (k2 < c->nb_aptitudes && strcmp(c->aptitudes[k2], w->classe) != 0) k2++;
                if (k2 == c->nb_aptitudes) continue;
                int tranche = 0;
                for (size_t s3 = 0; s3 < p->n && !tranche; s3++)
                    tranche = p->s[s3].classe && strcmp(p->s[s3].nom, v->nom) == 0 && strcmp(p->s[s3].classe, c->nom) == 0;
                if (!tranche) {
                    erreur_a(a, c->ligne, 1, grym_formater(
                        "« %s » est défini par les aptitudes « %s » et « %s » de « %s » : définis sa version "
                        "pour « %s » afin de trancher.", v->nom, v->classe, w->classe, c->nom, c->nom));
                    break;
                }
            }
        }
    }
}

static void liberer_jetons(Jeton *j, size_t n) {
    for (size_t k = 0; k < n; k++) jeton_liberer(&j[k]);
    free(j);
}

/* Ce que l'analyse laisse derrière elle pour l'aide à la saisie. */
typedef struct Capture {
    int valide;          /* vrai si les suites concernent la fin de la source */
    unsigned att;
    char **mots;
    size_t nb_mots;
    char **noms;         /* noms visibles à la fin de la source */
    int *sortes;
    size_t nb_noms;
} Capture;

/* Après une lecture compacte (§ 11.4) : un nom écrit sans article l'a perdu en forme compacte, qui n'en écrit pas ;
 * l'imprimeur littéral le lui rend par le genre de sa déclaration (« l'effectif », « du membre »). */
/* Une branche d'une seule phrase brève (« afficher », « rendre ») : elle s'écrit après la virgule (§ 11.4). */
static int phrase_courte_possible(const Noeud *corps) {
    if (!corps || corps->nb_enfants != 1) return 0;
    const Noeud *p = corps->enfants[0];
    for (size_t k = 0; k < p->nb_enfants; k++)   /* une phrase qui porte un bloc (Pour, Si, Tant que…) : non */
        if (p->enfants[k] && p->enfants[k]->type == N_BLOC) return 0;
    /* mesuré sur le guide : la forme courte y sert à « afficher » et à « rendre » ; une affectation, un appel, s'y
     * écrivent en bloc. Toute phrase sans bloc serait permise, mais s'éloignerait de l'usage. */
    return p->type == P_AFFICHAGE || p->type == P_RENDRE;
}

static void marquer_compact(Noeud *n) {
    if (!n) return;
    if (n->article_a_deviner == -1) n->article_a_deviner = 0;   /* « _nu » : écrit sans article, il le reste (2.35) */
    else if ((n->type == N_NOM || n->type == N_APPEL) && n->article == ART_AUCUN) n->article_a_deviner = 1;
    if (n->type == P_ECRAN && n->titre_calcule) marquer_compact(n->titre_calcule);   /* le titre calculé (2.33) */
    if (n->type == N_COMPARAISON && n->forme == 1) n->article_a_deviner = 1;   /* un symbole : les mots sont à retrouver */
    /* « Si x, afficher … » : la forme compacte n'écrit le Si qu'en bloc ; une branche d'une seule phrase, qui n'ouvre
     * pas de bloc, revient en forme courte (bits 1 et 4 : « écrit en bloc », pour l'alors et le sinon) ; « Cas de …,
     * rendre … » aussi : un cas est court quand son corps est sur sa ligne */
    if (n->type == N_CAS && n->nb_enfants && phrase_courte_possible(n->enfants[n->nb_enfants - 1]))
        n->enfants[n->nb_enfants - 1]->ligne = n->ligne;
    if (n->type == P_SI) {   /* sans marque (une forme compacte écrite à la main) : la règle du guide ; avec, rien */
        if (!(n->forme & 8) && n->nb_enfants > 1 && phrase_courte_possible(n->enfants[1])) n->forme &= ~1;
        if (!(n->forme & 16) && n->nb_enfants > 2 && phrase_courte_possible(n->enfants[2])
            && !(n->enfants[2]->enfants[0]->type == P_SI && (n->enfants[2]->enfants[0]->forme & 2)))
            n->forme &= ~4;
    }
    for (size_t k = 0; k < n->nb_enfants; k++) marquer_compact(n->enfants[k]);
}


/* Les parties (2.56) : avant l'analyse, chaque ligne « la partie « X », » d'un écran reçoit le corps de « La partie « X »
 * montre : », recalé sur son retrait ; la dernière virgule ou le point final est celui de la ligne remplacée. Les jetons
 * copiés gardent leur place dans la source : une erreur montre la partie, et l'imprimeur reconnaît ce qui vient d'elle. */
static int premier_de_sa_ligne(const Jeton *j, size_t k) { return k == 0 || j[k - 1].ligne != j[k].ligne; }

static int deplier_parties(Jeton **pj, size_t *pn, Diagnostic *diag) {
    for (int tour = 0; tour < 8; tour++) {
        Jeton *j = *pj;
        size_t n = *pn;
        /* les déclarations : [corps, fin] de chaque nom ; autant qu'il y en a (10 novembre 2026 : au-delà de 64, les
         * suivantes passaient pour « pas déclarées ») */
        size_t place = 0;
        for (size_t p = 0; p + 1 < n; p++)
            if (premier_de_sa_ligne(j, p) && j[p].colonne == 1 && est_mot(&j[p], "la") && est_mot(&j[p + 1], "partie")) place++;
        const char **noms = grym_allouer((place + 1) * sizeof *noms);
        size_t *corps = grym_allouer((place + 1) * sizeof *corps), *fins = grym_allouer((place + 1) * sizeof *fins), nb = 0;
        for (size_t p = 0; p + 5 < n && nb < place; p++) {
            if (!premier_de_sa_ligne(j, p) || j[p].colonne != 1 || !est_mot(&j[p], "la") || !est_mot(&j[p + 1], "partie")
                || j[p + 2].type != J_TEXTE || !est_mot(&j[p + 3], "montre") || j[p + 4].type != J_DEUX_POINTS) continue;
            size_t q = p + 5;
            while (q < n && j[q].type != J_FIN && !(premier_de_sa_ligne(j, q) && j[q].colonne == 1)) q++;
            if (q == p + 5 || j[q - 1].type != J_POINT) continue;   /* une partie vide ou mal finie : l'analyse le dira */
            noms[nb] = j[p + 2].valeur;
            corps[nb] = p + 5;
            fins[nb++] = q - 1;
        }
        /* les usages */
        size_t ajout = 0, usages = 0;
        for (size_t u = 0; u + 3 < n; u++) {
            if (!premier_de_sa_ligne(j, u) || j[u].colonne == 1 || !est_mot(&j[u], "la") || !est_mot(&j[u + 1], "partie")
                || j[u + 2].type != J_TEXTE || (j[u + 3].type != J_VIRGULE && j[u + 3].type != J_POINT)) continue;
            int connue = 0;
            for (size_t k = 0; k < nb; k++) {
                if (strcmp(noms[k], j[u + 2].valeur) != 0) continue;
                /* une partie qui s'utilise elle-même, directement ou par une autre, déjà dépliée : refusée ici, avant
                 * qu'aucun jeton ne soit libéré (10 novembre 2026 : refusée pendant la copie, après un premier usage,
                 * elle libérait deux fois les jetons de cet usage) */
                if (u >= corps[k] && u <= fins[k]) {
                    diag->message = grym_formater("La partie « %s » s'utilise elle-même.", noms[k]);
                    diag->ligne = j[u].ligne;
                    diag->colonne = j[u].colonne;
                    free(noms); free(corps); free(fins);
                    return 0;
                }
                ajout += fins[k] - corps[k] + 1; usages++; connue = 1;
            }
            if (!connue) {
                diag->message = grym_formater("La partie « %s » n'est pas déclarée : « La partie « %s » montre : », dans ce fichier.",
                                              j[u + 2].valeur, j[u + 2].valeur);
                diag->ligne = j[u + 2].ligne;
                diag->colonne = j[u + 2].colonne;
                free(noms); free(corps); free(fins);
                return 0;
            }
        }
        if (!usages) { free(noms); free(corps); free(fins); return 1; }
        Jeton *r = grym_allouer((n + ajout + 1) * sizeof *r);
        /* les usages remplacés ne se libèrent qu'à la fin : un usage peut être dans le corps d'une autre partie, que la
         * suite de la boucle recopie encore (10 novembre 2026 : des parties imbriquées, déclarées avant l'écran,
         * lisaient des jetons déjà libérés) */
        unsigned char *remplaces = grym_allouer(n + 1);
        memset(remplaces, 0, n + 1);
        size_t m = 0;
        for (size_t u = 0; u < n; u++) {
            int remplace = 0;
            if (premier_de_sa_ligne(j, u) && j[u].colonne != 1 && u + 3 < n && est_mot(&j[u], "la") && est_mot(&j[u + 1], "partie")
                && j[u + 2].type == J_TEXTE && (j[u + 3].type == J_VIRGULE || j[u + 3].type == J_POINT)) {
                for (size_t k = 0; k < nb && !remplace; k++) {
                    if (strcmp(noms[k], j[u + 2].valeur) != 0) continue;
                    const int decalage = j[u].retrait - j[corps[k]].retrait;
                    for (size_t c = corps[k]; c <= fins[k]; c++) {
                        Jeton x = j[c];
                        x.valeur = x.valeur ? grym_dupliquer(x.valeur) : NULL;
                        x.retrait += decalage;
                        if (c == fins[k]) { free(x.valeur); x.valeur = NULL; x.type = j[u + 3].type; }
                        r[m++] = x;
                    }
                    remplace = 1;
                }
            }
            if (remplace) {
                remplaces[u] = 1;
                u += 3;
                continue;
            }
            r[m++] = j[u];
        }
        for (size_t u = 0; u < n; u++)
            if (remplaces[u])
                for (size_t c = u; c < u + 4; c++) free(j[c].valeur);
        free(remplaces);
        free(j);
        free(noms); free(corps); free(fins);
        *pj = r;
        *pn = m;
    }
    return 1;
}

static int analyser_interne(const char *source, size_t taille, Portee *portee, int interactif,
                            Programme *programme, Diagnostic *diag, Capture *capture, int compact) {
    programme->phrases = NULL;
    programme->nb = 0;
    programme->nb_locaux = 0;
    programme->fichiers = NULL;
    programme->nb_fichiers = 0;
    diag->message = NULL;
    diag->ligne = diag->colonne = 0;
    diag->fichier = NULL;
    diag->origine_ligne = diag->origine_colonne = 0;

    /* Les sigles (§ 2.4) sont ceux du programme qu'on analyse et de ses fichiers utilisés ; la boucle interactive
     * garde ceux des saisies précédentes. */
    if (!interactif && portee->fichier_index == 0) sigles_oublier();
    char *err = NULL;
    Lexeur *lx = compact ? lexeur_creer_compact(source, taille, &err) : lexeur_creer(source, taille, &err);
    if (!lx) {
        diag->message = err;
        return 0;
    }

    /* Lecture de tous les jetons ; une erreur de lecture arrête tout. */
    Jeton *j = NULL;
    size_t n = 0, cap = 0;
    for (;;) {
        Jeton t = lexeur_suivant(lx);
        if (t.type == J_ERREUR) {
            diag->message = t.valeur;
            diag->ligne = t.ligne;
            diag->colonne = t.colonne;
            lexeur_detruire(lx);
            liberer_jetons(j, n);
            return 0;
        }
        if (n == cap) {
            cap = cap ? cap * 2 : 64;
            Jeton *nj = grym_allouer(cap * sizeof *nj);
            if (n) memcpy(nj, j, n * sizeof *nj);
            free(j);
            j = nj;
        }
        j[n++] = t;
        if (t.type == J_FIN) break;
    }
    lexeur_detruire(lx);

    if (compact) {
        /* La forme compacte est réécrite en jetons littéraires (§ 11). */
        Jeton *lj = NULL;
        size_t ln = 0;
        int ok = compact_vers_litteraire(j, n, &lj, &ln, diag);
        liberer_jetons(j, n);
        if (!ok) return 0;
        j = lj;
        n = ln;
    }
    if (!deplier_parties(&j, &n, diag)) { liberer_jetons(j, n); return 0; }   /* 2.56 */

    Portee copie;
    portee_copier(&copie, portee);
    Analyse a;
    memset(&a, 0, sizeof a);   /* tout champ ajouté naît à zéro (le scénario, § 9.7, en a ajouté trois) */
    a.dans_xml = 0;   /* 2.46 */
    a.dans_calendrier = a.dans_evenement = 0;   /* 3.63 */
    a.action_rend = 0;
    a.action_rend_liste = 0;
    a.j = j;
    a.n = n;
    a.i = 0;
    a.portee = &copie;
    a.interactif = interactif;
    a.style_declare = 0;
    a.base_chiffree_vue = 0;
    a.connexion_vue = 0;
    a.bibliotheque_vue = 0;
    a.interne_vu = 0;
    a.affichage_vu = 0;
    a.apparence_declaree = 0;
    a.sombres_declares = 0;
    a.langues_declarees = 0;
    a.boutons_mobiles = 0;
    a.couleur_a_mesurer = NULL;
    a.couleur_l = a.couleur_c = 0;
    a.fond_declare = 0;
    a.site_vu = a.site_ligne = a.site_l = a.site_c = a.site_document = 0;
    a.site_nom = NULL;
    a.ouvrir_vu = 0;
    a.profondeur = 0;
    a.diag = diag;
    a.echec = 0;
    a.valeurs_lues = NULL;
    a.couleurs_lues = NULL;
    a.att_pos = 0;
    a.att = 0;
    a.att_mots = NULL;
    a.att_nb = 0;
    a.article_force = ART_AUCUN;
    a.jeton_force = NULL;
    a.formule = 0;
    a.barriere = 0;
    a.nb_locaux = 0;
    a.niveau = 0;
    a.noms_fin = NULL;
    a.sortes_fin = NULL;
    a.nb_noms_fin = 0;
    a.boucle = 0;
    a.duree_permise = 0;
    a.motif = -1;
    a.sorte = -1;
    a.nb_arrets = 0;
    a.a_completer = NULL;
    a.dont = NULL;
    a.corbeille = 0;
    a.phrase_vue = 0;
    a.evenement = 0;
    a.essais = 0;
    a.ecran = NULL;
    a.libre = 0;
    a.menu = 0;
    a.document = 0;

    /* Colonne de référence : celle de la première phrase (les remarques ne comptent pas). */
    int colonne = 1;
    for (size_t k = 0; k < n; k++)
        if (j[k].type != J_REMARQUE) { colonne = j[k].type == J_FIN ? 1 : j[k].retrait; break; }
    Noeud *racine = bloc(&a, colonne, 1);
    if (racine && !a.echec) verifier_conflits(&a);
    if (racine && !a.echec && a.connexion_vue) {
        /* 3.17 : l'entité que la connexion lit, avec son nom unique et son mot de passe */
        const Classe *cu = classe_de(a.portee, "utilisateur");
        const char *tn = cu ? type_du_champ(a.portee, cu, "nom") : NULL, *tm = cu ? type_du_champ(a.portee, cu, "mot de passe") : NULL;
        int nom_unique = 0, autre_obligatoire = 0;
        const char *autre = NULL;
        for (size_t k = 0; cu && k < cu->nb; k++) {
            if (strcmp(cu->champs[k], "nom") == 0) nom_unique = cu->uniques[k];
            else if (strcmp(cu->champs[k], "mot de passe") != 0 && !cu->facultatifs[k] && !autre) autre = cu->champs[k];
        }
        autre_obligatoire = autre != NULL;
        char *m = NULL;
        if (!cu || !cu->conserve || !tn || strcmp(tn, "texte") != 0 || !nom_unique || !tm || strcmp(tm, "mot de passe") != 0)
            m = grym_dupliquer("« Les utilisateurs se connectent. » lit une entité « utilisateur », conservée, avec un nom "
                               "(texte), unique, et un mot de passe (mot de passe) : « Un utilisateur, conservé, a : un nom "
                               "(texte), unique, un mot de passe (mot de passe). »");
        else if (autre_obligatoire || cu->parent)
            m = grym_formater("« %s » : les autres champs d'un utilisateur sont facultatifs, et l'entité n'hérite de rien ; "
                              "le premier compte se crée avec un nom et un mot de passe seulement.", autre ? autre : cu->parent);
        if (m) { a.echec = 1; diag->message = m; diag->ligne = 1; diag->colonne = 1; }
    }
    if (racine && !a.echec && a.site_nom) {
        /* 3.55 : « Le site montre l'écran … » : l'écran se cherche une fois tout le programme lu, il peut se déclarer après la
         * phrase ; un document, qui s'imprime, ne se publie pas */
        char *m = NULL;
        char *doc = grym_formater("document %s", a.site_nom);
        if (a.site_document || (!ecran_connu(a.portee, a.site_nom) && ecran_connu(a.portee, doc)))
            m = grym_formater("« le document %s » est un document : il ne se publie pas (il s'imprime).", a.site_nom);
        else if (!ecran_connu(a.portee, a.site_nom)) {
            Chaine liste = {0};
            size_t nb = 0;
            for (size_t q = 0; q < a.portee->nb_ecrans; q++) {
                const char *e = a.portee->ecrans[q].nom;
                if (strncmp(e, "document ", 9) == 0 || strncmp(e, "partie ", 7) == 0) continue;
                chaine_ajouter(&liste, nb++ ? ", « " : " Écrans déclarés : « ");
                chaine_ajouter(&liste, e);
                chaine_ajouter(&liste, " »");
            }
            if (nb) chaine_ajouter(&liste, ".");
            char *l = chaine_rendre(&liste);
            m = grym_formater("L'écran « %s » n'existe pas : le site ne peut pas le montrer.%s", a.site_nom, l ? l : "");
            free(l);
        }
        free(doc);
        if (m) { a.echec = 1; diag->message = m; diag->ligne = a.site_l; diag->colonne = a.site_c; }
    }
    free(a.site_nom);
    a.site_nom = NULL;
    /* 3.88 : la couleur libre sans fond se lit sur le fond clair, sauf si les écrans sont sombres, où qu'en soit la phrase */
    if (racine && !a.echec && a.couleur_a_mesurer && !a.sombres_declares) {
        TeinteTheme th;
        char *m = NULL;
        if (!teinte_theme(a.couleur_a_mesurer, NULL, &th, &m)) { a.echec = 1; diag->message = m; diag->ligne = a.couleur_l; diag->colonne = a.couleur_c; }
    }
    free(a.couleur_a_mesurer);
    a.couleur_a_mesurer = NULL;
    /* 3.57 : « Le site ne montre pas le courriel du membre. » : l'entité et le champ, une fois tout lu */
    if (racine && !a.echec && a.nb_site_champs && !resoudre_site_champs(&a, diag)) a.echec = 1;
    liberer_site_champs(&a);
    if (racine && !a.echec && !interactif) verifier_contrats(&a);   /* § 13.7 bis ; pas dans la boucle interactive */
    if (racine && !a.echec && !interactif && copie.fichier_index == 0) {   /* un bouton sans événement (§ 22.2) */
        const char *ecran = NULL;
        int double_ = 0;
        const Noeud *orphelin = bouton_orphelin(racine->enfants, racine->nb_enfants, racine->enfants, racine->nb_enfants, &ecran, &double_);
        if (orphelin) {
            a.echec = 1;
            diag->message = double_
                ? grym_formater("Le bouton « %s » de l'écran « %s » ferme déjà l'écran (« qui ferme l'écran ») : retire son "
                                "« Quand on clique sur « %s » dans l'écran %s : », ou retire « qui ferme l'écran ».",
                                orphelin->texte, ecran, orphelin->texte, ecran)
                : grym_formater("Le bouton « %s » de l'écran « %s » n'a pas de « Quand on clique sur « %s » dans "
                                "l'écran %s : ».", orphelin->texte, ecran, orphelin->texte, ecran);
            diag->ligne = orphelin->ligne;
            diag->colonne = orphelin->colonne;
        }
    }
    if (racine && !a.echec) cles_des_releves(&a, racine, diag);   /* 3.65 */
    programme->nb_locaux = a.nb_locaux;
    if (racine) {
        programme->phrases = racine->enfants;
        programme->nb = racine->nb_enfants;
        racine->enfants = NULL;
        racine->nb_enfants = 0;
        noeud_liberer(racine);
    } else if (!a.echec) {
        erreur(&a, cour(&a), grym_dupliquer("Erreur interne de l'analyseur."));
    }

    if (capture) {
        capture->valide = a.att_pos == n - 1;
        capture->att = a.att;
        capture->mots = a.att_mots;
        capture->nb_mots = a.att_nb;
        capture->nb_noms = a.nb_noms_fin;
        capture->noms = a.noms_fin;
        capture->sortes = a.sortes_fin;
        a.noms_fin = NULL;
        a.sortes_fin = NULL;
        a.nb_noms_fin = 0;
    } else {
        for (size_t k = 0; k < a.att_nb; k++) free(a.att_mots[k]);
        free(a.att_mots);
    }
    free(a.valeurs_lues);
    free(a.couleurs_lues);
    free(a.scenarios);   /* § 9.7 : les titres eux-mêmes appartiennent aux jetons */
    liberer_noms_fin(&a);
    free(a.a_completer);
    free(a.rendu_type);   /* 3.35 */
    liberer_jetons(j, n);

    if (a.echec) {
        programme_liberer(programme);
        portee_vider(&copie);
        return 0;
    }
    programme->nb_fichiers = copie.nb_fichiers;
    programme->fichiers = copie.nb_fichiers ? grym_allouer(copie.nb_fichiers * sizeof *programme->fichiers) : NULL;
    for (size_t k = 0; k < copie.nb_fichiers; k++) programme->fichiers[k] = grym_dupliquer(copie.fichiers[k]);
    portee_vider(portee);
    *portee = copie;
    if (compact) for (size_t q = 0; q < programme->nb; q++) marquer_compact(programme->phrases[q]);   /* § 11.4 */
    return 1;
}

/* 3.35 : plusieurs lectures. La première relève les indices (les valeurs des variables globales, les arguments des
 * appels) ; la suivante les applique et relève à nouveau, ce qu'un indice appliqué a permis de déduire ; trois lectures
 * au plus, moins si rien ne change. Les types déduits ne servent qu'aux avertissements : chaque lecture fait le même
 * programme, la dernière avertit mieux. La boucle interactive lit une fois. */
static int analyser_deux_fois(const char *source, size_t taille, Portee *portee, int interactif,
                              Programme *programme, Diagnostic *diag, int compact) {
    avertissements_vider();   /* 3.33 */
    if (interactif) return analyser_interne(source, taille, portee, interactif, programme, diag, NULL, compact);
    Portee avant;
    portee_copier(&avant, portee);
    indices_vider(&releves);
    indices_vider(&appliques);
    relever = 1;
    appliquer = 0;
    int ok = analyser_interne(source, taille, portee, 0, programme, diag, NULL, compact);
    for (int lecture = 2; ok && lecture <= 3; lecture++) {
        if (!indices_utiles(&releves, portee) || (appliquer && indices_egaux(&releves, &appliques))) break;
        Indices x = appliques;   /* le relevé devient ce qu'on applique */
        appliques = releves;
        releves = x;
        indices_vider(&releves);
        appliquer = 1;
        relever = lecture < 3;
        Portee p;
        portee_copier(&p, &avant);
        programme_liberer(programme);
        portee_vider(portee);
        *portee = p;
        avertissements_vider();
        ok = analyser_interne(source, taille, portee, 0, programme, diag, NULL, compact);
    }
    relever = appliquer = 0;
    portee_vider(&avant);
    indices_vider(&releves);
    indices_vider(&appliques);
    return ok;
}

int analyser(const char *source, size_t taille, Portee *portee, int interactif,
             Programme *programme, Diagnostic *diag) {
    return analyser_deux_fois(source, taille, portee, interactif, programme, diag, 0);
}

int analyser_compact(const char *source, size_t taille, Portee *portee,
                     Programme *programme, Diagnostic *diag) {
    return analyser_deux_fois(source, taille, portee, 0, programme, diag, 1);
}

/* Les relèves d'une messagerie (3.65), dans le programme et ses fichiers utilisés. */
static void releves_de(Noeud *const *ph, size_t n, Noeud ***liste, size_t *nb) {
    for (size_t k = 0; k < n; k++) {
        if (ph[k]->type == P_UTILISER) releves_de(ph[k]->enfants, ph[k]->nb_enfants, liste, nb);
        if (ph[k]->type != P_ECHEANCE || ph[k]->forme != 9 || ph[k]->nb_enfants < 3) continue;
        Noeud **t = grym_allouer((*nb + 1) * sizeof *t);
        if (*nb) memcpy(t, *liste, *nb * sizeof *t);
        free(*liste);
        *liste = t;
        (*liste)[(*nb)++] = ph[k];
    }
}

/* La clé d'une relève est sa messagerie en forme littéraire canonique (« du cabinet conservé »), la même que le programme
 * soit écrit en forme littéraire ou compacte, ou réécrit par l'imprimeur : la base s'en souvient. Deux écritures d'une même
 * messagerie font une seule échéance. */
static void cles_des_releves(Analyse *a, Noeud *racine, Diagnostic *diag) {
    Noeud **liste = NULL;
    size_t nb = 0;
    releves_de(racine->enfants, racine->nb_enfants, &liste, &nb);
    Programme vue;
    memset(&vue, 0, sizeof vue);
    vue.phrases = racine->enfants;
    vue.nb = racine->nb_enfants;
    for (size_t k = 0; k < nb; k++) {
        Noeud *e = liste[k];
        char *texte3 = imprimer_complement(&vue, e->enfants[2]);   /* « du … », « de la … », « d'… » */
        free(e->texte3);
        e->texte3 = texte3;
        free(e->texte);
        e->texte = echeance_phrase_courriel(texte3, 1);
        for (size_t q = 0; q < k && !a->echec; q++)
            if (strcmp(liste[q]->texte, e->texte) == 0) {
                char *ecrite = echeance_phrase_courriel(texte3, 0);
                a->echec = 1;
                diag->message = grym_formater("« %s » existe déjà (ligne %d) : réunis les deux blocs.", ecrite, liste[q]->ligne);
                diag->ligne = e->ligne;
                diag->colonne = e->colonne;
                free(ecrite);
            }
    }
    free(liste);
}

/* Efface (garde seulement les sauts de ligne) la déclaration de premier niveau qui contient la ligne l (à partir de 1).
 * Rend 0 si aucune ligne sans retrait ne la précède, ou si rien n'a changé. */
static int effacer_declaration(char *t, size_t taille, int l) {
    size_t nb = 1;
    for (size_t k = 0; k < taille; k++) nb += t[k] == '\n';
    size_t *debut = grym_allouer((nb + 1) * sizeof *debut);
    size_t q = 0;
    debut[q++] = 0;
    for (size_t k = 0; k < taille; k++) if (t[k] == '\n') debut[q++] = k + 1;
    debut[q] = taille + 1;   /* au-delà de la dernière ligne */
    if (l < 1 || (size_t)l > nb) { free(debut); return 0; }
    #define TETE(x) (debut[x] < taille && t[debut[x]] != ' ' && t[debut[x]] != '\t' && t[debut[x]] != '\n' && t[debut[x]] != '\r')
    long s = l - 1;
    while (s >= 0 && !TETE((size_t)s)) s--;
    if (s < 0) { free(debut); return 0; }
    size_t e = (size_t)s + 1;
    while (e < nb && !TETE(e)) e++;
    #undef TETE
    const size_t de = debut[s], a = e < nb ? debut[e] : taille;
    int change = 0;
    for (size_t k = de; k < a && k < taille; k++)
        if (t[k] != '\n' && t[k] != ' ') { t[k] = ' '; change = 1; }
    free(debut);
    return change;
}

size_t erreurs_suivantes(const char *source, size_t taille, const char *chemin, int compact,
                         const Diagnostic *premiere, Diagnostic *suite, size_t max) {
    if (!premiere || !premiere->message || premiere->ligne <= 0 || premiere->fichier || max == 0) return 0;
    char *t = grym_allouer(taille + 1);
    memcpy(t, source, taille);
    t[taille] = '\0';
    size_t n = 0;
    int ligne = premiere->ligne;
    while (n < max && effacer_declaration(t, taille, ligne)) {
        Portee *p = portee_creer();
        if (chemin) portee_fichier(p, chemin);
        Programme prog = {0};
        Diagnostic d = {0};
        const int ok = compact ? analyser_compact(t, taille, p, &prog, &d) : analyser(t, taille, p, 0, &prog, &d);
        programme_liberer(&prog);
        portee_detruire(p);
        if (ok || !d.message || d.ligne <= 0 || d.fichier) { diagnostic_liberer(&d); break; }
        suite[n++] = d;
        ligne = d.ligne;
    }
    free(t);
    return n;
}

/* ---------------------------------------------------------------- */
/* Aide à la saisie (§ 8, charte art. 9)                            */
/* ---------------------------------------------------------------- */

/* Lettre au sens du lexeur (Latin-1, œ, Ÿ) ou chiffre. */
static int car_de_mot(uint32_t c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
        || (c >= 0xC0 && c <= 0xFF && c != 0xD7 && c != 0xF7)
        || c == 0x152 || c == 0x153 || c == 0x178;
}

/* Début du mot en cours de frappe à la fin de la source (taille si aucun). */
static size_t debut_mot_partiel(const char *s, size_t taille) {
    size_t i = taille;
    while (i > 0) {
        size_t k = i - 1;
        while (k > 0 && ((unsigned char)s[k] & 0xC0) == 0x80) k--;
        const unsigned char *p = (const unsigned char *)s + k;
        uint32_t c;
        if (*p < 0x80) c = *p;
        else if ((*p & 0xE0) == 0xC0 && k + 1 < taille) c = ((uint32_t)(p[0] & 0x1F) << 6) | (p[1] & 0x3F);
        else break;
        if (!car_de_mot(c)) break;
        i = k;
    }
    if (i < taille && s[i] >= '0' && s[i] <= '9') return taille; /* un nombre, pas un mot */
    if (i > 0 && s[i - 1] == '[') i--;                           /* nom entre crochets commencé */
    return i;
}

/* Minuscules pour comparer : ASCII, Latin-1 (À → à), Œ → œ. */
static char *plier(const char *s, size_t n) {
    char *r = grym_allouer(n + 1);
    memcpy(r, s, n);
    r[n] = '\0';
    for (size_t k = 0; k < n; k++) {
        unsigned char c = (unsigned char)r[k];
        if (c >= 'A' && c <= 'Z') r[k] = (char)(c + 32);
        else if (c == 0xC3 && k + 1 < n) {
            unsigned char d = (unsigned char)r[k + 1];
            if (d >= 0x80 && d <= 0x9E && d != 0x97) r[k + 1] = (char)(d + 0x20);
            k++;
        } else if (c == 0xC5 && k + 1 < n && (unsigned char)r[k + 1] == 0x92) {
            r[k + 1] = (char)0x93;
            k++;
        }
    }
    return r;
}

static void proposer(Suggestions *r, const char *item, const char *prefixe, size_t lp, int generique) {
    if (lp) {
        if (generique || strlen(item) < lp) return;
        char *a = plier(item, lp), *b = plier(prefixe, lp);
        int ok = strcmp(a, b) == 0;
        free(a);
        free(b);
        if (!ok) return;
    }
    for (size_t k = 0; k < r->nb; k++)
        if (strcmp(r->items[k], item) == 0) return;
    char **it = grym_allouer((r->nb + 1) * sizeof *it);
    if (r->nb) memcpy(it, r->items, r->nb * sizeof *it);
    free(r->items);
    r->items = it;
    r->items[r->nb++] = grym_dupliquer(item);
}

Suggestions suites_valides(const char *source, size_t taille) {
    return suites_valides_fichier(source, taille, NULL);
}

/* Le début de la source ne contient que des remarques et des phrases « Utiliser » : on peut encore en écrire une. */
static int tete_de_fichier(const char *source, size_t taille) {
    char *err = NULL;
    Lexeur *lx = lexeur_creer(source, taille, &err);
    if (!lx) { free(err); return 0; }
    int ok = 1, etat = 0;   /* 0 : début de phrase ; 1 : dans une phrase de tête (« Utiliser … », « Cette bibliothèque est
                               … », 2.61), jusqu'à son point */
    for (;;) {
        Jeton t = lexeur_suivant(lx);
        int fin = t.type == J_FIN || t.type == J_ERREUR;
        if (!fin) {
            int m = t.type == J_MOT;
            if (etat == 0 && t.type == J_REMARQUE) {}
            else if (etat == 0 && m && (strcmp(t.valeur, "utiliser") == 0 || strcmp(t.valeur, "cette") == 0
                                        || strcmp(t.valeur, "ce") == 0)) etat = 1;
            else if (etat == 1 && t.type == J_POINT) etat = 0;
            else if (etat == 1 && (t.type == J_TEXTE || t.type == J_VIRGULE || t.type == J_NOMBRE
                                   || (m && (strcmp(t.valeur, "la") == 0 || strcmp(t.valeur, "bibliothèque") == 0
                                             || strcmp(t.valeur, "est") == 0 || strcmp(t.valeur, "version") == 0
                                             || strcmp(t.valeur, "fichier") == 0 || strcmp(t.valeur, "interne") == 0
                                             || strcmp(t.valeur, "à") == 0 || strcmp(t.valeur, "sa") == 0)))) {}
            else ok = 0;
        }
        jeton_liberer(&t);
        if (fin || !ok) break;
    }
    lexeur_detruire(lx);
    return ok && etat == 0;
}

Suggestions suites_valides_fichier(const char *source, size_t taille, const char *chemin) {
    Suggestions r = { NULL, 0 };
    size_t d = debut_mot_partiel(source, taille);
    const char *pre = source + d;
    size_t lp = taille - d;

    Portee *portee = portee_creer();
    portee_fichier(portee, chemin);
    Programme prog;
    Diagnostic diag;
    Capture c = { 0, 0, NULL, 0, NULL, NULL, 0 };
    if (analyser_interne(source, d, portee, 0, &prog, &diag, &c, 0)) programme_liberer(&prog);
    else diagnostic_liberer(&diag);
    portee_detruire(portee);

    if (c.valide) {
        unsigned m = c.att;
        if (m & A_DEBUT) {
            proposer(&r, "Le", pre, lp, 0);
            proposer(&r, "La", pre, lp, 0);
            proposer(&r, "L'", pre, lp, 0);
            proposer(&r, "Afficher", pre, lp, 0);
            proposer(&r, "Si", pre, lp, 0);
            proposer(&r, "Tant que", pre, lp, 0);
            proposer(&r, "Répéter", pre, lp, 0);
            proposer(&r, "Pour chaque", pre, lp, 0);
            proposer(&r, "Selon", pre, lp, 0);
            proposer(&r, "Essayer", pre, lp, 0);
            proposer(&r, "Refuser", pre, lp, 0);
            proposer(&r, "Signaler", pre, lp, 0);   /* § 22.22 */
            proposer(&r, "Chaque", pre, lp, 0);   /* une règle (§ 16.14) */
            proposer(&r, "Saisir à nouveau", pre, lp, 0);
            proposer(&r, "Pour", pre, lp, 0);
            proposer(&r, "Quand on", pre, lp, 0);          /* écrans (§ 22) */
            proposer(&r, "Ouvrir l'écran", pre, lp, 0);
            proposer(&r, "Les écrans ont", pre, lp, 0);          /* apparence (§ 22.5) */
            proposer(&r, "Les nombres s'affichent", pre, lp, 0); /* style des nombres (§ 4.1) */
            proposer(&r, "Remarque :", pre, lp, 0);
            if (tete_de_fichier(source, d)) proposer(&r, "Utiliser", pre, lp, 0);   /* en tête seulement (§ 21) */
            for (size_t k = 0; k < c.nb_noms; k++)
                if (c.sortes[k] == S_ACTION) {
                    /* une action commence la phrase : « Relancer » */
                    char *x = grym_dupliquer(c.noms[k]);
                    if (x[0] >= 'a' && x[0] <= 'z') x[0] = (char)(x[0] - 32);
                    proposer(&r, x, pre, lp, 0);
                    free(x);
                }
        }
        if (m & (A_VALEUR | A_NOM))
            for (size_t k = 0; k < c.nb_noms; k++) {
                if (c.sortes[k] == S_ACTION) continue;
                /* Un nom qui contient un mot réservé se propose entre crochets (§ 2.2). */
                if (nom_a_crochets(c.noms[k])) {
                    char *x = grym_formater("[%s]", c.noms[k]);
                    proposer(&r, x, pre, lp, 0);
                    free(x);
                } else {
                    proposer(&r, c.noms[k], pre, lp, 0);
                }
            }
        for (size_t k = 0; k < c.nb_mots; k++) proposer(&r, c.mots[k], pre, lp, 0);
        if (m & A_NOUVEAU) proposer(&r, "(nouveau nom)", pre, lp, 1);
        if (m & A_VALEUR) {
            proposer(&r, "(nombre)", pre, lp, 1);
            proposer(&r, "(", pre, lp, 1);
            proposer(&r, "−", pre, lp, 1);
        }
        if (m & A_BOUCLE) {
            proposer(&r, "Sortir de la boucle", pre, lp, 0);
            proposer(&r, "Passer au tour suivant", pre, lp, 0);
        }
        if (m & A_BOOLEEN) { proposer(&r, "vrai", pre, lp, 0); proposer(&r, "faux", pre, lp, 0); }
        if (m & A_TEXTE) proposer(&r, "« … »", pre, lp, 1);
        if (m & A_OP_ADD) { proposer(&r, "+", pre, lp, 1); proposer(&r, "−", pre, lp, 1); }
        if (m & A_OP_MUL) { proposer(&r, "×", pre, lp, 1); proposer(&r, "÷", pre, lp, 1); }
        if (m & A_OP_PUISS) proposer(&r, "^", pre, lp, 1);
        if (m & A_COMPARAISON) {
            proposer(&r, "est", pre, lp, 0);
            proposer(&r, "n'est pas", pre, lp, 0);
            static const char *const SYMBOLES[] = { "=", "≠", "<", ">", "≤", "≥" };
            for (size_t k = 0; k < 6; k++) proposer(&r, SYMBOLES[k], pre, lp, 1);
        }
        if (m & A_LOGIQUE) { proposer(&r, "et", pre, lp, 0); proposer(&r, "ou", pre, lp, 0); }
        if (m & A_PAR_FERM) proposer(&r, ")", pre, lp, 1);
        if (m & A_SUITE_SI) { proposer(&r, ",", pre, lp, 1); proposer(&r, ":", pre, lp, 1); }
        if (m & A_VERBE) { proposer(&r, "vaut", pre, lp, 0); proposer(&r, "devient", pre, lp, 0); }
        if (m & A_PUIS) proposer(&r, "puis", pre, lp, 0);
        if (m & A_POINT) proposer(&r, ".", pre, lp, 1);
    }
    for (size_t k = 0; k < c.nb_mots; k++) free(c.mots[k]);
    free(c.mots);
    for (size_t k = 0; k < c.nb_noms; k++) free(c.noms[k]);
    free(c.noms);
    free(c.sortes);
    return r;
}

void suggestions_liberer(Suggestions *s) {
    for (size_t k = 0; k < s->nb; k++) free(s->items[k]);
    free(s->items);
    s->items = NULL;
    s->nb = 0;
}

void programme_liberer(Programme *p) {
    for (size_t i = 0; i < p->nb; i++) noeud_liberer(p->phrases[i]);
    free(p->phrases);
    p->phrases = NULL;
    p->nb = 0;
    for (size_t i = 0; i < p->nb_fichiers; i++) free(p->fichiers[i]);
    free(p->fichiers);
    p->fichiers = NULL;
    p->nb_fichiers = 0;
}

int programme_declarations_seules(const Programme *p) {
    for (size_t k = 0; k < p->nb; k++)
        if (!phrase_de_declaration(p->phrases[k])) return 0;
    return 1;
}

void diagnostic_liberer(Diagnostic *d) {
    free(d->message);
    d->message = NULL;
    free(d->fichier);
    d->fichier = NULL;
}
