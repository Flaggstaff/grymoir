/* GrymoiR : compilateur de l'arbre vers le bytecode, v0.2 */
#include "compilateur.h"
#include "chemins.h"
#include "imprimeur.h"
#include "texte.h"
#include "messages.h"
#include "textes.h"
#include "libelles.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Boucle en cours : où va « Passer au tour suivant », quels sauts « Sortir » doit corriger. */
/* 3.64 : les modes sont à chaque fil (GRYM_PAR_FIL) : on les pose dans le fil qui compile */
static GRYM_PAR_FIL int mode_exemples = 0;   /* grym exemples (grammaire, § 9.6) */
static GRYM_PAR_FIL int mode_scenario = 0;   /* grym scenarios (§ 9.7) : le rang du scénario à jouer, à partir de 1 ; 0 hors de ce mode */
static GRYM_PAR_FIL int nb_scenarios_vus = 0;
static int declaration_de_scenario(TypeNoeud t);
static GRYM_PAR_FIL char *titre_scenario = NULL;   /* le titre du scénario compilé en mode scénario */
static GRYM_PAR_FIL int mode_messagerie = 0;       /* 3.65 : avec mode_echeance, la messagerie d'une relève, sans le bloc */
static GRYM_PAR_FIL char *mode_echeance = NULL;    /* la clé de l'échéance compilée seule (3.52), NULL hors de ce mode */
static GRYM_PAR_FIL char *mode_publication = NULL; /* l'écran photographié seul (3.56), NULL hors de ce mode */
static const Noeud *phrase_suivante = NULL;   /* la phrase qui suit celle qu'on compile dans son bloc, ou NULL (3.52) */

typedef struct {
    size_t suivant;          /* cible de « Passer », si elle est déjà connue */
    int suivant_connu;
    size_t *sorties, nb_sorties;
    size_t *suivants, nb_suivants;   /* « Passer » en attente de leur cible */
    int essais;              /* essais ouverts à l'entrée de la boucle */
    int langues;             /* 3.163 : portées de langue ouvertes à l'entrée de la boucle */
} Boucle;

typedef struct {
    Bloc *b;           /* bloc en cours de compilation */
    Module *module;
    Diagnostic *diag;
    int echec;
    Boucle *boucles;
    size_t nb_boucles;
    int essais;        /* blocs « Essayer » ouverts autour de la phrase en cours (§ 18) */
    const Programme *programme;
    const char *fichier;   /* fichier utilisé dont on compile les déclarations (§ 21), NULL pour le principal */
    const Noeud **regles;  /* les règles du projet, fichiers utilisés compris (§ 16.14), dans l'ordre de lecture */
    char **cles;           /* la clé de chaque règle : son arbre décrit, avant que son calcul ne soit renommé */
    size_t nb_regles;
    int traduit;           /* 3.133 : le programme a un catalogue (CATALOGUE émise) ; sans lui, jamais de TRADUIRE */
    int parle;             /* 3.138 : le programme dit « L'application parle … » ; sans elle, jamais de TRADUIRE_VALEUR */
    int lettres_rendues;   /* 3.158 (ruling 27 précisé) : on compile un morceau du premier niveau d'un texte montré, hors
                            * portée (Afficher, texte d'écran ou de document) ; un « … en toutes lettres » y convertit sous
                            * TEXTE_RENDU 1 … 0, dans la langue de rendu à l'exécution (celle de session sans portée
                            * ouverte ; celle de la portée pour une action appelée depuis elle, ruling 19) */
    int en_portee;         /* 3.158 : on compile la phrase ou la valeur d'une portée de langue écrite ; son texte rendu se
                            * marque (rendu_actif), comme partout dans un programme qui dit « L'application parle … » */
    int langues;           /* 3.163 : portées de langue ouvertes autour de la phrase en cours (« Dans la langue de x : ») */
    int envoi;             /* 3.163 (ruling 19) : on compile l'objet ou le texte d'un courriel : ses conversions « en toutes
                            * lettres » s'ouvrent par TEXTE_RENDU 3 … 4, qui ne comptent que dans une portée ouverte */
} Compilation;

static void emettre(Compilation *c, CodeInstruction code, long op, int ligne, int colonne);

/* Le nom réservé du calcul de la k-ième règle : le \x01 initial ne s'écrit dans aucune source. */
static char *nom_regle(size_t k) { return grym_formater("\x01règle %lu", (unsigned long)k); }

/* Avant chaque validation (§ 16.14) : si la transaction a écrit, chaque règle parcourt ses objets et refuse au
 * premier qui la viole ; le refus est une erreur comme une autre, qu'un événement rattrape. Une règle dont rien de
 * ce qu'elle a lu la dernière fois n'a changé ne se revérifie pas (docs/vm.md, § 3.3) : RÈGLE_UTILE le dit. */
static void verifier_regles(Compilation *c, int ligne, int colonne) {
    if (!c->nb_regles) return;
    emettre(c, I_BASE_MODIFIEE, 0, ligne, colonne);
    size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ligne, colonne);
    for (size_t k = 0; k < c->nb_regles; k++) {
        char *nom = nom_regle(k);
        long i = bloc_nom(c->b, nom);
        free(nom);
        long cle = bloc_constante(c->b, C_TEXTE, c->cles[k]);
        if (i < 0 || cle < 0) { c->echec = 1; return; }
        emettre(c, I_REGLE_UTILE, cle, ligne, colonne);
        size_t sauter = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ligne, colonne);
        bloc_emettre_appel(c->b, (uint16_t)i, 0, 1, ligne, colonne);
        size_t s = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ligne, colonne);   /* rend vrai : on jette la valeur */
        bloc_corriger_saut(c->b, s, c->b->taille_code);
        emettre(c, I_REGLE_FAITE, cle, ligne, colonne);
        bloc_corriger_saut(c->b, sauter, c->b->taille_code);
    }
    bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
}

static void recenser_regles(Compilation *c, Noeud *const *ph, size_t nb) {
    for (size_t k = 0; k < nb; k++) {
        if (ph[k]->type == P_UTILISER) recenser_regles(c, ph[k]->enfants, ph[k]->nb_enfants);
        else if (ph[k]->type == P_REGLE) {
            const Noeud **t = grym_allouer((c->nb_regles + 1) * sizeof *t);
            char **cl = grym_allouer((c->nb_regles + 1) * sizeof *cl);
            if (c->nb_regles) memcpy(t, c->regles, c->nb_regles * sizeof *t);
            if (c->nb_regles) memcpy(cl, c->cles, c->nb_regles * sizeof *cl);
            free(c->regles);
            free(c->cles);
            c->regles = t;
            c->cles = cl;
            c->cles[c->nb_regles] = noeud_decrire(ph[k]);
            c->regles[c->nb_regles++] = ph[k];
        }
    }
}

static void trop_grand(Compilation *c, const Noeud *n) {
    if (c->echec) return;
    c->echec = 1;
    c->diag->message = grym_dupliquer(
        "Programme trop grand : un bloc accepte au plus 65'536 constantes et 65'536 noms.");
    c->diag->ligne = n->ligne;
    c->diag->colonne = n->colonne;
    c->diag->fichier = c->fichier ? grym_dupliquer(c->fichier) : NULL;
}

static void emettre(Compilation *c, CodeInstruction code, long operande, int ligne, int colonne) {
    bloc_emettre(c->b, code, (uint16_t)(operande < 0 ? 0 : operande), ligne, colonne);
}

static void constante(Compilation *c, TypeConstante type, const char *texte, const Noeud *n, int ligne, int colonne) {
    long k = bloc_constante(c->b, type, texte);
    if (k < 0) { trop_grand(c, n); return; }
    emettre(c, I_CONSTANTE, k, ligne, colonne);
}

static void expression(Compilation *c, const Noeud *n);
static void document(Compilation *c, const Noeud *n, int montrer);
static void portee_langue(Compilation *c, const Noeud *n);
static uint16_t unite_duree(const Noeud *d);
static void appel(Compilation *c, const Noeud *n, int rend);

/* Condition : après son code, la pile porte vrai ou faux. SAUTER_SI_FAUX vérifie
 * au passage que chaque membre de « et » et « ou » est bien un booléen. */
static void logique(Compilation *c, const Noeud *n) {
    int l = n->op_ligne, col = n->op_colonne;
    expression(c, n->enfants[0]);
    if (n->op == 'e') {
        /* g ; si faux → faux ; d ; si faux → faux ; vrai */
        size_t s1 = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        expression(c, n->enfants[1]);
        size_t s2 = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        constante(c, C_BOOLEEN, "vrai", n, l, col);
        size_t s3 = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, s1, c->b->taille_code);
        bloc_corriger_saut(c->b, s2, c->b->taille_code);
        constante(c, C_BOOLEEN, "faux", n, l, col);
        bloc_corriger_saut(c->b, s3, c->b->taille_code);
    } else {
        /* g ; si faux → examiner d ; vrai ; … d ; si faux → faux ; vrai */
        size_t s1 = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        constante(c, C_BOOLEEN, "vrai", n, l, col);
        size_t s2 = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, s1, c->b->taille_code);
        expression(c, n->enfants[1]);
        size_t s3 = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        constante(c, C_BOOLEEN, "vrai", n, l, col);
        size_t s4 = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, s3, c->b->taille_code);
        constante(c, C_BOOLEEN, "faux", n, l, col);
        bloc_corriger_saut(c->b, s2, c->b->taille_code);
        bloc_corriger_saut(c->b, s4, c->b->taille_code);
    }
}

static void comparaison(Compilation *c, const Noeud *n) {
    int l = n->op_ligne, col = n->op_colonne;
    if (n->op == 'E') {   /* « le fichier « x » existe » (3.115) : le chemin seul, le fichier n'est pas lu */
        expression(c, n->enfants[0]->enfants[0]);
        emettre(c, I_FICHIER_EXISTE, 0, l, col);
        if (n->negation) emettre(c, I_NON, 0, l, col);
        return;
    }
    expression(c, n->enfants[0]);
    CodeInstruction code;
    if (n->op == 'm') {   /* « m est parmi les élus » (§ 13.9) : la valeur, l'ensemble, puis PARMI */
        expression(c, n->enfants[1]);
        emettre(c, I_PARMI, 0, l, col);
        if (n->negation) emettre(c, I_NON, 0, l, col);
        return;
    }
    if (n->op == 'k') {   /* « le code de l'écran correspond au code du membre » : la clair, l'empreinte (§ 16.1) */
        expression(c, n->enfants[1]);   /* lu juste avant CORRESPOND : la seule lecture permise d'un mot de passe */
        emettre(c, I_CORRESPOND, 0, l, col);
        return;
    }
    if (n->op == 'c' || n->op == 'd' || n->op == 'f') {   /* contient, commence par, finit par (§ 4.5) */
        expression(c, n->enfants[1]);
        emettre(c, I_CONTIENT, n->op == 'c' ? 0 : n->op == 'd' ? 1 : 2, l, col);
        if (n->negation) emettre(c, I_NON, 0, l, col);
        return;
    }
    if (n->op == 'A' || n->op == 'R') {   /* est absent, est présent (§ 16.9) */
        emettre(c, I_EST_ABSENT, 0, l, col);
        if ((n->op == 'R') != (n->negation != 0)) emettre(c, I_NON, 0, l, col);
        return;
    }
    switch (n->op) {
    case '=': code = I_EGAL; break;
    case '!': code = I_DIFFERENT; break;
    case '<': code = I_INFERIEUR; break;
    case '>': code = I_SUPERIEUR; break;
    case 'l': code = I_INFERIEUR_OU_EGAL; break;
    case 'g': code = I_SUPERIEUR_OU_EGAL; break;
    case 'P': code = I_SUPERIEUR; break;   /* positif : > 0 (sens courant, § 5.1) */
    case 'N': code = I_INFERIEUR; break;   /* négatif : < 0 */
    case '0': code = I_EGAL; break;        /* nul : = 0 */
    default:  code = I_EGAL; break;        /* vrai, faux */
    }
    if (n->nb_enfants > 1)                        expression(c, n->enfants[1]);
    else if (n->op == 'V' || n->op == 'F')        constante(c, C_BOOLEEN, n->op == 'V' ? "vrai" : "faux", n, l, col);
    else                                          constante(c, C_NOMBRE, "0", n, l, col);
    emettre(c, code, 0, l, col);
    if (n->negation) emettre(c, I_NON, 0, l, col);
}

/* Arguments empilés dans l'ordre, puis APPELER (docs/vm.md, § 3). */
static void appel(Compilation *c, const Noeud *n, int rend) {
    if (n->nb_enfants > 255) { trop_grand(c, n); return; }
    for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);
    /* « comme une personne » (§ 13.8) : « saluer␞personne », la version cherchée depuis cette classe */
    char *x = n->texte2 ? grym_formater("%s\x1e%s", n->texte, n->texte2) : grym_dupliquer(n->texte);
    long nom = bloc_nom(c->b, x);
    free(x);
    if (nom < 0) { trop_grand(c, n); return; }
    bloc_emettre_appel(c->b, (uint16_t)nom, (uint8_t)n->nb_enfants, rend, n->ligne, n->colonne);
}

/* ---------------------------------------------------------------- */
/* Recherche dans la base (grammaire, § 16.4)                       */
/* ---------------------------------------------------------------- */

static void expression(Compilation *c, const Noeud *n);

/* Condition « dont » en descripteur ; chaque valeur comparée est calculée ici et devient « ?n ». */
/* La définition d'un adjectif (3.28), dans le programme ou un fichier utilisé ; d'abord pour l'entité, puis ses ancêtres
 * n'étant pas connus ici, pour le nom seul de l'entité écrite dans le nœud. */
static const Noeud *trouver_adjectif(Noeud *const *ph, size_t nb, const char *entite, const char *forme) {
    for (size_t k = 0; k < nb; k++) {
        if (ph[k]->type == P_UTILISER) {
            const Noeud *r = trouver_adjectif(ph[k]->enfants, ph[k]->nb_enfants, entite, forme);
            if (r) return r;
        }
        if (ph[k]->type == P_ADJECTIF && strcmp(ph[k]->texte, entite) == 0 && strcmp(ph[k]->texte2, forme) == 0) return ph[k];
    }
    return NULL;
}

static void condition_dont(Compilation *c, const Noeud *n, Chaine *d, int *parametres) {
    if (n->type == N_GROUPE) { condition_dont(c, n->enfants[0], d, parametres); return; }
    if (n->type == N_ADJECTIF) {   /* « impayées » (3.28) : la condition de sa définition, à sa place */
        const Noeud *def = trouver_adjectif(c->programme->phrases, c->programme->nb, n->texte2, n->texte);
        if (!def) { trop_grand(c, n); return; }
        condition_dont(c, def->enfants[0], d, parametres);
        return;
    }
    if (n->type == N_LOGIQUE) {
        chaine_ajouter(d, n->op == 'e' ? "(e" : "(o");
        condition_dont(c, n->enfants[0], d, parametres);
        condition_dont(c, n->enfants[1], d, parametres);
        chaine_ajouter(d, ")");
        return;
    }
    /* N_COMPARAISON, champ à gauche (vérifié à l'analyse) */
    if (n->negation) chaine_ajouter(d, "(n");
    char op[4] = { '(', n->op, '[', 0 };
    chaine_ajouter(d, op);
    if (n->enfants[0]->texte2) {   /* à travers des liens : « [écriture␜comptabilisation] » (§ 16.4) */
        chaine_ajouter(d, n->enfants[0]->texte2);
        chaine_ajouter(d, "\x1c");
    }
    chaine_ajouter(d, n->enfants[0]->texte);
    chaine_ajouter(d, "]");
    if (n->nb_enfants == 2 && n->enfants[1]->type == N_CHAMP_DONT) {   /* un second champ (3.26) : « [montant] » */
        chaine_ajouter(d, "[");
        if (n->enfants[1]->texte2) { chaine_ajouter(d, n->enfants[1]->texte2); chaine_ajouter(d, "\x1c"); }
        chaine_ajouter(d, n->enfants[1]->texte);
        chaine_ajouter(d, "]");
    } else if (n->nb_enfants == 2) {
        expression(c, n->enfants[1]);
        char t[16];
        snprintf(t, sizeof t, "?%d", ++*parametres);
        chaine_ajouter(d, t);
    }
    chaine_ajouter(d, ")");
    if (n->negation) chaine_ajouter(d, ")");
}

static void chercher(Compilation *c, const Noeud *n) {
    Chaine d = {0};
    chaine_ajouter(&d, n->texte);
    char t[8];
    /* modes 0 à 2 ; 3 à 5 : les mêmes, dans la corbeille (§ 16.12) ; 6 : somme du champ texte2, 7 : dans la corbeille ;
     * 8, 9 : moyenne ; a, b : plus grand ; c, d : plus petit ; e, f : l'objet au plus grand (ou petit) champ texte2 */
    static const char AGREGATS[] = "68ace";
    const char mode = n->forme == 9 ? 'g'   /* « il existe un … conservé » (3.27) : vrai dès le premier objet */
                    : n->forme == 8 ? '0'   /* la liste des objets liés, droite de « parmi » (3.19) */
                    : n->forme >= 3 ? (char)(AGREGATS[n->forme - 3] + (n->negation ? 1 : 0))
                                    : (char)('0' + n->forme + (n->negation ? 3 : 0));
    snprintf(t, sizeof t, "\x1f%c\x1f", mode);
    chaine_ajouter(&d, t);
    if (n->texte2) chaine_ajouter(&d, n->texte2);
    chaine_ajouter(&d, (n->entier & 1) ? "\x1f" "1\x1f" : "\x1f" "0\x1f");
    int parametres = 0;
    /* « les œuvres de bach » (§ 16.10), « les interprètes de o » (§ 16.13) : l'objet en dernier enfant */
    int inverse = n->op == 'I' || n->op == 'M';
    /* la grille d'un agenda (2.74), un enfant N_SI_ECRAN, n'est pas une condition */
    int condition = n->nb_enfants > (size_t)inverse && n->enfants[0]->type != N_SI_ECRAN;
    if (inverse) {
        if (condition) chaine_ajouter(&d, "(e");
        expression(c, n->enfants[n->nb_enfants - 1]);
        char t[16];
        snprintf(t, sizeof t, "(%c?%d", n->op, ++parametres);
        chaine_ajouter(&d, t);
        if (n->op == 'M') { chaine_ajouter(&d, "["); chaine_ajouter(&d, n->texte3); chaine_ajouter(&d, "]"); }
        chaine_ajouter(&d, ")");
    }
    if (condition) condition_dont(c, n->enfants[0], &d, &parametres);
    if (inverse && condition) chaine_ajouter(&d, ")");
    char *texte = chaine_rendre(&d);
    long k = bloc_constante(c->b, C_RECHERCHE, texte);
    free(texte);
    if (k < 0) { trop_grand(c, n); return; }
    emettre(c, I_CHERCHER, k, n->ligne, n->colonne);
    if (n->forme == 9 && (n->entier & 2)) emettre(c, I_NON, 0, n->ligne, n->colonne);   /* « il n'existe aucun … » */
}

/* 3.158 (ruling 27) : un nœud par lequel un morceau du premier niveau d'un texte rendu le reste (comme rendu_morceaux) :
 * « suivi de », un texte suivant, « de x », « … en toutes lettres », lui seul entre parenthèses ; 3.163, les valeurs de « la
 * traduction de « … » avec … » (ruling 5 : chacune écrite comme un morceau de « suivi de » au même endroit). */
static int garde_le_premier_niveau(const Noeud *n) {
    if (n->type == N_COLLAGE || n->type == N_GABARIT || n->type == N_ELISION || n->type == N_TRADUCTION_DE) return 1;   /* 3.163 */
    while (n->type == N_GROUPE) n = n->enfants[0];   /* « (… suivi de …) » reste un morceau, au style français */
    return n->type == N_CONVERSION && n->entier == 8;
}

static void rendu_morceaux(Compilation *c, const Noeud *n, int affichee, int seul);
static int champ_permis_traduit(Compilation *c, const Noeud *n);

/* Un gabarit (3.163) : la clé, une constante texte, puis chaque valeur, puis GABARIT n, qui traduit la clé dans la langue de
 * rendu et en remplit les trous. Chaque valeur s'écrit comme un morceau du premier niveau de « suivi de » au même endroit
 * (ruling 5) : dans un texte rendu (rendu), marquée TEXTE_RENDU 2, au style de la langue si une portée est ouverte à
 * l'exécution ; ailleurs comme « suivi de »
 * l'écrit (dans un texte montré, « … en toutes lettres » dans la langue de session). Jamais TRADUIRE sur une valeur : un
 * texte inséré n'est pas traduit (point 1) ; 3.173 : sauf le champ à valeurs permises inséré seul, lu par TRADUIRE_VALEUR
 * comme « Afficher le moyen de la p. » (« , Zahlung: bar. »). */
static void gabarit_emettre(Compilation *c, const Noeud *n, const char *cle, Noeud *const *valeurs, size_t nb, int rendu) {
    if (nb > 4000) { trop_grand(c, n); return; }
    constante(c, C_TEXTE, cle, n, n->ligne, n->colonne);
    for (size_t k = 0; k < nb; k++) {
        if (champ_permis_traduit(c, valeurs[k])) {   /* 3.173 : « avec le moyen de la pièce », traduit comme Afficher */
            if (rendu) emettre(c, I_TEXTE_RENDU, 2, valeurs[k]->ligne, valeurs[k]->colonne);
            continue;
        }
        if (rendu) rendu_morceaux(c, valeurs[k], 0, 0);
        else expression(c, valeurs[k]);
    }
    emettre(c, I_GABARIT, (long)nb, n->ligne, n->colonne);
}

static void traduction_de(Compilation *c, const Noeud *n, int rendu) {
    gabarit_emettre(c, n, n->texte, n->enfants, n->nb_enfants, rendu);
}

/* Le texte suivant d'un courriel, quand l'application déclare ses langues (3.163) : un gabarit traduit d'un seul tenant,
 * ses « {expression} » devenus « {1} », « {2} »… dans la clé, dans l'ordre (textes_cle_gabarit) ; sinon, comme avant. */
static void texte_suivant_de_courriel(Compilation *c, const Noeud *g, int rendu) {
    char *cle = textes_cle_gabarit(g);
    if (!cle) {   /* refusé plus tôt, par gabarits_verifier : ne se produit pas */
        trop_grand(c, g);
        return;
    }
    Noeud **valeurs = grym_allouer((g->nb_enfants ? g->nb_enfants : 1) * sizeof *valeurs);
    size_t nb = 0;
    for (size_t k = 0; k < g->nb_enfants; k++)
        if (!(g->enfants[k]->type == N_TEXTE && g->enfants[k]->forme == 1)) valeurs[nb++] = g->enfants[k];
    gabarit_emettre(c, g, cle, valeurs, nb, rendu);
    free(valeurs);
    free(cle);
}

static void expression(Compilation *c, const Noeud *n) {
    if (c->echec) return;
    if (c->lettres_rendues && !garde_le_premier_niveau(n)) {   /* une clé, un argument : au français (règle de sûreté) */
        c->lettres_rendues = 0;
        expression(c, n);
        c->lettres_rendues = 1;
        return;
    }
    switch (n->type) {
    case N_ADJECTIF: {   /* « f est impayée » (3.28) : la base cherche cet objet-là avec la définition, mode « g » */
        const Noeud *def = trouver_adjectif(c->programme->phrases, c->programme->nb, n->texte2, n->texte);
        if (!def || n->forme != 1) { trop_grand(c, n); return; }
        Chaine d = {0};
        chaine_ajouter(&d, def->texte);
        chaine_ajouter(&d, "\x1fg\x1f\x1f" "0\x1f(e(S?1)");
        int parametres = 1;
        expression(c, n->enfants[0]);
        condition_dont(c, def->enfants[0], &d, &parametres);
        chaine_ajouter(&d, ")");
        char *texte = chaine_rendre(&d);
        long k = bloc_constante(c->b, C_RECHERCHE, texte);
        free(texte);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_CHERCHER, k, n->ligne, n->colonne);
        if (n->negation) emettre(c, I_NON, 0, n->ligne, n->colonne);
        return;
    }
    case N_NOMBRE:
    case N_TEXTE: {
        long k = bloc_constante(c->b, n->type == N_NOMBRE ? C_NOMBRE : C_TEXTE, n->texte);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_CONSTANTE, k, n->ligne, n->colonne);
        return;
    }
    case N_SUJET:
        emettre(c, I_LIRE_LOCAL, n->local, n->ligne, n->colonne);
        return;
    case N_NOM: {
        if (n->local >= 0) {
            emettre(c, I_LIRE_LOCAL, n->local, n->ligne, n->colonne);
            return;
        }
        long k = bloc_nom(c->b, n->texte);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_LIRE, k, n->ligne, n->colonne);
        return;
    }
    case N_APPEL:
        appel(c, n, 1);
        return;
    case N_NOUVEAU: {
        long k = bloc_nom(c->b, n->texte);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_NOUVEAU, k, n->ligne, n->colonne);
        for (size_t q = 0; q < n->nb_enfants; q++) {
            const Noeud *init = n->enfants[q];
            expression(c, init->enfants[0]);
            long ch = bloc_nom(c->b, init->texte);
            if (ch < 0) { trop_grand(c, n); return; }
            emettre(c, I_INITIALISER_CHAMP, ch, init->ligne, init->colonne);
        }
        if (n->op == 'S') {   /* « saisi » : les champs du bloc ne sont pas demandés (§ 19) */
            Chaine deja = {0};
            for (size_t q = 0; q < n->nb_enfants; q++) {
                if (q) chaine_ajouter(&deja, ", ");
                chaine_ajouter(&deja, n->enfants[q]->texte);
            }
            char *t = chaine_rendre(&deja);
            long k2 = bloc_constante(c->b, C_TEXTE, t);
            free(t);
            if (k2 < 0) { trop_grand(c, n); return; }
            verifier_regles(c, n->ligne, n->colonne);   /* un formulaire valide ce qui précède */
            emettre(c, I_SAISIR, k2, n->ligne, n->colonne);
        }
        return;
    }
    case N_DATE: {
        long k = bloc_constante(c->b, C_DATE, n->texte);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_CONSTANTE, k, n->ligne, n->colonne);
        return;
    }
    case N_AUJOURDHUI:
        emettre(c, I_AUJOURDHUI, 0, n->ligne, n->colonne);
        return;
    case N_HEURE:   /* « 14:30 » : HEURE avec les minutes (§ 14.7) */
        emettre(c, I_HEURE, n->entier, n->ligne, n->colonne);
        return;
    case N_MAINTENANT:
        emettre(c, I_MAINTENANT, 0, n->ligne, n->colonne);
        return;
    case N_ABSENT:
        emettre(c, I_ABSENT, 0, n->ligne, n->colonne);
        return;
    case N_CHERCHER:
        chercher(c, n);
        return;
    case N_ENVOI: {   /* « l'envoi à … de : » (2.42) : l'adresse, puis chaque clé et sa valeur ; un secret s'y lit */
        /* l'opérande : la lecture (bit 0), le corps (bits 1-2 : 0 aucun, 1 objet, 2 tableau), les paires de l'adresse
         * (bits 3-8), les éléments du corps (bits 9-15) (2.43) */
        const long nq = n->entier;
        const long nb = n->op == 'o' ? (long)(n->nb_enfants - 1 - 2 * nq) / 2 : n->op == 't' ? (long)(n->nb_enfants - 1 - 2 * nq) : 0;
        if (nq > 63 || nb > 127) {
            if (!c->echec) {
                c->echec = 1;
                c->diag->message = grym_dupliquer("Un envoi porte au plus 63 valeurs d'adresse et 127 valeurs de corps.");
                c->diag->ligne = n->ligne;
                c->diag->colonne = n->colonne;
                c->diag->fichier = c->fichier ? grym_dupliquer(c->fichier) : NULL;
            }
            return;
        }
        emettre(c, I_ENVOI_DEBUT, 0, n->ligne, n->colonne);
        for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);
        emettre(c, I_ENVOI, n->forme | (n->op == 'o' ? 2 : n->op == 't' ? 4 : 0) | nq << 3 | nb << 9, n->ligne, n->colonne);
        return;
    }
    case N_XML: {   /* « le XML de facture » (2.46) : la racine, l'action qui écrit les éléments, puis le fichier */
        long k = bloc_constante(c->b, C_TEXTE, n->texte2);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_XML_DEBUT, k, n->ligne, n->colonne);
        Noeud ap = *n;
        ap.type = P_APPEL;   /* ses valeurs, s'il en a (2.63), sont celles de l'appel */
        ap.texte2 = NULL;   /* la racine n'est pas une classe : l'action n'a qu'une version */
        ap.texte3 = NULL;
        appel(c, &ap, 0);
        emettre(c, I_XML_FIN, 0, n->ligne, n->colonne);
        return;
    }
    case N_JSON_LISTE: {   /* la liste d'un champ JSON, ou son nombre d'éléments (2.60) */
        expression(c, n->enfants[0]);
        long k = bloc_constante(c->b, C_TEXTE, n->texte);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_JSON_LISTE, k, n->ligne, n->colonne);
        if (n->forme == 1) emettre(c, I_TAILLE_ENSEMBLE, 0, n->ligne, n->colonne);
        return;
    }
    case N_CHAMP_JSON: {   /* « le champ « a.b » de r » (2.42) */
        expression(c, n->enfants[0]);
        long k = bloc_constante(c->b, C_TEXTE, n->texte);
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_CHAMP_JSON, k, n->ligne, n->colonne);
        return;
    }
    case N_WSJTX:   /* « les décodages WSJT [du port p] » (2.88) */
        if (n->nb_enfants) expression(c, n->enfants[0]);
        emettre(c, I_WSJTX, n->nb_enfants ? 1 : 0, n->ligne, n->colonne);
        return;
    case N_LANGUE:   /* « la langue reconnue de t » (2.86) */
        expression(c, n->enfants[0]);
        emettre(c, I_LANGUE, 0, n->ligne, n->colonne);
        return;
    case N_HISTORIQUE:   /* « l'historique de x », « l'historique de la base » (2.85) */
        if (!n->forme) expression(c, n->enfants[0]);
        emettre(c, I_HISTORIQUE, n->forme ? 1 : 0, n->ligne, n->colonne);
        return;
    case N_DERNIERE_SAUVEGARDE:   /* « la dernière sauvegarde de p » (2.85) */
        expression(c, n->enfants[0]);
        emettre(c, I_DERNIERE_SAUVEGARDE, 0, n->ligne, n->colonne);
        return;
    case N_CODE_QR:   /* « le code QR suisse de t » : le texte, puis son image PNG (2.27) */
        expression(c, n->enfants[0]);
        emettre(c, I_CODE_QR, n->forme, n->ligne, n->colonne);
        return;
    case N_DOCUMENT:   /* « le document de quittance » : son PDF, un fichier (2.25) */
        document(c, n, 0);
        return;
    case N_PORTEE_LANGUE:   /* « le document de quittance, en allemand » (3.158) */
        portee_langue(c, n);
        return;
    case N_ECRAN:   /* « l'écran » : l'objet de l'écran ouvert (§ 22.2) */
        emettre(c, I_ECRAN_OBJET, 0, n->ligne, n->colonne);
        return;
    case N_CADRE:   /* la valeur, la largeur, puis CADRER avec le sens (§ 4.2) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_CADRER, (long)n->forme, n->op_ligne, n->op_colonne);
        return;
    case N_POSTES:   /* 3.18 */
        emettre(c, I_POSTES, 0, n->ligne, n->colonne);
        return;
    case N_COURRIEL_RECU:   /* « l'objet du courriel reçu » (3.65) */
        emettre(c, I_COURRIEL_RECU, n->forme, n->ligne, n->colonne);
        return;
    case N_PREVUE:   /* « la date prévue », « l'heure prévue » (3.50) : l'occurrence de l'échéance jouée */
        if (n->forme == 2) emettre(c, I_ARRIVE, 0, n->ligne, n->colonne);   /* « le fichier arrivé » (3.54) */
        else emettre(c, I_PREVUE, n->forme, n->ligne, n->colonne);
        return;
    case N_CONNECTE:   /* 3.17 */
        emettre(c, I_CONNECTE, 0, n->ligne, n->colonne);
        return;
    case N_DOCUMENTS_SORTIS:   /* 3.09 */
        emettre(c, I_DOCUMENTS_SORTIS, 0, n->ligne, n->colonne);
        return;
    case N_PRESSE_PAPIERS:   /* 3.75 */
        emettre(c, I_PRESSE_PAPIERS, 0, n->ligne, n->colonne);
        return;
    case N_LANGUE_APPLICATION:   /* « la langue de l'application » (3.128) */
        emettre(c, I_PASSER_LANGUE, 1, n->ligne, n->colonne);
        return;
    case N_NATIF: {   /* les paramètres du calcul, dans l'ordre, puis NATIF « n␟bibliothèque␟fonction » (3.14) */
        char *d = grym_formater("%lu\x1f%s\x1f%s", (unsigned long)n->nb_enfants, n->texte2, n->texte);
        long k = bloc_constante(c->b, C_TEXTE, d);
        free(d);
        if (k < 0) { trop_grand(c, n); return; }
        for (size_t q = 0; q < n->nb_enfants; q++) expression(c, n->enfants[q]);
        emettre(c, I_NATIF, k, n->ligne, n->colonne);
        return;
    }
    case N_COMMANDE:   /* le programme, [la liste des arguments,] puis COMMANDE 0 ou 1 (§ 15.10) */
        expression(c, n->enfants[0]);
        if (n->nb_enfants > 1) expression(c, n->enfants[1]);
        emettre(c, I_COMMANDE, n->nb_enfants > 1, n->ligne, n->colonne);
        return;
    case N_LIGNES: case N_JSON_ECRIT:   /* la valeur, puis LIGNES ou JSON (§ 15.9) */
        expression(c, n->enfants[0]);
        if (n->type == N_LIGNES && n->nb_enfants > 1) expression(c, n->enfants[1]);   /* le nombre de voix (3.40) */
        emettre(c, n->type == N_LIGNES ? I_LIGNES : I_JSON,
                n->type != N_LIGNES ? 0 : n->forme == 1 ? 1 : n->forme == 2 ? (n->nb_enfants > 1 ? 3 : 2) : 0,
                n->ligne, n->colonne);   /* 1 : segments (3.39) ; 2 : voix, 3 : voix d'un nombre donné (3.40) */
        return;
    case N_LOCAL:   /* une case cachée (2.97) */
        emettre(c, I_LIRE_LOCAL, n->local, n->ligne, n->colonne);
        return;
    case N_TRI: {   /* la liste, [le nom du champ], puis TRIER 1 décroissant | 2 par un champ (§ 13.12) */
        if (n->forme & 16) {   /* par un calcul (2.97) : une boucle qui range sa clé pour chaque élément, puis TRIER | 4 */
            const int L = n->entier, K = n->entier + 1, R = n->entier + 2, E = n->entier + 3, l = n->ligne, col = n->colonne;
            expression(c, n->enfants[0]);
            emettre(c, I_ECRIRE_LOCAL, L, l, col);
            emettre(c, I_LISTE, 0, l, col);
            emettre(c, I_ECRIRE_LOCAL, K, l, col);
            constante(c, C_NOMBRE, "0", n, l, col);
            emettre(c, I_ECRIRE_LOCAL, R, l, col);
            const size_t test = c->b->taille_code;
            emettre(c, I_LIRE_LOCAL, R, l, col);
            emettre(c, I_LIRE_LOCAL, L, l, col);
            emettre(c, I_TAILLE_LISTE, 0, l, col);
            emettre(c, I_INFERIEUR, 0, l, col);
            const size_t sortie = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
            emettre(c, I_LIRE_LOCAL, L, l, col);
            emettre(c, I_LIRE_LOCAL, R, l, col);
            emettre(c, I_ELEMENT, 0, l, col);
            emettre(c, I_ECRIRE_LOCAL, E, l, col);
            emettre(c, I_LIRE_LOCAL, K, l, col);
            expression(c, n->enfants[1]);   /* l'appel du calcul, sur la case E */
            emettre(c, I_AJOUTER, 0, l, col);
            emettre(c, I_ECRIRE_LOCAL, K, l, col);
            emettre(c, I_LIRE_LOCAL, R, l, col);
            constante(c, C_NOMBRE, "1", n, l, col);
            emettre(c, I_ADDITION, 0, l, col);
            emettre(c, I_ECRIRE_LOCAL, R, l, col);
            const size_t retour = bloc_emettre_saut(c->b, I_SAUTER, l, col);
            bloc_corriger_saut(c->b, retour, test);
            bloc_corriger_saut(c->b, sortie, c->b->taille_code);
            emettre(c, I_LIRE_LOCAL, L, l, col);
            emettre(c, I_LIRE_LOCAL, K, l, col);
            emettre(c, I_TRIER, (n->forme & 1) | 4, n->op_ligne ? n->op_ligne : l, n->op_ligne ? n->op_colonne : col);
            return;
        }
        expression(c, n->enfants[0]);
        if (n->texte) {
            long k = bloc_constante(c->b, C_TEXTE, n->texte);
            if (k < 0) { trop_grand(c, n); return; }
            emettre(c, I_CONSTANTE, k, n->ligne, n->colonne);
        }
        emettre(c, I_TRIER, (n->forme & 1) | (n->texte ? 2 : 0), n->op_ligne ? n->op_ligne : n->ligne, n->op_ligne ? n->op_colonne : n->colonne);
        return;
    }
    case N_MATH:   /* les arguments, puis MATH forme | nombre d'arguments × 8 (§ 3.7) */
        if (n->nb_enfants > 4000) { trop_grand(c, n); return; }
        for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);
        emettre(c, I_MATH, (long)n->forme | (long)(n->nb_enfants << 3), n->ligne, n->colonne);
        return;
    case N_TRADUCTION_DE:   /* « la traduction de « … » avec a et b » (3.163) : la clé, les valeurs, puis GABARIT n */
        traduction_de(c, n, 0);
        return;
    case N_GABARIT: {   /* « le texte suivant : » : un texte vide, puis chaque morceau collé, comme « suivi de » (§ 4.7) */
        long k = bloc_constante(c->b, C_TEXTE, "");
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_CONSTANTE, k, n->ligne, n->colonne);
        for (size_t q = 0; q < n->nb_enfants; q++) {
            expression(c, n->enfants[q]);
            emettre(c, I_COLLER, 0, n->enfants[q]->ligne, n->enfants[q]->colonne);
        }
        return;
    }
    case N_COLLAGE:   /* « a suivi de b » : COLLER (§ 4.4) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_COLLER, 0, n->op_ligne, n->op_colonne);
        return;
    case N_ELISION:   /* « de x » : ÉLIDER 0 ; « que x » : ÉLIDER 1 (§ 4.4) */
        expression(c, n->enfants[0]);
        emettre(c, I_ELIDER, n->op == 'q', n->ligne, n->colonne);
        return;
    case N_SORTE:   /* « la sorte de l'échec » : sa case (§ 18.2) */
    case N_MOTIF:   /* « le motif de l'échec » : la case où l'échec l'a rangé (§ 18) */
        emettre(c, I_LIRE_LOCAL, n->local, n->ligne, n->colonne);
        return;
    case N_REPONSE: {   /* la question, puis DEMANDER avec le type (§ 17) */
        expression(c, n->enfants[0]);
        long t = bloc_nom(c->b, n->texte2);
        if (t < 0) { trop_grand(c, n); return; }
        verifier_regles(c, n->ligne, n->colonne);   /* une question valide ce qui précède */
        emettre(c, I_DEMANDER, t, n->ligne, n->colonne);
        return;
    }
    case N_FICHIER:
        expression(c, n->enfants[0]);
        emettre(c, I_LIRE_FICHIER, 0, n->ligne, n->colonne);
        return;
    case N_CHAMP: {
        expression(c, n->enfants[0]);
        long ch = bloc_nom(c->b, n->texte);
        if (ch < 0) { trop_grand(c, n); return; }
        emettre(c, I_LIRE_CHAMP, ch, n->op_ligne, n->op_colonne);
        return;
    }
    case N_ECART:   /* d1, d2, puis ÉCART avec l'unité (§ 14.6) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_ECART, n->op == 'j' ? 0 : n->op == 's' ? 1 : n->op == 'm' ? 2 : n->op == 'n' ? 4 : n->op == 'h' ? 5
                            : n->op == 'o' ? 6 : 3,
                n->ligne, n->colonne);
        return;
    case N_HASARD:   /* les bornes, ou l'ensemble, puis HASARD (§ 3.6) */
        for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);
        emettre(c, I_HASARD, n->forme, n->ligne, n->colonne);
        return;
    case N_ENSEMBLE:   /* les éléments, puis ENSEMBLE n (§ 13.9) */
        if (n->nb_enfants > 65535) { trop_grand(c, n); return; }
        for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);
        emettre(c, n->forme == 1 ? I_LISTE : I_ENSEMBLE, (long)n->nb_enfants, n->ligne, n->colonne);   /* liste : § 13.10 */
        return;
    case N_TABLE: case N_TABLE_LIRE: case N_TABLE_ECRIRE: {
        /* les enfants dans l'ordre, puis le nom de la table (pour les messages), puis TABLE n (les paires), TABLE_LIRE,
         * TABLE_ECRIRE forme ; « perdent » (forme 2) n'a pas de message, donc pas de nom (§ 13.11) */
        if (n->nb_enfants > 2 * 32767) { trop_grand(c, n); return; }
        for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);
        if (!(n->type == N_TABLE_ECRIRE && n->forme == 2)) {
            const char *nom = n->type == N_TABLE ? n->texte : n->type == N_TABLE_LIRE ? n->enfants[1]->texte : n->enfants[0]->texte;
            long k = bloc_constante(c->b, C_TEXTE, nom ? nom : "");
            if (k < 0) { trop_grand(c, n); return; }
            emettre(c, I_CONSTANTE, k, n->ligne, n->colonne);
        }
        emettre(c, n->type == N_TABLE ? I_TABLE : n->type == N_TABLE_LIRE ? I_TABLE_LIRE : I_TABLE_ECRIRE,
                n->type == N_TABLE ? (long)(n->nb_enfants / 2) : n->type == N_TABLE_ECRIRE ? n->forme : 0, n->ligne, n->colonne);
        return;
    }
    case N_TABLE_LISTE:   /* la table, puis TABLE_LISTE 0 (les clés) ou 1 (les valeurs) (§ 13.11) */
        expression(c, n->enfants[0]);
        emettre(c, I_TABLE_LISTE, n->forme, n->ligne, n->colonne);
        return;
    case N_EXTRAIRE:   /* les enfants dans l'ordre, puis EXTRAIRE forme (§ 4.6) */
        for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);
        emettre(c, I_EXTRAIRE, n->forme, n->ligne, n->colonne);
        return;
    case N_RANG:   /* la liste, [le rang], puis RANG 0 (un rang), 1 (le premier), 2 (le dernier) (§ 13.10) */
        for (size_t k = 0; k < n->nb_enfants; k++) expression(c, n->enfants[k]);   /* une tranche (3.48) : RANG 3, 4, 5 */
        emettre(c, I_RANG, n->forme == 2 ? 1 : n->forme == 3 ? 2 : n->forme >= 4 ? (unsigned)n->forme - 1 : 0, n->ligne, n->colonne);
        return;
    case N_AJOUT:
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_AJOUTER, n->op == 'p', n->ligne, n->colonne);
        return;
    case N_TAILLE:
        expression(c, n->enfants[0]);
        emettre(c, I_TAILLE_ENSEMBLE, 0, n->ligne, n->colonne);
        return;
    case N_JOINDRE:
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_JOINDRE, 0, n->ligne, n->colonne);
        return;
    case N_REMPLACER:   /* le texte, ce qu'on cherche, le remplaçant, puis REMPLACER (2.81) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        expression(c, n->enfants[2]);
        emettre(c, I_REMPLACER, 0, n->ligne, n->colonne);
        return;
    case N_MOTS:   /* le texte, puis MOTS ; leur nombre : TAILLE_ENSEMBLE (2.81) */
        expression(c, n->enfants[0]);
        emettre(c, I_MOTS, 0, n->ligne, n->colonne);
        if (n->forme == 1) emettre(c, I_TAILLE_ENSEMBLE, 0, n->ligne, n->colonne);
        return;
    case N_PORTS:   /* la liste des ports série (2.82) */
        emettre(c, I_PORTS, 0, n->ligne, n->colonne);
        return;
    case N_PORT_SERIE:   /* le port, la question, la vitesse, puis PORT_SERIE (2.82) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        expression(c, n->enfants[2]);
        emettre(c, I_PORT_SERIE, 0, n->ligne, n->colonne);
        return;
    case N_SANS:   /* le texte, ce qui s'en retire, puis RETIRER (2.64) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_RETIRER, 0, n->ligne, n->colonne);
        return;
    case N_COLONNE:   /* la ligne, le titre, puis COLONNE (§ 15.5) */
        expression(c, n->enfants[1]);
        expression(c, n->enfants[0]);
        emettre(c, I_COLONNE, 0, n->ligne, n->colonne);
        return;
    case N_RESTE:   /* le dividende, le diviseur, puis RESTE (§ 3.5) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_RESTE, 0, n->ligne, n->colonne);
        return;
    case N_CONVERSION:   /* la valeur, puis CONVERTIR vers la cible (§ 4.5) */
        if (c->lettres_rendues) {   /* n->entier == 8 : un morceau « … en toutes lettres » d'un texte montré */
            c->lettres_rendues = 0;
            expression(c, n->enfants[0]);
            c->lettres_rendues = 1;
            emettre(c, I_TEXTE_RENDU, 1, n->op_ligne, n->op_colonne);
            emettre(c, I_CONVERTIR, (long)n->entier, n->op_ligne, n->op_colonne);
            emettre(c, I_TEXTE_RENDU, 0, n->op_ligne, n->op_colonne);
            return;
        }
        expression(c, n->enfants[0]);
        emettre(c, I_CONVERTIR, (long)n->entier, n->op_ligne, n->op_colonne);
        return;
    case N_ARRONDI:   /* la valeur, le pas, puis ARRONDIR avec le sens (§ 3.4) */
        expression(c, n->enfants[0]);
        expression(c, n->enfants[1]);
        emettre(c, I_ARRONDIR, n->op == 'b' ? 1 : n->op == 'h' ? 2 : n->op == 'e' ? 3 : 0, n->ligne, n->colonne);
        return;
    case N_GROUPE:
        expression(c, n->enfants[0]);
        return;
    case N_BOOLEEN:
        constante(c, C_BOOLEEN, n->texte, n, n->ligne, n->colonne);
        return;
    case N_COMPARAISON:
        comparaison(c, n);
        return;
    case N_LOGIQUE:
        logique(c, n);
        return;
    case N_NEGATION:
        expression(c, n->enfants[0]);
        emettre(c, I_NEGATION, 0, n->ligne, n->colonne);
        return;
    case N_OPERATION: {
        expression(c, n->enfants[0]);
        if (n->enfants[1]->type == N_DUREE) {   /* « d + 3 mois », « d − 1 an » (§ 14.2) */
            const Noeud *d = n->enfants[1];
            expression(c, d->enfants[0]);
            if (n->op == '-') emettre(c, I_NEGATION, 0, n->op_ligne, n->op_colonne);
            emettre(c, I_DECALER, unite_duree(d), n->op_ligne, n->op_colonne);
            return;
        }
        expression(c, n->enfants[1]);
        CodeInstruction code =
            n->op == '+' ? I_ADDITION :
            n->op == '-' ? I_SOUSTRACTION :
            n->op == '*' ? I_MULTIPLICATION :
            n->op == '/' ? I_DIVISION : I_PUISSANCE;
        emettre(c, code, 0, n->op_ligne, n->op_colonne);   /* l'erreur pointera l'opérateur */
        return;
    }
    default:
        return;
    }
}

/* L'opérande de DÉCALER : 0 jours, 1 semaines, 2 mois, 3 années. */
static uint16_t unite_duree(const Noeud *d) {
    return d->op == 'j' ? 0 : d->op == 's' ? 1 : d->op == 'm' ? 2 : d->op == 'n' ? 4 : d->op == 'h' ? 5 : 3;
}

static void ajouter_saut(size_t **liste, size_t *nb, size_t pos) {
    size_t *t = grym_allouer((*nb + 1) * sizeof *t);
    if (*nb) memcpy(t, *liste, *nb * sizeof *t);
    free(*liste);
    *liste = t;
    (*liste)[(*nb)++] = pos;
}

static void entrer_boucle(Compilation *c, size_t suivant, int connu) {
    Boucle *t = grym_allouer((c->nb_boucles + 1) * sizeof *t);
    if (c->nb_boucles) memcpy(t, c->boucles, c->nb_boucles * sizeof *t);
    free(c->boucles);
    c->boucles = t;
    Boucle *b = &c->boucles[c->nb_boucles++];
    b->suivant = suivant;
    b->suivant_connu = connu;
    b->sorties = b->suivants = NULL;
    b->nb_sorties = b->nb_suivants = 0;
    b->essais = c->essais;
    b->langues = c->langues;
}

/* Quitter n essais sans échec : « Sortir de la boucle » ou « Rendre » depuis un bloc « Essayer » (§ 18). */
static void quitter_essais(Compilation *c, int n, const Noeud *ph) {
    for (int k = 0; k < n; k++) emettre(c, I_FIN_ESSAI, 0, ph->ligne, ph->colonne);
}

/* Quitter n portées de langue (3.163) : « Rendre », « Sortir de la boucle », « Passer au tour suivant » depuis un bloc
 * « Dans la langue de x : » ; LANGUE_FIN rend la langue de rendu d'avant chacune. */
static void quitter_langues(Compilation *c, int n, const Noeud *ph) {
    for (int k = 0; k < n; k++) emettre(c, I_LANGUE_FIN, 0, ph->ligne, ph->colonne);
}

/* Fixe la cible des « Passer » en attente (tour suivant). */
static void cible_suivant(Compilation *c, size_t cible) {
    Boucle *b = &c->boucles[c->nb_boucles - 1];
    for (size_t k = 0; k < b->nb_suivants; k++) bloc_corriger_saut(c->b, b->suivants[k], cible);
    b->nb_suivants = 0;
    b->suivant = cible;
    b->suivant_connu = 1;
}

/* Termine la boucle : les « Sortir » sautent ici. */
static void sortir_boucle(Compilation *c) {
    Boucle *b = &c->boucles[--c->nb_boucles];
    for (size_t k = 0; k < b->nb_sorties; k++) bloc_corriger_saut(c->b, b->sorties[k], c->b->taille_code);
    free(b->sorties);
    free(b->suivants);
}

static void echouer_si(Compilation *c, const char *message, const Noeud *n) {
    long k = bloc_constante(c->b, C_TEXTE, message);
    if (k < 0) { trop_grand(c, n); return; }
    emettre(c, I_ECHOUER, k, n->ligne, n->colonne);
}

/* Selon : le sujet est rangé une fois ; chaque cas teste ses conditions dans l'ordre. */
static void condition_de_cas(Compilation *c, const Noeud *e, int case_sujet) {
    if (e->type == N_INTERVALLE) {
        /* Entre deux bornes, dans un ordre quelconque : (s ≥ a et s ≤ b) ou (s ≤ a et s ≥ b).
         * Les bornes peuvent être calculées deux fois : ce sont des expressions sans effet. */
        int l = e->ligne, col = e->colonne;
        emettre(c, I_LIRE_LOCAL, case_sujet, l, col);
        expression(c, e->enfants[0]);
        emettre(c, I_SUPERIEUR_OU_EGAL, 0, l, col);
        size_t autre1 = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        emettre(c, I_LIRE_LOCAL, case_sujet, l, col);
        expression(c, e->enfants[1]);
        emettre(c, I_INFERIEUR_OU_EGAL, 0, l, col);
        size_t autre2 = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        constante(c, C_BOOLEEN, "vrai", e, l, col);
        size_t fin1 = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, autre1, c->b->taille_code);
        bloc_corriger_saut(c->b, autre2, c->b->taille_code);
        emettre(c, I_LIRE_LOCAL, case_sujet, l, col);
        expression(c, e->enfants[0]);
        emettre(c, I_INFERIEUR_OU_EGAL, 0, l, col);
        size_t faux = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        emettre(c, I_LIRE_LOCAL, case_sujet, l, col);
        expression(c, e->enfants[1]);
        emettre(c, I_SUPERIEUR_OU_EGAL, 0, l, col);
        size_t fin2 = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, faux, c->b->taille_code);
        constante(c, C_BOOLEEN, "faux", e, l, col);
        bloc_corriger_saut(c->b, fin1, c->b->taille_code);
        bloc_corriger_saut(c->b, fin2, c->b->taille_code);
        return;
    }
    expression(c, e);   /* N_COMPARAISON dont le sujet est un N_SUJET */
}

static void phrase(Compilation *c, const Noeud *ph);

static void selon(Compilation *c, const Noeud *ph) {
    int cs = ph->entier;
    expression(c, ph->enfants[0]);
    emettre(c, I_ECRIRE_LOCAL, cs, ph->ligne, ph->colonne);
    size_t *vers_fin = NULL, nb_fin = 0;
    for (size_t k = 1; k < ph->nb_enfants && !c->echec; k++) {
        const Noeud *cas = ph->enfants[k];
        if (cas->type != N_CAS) continue;   /* remarques */
        const Noeud *corps = cas->enfants[cas->nb_enfants - 1];
        if (cas->forme == 1) {               /* Autrement */
            phrase(c, corps);
            continue;
        }
        size_t *vers_corps = NULL, nb_corps = 0;
        size_t vers_suivant = 0;
        size_t nb_cond = cas->nb_enfants - 1;
        for (size_t q = 0; q < nb_cond; q++) {
            condition_de_cas(c, cas->enfants[q], cs);
            size_t faux = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, cas->ligne, cas->colonne);
            if (q + 1 < nb_cond) {
                ajouter_saut(&vers_corps, &nb_corps, bloc_emettre_saut(c->b, I_SAUTER, cas->ligne, cas->colonne));
                bloc_corriger_saut(c->b, faux, c->b->taille_code);
            } else {
                vers_suivant = faux;
            }
        }
        for (size_t q = 0; q < nb_corps; q++) bloc_corriger_saut(c->b, vers_corps[q], c->b->taille_code);
        free(vers_corps);
        phrase(c, corps);
        ajouter_saut(&vers_fin, &nb_fin, bloc_emettre_saut(c->b, I_SAUTER, cas->ligne, cas->colonne));
        bloc_corriger_saut(c->b, vers_suivant, c->b->taille_code);
    }
    for (size_t q = 0; q < nb_fin; q++) bloc_corriger_saut(c->b, vers_fin[q], c->b->taille_code);
    free(vers_fin);
}

static void phrases(Compilation *c, Noeud *const *liste, size_t nb) {
    const Noeud *garde = phrase_suivante;
    for (size_t i = 0; i < nb && !c->echec; i++) {
        phrase_suivante = i + 1 < nb ? liste[i + 1] : NULL;   /* « On attend … » suivi de « On voit l'échec … » (3.52) */
        phrase(c, liste[i]);
    }
    phrase_suivante = garde;
}

/* Les échéances du programme, dans l'ordre écrit, celles d'un programme éprouvé par un fichier de scénarios comprises
 * (3.52) : leur rang (à partir de 1) est celui que ÉCHÉANCE 2 empile. */
static void echeances_de(Noeud *const *ph, size_t n, const Noeud ***liste, size_t *nb) {
    for (size_t k = 0; k < n; k++) {
        if (ph[k]->type == P_UTILISER) echeances_de(ph[k]->enfants, ph[k]->nb_enfants, liste, nb);
        if (ph[k]->type != P_ECHEANCE) continue;
        const Noeud **t = grym_allouer((*nb + 1) * sizeof *t);
        if (*nb) memcpy(t, *liste, *nb * sizeof *t);
        free(*liste);
        *liste = t;
        (*liste)[(*nb)++] = ph[k];
    }
}

/* « chaque jour à 07:00␞toutes les 15 minutes » : les clés, dans l'ordre des rangs. */
static char *cles_echeances(const Noeud *const *liste, size_t nb) {
    Chaine ch = {0};
    chaine_ajouter(&ch, "");
    for (size_t k = 0; k < nb; k++) {
        if (k) chaine_ajouter(&ch, "\x1e");
        chaine_ajouter(&ch, liste[k]->texte);
    }
    return chaine_rendre(&ch);
}

static void phrase(Compilation *c, const Noeud *ph);

/* Un événement appelé hors de l'attente (ouverture, fermeture) : ESSAYER ; APPELER ; FIN_ESSAI ; → fin ;
 * raté : ÉCRAN_ERREUR ; fin. */
static void evenement_seul(Compilation *c, const Noeud *ph, const Noeud *q) {
    size_t vers_rate = bloc_emettre_saut(c->b, I_ESSAYER, ph->ligne, ph->colonne);
    long nom = bloc_nom(c->b, q->texte);
    if (nom < 0) { trop_grand(c, ph); return; }
    bloc_emettre_appel(c->b, (uint16_t)nom, 0, 0, ph->ligne, ph->colonne);
    verifier_regles(c, ph->ligne, ph->colonne);   /* dans l'essai : une règle violée n'annule que l'événement */
    emettre(c, I_FIN_ESSAI, 0, ph->ligne, ph->colonne);
    size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
    bloc_corriger_saut(c->b, vers_rate, c->b->taille_code);
    emettre(c, I_ECRAN_ERREUR, 0, ph->ligne, ph->colonne);
    bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
}

/* L'écran de ce nom, et l'événement d'un bouton ou d'une liste, dans tout le programme (§ 22). */
static const Noeud *trouver_ecran(Noeud *const *ph, size_t nb, const char *nom) {
    for (size_t k = 0; k < nb; k++) {
        if (ph[k]->type == P_UTILISER) {
            const Noeud *r = trouver_ecran(ph[k]->enfants, ph[k]->nb_enfants, nom);
            if (r) return r;
        }
        if (ph[k]->type == P_ECRAN && strcmp(ph[k]->texte, nom) == 0) return ph[k];
    }
    return NULL;
}

/* « L'écran X permet d'annuler. » (3.67) est-elle écrite pour cet écran ? */
static int ecran_annulable(Noeud *const *ph, size_t nb, const char *nom) {
    for (size_t k = 0; k < nb; k++) {
        if (ph[k]->type == P_UTILISER && ecran_annulable(ph[k]->enfants, ph[k]->nb_enfants, nom)) return 1;
        if (ph[k]->type == P_ANNULABLE && strcmp(ph[k]->texte, nom) == 0) return 1;
    }
    return 0;
}

/* Le programme, fichiers utilisés compris, a-t-il une phrase d'apparence de cette forme ? 0 : « Les écrans ont … » ;
 * 1 : « Les écrans sont sombres. » (3.85). */
static int apparence_dans(Noeud *const *ph, size_t nb, int forme) {
    for (size_t k = 0; k < nb; k++) {
        if (ph[k]->type == P_UTILISER && apparence_dans(ph[k]->enfants, ph[k]->nb_enfants, forme)) return 1;
        if (ph[k]->type == P_APPARENCE && ph[k]->forme == forme) return 1;
    }
    return 0;
}

static const Noeud *trouver_quand(Noeud *const *ph, size_t nb, const char *ecran, int forme, const char *objet) {
    for (size_t k = 0; k < nb; k++) {
        if (ph[k]->type == P_UTILISER) {
            const Noeud *r = trouver_quand(ph[k]->enfants, ph[k]->nb_enfants, ecran, forme, objet);
            if (r) return r;
        }
        if (ph[k]->type == P_QUAND && ph[k]->forme == forme && strcmp(ph[k]->texte3, ecran) == 0
            && strcmp(ph[k]->enfants[2]->texte, objet) == 0) return ph[k];
    }
    return NULL;
}

/* Les zones de l'écran qu'un corps lit (« le nom de l'écran »), chacune une fois, séparées par U+001E (§ 22.6).
 * testees : 1 pour ne garder que celles dont il teste la présence (« le nom de l'écran est présent »). */
static void zones_lues_ou_testees(const Noeud *n, Chaine *c, int testees) {
    if (!n) return;
    const Noeud *z = NULL;   /* la zone lue ici */
    if (!testees && n->type == N_CHAMP && n->texte && n->nb_enfants == 1 && n->enfants[0] && n->enfants[0]->type == N_ECRAN)
        z = n;
    if (testees && n->type == N_COMPARAISON && (n->op == 'A' || n->op == 'R') && n->nb_enfants >= 1 && n->enfants[0]
        && n->enfants[0]->type == N_CHAMP && n->enfants[0]->texte && n->enfants[0]->nb_enfants == 1
        && n->enfants[0]->enfants[0] && n->enfants[0]->enfants[0]->type == N_ECRAN)
        z = n->enfants[0];
    if (z) {
        int deja = 0;
        for (const char *p = c->d ? c->d : ""; *p && !deja;) {
            const char *f = strchr(p, '\x1e');
            const size_t l = f ? (size_t)(f - p) : strlen(p);
            deja = l == strlen(z->texte) && strncmp(p, z->texte, l) == 0;
            p = f ? f + 1 : p + l;
        }
        if (!deja) {
            if (c->n) chaine_ajouter(c, "\x1e");
            chaine_ajouter(c, z->texte);
        }
    }
    for (size_t k = 0; k < n->nb_enfants; k++) zones_lues_ou_testees(n->enfants[k], c, testees);
}

/* Les zones qu'un événement exige d'emblée (§ 22.6) : celles qu'il lit, sauf celles dont il teste lui-même la présence ;
 * celles-là, il s'en charge, et les lire vides plus loin l'arrête encore, au moment de la lecture. */
static void zones_lues(const Noeud *n, Chaine *c) {
    Chaine lues = {0}, testees = {0};
    zones_lues_ou_testees(n, &lues, 0);
    zones_lues_ou_testees(n, &testees, 1);
    for (const char *p = lues.d ? lues.d : ""; *p;) {
        const char *f = strchr(p, '\x1e');
        const size_t l = f ? (size_t)(f - p) : strlen(p);
        int teste = 0;
        for (const char *q = testees.d ? testees.d : ""; *q && !teste;) {
            const char *g = strchr(q, '\x1e');
            const size_t m = g ? (size_t)(g - q) : strlen(q);
            teste = m == l && strncmp(p, q, l) == 0;
            q = g ? g + 1 : q + m;
        }
        if (!teste) {
            if (c->n) chaine_ajouter(c, "\x1e");
            char *zone = grym_formater("%.*s", (int)l, p);
            chaine_ajouter(c, zone);
            free(zone);
        }
        p = f ? f + 1 : p + l;
    }
    free(lues.d);
    free(testees.d);
}

/* La description d'un écran (ou d'un document, 2.25), constante de ÉCRAN_OUVRIR ; -1 si le programme est trop grand. */
static long description_ecran(Compilation *c, const Noeud *e, const Noeud *ph) {
    (void)ph;
    Chaine d = {0};
    chaine_ajouter(&d, e->texte);
    chaine_ajouter(&d, "\x1f");
    if (e->texte2) chaine_ajouter(&d, e->texte2);
    if (e->taille_titre) chaine_ajouter(&d, e->taille_titre > 0 ? "\x1dg" : "\x1dp");   /* la taille du titre (§ 22.5) */
    if (ecran_annulable(c->programme->phrases, c->programme->nb, e->texte)) chaine_ajouter(&d, "\x1d" "a");   /* 3.67 */
    for (size_t k = 0; k < e->nb_enfants; k++) {
        const Noeud *el = e->enfants[k];
        if (el->type == N_DISPOSITION) {   /* « côte à côte » : H, « l'un sous l'autre » : V, fin du bloc : F */
            if (el->place_dite) {   /* un bloc placé dans un bloc libre : sa place devant sa lettre (§ 22.9) */
                char *pl = grym_formater("\x1f\x1d%d,%d,%d,%d\x1d", el->place[0], el->place[1],
                                         (el->place_dite & 2) ? el->place[2] : 0, (el->place_dite & 4) ? el->place[3] : 0);
                chaine_ajouter(&d, pl);
                free(pl);
                chaine_ajouter(&d, el->forme == 1 ? "H" : el->forme == 2 ? "V" : el->forme == 3 ? "G" : el->forme == 5 ? "O" : "P");
                if (el->forme == 3) chaine_ajouter(&d, el->texte);
                if (el->forme == 3 && (el->entier & 1)) chaine_ajouter(&d, "\x1e" "i");   /* 2.18 */
                continue;
            }
            chaine_ajouter(&d, el->forme == 1 ? "\x1f" "H" : el->forme == 2 ? "\x1f" "V" : el->forme == 3 ? "\x1f" "G"
                               : el->forme == 4 ? "\x1f" "P" : el->forme == 5 ? "\x1f" "O" : el->forme == 6 ? "\x1f" "Q"
                               : el->forme == 7 ? "\x1f" "M" : "\x1f" "F");   /* M : un menu (§ 22.12) */   /* P : en position libre (§ 22.9) ; O, Q : les onglets, un onglet (§ 22.10) */
            if (el->forme == 3 || el->forme == 6 || el->forme == 7) chaine_ajouter(&d, el->texte);   /* « Gadresse » : le titre (§ 22.7) */
            if (el->forme == 3 && (el->entier & 1)) chaine_ajouter(&d, "\x1e" "i");   /* « Gprix ␞ i » : en couleur inversée (2.18) */
            continue;
        }
        chaine_ajouter(&d, "\x1f");
        if (el->place_dite) {   /* « ␝96,16,240,0␝ » devant l'élément : sa place et sa taille, 0 si non dite (§ 22.9) */
            char *pl = grym_formater("\x1d%d,%d,%d,%d\x1d", el->place[0], el->place[1],
                                     (el->place_dite & 2) ? el->place[2] : 0, (el->place_dite & 4) ? el->place[3] : 0);
            chaine_ajouter(&d, pl);
            free(pl);
        }
        if (el->type == N_CHOIX_LANGUE) {   /* « C » : un choix de langue (3.143) ; ses langues, la machine les tient de LANGUES */
            chaine_ajouter(&d, "C");
            continue;
        }
        if (el->type == N_ECOUTE) {   /* « Ustryker ␞ 3000 » : une écoute, et le silence qui coupe, en ms (2.69) */
            char *u = grym_formater("U%s\x1e%d", el->texte, el->entier * 1000);
            chaine_ajouter(&d, u);
            free(u);
            continue;
        }
        if (el->type == N_CHERCHER && el->graphique) {   /* « Rb+ » : un graphique, en barres ou en secteurs, compté ou additionné (§ 22.11) */
            /* « R », la forme et la période en une lettre (b s : sans ; c t : par mois ; d u : par semaine ; e v : par
             * année ; barres puis secteurs), « + » somme ou « n » nombre (§ 22.11) ; deux lettres seulement, pour
             * que l'ancienne lecture ne change pas */
            const int pe = (el->graphique & 8) ? 1 : (el->graphique & 16) ? 2 : (el->graphique & 32) ? 3 : 0;
            const char forme[2] = {"bcdestuv"[(el->graphique & 2 ? 4 : 0) + pe], 0};
            chaine_ajouter(&d, "R");
            chaine_ajouter(&d, forme);
            chaine_ajouter(&d, (el->graphique & 4) ? "+" : "n");
        } else
        chaine_ajouter(&d, el->type == N_CHERCHER ? "L" : el->type == N_BOUTON ? "B"
                         : el->type == N_NOM ? "Z" : el->type == N_IMAGE_ECRAN ? (el->texte ? "I" : "J") : "T");
        if (el->texte) chaine_ajouter(&d, el->texte);   /* « J » : une image calculée, sans fichier écrit (§ 22.8) */
        if (el->type == N_TEXTE_ECRAN && (el->entier & 2048)) chaine_ajouter(&d, "\x1e" "s");   /* en petites capitales (2.20) */
        if (el->type == N_TEXTE_ECRAN && (el->entier & 4096)) chaine_ajouter(&d, "\x1e" "q");   /* la section paiement (2.28) */
        const int mobiles = el->type == N_BOUTON && apparence_dans(c->programme->phrases, c->programme->nb, 2);   /* 3.118 */
        if (el->type == N_BOUTON && ((el->entier & (256 | 512 | 1024)) || el->confirmation || el->raccourci || el->touche || el->destructif || el->coupe || mobiles)) {   /* « Bclients ␞ pte ␝ description ␚ image » (2.14 à 2.17) */
            chaine_ajouter(&d, "\x1e");
            if (el->entier & 256) chaine_ajouter(&d, "p");
            if (el->entier & 512) chaine_ajouter(&d, "t");
            if (el->entier & 1024) chaine_ajouter(&d, "e");   /* à côté du titre, dans l'en-tête */
            if (el->confirmation_si_modifie) chaine_ajouter(&d, "m");
            if (mobiles) chaine_ajouter(&d, "b");   /* il bouge : « Les boutons se déplacent. » (3.118) */
            if (el->destructif) chaine_ajouter(&d, "d");   /* destructif (2.72) */   /* à confirmer si l'écran est modifié (2.67) */
            if (el->indication) { chaine_ajouter(&d, "\x1d"); chaine_ajouter(&d, el->indication); }
            if (el->texte2) { chaine_ajouter(&d, "\x1a"); chaine_ajouter(&d, el->texte2); }
            /* « ␙ question ␘ mot » : à confirmer, en tapant le mot (2.65) */
            if (el->confirmation) { chaine_ajouter(&d, "\x19"); chaine_ajouter(&d, el->confirmation); }
            if (el->confirmation_mot) { chaine_ajouter(&d, "\x18"); chaine_ajouter(&d, el->confirmation_mot); }
            if (el->raccourci) { const char r[3] = {'\x17', el->raccourci, 0}; chaine_ajouter(&d, r); }   /* « ␗ N » (2.68) */
            if (el->touche) { const char r[3] = {'\x16', el->touche, 0}; chaine_ajouter(&d, r); }   /* « ␖ S » : la touche seule (3.103) */
            if (el->coupe) {   /* « ␔ dépôt de fichiers » : la zone qui reçoit les fichiers choisis (3.112) ; en dernier */
                const char *z = el->coupe;
                static const char *const ARTICLES[] = { "le ", "la ", "les ", "un ", "une ", "l'" };
                for (size_t q = 0; q < sizeof ARTICLES / sizeof *ARTICLES; q++)
                    if (strncmp(z, ARTICLES[q], strlen(ARTICLES[q])) == 0) { z += strlen(ARTICLES[q]); break; }
                chaine_ajouter(&d, "\x14");
                chaine_ajouter(&d, z);
            }
        }
        if (el->type == N_CHERCHER && el->texte3) {   /* colonnes choisies : « ␛ écrit ␝ a ␜ b ␞ … » */
            chaine_ajouter(&d, "\x1b");
            char *cols = grym_dupliquer(el->texte3);
            for (char *q = cols; *q; q++) if (*q == '\x1f') *q = '\x1c';
            chaine_ajouter(&d, cols);
            free(cols);
        }
        if (el->type == N_CHERCHER && !el->graphique && (el->entier & 2)) chaine_ajouter(&d, "\x15" "c");   /* en cartes (2.19) */
        if (el->type == N_CHERCHER && el->agenda == 1) chaine_ajouter(&d, "\x15" "a");   /* en agenda (2.74) */
        if (el->type == N_CHERCHER && el->support) chaine_ajouter(&d, "\x15" "s");   /* la liste des pistes d'une ligne de temps (3.109) */
        if (el->type == N_CHERCHER && el->agenda == 2)   /* en ligne de temps (3.69) ; « ␕ tn » : la dernière colonne nomme les pistes (3.91) */
        {   /* « ␕ tc », « ␕ tnc » : la toute dernière colonne colore les objets (3.97) */
            chaine_ajouter(&d, el->pistes_nommees ? "\x15" "tn" : "\x15" "t");
            if (el->couleurs_selon) chaine_ajouter(&d, "c");
            /* « ␕ tncf », « ␕ tff » : les deux dernières colonnes sont les fondus de chaque objet ; « ff » : les quatre
               dernières, deux paires (3.124) */
            if (el->fondus) chaine_ajouter(&d, el->fondus == 4 ? "ff" : "f");
            if (el->dessin) chaine_ajouter(&d, "d");   /* « ␕ tfd » : les trois toutes dernières, le dessin des plans (3.136) */
            if (el->cles) chaine_ajouter(&d, "k");   /* « ␕ tdk » : la toute dernière, les images clés de chaque objet (3.151) */
            if (el->coupe) { chaine_ajouter(&d, "\x16"); chaine_ajouter(&d, el->coupe); }   /* « ␖ Couper » : le bouton de la coupe (3.106) */
        }
        if (el->type == N_CHERCHER && el->apercu) {   /* l'aperçu (3.76) : « ␕ p », puis le nom de la zone de la tête, sans article */
            const char *z = el->indication ? el->indication : "";
            if (!strncmp(z, "le ", 3) || !strncmp(z, "la ", 3)) z += 3;
            else if (!strncmp(z, "l'", 2)) z += 2;
            chaine_ajouter(&d, "\x15" "p");
            chaine_ajouter(&d, z);
            if (el->coupe) {   /* « ␖ prise de voix » : la zone (son) qui reçoit la voix enregistrée (3.115), sans article */
                const char *v = el->coupe;
                if (!strncmp(v, "le ", 3) || !strncmp(v, "la ", 3)) v += 3;
                else if (!strncmp(v, "l'", 2)) v += 2;
                chaine_ajouter(&d, "\x16");
                chaine_ajouter(&d, v);
            }
        }
        if (el->type == N_CHERCHER && el->ecoutes) {   /* « ␕ u 3000 » : des écoutes, et le silence en ms (2.70) */
            char *u = grym_formater("\x15u%d", (el->ecoutes - 1) * 1000);
            chaine_ajouter(&d, u);
            free(u);
        }
        if (el->type == N_NOM) {   /* « Zpays ␞ texte ␞ f » : le type, et « f » si facultative */
            chaine_ajouter(&d, "\x1e");
            chaine_ajouter(&d, el->texte2);
            chaine_ajouter(&d, (el->entier & 1) ? "\x1e" "f" : "\x1e" "-");
            if (el->entier & 2) chaine_ajouter(&d, "m");   /* sur plusieurs lignes (§ 22.6) */
            if (el->entier & 4) chaine_ajouter(&d, "s");   /* en lecture seule */
            if (el->entier & 8) chaine_ajouter(&d, "i");   /* en interrupteur */
            if (el->entier & 16) chaine_ajouter(&d, "p");  /* des choix multiples */
            if (el->entier & 32) chaine_ajouter(&d, "r");  /* avec recherche */
            if (el->entier & 64) chaine_ajouter(&d, "c");  /* masqué */
            if (el->entier & 4096) chaine_ajouter(&d, "d");  /* avec le choix d'un dossier (2.32) */
            if (el->entier & 131072) chaine_ajouter(&d, "g");   /* en curseur (3.141) */
            if (el->place_dite & 8) {   /* « large de 12 caractères » (2.34) : « ␙12 » */
                char w[16];
                snprintf(w, sizeof w, "\x19%d", el->place[2]);
                chaine_ajouter(&d, w);
            }
            if (el->borne_min || el->borne_max) {   /* « ␜ 1 ␛ 99 » : les bornes, l'une ou l'autre vide (§ 22.6) */
                chaine_ajouter(&d, "\x1c");
                if (el->borne_min) chaine_ajouter(&d, el->borne_min);
                chaine_ajouter(&d, "\x1b");
                if (el->borne_max) chaine_ajouter(&d, el->borne_max);
                if (el->pas) {   /* « ␜ 0 ␛ 1 ␓ 0.05 » : le pas d'un curseur, après les bornes (3.141) */
                    chaine_ajouter(&d, "\x13");
                    chaine_ajouter(&d, el->pas);
                }
            }
            if (el->unite) {   /* « ␚ < CHF » : l'unité, « < » devant, « > » derrière (§ 22.6) */
                chaine_ajouter(&d, (el->entier & 128) ? "\x1a<" : "\x1a>");
                chaine_ajouter(&d, el->unite);
            }
            if (el->indication) {   /* « ␝ 4 chiffres » : après les lettres des options, qu'elle ne doit pas brouiller */
                chaine_ajouter(&d, "\x1d");
                chaine_ajouter(&d, el->indication);
            }
        }
    }
    char *desc = chaine_rendre(&d);
    long kd = bloc_constante(c->b, C_TEXTE, desc);
    free(desc);
    return kd;
}

/* Les champs à valeurs permises du programme (§ 16.15, § 22.7), fichiers utilisés compris : pour chacun, son nom, ses
 * valeurs (U+001E entre elles) et le nœud qui le déclare. Rend 1 si voir a rendu 1 (on s'arrête). */
typedef int (*VoirPermises)(void *ctx, const char *champ, const char *valeurs, const Noeud *ou);
static int permises_parcourir(Noeud *const *ph, size_t n, VoirPermises voir, void *ctx) {
    for (size_t k = 0; k < n; k++) {
        const Noeud *p = ph[k];
        if (p->type == P_UTILISER && permises_parcourir(p->enfants, p->nb_enfants, voir, ctx)) return 1;
        if (p->type == P_CLASSE || p->type == P_APTITUDE)
            for (size_t q = 0; q < p->nb_enfants; q++) {
                const Noeud *ch = p->enfants[q];   /* comme la déclaration de la classe : « texte␞à faire␞fini » */
                if (ch->type == N_TEXTE || (ch->entier & ABANDONNE) || !ch->texte3 || ch->forme == 3 || !ch->texte2) continue;
                if (voir(ctx, ch->texte, ch->texte3, ch)) return 1;
            }
        if (p->type == P_ECRAN)
            for (size_t q = 0; q < p->nb_enfants; q++) {
                const Noeud *el = p->enfants[q];
                if (el->type == N_NOM && el->texte3 && voir(ctx, el->texte, el->texte3, el)) return 1;
            }
    }
    return 0;
}

static int permises_nommees(void *ctx, const char *champ, const char *valeurs, const Noeud *ou) {
    (void)valeurs;
    (void)ou;
    return strcmp(champ, (const char *)ctx) == 0;
}

/* Une expression qu'on affiche (3.133) : une constante littérale (« Afficher « Bonjour ». ») est suivie de TRADUIRE quand
 * le programme a un catalogue. Un texte assemblé (« suivi de ») ne se traduit pas : règle de sûreté, conception 7, § 4.2.
 * 3.138 : avec valeurs (« Afficher », un texte calculé d'écran ou de document), le champ montré seul (« Afficher le
 * paiement de f. ») d'un nom qui a des valeurs permises se lit par TRADUIRE_VALEUR au lieu de LIRE_CHAMP, quand le
 * programme dit « L'application parle … » : la machine y traduit une valeur permise de ce champ de la classe de l'objet,
 * et rien d'autre (docs/vm.md, 2.78). Jamais pour « Refuser » ni « Signaler » : leur motif se compare et se range. */
/* Le champ à valeurs permises montré seul (3.138) ou inséré seul dans un gabarit (3.173) : son objet, puis TRADUIRE_VALEUR.
 * Rend 0, sans rien émettre, pour toute autre expression, ou sans « L'application parle … ». */
static int champ_permis_traduit(Compilation *c, const Noeud *n) {
    if (!(c->parle && n->type == N_CHAMP && n->texte && n->nb_enfants == 1
          && permises_parcourir(c->programme->phrases, c->programme->nb, permises_nommees, n->texte)))
        return 0;
    const int lettres = c->lettres_rendues;   /* l'objet du champ n'est pas un morceau */
    c->lettres_rendues = 0;
    expression(c, n->enfants[0]);
    c->lettres_rendues = lettres;
    long ch = bloc_nom(c->b, n->texte);
    if (ch < 0) { trop_grand(c, n); return 1; }
    emettre(c, I_TRADUIRE_VALEUR, ch, n->op_ligne, n->op_colonne);
    return 1;
}

static void expression_affichee(Compilation *c, const Noeud *n, int valeurs) {
    if (valeurs && champ_permis_traduit(c, n)) return;
    expression(c, n);
    if (c->traduit && textes_litteral(n)) emettre(c, I_TRADUIRE, 0, n->ligne, n->colonne);
}

/* Le texte calculé d'un écran ou d'un document (3.133) : chacun de ses morceaux littéraux se traduit, la valeur jointe non
 * (« le texte « Total : » suivi du total ») ; sauf, 3.138, le champ joint qui a des valeurs permises (TRADUIRE_VALEUR). */
static void expression_d_ecran(Compilation *c, const Noeud *n) {
    if ((c->traduit || c->parle) && textes_assemblage_d_ecran(n)) {   /* 3.138 : ses champs aussi, sans catalogue */
        expression_d_ecran(c, n->enfants[0]);
        expression_d_ecran(c, n->enfants[1]);
        emettre(c, I_COLLER, 0, n->op_ligne, n->op_colonne);
        return;
    }
    expression_affichee(c, n, 1);
}

/* Ce qu'un écran relit avant chaque attente, et qu'un document lit une fois (2.25) : listes, états, images, textes. */
/* 3.163 (ruling 19) : dans une application qui déclare ses langues, chaque puits rendu (Afficher, écran, document, courriel,
 * export) marque son texte rendu, dans une portée écrite ou non : une action appelée depuis une portée rend comme elle. La
 * machine décide à l'exécution : le style de la langue seulement dans une portée ouverte ; les lettres d'un texte montré
 * (TEXTE_RENDU 1) dans la langue de rendu, toujours ; celles d'un courriel (TEXTE_RENDU 3) seulement dans une portée. Sans
 * « L'application parle … », rien : le bytecode ne change pas. */
static int rendu_actif(const Compilation *c) { return c->en_portee || c->parle; }

/* 3.158 : TEXTE_RENDU 1 … 0 autour d'une conversion rendue (règle de sûreté : le reste, clés, chemins, « = », garde le style
 * français) ; 3.163 (ruling 19) : dans toute application qui déclare ses langues (rendu_actif), 3 … 4 dans un courriel.
 * Sans la déclaration, rien : le bytecode ne change pas. */
static void texte_rendu(Compilation *c, int debut, int ligne, int colonne) {
    if (rendu_actif(c)) emettre(c, I_TEXTE_RENDU, c->envoi ? (debut ? 3 : 4) : debut, ligne, colonne);
}

/* 3.158 (registre, fix 2) : un texte rendu (rendu_actif : une portée écrite, ou un programme qui dit « L'application
 * parle … », 3.163 ruling 19 ; la machine décide à l'exécution). Seule la conversion finale de chacun de ses morceaux
 * du premier niveau (les deux côtés d'un « suivi de », les trous d'un texte suivant, « de x ») prend le style et la langue du
 * rendu : TEXTE_RENDU 2 écrit un nombre ainsi, et un morceau « … en toutes lettres » convertit sous TEXTE_RENDU 1 … 0. Ce qui
 * est dans un morceau (les arguments de « la valeur de … dans … », un « suivi de » imbriqué dans un argument, une clé, une
 * comparaison) se compile comme ailleurs, au style français. affichee : un texte d'écran ou de document (TRADUIRE, 3.133) ;
 * seul : le texte entier est un seul morceau, que celui qui le reçoit convertit lui-même (ÉCRAN_TEXTE, sous TEXTE_RENDU 1). */
static void rendu_morceaux(Compilation *c, const Noeud *n, int affichee, int seul) {
    const Noeud *g = n;   /* « (16.10.2026 en toutes lettres) » : un morceau entre parenthèses ; un « suivi de » entre
                             parenthèses reste un morceau, au style français, comme un argument */
    while (g->type == N_GROUPE) g = g->enfants[0];
    if (g->type == N_CONVERSION) n = g;
    switch (n->type) {
    case N_COLLAGE:
        rendu_morceaux(c, n->enfants[0], affichee, 0);
        rendu_morceaux(c, n->enfants[1], affichee, 0);
        emettre(c, I_COLLER, 0, n->op_ligne, n->op_colonne);
        return;
    case N_GABARIT: {
        long k = bloc_constante(c->b, C_TEXTE, "");
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_CONSTANTE, k, n->ligne, n->colonne);
        for (size_t q = 0; q < n->nb_enfants; q++) {
            rendu_morceaux(c, n->enfants[q], affichee, 0);
            emettre(c, I_COLLER, 0, n->enfants[q]->ligne, n->enfants[q]->colonne);
        }
        return;
    }
    case N_ELISION:
        rendu_morceaux(c, n->enfants[0], affichee, 0);
        emettre(c, I_ELIDER, n->op == 'q', n->ligne, n->colonne);
        return;
    case N_TRADUCTION_DE:   /* 3.163 : un texte ; ses valeurs, des morceaux du premier niveau (ruling 5) */
        traduction_de(c, n, 1);
        return;
    case N_CONVERSION:
        if (n->entier == 8) {   /* « … en toutes lettres » : sa valeur au style français, la conversion dans la langue */
            expression(c, n->enfants[0]);
            emettre(c, I_TEXTE_RENDU, c->envoi ? 3 : 1, n->op_ligne, n->op_colonne);
            emettre(c, I_CONVERTIR, (long)n->entier, n->op_ligne, n->op_colonne);
            emettre(c, I_TEXTE_RENDU, c->envoi ? 4 : 0, n->op_ligne, n->op_colonne);
            return;
        }
        break;
    default:
        break;
    }
    if (affichee) expression_affichee(c, n, 1);
    else expression(c, n);
    if (!seul) emettre(c, I_TEXTE_RENDU, 2, n->ligne, n->colonne);
}

/* Un texte montré à l'utilisateur, hors d'une portée (Afficher, texte calculé d'un écran ou d'un document) : du texte rendu
 * dans la langue de session (ruling 27 précisé) ; ses morceaux « … en toutes lettres » du premier niveau convertissent sous
 * TEXTE_RENDU 1 … 0. Ailleurs (courriel et export sans portée, clé, chemin, comparaison), la date en toutes lettres est en
 * français. Sans « L'application parle … », la session est française : rien de plus, le bytecode ne change pas. */
static void texte_montre(Compilation *c, const Noeud *n, int d_ecran) {
    c->lettres_rendues = c->parle;
    if (d_ecran) expression_d_ecran(c, n);
    else expression_affichee(c, n, 1);
    c->lettres_rendues = 0;
}

static void relire_ecran(Compilation *c, const Noeud *e, const Noeud *ph) {
    (void)ph;
    if (e->titre_calcule) {   /* le titre calculé (2.33) : ÉCRAN_TEXTE 0xFFFF, relu à chaque tour comme un texte */
        if (rendu_actif(c)) rendu_morceaux(c, e->titre_calcule, 1, 1);   /* 3.158, 3.163 */
        else texte_montre(c, e->titre_calcule, 1);
        texte_rendu(c, 1, e->ligne, e->colonne);   /* un morceau seul : ÉCRAN_TEXTE en fait le texte rendu */
        emettre(c, I_ECRAN_TEXTE, 0xFFFF, e->ligne, e->colonne);
        texte_rendu(c, 0, e->ligne, e->colonne);
    }
    for (size_t k = 0; k < e->nb_enfants; k++) {
        if (e->enfants[k]->type != N_CHERCHER) continue;
        expression(c, e->enfants[k]);
        texte_rendu(c, 1, ph->ligne, ph->colonne);   /* les cellules d'une liste de document */
        emettre(c, I_ECRAN_LISTE, (long)k, ph->ligne, ph->colonne);
        texte_rendu(c, 0, ph->ligne, ph->colonne);
    }
    for (size_t k = 0; k < e->nb_enfants; k++)   /* « actif si », « visible si » : relus à chaque tour (§ 22.6) */
        for (size_t q = 0; q < e->enfants[k]->nb_enfants; q++) {
            const Noeud *si = e->enfants[k]->enfants[q];
            if (si->type != N_SI_ECRAN) continue;
            /* l'image calculée (§ 22.8) : ÉCRAN_IMAGE k × 2 + 1 ouvre la source (un objet absent la rend absente),
             * k × 2 la montre */
            if (si->forme == 5) {   /* la grille d'un agenda (2.74) : ÉCRAN_TEXTE 0x8000 + k */
                expression(c, si->enfants[0]);
                emettre(c, I_ECRAN_TEXTE, (long)(0x8000 | k), si->ligne, si->colonne);
                continue;
            }
            if (si->forme == 4) {   /* le texte calculé (2.24) : sa valeur, relue à chaque tour */
                if (rendu_actif(c)) rendu_morceaux(c, si->enfants[0], 1, 1);   /* 3.158, 3.163 */
                else texte_montre(c, si->enfants[0], 1);
                texte_rendu(c, 1, si->ligne, si->colonne);   /* un morceau seul : ÉCRAN_TEXTE en fait le texte rendu */
                emettre(c, I_ECRAN_TEXTE, (long)k, si->ligne, si->colonne);
                texte_rendu(c, 0, si->ligne, si->colonne);
                continue;
            }
            if (si->forme == 3) emettre(c, I_ECRAN_IMAGE, (long)(k * 2 + 1), si->ligne, si->colonne);
            expression(c, si->enfants[0]);
            if (si->forme == 3) emettre(c, I_ECRAN_IMAGE, (long)(k * 2), si->ligne, si->colonne);
            else emettre(c, I_ECRAN_ETAT, (long)(k * 2 + (si->forme == 2)), si->ligne, si->colonne);
        }
}

/* Les choix filtrés des zones (2.48) : « un patient (patient dont l'archivage est absent) » ; chaque liste, empilée avant
 * que l'écran s'ouvre, remplace le menu de toutes les clés. */
static void filtres_de_zones(Compilation *c, const Noeud *e, const Noeud *ph) {
    for (size_t k = 0; k < e->nb_enfants; k++) {
        const Noeud *el = e->enfants[k];
        if (el->type != N_NOM || !el->titre_calcule) continue;
        expression(c, el->titre_calcule);
        emettre(c, I_ECRAN_FILTRE, (long)k, ph->ligne, ph->colonne);
    }
}

/* « , en allemand », « , dans la langue de x » (3.158, conception 7, § 4.2) : la langue (son nom, ou x), LANGUE_RENDU, la
 * valeur ou la phrase, LANGUE_FIN. L'opérande nomme x pour « La langue du patient de la séance est absente. ». Seul un
 * programme qui dit « L'application parle … » l'écrit (l'analyse refuse la portée sans elle) : sans, rien ne change. */
static void portee_langue(Compilation *c, const Noeud *n) {
    long k;
    if (n->forme == 0) {
        k = bloc_constante(c->b, C_TEXTE, langue_nom(n->langues[0]));
        if (k < 0) { trop_grand(c, n); return; }
        emettre(c, I_CONSTANTE, k, n->ligne, n->colonne);
    } else {
        char *nomme = imprimer_complement(c->programme, n->enfants[1]);   /* « du patient de la séance », « de x » */
        k = bloc_constante(c->b, C_TEXTE, nomme);
        free(nomme);
        if (k < 0) { trop_grand(c, n); return; }
        expression(c, n->enfants[1]);
    }
    emettre(c, I_LANGUE_RENDU, k, n->ligne, n->colonne);
    const int avant = c->en_portee;
    c->en_portee = 1;
    c->langues++;
    if (n->enfants[0]->type == N_DOCUMENT) expression(c, n->enfants[0]);   /* la valeur */
    else phrase(c, n->enfants[0]);   /* Ouvrir, Enregistrer, un courriel, un export ; le N_BLOC de « Dans la langue de x : » */
    c->langues--;
    c->en_portee = avant;
    emettre(c, I_LANGUE_FIN, 0, n->ligne, n->colonne);
}

/* Un document (2.25) : l'écran qu'il déclare, ouvert sans interface, lu une fois, puis rendu en PDF : empilé
 * (montrer = 0), ou montré dans un aperçu d'où l'on imprime (montrer = 1). */
static void document_rendu(Compilation *c, const Noeud *n, int montrer);
static void document(Compilation *c, const Noeud *n, int montrer) {
    const int envoi = c->envoi;   /* 3.163 : un document dans le texte d'un courriel est un texte montré */
    c->envoi = 0;
    document_rendu(c, n, montrer);
    c->envoi = envoi;
}

static void document_rendu(Compilation *c, const Noeud *n, int montrer) {
    const Noeud *e = trouver_ecran(c->programme->phrases, c->programme->nb, n->texte);
    if (!e) { trop_grand(c, n); return; }
    const long kd = description_ecran(c, e, n);
    if (kd < 0) return;
    /* « pour la feuille de l'écran » (3.32) : lu avant l'ouverture, là où « l'écran » est encore celui d'où l'on vient */
    const int pour = n->type == P_OUVRIR && n->nb_enfants == 1 && e->texte3;
    if (pour) {
        expression(c, n->enfants[0]);
        emettre(c, I_ECRIRE_LOCAL, n->local, n->ligne, n->colonne);
    }
    filtres_de_zones(c, e, n);
    emettre(c, I_ECRAN_OUVRIR, kd, n->ligne, n->colonne);
    if (pour) {
        long ko = bloc_nom(c->b, e->texte3);
        if (ko < 0) { trop_grand(c, n); return; }
        emettre(c, I_ECRAN_OBJET, 0, n->ligne, n->colonne);
        emettre(c, I_LIRE_LOCAL, n->local, n->ligne, n->colonne);
        emettre(c, I_ECRIRE_CHAMP, ko, n->ligne, n->colonne);
    }
    relire_ecran(c, e, n);
    emettre(c, I_DOCUMENT, montrer, n->ligne, n->colonne);
}

/* Le modèle caché d'un écran d'un objet (3.30) : le nouvel objet de « pour un nouvel acte : Le soin vaut … », pas
 * encore conservé ; « Enregistrer » part de lui. Un nom qu'aucune zone ne peut porter (une parenthèse). */
#define MODELE_ECRAN "(modèle)"

/* L'écran d'un objet (3.25) : ses zones liées sont celles que l'analyse a marquées (entier 65536), chacune au nom de son
 * champ. L'objet est le champ caché de l'écran qui porte le nom de l'entité (« le salarié de l'écran »). */
static int nom_ou_echec(Compilation *c, const char *nom, int ligne, int colonne, long *k) {
    *k = bloc_nom(c->b, nom);
    if (*k >= 0) return 1;
    Noeud faux = {0};
    faux.ligne = ligne;
    faux.colonne = colonne;
    trop_grand(c, &faux);
    return 0;
}

/* Les zones liées reçoivent les champs de l'objet, s'il est là (« Ouvrir l'écran du salarié pour s. »). L'écran est
 * l'écran en cours (ÉCRAN_OBJET). */
static void charger_objet(Compilation *c, const Noeud *e, int l, int col) {
    long ko;
    if (!nom_ou_echec(c, e->texte3, l, col, &ko)) return;
    emettre(c, I_ECRAN_OBJET, 0, l, col);
    emettre(c, I_LIRE_CHAMP, ko, l, col);
    emettre(c, I_EST_ABSENT, 0, l, col);
    emettre(c, I_NON, 0, l, col);
    const size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
    for (size_t k = 0; k < e->nb_enfants; k++) {
        const Noeud *z = e->enfants[k];
        if (z->type != N_NOM || !(z->entier & 65536)) continue;
        long kz;
        if (!nom_ou_echec(c, z->texte, l, col, &kz)) return;
        emettre(c, I_ECRAN_OBJET, 0, l, col);
        emettre(c, I_ECRAN_OBJET, 0, l, col);
        emettre(c, I_LIRE_CHAMP, ko, l, col);
        emettre(c, I_LIRE_CHAMP, kz, l, col);
        emettre(c, I_ECRIRE_CHAMP, kz, l, col);
    }
    bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
}

/* « Enregistrer le salarié de l'écran. » : un salarié absent naît des zones liées, se conserve et devient l'objet de
 * l'écran ; présent, il reçoit les zones liées. Les règles se vérifient à la fin de l'événement, comme toujours. */
static void enregistrer_objet(Compilation *c, const Noeud *e, int l, int col) {
    long ko;
    if (!nom_ou_echec(c, e->texte3, l, col, &ko)) return;
    emettre(c, I_ECRAN_OBJET, 0, l, col);
    emettre(c, I_LIRE_CHAMP, ko, l, col);
    emettre(c, I_EST_ABSENT, 0, l, col);
    const size_t vers_present = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
    emettre(c, I_ECRAN_OBJET, 0, l, col);   /* la cible : l'objet ira dans le champ caché de l'écran */
    /* le modèle de « pour un nouvel acte : … » (3.30), sinon un objet neuf (le nom de l'entité est celui du champ caché) */
    long km;
    if (!nom_ou_echec(c, MODELE_ECRAN, l, col, &km)) return;
    emettre(c, I_ECRAN_OBJET, 0, l, col);
    emettre(c, I_LIRE_CHAMP, km, l, col);
    emettre(c, I_EST_ABSENT, 0, l, col);
    const size_t vers_modele = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
    emettre(c, I_NOUVEAU, ko, l, col);
    const size_t vers_zones = bloc_emettre_saut(c->b, I_SAUTER, l, col);
    bloc_corriger_saut(c->b, vers_modele, c->b->taille_code);
    emettre(c, I_ECRAN_OBJET, 0, l, col);
    emettre(c, I_LIRE_CHAMP, km, l, col);
    bloc_corriger_saut(c->b, vers_zones, c->b->taille_code);
    for (size_t k = 0; k < e->nb_enfants; k++) {
        const Noeud *z = e->enfants[k];
        if (z->type != N_NOM || !(z->entier & 65536)) continue;
        long kz;
        if (!nom_ou_echec(c, z->texte, l, col, &kz)) return;
        emettre(c, I_ECRAN_OBJET, 0, l, col);
        emettre(c, I_LIRE_CHAMP, kz, l, col);
        emettre(c, I_INITIALISER_CHAMP, kz, l, col);
    }
    emettre(c, I_ECRIRE_CHAMP, ko, l, col);
    emettre(c, I_ECRAN_OBJET, 0, l, col);
    emettre(c, I_LIRE_CHAMP, ko, l, col);
    emettre(c, I_CONSERVER, 0, l, col);
    const size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER, l, col);
    bloc_corriger_saut(c->b, vers_present, c->b->taille_code);
    for (size_t k = 0; k < e->nb_enfants; k++) {
        const Noeud *z = e->enfants[k];
        if (z->type != N_NOM || !(z->entier & 65536)) continue;
        long kz;
        if (!nom_ou_echec(c, z->texte, l, col, &kz)) return;
        emettre(c, I_ECRAN_OBJET, 0, l, col);
        emettre(c, I_LIRE_CHAMP, ko, l, col);
        emettre(c, I_ECRAN_OBJET, 0, l, col);
        emettre(c, I_LIRE_CHAMP, kz, l, col);
        emettre(c, I_ECRIRE_CHAMP, kz, l, col);
    }
    bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
}

/* Les gestes du temps d'un scénario (3.52, § 23.6). « On est le D à H. » : GESTE « 14␟ligne␟␟clés » (la date et l'heure,
 * la naissance des échéances). « On attend jusqu'au D à H. », « On rallume l'ordinateur le D à H. » : GESTE
 * « 11␟ligne␟v␟clés » (12 pour rallumer ; « v » si « On voit l'échec » suit) prépare les occurrences dues, puis :
 *     tour : ÉCHÉANCE 1 ; SAUTER_SI_FAUX → fin ; ESSAYER → ratée ; ÉCHÉANCE 5 ; SAUTER_SI_FAUX → après ;
 *            [ÉCHÉANCE 2 ; CONSTANTE k ; ÉGAL ; SAUTER_SI_FAUX → suivant ; APPELER l'échéance k ; SAUTER → après ;
 *            suivant :] pour chaque échéance ; après : les règles ; FIN_ESSAI ; SAUTER → tour ;
 *     ratée : ÉCHÉANCE 3 ; SAUTER → tour ; fin : ÉCHÉANCE 4.
 * Chaque occurrence est un essai, comme un événement : un échec annule ce qu'elle a écrit, en base et en mémoire.
 * « On voit l'échec « … ». » : GESTE « 13␟ligne␟v␟texte ». */
static void geste_du_temps(Compilation *c, const Noeud *ph) {
    const Noeud **liste = NULL;
    size_t nb = 0;
    echeances_de(c->programme->phrases, c->programme->nb, &liste, &nb);
    const int suivi = phrase_suivante && phrase_suivante->type == P_GESTE && phrase_suivante->forme == 13;
    char *cles = cles_echeances(liste, nb);
    char *d = ph->forme == 13 ? grym_formater("13\x1f%d\x1f%s\x1f%s", ph->ligne, suivi ? "v" : "", ph->texte ? ph->texte : "")
            : grym_formater("%d\x1f%d\x1f%s\x1f%s", ph->forme == 10 ? 14 : ph->forme, ph->ligne, suivi ? "v" : "", cles);
    free(cles);
    long k = bloc_constante(c->b, C_TEXTE, d);
    free(d);
    if (k < 0) { free(liste); trop_grand(c, ph); return; }
    for (size_t q = 0; q < ph->nb_enfants; q++) expression(c, ph->enfants[q]);   /* la date, puis l'heure */
    emettre(c, I_GESTE, k, ph->ligne, ph->colonne);
    if (ph->forme == 10 || ph->forme == 13) { free(liste); return; }
    const int l = ph->ligne, co = ph->colonne;
    size_t tour = c->b->taille_code;
    emettre(c, I_ECHEANCE, 1, l, co);
    size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, co);
    size_t vers_ratee = bloc_emettre_saut(c->b, I_ESSAYER, l, co);
    emettre(c, I_ECHEANCE, 5, l, co);
    size_t *vers_apres = grym_allouer((nb + 1) * sizeof *vers_apres);
    size_t nb_apres = 0;
    vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, co);
    for (size_t q = 0; q < nb && !c->echec; q++) {
        emettre(c, I_ECHEANCE, 2, l, co);
        char rang[24];
        snprintf(rang, sizeof rang, "%lu", (unsigned long)(q + 1));
        emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, rang), l, co);
        emettre(c, I_EGAL, 0, l, co);
        size_t suivant = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, co);
        char *nom = grym_formater("\x01échéance %s", liste[q]->texte);
        long kn = bloc_nom(c->b, nom);
        free(nom);
        if (kn < 0) { free(vers_apres); free(liste); trop_grand(c, ph); return; }
        bloc_emettre_appel(c->b, (uint16_t)kn, 0, 0, l, co);
        vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, l, co);
        bloc_corriger_saut(c->b, suivant, c->b->taille_code);
    }
    for (size_t q = 0; q < nb_apres; q++) bloc_corriger_saut(c->b, vers_apres[q], c->b->taille_code);
    free(vers_apres);
    free(liste);
    verifier_regles(c, l, co);   /* dans l'essai : une règle violée n'annule que cette occurrence (§ 16.14) */
    emettre(c, I_FIN_ESSAI, 0, l, co);
    size_t retour = bloc_emettre_saut(c->b, I_SAUTER, l, co);
    bloc_corriger_saut(c->b, retour, tour);
    bloc_corriger_saut(c->b, vers_ratee, c->b->taille_code);
    emettre(c, I_ECHEANCE, 3, l, co);
    size_t retour2 = bloc_emettre_saut(c->b, I_SAUTER, l, co);
    bloc_corriger_saut(c->b, retour2, tour);
    bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
    emettre(c, I_ECHEANCE, 4, l, co);
}

/* « On dépose le fichier « f » dans « d ». » (3.54, § 23.8) : GESTE « 15␟ligne␟v␟clé␟f » lit le fichier et prépare son
 * arrivée (« v » si « On voit l'échec » suit), puis, comme une occurrence :
 *     ESSAYER → ratée ; ÉCHÉANCE 5 ; SAUTER_SI_FAUX → après ; APPELER l'échéance ; après : les règles ; FIN_ESSAI ;
 *     SAUTER → fin ; ratée : ÉCHÉANCE 3 ; fin : ÉCHÉANCE 6.
 * Le dossier doit être celui d'une échéance du programme. */
static void geste_depot(Compilation *c, const Noeud *ph) {
    const Noeud **liste = NULL;
    size_t nb = 0;
    echeances_de(c->programme->phrases, c->programme->nb, &liste, &nb);
    const Noeud *e = NULL;
    for (size_t q = 0; q < nb && !e; q++)
        if (liste[q]->forme == 8 && liste[q]->texte3 && ph->texte3 && strcmp(liste[q]->texte3, ph->texte3) == 0) e = liste[q];
    free(liste);
    const int l = ph->ligne, co = ph->colonne;
    if (!e) {
        if (c->echec) return;
        c->echec = 1;
        c->diag->message = grym_formater("Aucune échéance ne surveille « %s » : « Quand un fichier arrive dans « %s » : ».",
                                         ph->texte3 ? ph->texte3 : "", ph->texte3 ? ph->texte3 : "");
        c->diag->ligne = l;
        c->diag->colonne = co;
        c->diag->fichier = c->fichier ? grym_dupliquer(c->fichier) : NULL;
        return;
    }
    const int suivi = phrase_suivante && phrase_suivante->type == P_GESTE && phrase_suivante->forme == 13;
    char *d = grym_formater("15\x1f%d\x1f%s\x1f%s\x1f%s", l, suivi ? "v" : "", e->texte, ph->texte ? ph->texte : "");
    long k = bloc_constante(c->b, C_TEXTE, d);
    free(d);
    if (k < 0) { trop_grand(c, ph); return; }
    emettre(c, I_GESTE, k, l, co);
    size_t vers_ratee = bloc_emettre_saut(c->b, I_ESSAYER, l, co);
    emettre(c, I_ECHEANCE, 5, l, co);
    size_t vers_apres = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, co);
    char *nom = grym_formater("\x01échéance %s", e->texte);
    long kn = bloc_nom(c->b, nom);
    free(nom);
    if (kn < 0) { trop_grand(c, ph); return; }
    bloc_emettre_appel(c->b, (uint16_t)kn, 0, 0, l, co);
    bloc_corriger_saut(c->b, vers_apres, c->b->taille_code);
    verifier_regles(c, l, co);   /* dans l'essai : une règle violée n'annule que cette arrivée (§ 16.14) */
    emettre(c, I_FIN_ESSAI, 0, l, co);
    size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER, l, co);
    bloc_corriger_saut(c->b, vers_ratee, c->b->taille_code);
    emettre(c, I_ECHEANCE, 3, l, co);
    bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
    emettre(c, I_ECHEANCE, 6, l, co);
}

static void phrase(Compilation *c, const Noeud *ph) {
    switch (ph->type) {
    case P_CONTRAT:   /* une version abstraite : sans code ; l'analyse a vérifié les versions concrètes (§ 13.7 bis) */
    case P_TYPE:   /* « Un état est … » : une déclaration, sans code (§ 16.16) */
        return;
    case P_CREATION:
    case P_MODIFICATION: {
        expression(c, ph->enfants[0]);
        if (ph->texte2 && (strchr(ph->texte2, '\x1d') || ph->texte2[0] == '\x1c')) {   /* une variable typée (§ 16.16, 3.00) */
            long k = bloc_constante(c->b, C_TEXTE, ph->texte2);
            if (k < 0) { trop_grand(c, ph); return; }
            emettre(c, I_PERMIS, k, ph->ligne, ph->colonne);
        }
        if (ph->local >= 0) {
            emettre(c, I_ECRIRE_LOCAL, ph->local, ph->ligne, ph->colonne);
            return;
        }
        long k = bloc_nom(c->b, ph->texte);
        if (k < 0) { trop_grand(c, ph); return; }
        emettre(c, I_ECRIRE, k, ph->ligne, ph->colonne);
        return;
    }
    case P_FICHE:   /* l'objet, puis FICHE (§ 20) */
        expression(c, ph->enfants[0]);
        emettre(c, I_FICHE, 0, ph->ligne, ph->colonne);
        return;
    case P_RESAISIR:   /* l'objet, puis RESAISIR (§ 19) */
        expression(c, ph->enfants[0]);
        emettre(c, I_RESAISIR, 0, ph->ligne, ph->colonne);
        return;
    case N_PORTEE_LANGUE:   /* « Ouvrir le document de quittance, en allemand. », un courriel, un export (3.158) */
        portee_langue(c, ph);
        return;
    case P_COURRIEL:   /* le destinataire, l'objet, la messagerie, le texte, puis COURRIEL (§ 22.27) */
        for (size_t k = 0; k < ph->nb_enfants; k++) {   /* 3.158 : l'objet et le texte sont rendus ; 3.163, ruling 19 : */
            c->envoi = k == 1 || k == 3;                 /* marqués même hors d'une portée écrite (TEXTE_RENDU 3 … 4) */
            if (k == 3 && c->parle && ph->enfants[k]->type == N_GABARIT)   /* 3.163 : le texte suivant, un gabarit traduit */
                texte_suivant_de_courriel(c, ph->enfants[k], 1);
            else if (rendu_actif(c) && (k == 1 || k == 3)) rendu_morceaux(c, ph->enfants[k], 0, 1);
            else expression(c, ph->enfants[k]);
            c->envoi = 0;
        }
        emettre(c, I_COURRIEL, 0, ph->ligne, ph->colonne);
        return;
    case P_ESSAYER: {
        /* ESSAYER → échec ; corps ; FIN_ESSAI ; → fin ; échec : motif → case ; bloc « En cas d'échec » ; fin (§ 18) */
        size_t vers_echec = bloc_emettre_saut(c->b, I_ESSAYER, ph->ligne, ph->colonne);
        c->essais++;
        phrase(c, ph->enfants[0]);
        c->essais--;
        emettre(c, I_FIN_ESSAI, 0, ph->ligne, ph->colonne);
        size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
        bloc_corriger_saut(c->b, vers_echec, c->b->taille_code);
        emettre(c, I_ECRIRE_LOCAL, ph->entier, ph->ligne, ph->colonne);
        emettre(c, I_SORTE_ECHEC, 0, ph->ligne, ph->colonne);   /* § 18.2 */
        emettre(c, I_ECRIRE_LOCAL, ph->local, ph->ligne, ph->colonne);
        /* chaque bloc : ses sortes testées l'une après l'autre ; le premier qui convient s'exécute, puis la fin ; sans bloc
         * qui convienne, l'échec remonte (RELANCER) */
        size_t vers_fins[64], nb_fins = 0;
        int tout_pris = 0;
        for (size_t q = 1; q < ph->nb_enfants && !tout_pris; q++) {
            const Noeud *cas = ph->enfants[q];
            size_t vers_suivant = (size_t)-1;
            if (cas->texte) {
                size_t vers_corps[16], nb_corps = 0;
                char *s = grym_dupliquer(cas->texte);
                char *mot = s;
                for (;;) {
                    char *barre = strchr(mot, '|');
                    if (barre) *barre = 0;
                    long k = bloc_constante(c->b, C_TEXTE, mot);
                    if (k < 0) { free(s); trop_grand(c, ph); return; }
                    emettre(c, I_LIRE_LOCAL, ph->local, cas->ligne, cas->colonne);
                    emettre(c, I_CONSTANTE, k, cas->ligne, cas->colonne);
                    emettre(c, I_EGAL, 0, cas->ligne, cas->colonne);
                    if (!barre) {
                        vers_suivant = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, cas->ligne, cas->colonne);
                        break;
                    }
                    size_t non = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, cas->ligne, cas->colonne);
                    if (nb_corps < 16) vers_corps[nb_corps++] = bloc_emettre_saut(c->b, I_SAUTER, cas->ligne, cas->colonne);
                    bloc_corriger_saut(c->b, non, c->b->taille_code);
                    mot = barre + 1;
                }
                free(s);
                for (size_t v = 0; v < nb_corps; v++) bloc_corriger_saut(c->b, vers_corps[v], c->b->taille_code);
            } else tout_pris = 1;
            phrase(c, cas->enfants[0]);
            if (nb_fins < 64) vers_fins[nb_fins++] = bloc_emettre_saut(c->b, I_SAUTER, cas->ligne, cas->colonne);
            if (vers_suivant != (size_t)-1) bloc_corriger_saut(c->b, vers_suivant, c->b->taille_code);
        }
        if (!tout_pris) {   /* aucun bloc ne convient : l'échec remonte, avec son motif et sa sorte (§ 18.2) */
            emettre(c, I_LIRE_LOCAL, ph->entier, ph->ligne, ph->colonne);
            emettre(c, I_LIRE_LOCAL, ph->local, ph->ligne, ph->colonne);
            emettre(c, I_RELANCER, 0, ph->ligne, ph->colonne);
        }
        for (size_t v = 0; v < nb_fins; v++) bloc_corriger_saut(c->b, vers_fins[v], c->b->taille_code);
        bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
        return;
    }
    case P_SCENARIO:   /* § 9.7 : ne se compile qu'en mode scénario, à part (voir compiler) */
        return;
    case P_GESTE: {   /* [la valeur,] puis GESTE « forme␟ligne␟écran␟élément » (3.08) */
        if (ph->forme == 14) {   /* « On dépose le fichier … » (3.54) */
            geste_depot(c, ph);
            return;
        }
        if ((ph->forme == 10 && ph->nb_enfants == 2) || ph->forme == 11 || ph->forme == 12 || ph->forme == 13) {
            geste_du_temps(c, ph);   /* 3.52 */
            return;
        }
        char *d = grym_formater("%d\x1f%d\x1f%s\x1f%s", ph->forme, ph->ligne, ph->texte3 ? ph->texte3 : "", ph->texte ? ph->texte : "");
        long k = bloc_constante(c->b, C_TEXTE, d);
        free(d);
        if (k < 0) { trop_grand(c, ph); return; }
        for (size_t q = 0; q < ph->nb_enfants; q++) expression(c, ph->enfants[q]);   /* déplacer : l'objet, la date, l'heure */
        emettre(c, I_GESTE, k, ph->ligne, ph->colonne);
        return;
    }
    case P_VERIFIER: {   /* la condition, puis VÉRIFIER « ligne N : … » (§ 9.7) */
        char *t = imprimer_phrase(c->programme, ph, 0);
        size_t l = strlen(t);
        while (l && (t[l - 1] == '\n' || t[l - 1] == '.')) t[--l] = '\0';
        const char *corps = strncmp(t, "Vérifier que ", strlen("Vérifier que ")) == 0 ? t + strlen("Vérifier que ") : t;
        char *texte = grym_dupliquer(corps);   /* la position est celle de l'échec : la ligne n'est pas répétée */
        free(t);
        long k = bloc_constante(c->b, C_TEXTE, texte);
        free(texte);
        if (k < 0) { trop_grand(c, ph); return; }
        expression(c, ph->enfants[0]);
        emettre(c, I_VERIFIER, k, ph->ligne, ph->colonne);
        return;
    }
    case P_EXEMPLE: {   /* § 9.6 : ESSAYER → raté ; obtenu ; attendu ; EXEMPLE ; FIN_ESSAI ; → fin ; raté : EXEMPLE_RATÉ */
        if (!mode_exemples) return;   /* un exemple ne s'exécute qu'avec « grym exemples » */
        char *t = imprimer_phrase(c->programme, ph, 0);
        size_t l = strlen(t);
        while (l && (t[l - 1] == '\n' || t[l - 1] == '.')) t[--l] = '\0';
        const char *corps = strncmp(t, "Exemple : ", 10) == 0 ? t + 10 : t;
        char *texte = grym_formater("ligne %d : %s", ph->ligne, corps);
        free(t);
        long k = bloc_constante(c->b, C_TEXTE, texte);
        free(texte);
        if (k < 0) { trop_grand(c, ph); return; }
        size_t vers_rate = bloc_emettre_saut(c->b, I_ESSAYER, ph->ligne, ph->colonne);
        c->essais++;
        expression(c, ph->enfants[0]);
        expression(c, ph->enfants[1]);
        emettre(c, I_EXEMPLE, k, ph->ligne, ph->colonne);
        c->essais--;
        emettre(c, I_FIN_ESSAI, 0, ph->ligne, ph->colonne);
        size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
        bloc_corriger_saut(c->b, vers_rate, c->b->taille_code);
        emettre(c, I_EXEMPLE_RATE, k, ph->ligne, ph->colonne);
        bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
        return;
    }
    case P_EFFACER:   /* « Effacer l'écran. » (§ 4.3) */
        emettre(c, I_EFFACER, 0, ph->ligne, ph->colonne);
        return;
    case P_STYLE:   /* « Les nombres s'affichent à la française. » (§ 4.1) */
        emettre(c, I_STYLE, ph->entier, ph->ligne, ph->colonne);
        return;
    case P_SIGNER:   /* « Signer le journal avec t. » (2.87) */
        expression(c, ph->enfants[0]);
        emettre(c, I_SIGNER, 0, ph->ligne, ph->colonne);
        return;
    case P_ECOUTER:   /* « Écouter x[, de d à f]. », « Arrêter l'écoute. » (3.41) */
        for (size_t k = 0; k < ph->nb_enfants; k++) expression(c, ph->enfants[k]);
        emettre(c, I_ECOUTER, ph->forme, ph->ligne, ph->colonne);
        return;
    case P_COPIER:   /* « Copier t dans le presse-papiers. » (3.73) */
        expression(c, ph->enfants[0]);
        emettre(c, I_COPIER, 0, ph->ligne, ph->colonne);
        return;
    case P_AMORCER:   /* « Amorcer la transcription avec t. » (2.80) */
        expression(c, ph->enfants[0]);
        if (ph->forme == 2) expression(c, ph->enfants[1]);   /* les langues attendues (3.42) */
        emettre(c, ph->forme ? I_AMORCER_LANGUES : I_AMORCER, ph->forme == 2, ph->ligne, ph->colonne);
        return;
    case P_SIGNALER:   /* « Signaler « … » puis x. » (§ 22.22) */
    case P_REFUSER:   /* « Refuser « … » puis x. » (§ 18.1) */
        if (ph->nb_enfants > 0xFFFF) { trop_grand(c, ph); return; }
        for (size_t e = 0; e < ph->nb_enfants; e++) expression_affichee(c, ph->enfants[e], 0);   /* 3.133, 3.138 */
        emettre(c, ph->type == P_SIGNALER ? I_SIGNALER : I_REFUSER, (long)ph->nb_enfants, ph->ligne, ph->colonne);
        return;
    case P_APPARENCE: {   /* « Les écrans ont la couleur verte et le logo « … ». » (§ 22.5) : le logo lu, ou absent */
        /* 3.85 : « Les écrans sont sombres. » (forme 1) se joint à « Les écrans ont … », où qu'elle soit écrite : le drapeau
         * 0x400 de son instruction. Seule dans le programme, elle émet l'instruction elle-même, sans réglage. */
        if (ph->forme == 2) return;   /* « Les boutons se déplacent. » (3.118) : un drapeau sur la description de chaque bouton */
        const int sombre = apparence_dans(c->programme->phrases, c->programme->nb, 1);
        if (ph->forme == 1) {
            if (apparence_dans(c->programme->phrases, c->programme->nb, 0)) return;
            for (int r = 0; r < 4; r++) emettre(c, I_ABSENT, 0, ph->ligne, ph->colonne);   /* le logo, la police, la couleur, le fond */
            emettre(c, I_APPARENCE, 0x100 | 0x400, ph->ligne, ph->colonne);
            return;
        }
        if (apparence_expression(ph, 'L')) {   /* 2.33 : le logo calculé, une image ou absent */
            expression(c, apparence_expression(ph, 'L'));
        } else if (ph->texte) {
            long k = bloc_constante(c->b, C_TEXTE, ph->texte);
            if (k < 0) { trop_grand(c, ph); return; }
            emettre(c, I_CONSTANTE, k, ph->ligne, ph->colonne);
            emettre(c, I_LIRE_FICHIER, 0, ph->ligne, ph->colonne);
        } else {
            emettre(c, I_ABSENT, 0, ph->ligne, ph->colonne);
        }
        if (ph->texte2 || ph->texte3 || ph->nb_enfants || sombre) {   /* 2.13 : la police, la couleur libre, le fond, ou absents ;
                                                                 2.16 : puis la signature, si elle est écrite (0x200) */
            const char *signature = apparence_reglage(ph, 1);
            const Noeud *signature_calculee = apparence_expression(ph, 'S');   /* 2.33 */
            const char *suite[4] = { apparence_reglage(ph, 0), ph->texte2, ph->texte3, signature };
            const int avec_signature = signature || signature_calculee;
            for (int r = 0; r < (avec_signature ? 4 : 3); r++) {
                if (r == 3 && signature_calculee) { expression(c, signature_calculee); continue; }
                if (!suite[r]) { emettre(c, I_ABSENT, 0, ph->ligne, ph->colonne); continue; }
                long k = bloc_constante(c->b, C_TEXTE, suite[r]);
                if (k < 0) { trop_grand(c, ph); return; }
                emettre(c, I_CONSTANTE, k, ph->ligne, ph->colonne);
                if (r == 0 || r == 3) emettre(c, I_LIRE_FICHIER, 0, ph->ligne, ph->colonne);
            }
            emettre(c, I_APPARENCE, (ph->entier + 1) | 0x100 | (avec_signature ? 0x200 : 0) | (sombre ? 0x400 : 0), ph->ligne, ph->colonne);
            return;
        }
        emettre(c, I_APPARENCE, ph->entier + 1, ph->ligne, ph->colonne);
        return;
    }
    case P_AFFICHAGE:
        if (ph->nb_enfants > 0xFFFF) { trop_grand(c, ph); return; }
        if (rendu_actif(c)) {   /* 3.163 (ruling 19) : du texte rendu ; seul un texte écrit seul se traduit, comme hors portée */
            for (size_t e = 0; e < ph->nb_enfants; e++) {
                const Noeud *x = ph->enfants[e];
                rendu_morceaux(c, x, x->type != N_COLLAGE && x->type != N_GABARIT && x->type != N_ELISION, 1);
            }
            texte_rendu(c, 1, ph->ligne, ph->colonne);   /* chaque élément, un morceau seul : AFFICHER le convertit */
            emettre(c, ph->forme ? I_AFFICHER_SANS_LIGNE : I_AFFICHER, (long)ph->nb_enfants, ph->ligne, ph->colonne);
            texte_rendu(c, 0, ph->ligne, ph->colonne);
            return;
        }
        for (size_t e = 0; e < ph->nb_enfants; e++) texte_montre(c, ph->enfants[e], 0);   /* 3.133, 3.138, 3.158 */
        emettre(c, ph->forme ? I_AFFICHER_SANS_LIGNE : I_AFFICHER, (long)ph->nb_enfants, ph->ligne, ph->colonne);
        return;
    case P_EXPRESSION:
        expression(c, ph->enfants[0]);
        emettre(c, I_AFFICHER, 1, ph->ligne, ph->colonne);
        return;
    case P_SI: {
        /* condition ; si faux → sinon ; alors ; → fin ; sinon ; fin */
        const Noeud *cond = ph->enfants[0];
        expression(c, cond);
        size_t vers_sinon = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, cond->ligne, cond->colonne);
        phrase(c, ph->enfants[1]);
        if (ph->nb_enfants > 2) {
            size_t vers_fin = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
            bloc_corriger_saut(c->b, vers_sinon, c->b->taille_code);
            phrase(c, ph->enfants[2]);
            bloc_corriger_saut(c->b, vers_fin, c->b->taille_code);
        } else {
            bloc_corriger_saut(c->b, vers_sinon, c->b->taille_code);
        }
        return;
    }
    case N_BLOC:
        phrases(c, ph->enfants, ph->nb_enfants);
        return;
    case P_RENDRE:
        expression(c, ph->enfants[0]);
        quitter_essais(c, c->essais, ph);
        quitter_langues(c, c->langues, ph);   /* 3.163 */
        emettre(c, I_RENDRE, 0, ph->ligne, ph->colonne);
        return;
    case P_APPEL:
        appel(c, ph, 0);
        return;
    case P_XML: {   /* un élément d'un XML déclaré (2.46) */
        long k = ph->texte ? bloc_constante(c->b, C_TEXTE, ph->texte) : 0;
        if (k < 0) { trop_grand(c, ph); return; }
        if (ph->op == 'p') {   /* une ligne d'un événement (3.63) : sa valeur ; l'heure d'un début ou d'une fin, à part */
            expression(c, ph->enfants[0]);
            emettre(c, I_XML_ATTRIBUT, k, ph->ligne, ph->colonne);
            if (ph->nb_enfants > 1) {
                char *nh = grym_formater("%s à", ph->texte);
                const long kh = bloc_constante(c->b, C_TEXTE, nh);
                free(nh);
                if (kh < 0) { trop_grand(c, ph); return; }
                expression(c, ph->enfants[1]);
                emettre(c, I_XML_ATTRIBUT, kh, ph->ligne, ph->colonne);
            }
            return;
        }
        if (ph->op == 'v') {   /* « l'événement : » (3.63) */
            const long ke = bloc_constante(c->b, C_TEXTE, "événement");
            if (ke < 0) { trop_grand(c, ph); return; }
            emettre(c, I_XML_ELEMENT, ke, ph->ligne, ph->colonne);
            phrase(c, ph->enfants[0]);
            emettre(c, I_XML_FERMER, 0, ph->ligne, ph->colonne);
            return;
        }
        if (ph->op == 'a') { expression(c, ph->enfants[0]); emettre(c, I_XML_ATTRIBUT, k, ph->ligne, ph->colonne); return; }
        if (ph->op == 'c') { expression(c, ph->enfants[0]); emettre(c, I_XML_CONTENU, 0, ph->ligne, ph->colonne); return; }
        emettre(c, I_XML_ELEMENT, k, ph->ligne, ph->colonne);
        if (ph->op == 'b') phrase(c, ph->enfants[0]);
        else if (ph->nb_enfants) { expression(c, ph->enfants[0]); emettre(c, I_XML_CONTENU, 0, ph->ligne, ph->colonne); }
        emettre(c, I_XML_FERMER, 0, ph->ligne, ph->colonne);
        return;
    }
    case P_TANT_QUE: {
        /* test ; si faux → sortie ; corps ; → test */
        size_t test = c->b->taille_code;
        const Noeud *cond = ph->enfants[0];
        expression(c, cond);
        size_t sortie = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, cond->ligne, cond->colonne);
        entrer_boucle(c, test, 1);
        phrase(c, ph->enfants[1]);
        size_t retour = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
        bloc_corriger_saut(c->b, retour, test);
        bloc_corriger_saut(c->b, sortie, c->b->taille_code);
        sortir_boucle(c);
        return;
    }
    case P_REPETER: {
        /* reste ← n (entier ≥ 0) ; test : reste > 0 ? ; reste ← reste − 1 ; corps ; → test */
        int r = ph->entier, l = ph->ligne, col = ph->colonne;
        expression(c, ph->enfants[0]);
        emettre(c, I_EXIGER_ENTIER_NATUREL, 0, ph->enfants[0]->ligne, ph->enfants[0]->colonne);
        emettre(c, I_ECRIRE_LOCAL, r, l, col);
        size_t test = c->b->taille_code;
        emettre(c, I_LIRE_LOCAL, r, l, col);
        constante(c, C_NOMBRE, "0", ph, l, col);
        emettre(c, I_SUPERIEUR, 0, l, col);
        size_t sortie = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        emettre(c, I_LIRE_LOCAL, r, l, col);
        constante(c, C_NOMBRE, "1", ph, l, col);
        emettre(c, I_SOUSTRACTION, 0, l, col);
        emettre(c, I_ECRIRE_LOCAL, r, l, col);
        entrer_boucle(c, test, 1);
        phrase(c, ph->enfants[1]);
        size_t retour = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, retour, test);
        bloc_corriger_saut(c->b, sortie, c->b->taille_code);
        sortir_boucle(c);
        return;
    }
    case P_POUR_CHAQUE: {
        int i = ph->local, f = ph->entier, p = ph->entier + 1, l = ph->ligne, col = ph->colonne;
        const Noeud *corps = ph->enfants[ph->nb_enfants - 1];
        if ((ph->forme & 1) && ph->enfants[2]->type == N_DUREE) {
            /* « par pas de 1 mois » (§ 14.2) : le compteur vaut départ + k unités, recalculé à chaque tour depuis le
             * départ ; sinon le 28 février d'un départ au 31 janvier se répéterait tous les mois suivants.
             *   départ ← début ; fin ← fin ; pas ← nombre ; compteur ← départ + pas unités (vérifie la date et le pas) ;
             *   pas = 0 ? ÉCHOUER ; compteur ← départ + 0 unité ; k ← 0 ;
             *   T: (pas > 0 ? compteur ≤ fin : compteur ≥ fin) sinon S ; corps ;
             *   P: k ← k + pas ; compteur ← départ + k unités ; SAUTER T ; S: */
            const Noeud *duree = ph->enfants[2];
            int s = ph->entier + 2, k = ph->entier + 3;
            uint16_t u = unite_duree(duree);
            expression(c, ph->enfants[0]);
            emettre(c, I_ECRIRE_LOCAL, s, l, col);
            expression(c, ph->enfants[1]);
            emettre(c, I_ECRIRE_LOCAL, f, l, col);
            expression(c, duree->enfants[0]);
            emettre(c, I_ECRIRE_LOCAL, p, l, col);
            emettre(c, I_LIRE_LOCAL, s, l, col);
            emettre(c, I_LIRE_LOCAL, p, l, col);
            emettre(c, I_DECALER, u, duree->op_ligne, duree->op_colonne);
            emettre(c, I_ECRIRE_LOCAL, i, l, col);
            emettre(c, I_LIRE_LOCAL, p, l, col);
            constante(c, C_NOMBRE, "0", ph, l, col);
            emettre(c, I_EGAL, 0, l, col);
            size_t non_nul = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
            echouer_si(c, "Pas nul : la boucle ne finirait jamais.", ph);
            bloc_corriger_saut(c->b, non_nul, c->b->taille_code);
            emettre(c, I_LIRE_LOCAL, s, l, col);
            constante(c, C_NOMBRE, "0", ph, l, col);
            emettre(c, I_DECALER, u, duree->op_ligne, duree->op_colonne);
            emettre(c, I_ECRIRE_LOCAL, i, l, col);
            constante(c, C_NOMBRE, "0", ph, l, col);
            emettre(c, I_ECRIRE_LOCAL, k, l, col);
            size_t test = c->b->taille_code;
            emettre(c, I_LIRE_LOCAL, p, l, col);
            constante(c, C_NOMBRE, "0", ph, l, col);
            emettre(c, I_SUPERIEUR, 0, l, col);
            size_t descendant = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
            emettre(c, I_LIRE_LOCAL, i, l, col);
            emettre(c, I_LIRE_LOCAL, f, l, col);
            emettre(c, I_INFERIEUR_OU_EGAL, 0, l, col);
            size_t verdict = bloc_emettre_saut(c->b, I_SAUTER, l, col);
            bloc_corriger_saut(c->b, descendant, c->b->taille_code);
            emettre(c, I_LIRE_LOCAL, i, l, col);
            emettre(c, I_LIRE_LOCAL, f, l, col);
            emettre(c, I_SUPERIEUR_OU_EGAL, 0, l, col);
            bloc_corriger_saut(c->b, verdict, c->b->taille_code);
            size_t sortie = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
            entrer_boucle(c, 0, 0);
            phrase(c, corps);
            cible_suivant(c, c->b->taille_code);
            emettre(c, I_LIRE_LOCAL, k, l, col);
            emettre(c, I_LIRE_LOCAL, p, l, col);
            emettre(c, I_ADDITION, 0, l, col);
            emettre(c, I_ECRIRE_LOCAL, k, l, col);
            emettre(c, I_LIRE_LOCAL, s, l, col);
            emettre(c, I_LIRE_LOCAL, k, l, col);
            emettre(c, I_DECALER, u, duree->op_ligne, duree->op_colonne);
            emettre(c, I_ECRIRE_LOCAL, i, l, col);
            size_t retour = bloc_emettre_saut(c->b, I_SAUTER, l, col);
            bloc_corriger_saut(c->b, retour, test);
            bloc_corriger_saut(c->b, sortie, c->b->taille_code);
            sortir_boucle(c);
            return;
        }
        expression(c, ph->enfants[0]);
        emettre(c, I_ECRIRE_LOCAL, i, l, col);
        expression(c, ph->enfants[1]);
        emettre(c, I_ECRIRE_LOCAL, f, l, col);
        if (ph->forme & 1) {
            expression(c, ph->enfants[2]);
        } else {
            /* sens automatique : +1 si début ≤ fin, sinon −1 */
            emettre(c, I_LIRE_LOCAL, i, l, col);
            emettre(c, I_LIRE_LOCAL, f, l, col);
            emettre(c, I_INFERIEUR_OU_EGAL, 0, l, col);
            size_t desc = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
            constante(c, C_NOMBRE, "1", ph, l, col);
            size_t apres = bloc_emettre_saut(c->b, I_SAUTER, l, col);
            bloc_corriger_saut(c->b, desc, c->b->taille_code);
            constante(c, C_NOMBRE, "-1", ph, l, col);
            bloc_corriger_saut(c->b, apres, c->b->taille_code);
        }
        emettre(c, I_ECRIRE_LOCAL, p, l, col);
        /* un pas nul ne finirait jamais */
        emettre(c, I_LIRE_LOCAL, p, l, col);
        constante(c, C_NOMBRE, "0", ph, l, col);
        emettre(c, I_EGAL, 0, l, col);
        size_t non_nul = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        echouer_si(c, "Pas nul : la boucle ne finirait jamais.", ph);
        bloc_corriger_saut(c->b, non_nul, c->b->taille_code);
        /* test : compteur ≤ fin (pas positif) ou compteur ≥ fin (pas négatif) */
        size_t test = c->b->taille_code;
        emettre(c, I_LIRE_LOCAL, p, l, col);
        constante(c, C_NOMBRE, "0", ph, l, col);
        emettre(c, I_SUPERIEUR, 0, l, col);
        size_t descendant = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        emettre(c, I_LIRE_LOCAL, i, l, col);
        emettre(c, I_LIRE_LOCAL, f, l, col);
        emettre(c, I_INFERIEUR_OU_EGAL, 0, l, col);
        size_t verdict = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, descendant, c->b->taille_code);
        emettre(c, I_LIRE_LOCAL, i, l, col);
        emettre(c, I_LIRE_LOCAL, f, l, col);
        emettre(c, I_SUPERIEUR_OU_EGAL, 0, l, col);
        bloc_corriger_saut(c->b, verdict, c->b->taille_code);
        size_t sortie = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        entrer_boucle(c, 0, 0);
        phrase(c, corps);
        cible_suivant(c, c->b->taille_code);
        emettre(c, I_LIRE_LOCAL, i, l, col);
        emettre(c, I_LIRE_LOCAL, p, l, col);
        emettre(c, I_ADDITION, 0, l, col);
        emettre(c, I_ECRIRE_LOCAL, i, l, col);
        size_t retour = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, retour, test);
        bloc_corriger_saut(c->b, sortie, c->b->taille_code);
        sortir_boucle(c);
        return;
    }
    case P_SORTIR:
    case P_PASSER: {
        Boucle *b = &c->boucles[c->nb_boucles - 1];
        quitter_essais(c, c->essais - b->essais, ph);
        quitter_langues(c, c->langues - b->langues, ph);   /* 3.163 */
        size_t saut = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
        if (ph->type == P_SORTIR) ajouter_saut(&b->sorties, &b->nb_sorties, saut);
        else if (b->suivant_connu) bloc_corriger_saut(c->b, saut, b->suivant);
        else ajouter_saut(&b->suivants, &b->nb_suivants, saut);
        return;
    }
    case P_SELON:
        selon(c, ph);
        return;
    case P_CLASSE:
    case P_APTITUDE: {
        ClasseModule *cm = module_ajouter_classe(c->module, ph->texte, ph->type == P_APTITUDE || (ph->forme & 3) == 2);
        cm->aptitude = ph->type == P_APTITUDE;
        cm->conserve = ph->type == P_CLASSE && (ph->forme & 32);
        cm->hors_fiches = ph->type == P_CLASSE && (ph->forme & 64);
        cm->journal = ph->type == P_CLASSE && (ph->forme & 128);   /* 2.85 */
        if (ph->type == P_CLASSE && ph->texte3) cm->pluriel = grym_dupliquer(ph->texte3);
        if (ph->type == P_CLASSE && ph->texte2) cm->parent = grym_dupliquer(ph->texte2);
        if (ph->type == P_CLASSE && ph->ancien) cm->ancien = grym_dupliquer(ph->ancien);   /* § 16.7 */
        for (size_t q = 0; q < ph->nb_enfants; q++) {
            const Noeud *ch = ph->enfants[q];
            if (ch->type == N_TEXTE) classe_ajouter_aptitude(cm, ch->texte);
            else if (ch->entier & ABANDONNE) classe_ajouter_abandonne(cm, ch->texte);   /* 2.49 */
            else {
                classe_ajouter_champ(cm, ch->texte);
                if (ch->texte3 && ch->forme != 3 && ch->texte2) {   /* valeurs permises : « texte␞à faire␞fini » (§ 16.15) */
                    /* « texte␞payée␞en retard␝vr » : les couleurs des étiquettes, une lettre par valeur (§ 16.15) */
                    char *t = grym_formater("%s\x1e%s%s%s", ch->texte2, ch->texte3, ch->couleurs ? "\x1d" : "", ch->couleurs ? ch->couleurs : "");
                    classe_typer_dernier_champ(cm, t, ch->op == 'U');
                    free(t);
                } else if (ch->transcrit_de) {   /* « texte␜mémo » : le champ (son) qu'il transcrit (§ 15.8) */
                    char *t = grym_formater("%s\x1c%s", ch->texte2, ch->transcrit_de);
                    classe_typer_dernier_champ(cm, t, ch->op == 'U');
                    free(t);
                } else classe_typer_dernier_champ(cm, ch->texte2, ch->op == 'U');
                if (ch->entier & 1) classe_facultatif_dernier_champ(cm);
                if (ch->entier & 2) classe_cascade_dernier_champ(cm);
                if (ch->forme == 3) classe_multiple_dernier_champ(cm);   /* champ multiple (§ 16.13) */
                if (ch->ancien) classe_ancien_dernier_champ(cm, ch->ancien);   /* « , anciennement « client » » (§ 16.7) */
                if (ch->nb_enfants) {   /* valeur de départ, sous forme canonique */
                    const Noeud *v = ch->enfants[0];
                    char *t = v->type == N_NEGATION ? grym_formater("-%s", v->enfants[0]->texte) : grym_dupliquer(v->texte);
                    classe_depart_dernier_champ(cm, t);
                    free(t);
                }
            }
        }
        return;
    }
    case P_POUR_CONSERVE: {
        /* liste figée au début de la boucle, parcourue par rang (§ 16.4) */
        int v = ph->local, liste = ph->entier, rang = ph->entier + 1, l = ph->ligne, col = ph->colonne;
        chercher(c, ph->enfants[0]);
        emettre(c, I_ECRIRE_LOCAL, liste, l, col);
        constante(c, C_NOMBRE, "0", ph, l, col);
        emettre(c, I_ECRIRE_LOCAL, rang, l, col);
        size_t test = c->b->taille_code;
        emettre(c, I_LIRE_LOCAL, rang, l, col);
        emettre(c, I_LIRE_LOCAL, liste, l, col);
        emettre(c, I_TAILLE_LISTE, 0, l, col);
        emettre(c, I_INFERIEUR, 0, l, col);
        size_t sortie = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        emettre(c, I_LIRE_LOCAL, liste, l, col);
        emettre(c, I_LIRE_LOCAL, rang, l, col);
        emettre(c, I_ELEMENT, 0, l, col);
        emettre(c, I_ECRIRE_LOCAL, v, l, col);
        entrer_boucle(c, 0, 0);
        phrase(c, ph->enfants[1]);
        cible_suivant(c, c->b->taille_code);
        emettre(c, I_LIRE_LOCAL, rang, l, col);
        constante(c, C_NOMBRE, "1", ph, l, col);
        emettre(c, I_ADDITION, 0, l, col);
        emettre(c, I_ECRIRE_LOCAL, rang, l, col);
        size_t retour = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, retour, test);
        bloc_corriger_saut(c->b, sortie, c->b->taille_code);
        sortir_boucle(c);
        return;
    }
    case P_POUR_TABLEAU: {   /* le tableau lu une fois, au début, puis parcouru par rang (§ 15.5) */
        int v = ph->local, tableau = ph->entier, rang = ph->entier + 1, l = ph->ligne, col = ph->colonne;
        expression(c, ph->enfants[0]);
        if (ph->op != 'p') {   /* « parmi les couleurs » (§ 13.9) : l'ensemble lui-même, figé par sa copie */
            emettre(c, I_LIRE_FICHIER, 0, l, col);
            emettre(c, I_TABLEAU, 0, l, col);
        }
        emettre(c, I_ECRIRE_LOCAL, tableau, l, col);
        constante(c, C_NOMBRE, "0", ph, l, col);
        emettre(c, I_ECRIRE_LOCAL, rang, l, col);
        size_t test = c->b->taille_code;
        emettre(c, I_LIRE_LOCAL, rang, l, col);
        emettre(c, I_LIRE_LOCAL, tableau, l, col);
        emettre(c, I_TAILLE_LISTE, 0, l, col);
        emettre(c, I_INFERIEUR, 0, l, col);
        size_t sortie = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, l, col);
        emettre(c, I_LIRE_LOCAL, tableau, l, col);
        emettre(c, I_LIRE_LOCAL, rang, l, col);
        emettre(c, I_ELEMENT, 0, l, col);
        emettre(c, I_ECRIRE_LOCAL, v, l, col);
        entrer_boucle(c, 0, 0);
        phrase(c, ph->enfants[1]);
        cible_suivant(c, c->b->taille_code);
        emettre(c, I_LIRE_LOCAL, rang, l, col);
        constante(c, C_NOMBRE, "1", ph, l, col);
        emettre(c, I_ADDITION, 0, l, col);
        emettre(c, I_ECRIRE_LOCAL, rang, l, col);
        size_t retour = bloc_emettre_saut(c->b, I_SAUTER, l, col);
        bloc_corriger_saut(c->b, retour, test);
        bloc_corriger_saut(c->b, sortie, c->b->taille_code);
        sortir_boucle(c);
        return;
    }
    case P_CONSERVER:
    case P_SUPPRIMER:
        expression(c, ph->enfants[0]);
        emettre(c, ph->type == P_CONSERVER ? I_CONSERVER : ph->entier == 2 ? I_RETABLIR
                   : ph->entier == 1 ? I_SUPPRIMER_DEFINITIVEMENT : I_SUPPRIMER, 0, ph->ligne, ph->colonne);
        return;
    case P_EXPORTER: {   /* la liste, le chemin, puis EXPORTER avec « entité ␛ colonnes » (§ 15.4) */
        const Noeud *el = ph->enfants[0];
        chercher(c, el);
        expression(c, ph->enfants[1]);
        /* « entité ␛ colonnes [␚ titre] [␙ totaux] » : le titre et les totaux d'un rapport (§ 15.6) */
        char *d = grym_formater("%s\x1b%s%s%s%s%s", el->texte, el->texte3 ? el->texte3 : "", ph->texte ? "\x1a" : "",
                                ph->texte ? ph->texte : "", ph->texte2 ? "\x19" : "", ph->texte2 ? ph->texte2 : "");
        long k = bloc_constante(c->b, C_TEXTE, d);
        free(d);
        if (k < 0) { trop_grand(c, ph); return; }
        emettre(c, I_EXPORTER, k, ph->ligne, ph->colonne);
        return;
    }
    case P_SAUVEGARDER:   /* « Sauvegarder la base dans « … » [avec le mot de passe m]. » (2.29, 2.30) */
        expression(c, ph->enfants[0]);
        if (ph->forme) expression(c, ph->enfants[1]);
        emettre(c, ph->forme ? I_SAUVEGARDER_COFFRE : ph->entier ? I_SAUVEGARDER_JOUR : I_SAUVEGARDER, 0, ph->ligne, ph->colonne);
        return;
    case P_RESTAURER:     /* « Restaurer la base depuis f [avec le mot de passe m]. » (2.30) */
        expression(c, ph->enfants[0]);
        if (ph->forme) expression(c, ph->enfants[1]);
        emettre(c, I_RESTAURER, ph->forme | (ph->entier ? 2 : 0), ph->ligne, ph->colonne);
        return;
    case P_CONNEXION:   /* 3.17 : la connexion se fait à la place de la phrase ; le module le note */
        c->module->connexion = 1;
        emettre(c, I_CONNEXION, 0, ph->ligne, ph->colonne);
        return;
    case P_ADJECTIF:   /* « Une facture est impayée si … » (3.28) : une définition, lue là où l'adjectif s'emploie */
        return;
    case P_ANNULABLE:   /* « L'écran X permet d'annuler. » (3.67) : la description de l'écran porte la marque ; rien à exécuter */
        return;
    case P_SITE:   /* « Le site montre l'écran des œuvres. » (3.55, § 24) : une déclaration pour la publication ; rien à exécuter */
        return;
    case P_LANGUES:   /* « L'application parle … » (conception 7) : LANGUES, émise en tête du bloc principal (compiler) */
        return;
    case P_TRADUCTION: case P_CATALOGUE:   /* 3.133 : le catalogue, rangé en tête du bloc principal (compiler_catalogue) */
        return;
    case P_PASSER_LANGUE:   /* « Passer l'application en allemand. » (3.128) : le nom, puis PASSER_LANGUE 0 */
        emettre(c, I_CONSTANTE, bloc_constante(c->b, C_TEXTE, langue_nom(ph->langues[0])), ph->ligne, ph->colonne);
        emettre(c, I_PASSER_LANGUE, 0, ph->ligne, ph->colonne);
        return;
    case P_BASE_CHIFFREE:   /* « La base est chiffrée. » (2.37) : une marque du module, lue avant d'ouvrir la base */
        c->module->base_chiffree = 1;
        return;
    case P_CHANGER_MDP:     /* « Changer le mot de passe de la base pour n, l'ancien étant a. » (2.37) */
        expression(c, ph->enfants[1]);
        expression(c, ph->enfants[0]);
        emettre(c, I_CHANGER_MDP_BASE, 0, ph->ligne, ph->colonne);
        return;
    case P_ENREGISTRER:
        if (ph->forme == 1) {   /* « Enregistrer le salarié de l'écran. » (3.25) */
            const Noeud *e = trouver_ecran(c->programme->phrases, c->programme->nb, ph->texte);
            if (!e || !e->texte3) { trop_grand(c, ph); return; }
            enregistrer_objet(c, e, ph->ligne, ph->colonne);
            return;
        }
        expression(c, ph->enfants[0]);
        expression(c, ph->enfants[1]);
        emettre(c, ph->forme == 2 ? I_ENREGISTRER_ICI : I_ENREGISTRER, 0, ph->ligne, ph->colonne);   /* forme 2 : « , sur-le-champ » (3.115) */
        return;
    case P_GAGNER: {   /* « Les genres de o gagnent baroque. » (§ 16.13) */
        expression(c, ph->enfants[0]);
        expression(c, ph->enfants[1]);
        long ch = bloc_nom(c->b, ph->texte);
        if (ch < 0) { trop_grand(c, ph); return; }
        emettre(c, ph->forme ? I_PERDRE : I_GAGNER, ch, ph->op_ligne, ph->op_colonne);
        return;
    }
    case P_MODIF_CHAMP: {
        expression(c, ph->enfants[0]);
        expression(c, ph->enfants[1]);
        long ch = bloc_nom(c->b, ph->texte);
        if (ch < 0) { trop_grand(c, ph); return; }
        emettre(c, I_ECRIRE_CHAMP, ch, ph->ligne, ph->colonne);
        return;
    }
    case P_CALCUL:
    case P_QUAND:   /* un événement d'écran se compile comme une action (grammaire, § 22.2) */
    case P_ACTION: {
        Chaine exige = {0};   /* un événement : les zones de l'écran que son corps lit, vérifiées d'un coup en tête (§ 22.6) */
        if (ph->type == P_QUAND) zones_lues(ph->enfants[1], &exige);
        /* Une formule se compile dans son propre bloc ; le programme n'en garde aucune trace. */
        Bloc *prec = c->b;
        Bloc *f = bloc_creer();
        f->nom = grym_dupliquer(ph->texte);
        f->classe = ph->texte2 ? grym_dupliquer(ph->texte2) : NULL;
        f->fichier = c->fichier ? grym_dupliquer(c->fichier) : NULL;
        f->sorte = ph->type == P_CALCUL ? B_CALCUL : B_ACTION;
        f->nb_parametres = (int)ph->enfants[0]->nb_enfants;
        f->nb_locaux = ph->entier;
        module_ajouter(c->module, f);
        c->b = f;
        Boucle *boucles = c->boucles;
        size_t nb_boucles = c->nb_boucles;
        int essais = c->essais, langues = c->langues, en_portee = c->en_portee;
        c->boucles = NULL;
        c->nb_boucles = 0;
        c->essais = 0;
        c->langues = 0;
        c->en_portee = 0;
        const Noeud *corps = ph->enfants[1];
        if (exige.n) {
            char *z = chaine_rendre(&exige);
            long kz = bloc_constante(c->b, C_TEXTE, z);
            free(z);
            emettre(c, I_ECRAN_EXIGER, kz, ph->ligne, ph->colonne);
        } else free(chaine_rendre(&exige));
        if (ph->type != P_QUAND)   /* les paramètres typés, vérifiés en tête : lus, vérifiés, remis (3.00) */
            for (size_t k = 0; k < ph->enfants[0]->nb_enfants; k++) {
                const Noeud *pa = ph->enfants[0]->enfants[k];
                if (!pa->texte3 || pa->entier == 1 || pa->local < 0) continue;
                long kt = bloc_constante(c->b, C_TEXTE, pa->texte3);
                if (kt < 0) { trop_grand(c, ph); return; }
                emettre(c, I_LIRE_LOCAL, pa->local, pa->ligne, pa->colonne);
                emettre(c, I_PERMIS, kt, pa->ligne, pa->colonne);
                emettre(c, I_ECRIRE_LOCAL, pa->local, pa->ligne, pa->colonne);
            }
        if (ph->type == P_CALCUL && ph->forme == 0) {
            expression(c, corps);
            emettre(c, I_RENDRE, 0, corps->ligne, corps->colonne);
        } else {
            phrase(c, corps);
            if (ph->type != P_CALCUL) emettre(c, I_RETOUR, 0, ph->ligne, 0);
        }
        free(c->boucles);
        c->boucles = boucles;
        c->nb_boucles = nb_boucles;
        c->essais = essais;
        c->langues = langues;
        c->en_portee = en_portee;
        c->b = prec;
        return;
    }
    case P_ECRAN: {   /* la classe de l'écran : ses zones, la ligne choisie de chaque liste (§ 22.1) ; « Ouvrir » la retrouve */
        char *nom = grym_formater("écran %s", ph->texte);
        ClasseModule *cm = module_ajouter_classe(c->module, nom, 0);
        free(nom);
        for (size_t k = 0; k < ph->nb_enfants; k++) {
            const Noeud *el = ph->enfants[k];
            if (el->type == N_NOM) {
                classe_ajouter_champ(cm, el->texte);
                if (el->texte3) {   /* valeurs permises d'une zone : « texte␞actif␞retiré » (§ 22.7) */
                    char *t = grym_formater("%s\x1e%s", el->texte2, el->texte3);
                    classe_typer_dernier_champ(cm, t, 0);
                    free(t);
                } else if (el->transcrit_de) {   /* « texte␜mémo » : transcrite d'une zone (son) (§ 15.8) */
                    char *t = grym_formater("%s\x1c%s", el->texte2, el->transcrit_de);
                    classe_typer_dernier_champ(cm, t, 0);
                    free(t);
                } else
                classe_typer_dernier_champ(cm, el->texte2, 0);
                if (el->entier & 1) classe_facultatif_dernier_champ(cm);
                if (el->entier & 16) classe_multiple_dernier_champ(cm);   /* « des genres (genre) » (§ 22.1) */
            } else if (el->type == N_BOUTON && (el->entier & 8192)) {
                /* « , qui ferme l'écran » (3.22) : l'événement que le programme n'écrit pas, « Fermer l'écran. » seul */
                Bloc *f = bloc_creer();
                f->nom = grym_formater("quand clic « %s » dans l'écran %s", el->texte, ph->texte);
                f->fichier = c->fichier ? grym_dupliquer(c->fichier) : NULL;
                f->sorte = B_ACTION;
                module_ajouter(c->module, f);
                if (el->entier & 32768) {   /* « , qui enregistre et ferme l'écran » (3.25) : enregistrer, puis fermer */
                    Bloc *prec = c->b;
                    c->b = f;
                    enregistrer_objet(c, ph, el->ligne, el->colonne);
                    c->b = prec;
                }
                bloc_emettre(f, I_FERMER_ECRAN, 0, el->ligne, el->colonne);
                bloc_emettre(f, I_RETOUR, 0, el->ligne, 0);
            } else if (el->type == N_CHERCHER && !el->graphique && !el->apercu) {   /* un graphique ne se choisit pas (§ 22.11), ni un aperçu (3.76) */
                int fem = 0;   /* « le compositeur choisi », « la partition choisie » : le genre de l'entité */
                for (size_t q = 0; q < c->module->nb_classes; q++)
                    if (strcmp(c->module->classes[q].nom, el->texte) == 0) fem = c->module->classes[q].feminin;
                /* des écoutes (2.70) : « le poste capté », écrit par la machine avant « Quand un poste capte un son » */
                char *choisi = grym_formater("%s %s", el->texte, el->ecoutes ? (fem ? "captée" : "capté") : fem ? "choisie" : "choisi");
                classe_ajouter_champ(cm, choisi);
                classe_typer_dernier_champ(cm, el->texte, 0);
                classe_facultatif_dernier_champ(cm);
                free(choisi);
                if (el->agenda == 2) {   /* la ligne de temps (3.69) : écrits par la machine avant « Quand on déplace », « retaille » */
                    static const char *const ARRIVEES[] = { "piste d'arrivée", "début d'arrivée", "durée d'arrivée" };
                    for (size_t r = 0; r < 3; r++) {
                        classe_ajouter_champ(cm, ARRIVEES[r]);
                        classe_typer_dernier_champ(cm, "nombre entier", 0);
                        classe_facultatif_dernier_champ(cm);
                    }
                    classe_ajouter_champ(cm, "touche d'arrivée");   /* 3.146 */
                    classe_typer_dernier_champ(cm, "texte", 0);
                    classe_facultatif_dernier_champ(cm);
                    if (el->cles) {   /* 3.151 : écrits par la machine avant « Quand on déplace une image clé » */
                        static const char *const CLES[] = { "image clé de départ", "image clé d'arrivée" };
                        for (size_t r = 0; r < 2; r++) {
                            classe_ajouter_champ(cm, CLES[r]);
                            classe_typer_dernier_champ(cm, "nombre entier", 0);
                            classe_facultatif_dernier_champ(cm);
                        }
                    }
                    if (el->fondus) {   /* 3.124 : écrits par la machine avant « Quand on fond » */
                        static const char *const FONDUS[] = { "fondu d'entrée d'arrivée", "fondu de sortie d'arrivée" };
                        for (size_t r = 0; r < 2; r++) {
                            classe_ajouter_champ(cm, FONDUS[r]);
                            classe_typer_dernier_champ(cm, "nombre entier", 0);
                            classe_facultatif_dernier_champ(cm);
                        }
                    }
                }
                if (el->agenda == 1) {   /* là où une séance a été déposée (2.74) : écrits par la machine avant « Quand on déplace » */
                    classe_ajouter_champ(cm, "date d'arrivée");
                    classe_typer_dernier_champ(cm, "date", 0);
                    classe_facultatif_dernier_champ(cm);
                    classe_ajouter_champ(cm, "heure d'arrivée");
                    classe_typer_dernier_champ(cm, "heure", 0);
                    classe_facultatif_dernier_champ(cm);
                }
            }
        }
        if (ph->texte3) {   /* « , pour un salarié, » (3.25) : « le salarié de l'écran », absent pour un nouveau salarié */
            classe_ajouter_champ(cm, ph->texte3);
            classe_typer_dernier_champ(cm, ph->texte3, 0);
            classe_facultatif_dernier_champ(cm);
            classe_ajouter_champ(cm, MODELE_ECRAN);   /* et son modèle (3.30) */
            classe_typer_dernier_champ(cm, ph->texte3, 0);
            classe_facultatif_dernier_champ(cm);
        }
        return;
    }
    case P_FERMER:
        emettre(c, I_FERMER_ECRAN, 0, ph->ligne, ph->colonne);
        return;
    case P_OUVRIR: {
        if (ph->forme == 3) {   /* « Ouvrir le justificatif du frais. » (2.26) : le fichier, montré par le système */
            expression(c, ph->enfants[0]);
            emettre(c, I_DOCUMENT, 2, ph->ligne, ph->colonne);
            return;
        }
        if (ph->forme == 2) {   /* « Ouvrir le document de quittance. » (2.25) : l'aperçu, d'où l'on imprime */
            document(c, ph, 1);
            return;
        }
        if (ph->forme == 1) {   /* « Ouvrir la fiche de c. » (§ 22.3) */
            expression(c, ph->enfants[0]);
            verifier_regles(c, ph->ligne, ph->colonne);
            emettre(c, I_FICHE_ECRAN, 0, ph->ligne, ph->colonne);
            return;
        }
        /* ÉCRAN_OUVRIR ; T : listes (CHERCHER ; ÉCRAN_LISTE i) ; ÉCRAN_ATTENDRE → objet, code ;
         * code = 0 → S ; ESSAYER → raté ; aiguillage des événements (APPELER) ; FIN_ESSAI ; → T ;
         * raté : ÉCRAN_ERREUR ; → T ; S : ÉCRAN_FERMER. Chaque attente valide ce qui précède : un événement
         * est une transaction, et un événement raté n'écrit rien (grammaire, § 22.3 ; charte, art. 7). */
        const Noeud *e = trouver_ecran(c->programme->phrases, c->programme->nb, ph->texte);
        if (!e) { trop_grand(c, ph); return; }
        const long kd = description_ecran(c, e, ph);
        if (kd < 0) return;
        const int ev = ph->local, objet = ph->local + 1;
        /* « pour s » (3.25) : lu avant l'ouverture, où « l'écran » désigne encore celui d'où l'on vient */
        if (ph->forme == 4) {
            expression(c, ph->enfants[0]);
            emettre(c, I_ECRIRE_LOCAL, objet, ph->ligne, ph->colonne);
        }
        verifier_regles(c, ph->ligne, ph->colonne);   /* « Ouvrir » valide ce qui précède */
        filtres_de_zones(c, e, ph);
        emettre(c, I_ECRAN_OUVRIR, kd, ph->ligne, ph->colonne);
        for (size_t k = 0; k < e->nb_enfants; k++) {   /* les valeurs de départ des zones */
            const Noeud *el = e->enfants[k];
            const int depart = el->type == N_NOM && el->nb_enfants && el->enfants[0]->type != N_SI_ECRAN;
            /* une case à cocher obligatoire montre « non » : elle vaut faux tant qu'on ne l'a pas cochée (§ 22.6) */
            const int case_vide = el->type == N_NOM && !depart && !(el->entier & 1) && strcmp(el->texte2, "vrai ou faux") == 0;
            if (!depart && !case_vide) continue;
            emettre(c, I_ECRAN_OBJET, 0, ph->ligne, ph->colonne);
            if (depart) expression(c, el->enfants[0]);
            else emettre(c, I_CONSTANTE, bloc_constante(c->b, C_BOOLEEN, "faux"), ph->ligne, ph->colonne);
            long nz = bloc_nom(c->b, el->texte);
            if (nz < 0) { trop_grand(c, ph); return; }
            emettre(c, I_ECRIRE_CHAMP, nz, ph->ligne, ph->colonne);
        }
        if (ph->forme == 4 && ph->enfants[0]->type == N_NOUVEAU) {
            /* « pour un nouvel acte : Le soin vaut … » (3.30) : le modèle, et les zones liées que son bloc nomme */
            long km;
            if (!nom_ou_echec(c, MODELE_ECRAN, ph->ligne, ph->colonne, &km)) return;
            emettre(c, I_ECRAN_OBJET, 0, ph->ligne, ph->colonne);
            emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
            emettre(c, I_ECRIRE_CHAMP, km, ph->ligne, ph->colonne);
            const Noeud *nv = ph->enfants[0];
            for (size_t q = 0; q < nv->nb_enfants; q++) {
                const char *champ = nv->enfants[q]->texte;
                int liee = 0;
                for (size_t k = 0; k < e->nb_enfants && !liee; k++)
                    liee = e->enfants[k]->type == N_NOM && (e->enfants[k]->entier & 65536) && strcmp(e->enfants[k]->texte, champ) == 0;
                if (!liee) continue;
                long kz;
                if (!nom_ou_echec(c, champ, ph->ligne, ph->colonne, &kz)) return;
                emettre(c, I_ECRAN_OBJET, 0, ph->ligne, ph->colonne);
                emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
                emettre(c, I_LIRE_CHAMP, kz, ph->ligne, ph->colonne);
                emettre(c, I_ECRIRE_CHAMP, kz, ph->ligne, ph->colonne);
            }
        } else if (ph->forme == 4) {   /* l'objet de l'écran, puis ses champs dans les zones liées, avant « Quand on ouvre » (3.25) */
            long ko;
            if (!nom_ou_echec(c, e->texte3, ph->ligne, ph->colonne, &ko)) return;
            emettre(c, I_ECRAN_OBJET, 0, ph->ligne, ph->colonne);
            emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
            emettre(c, I_ECRIRE_CHAMP, ko, ph->ligne, ph->colonne);
            charger_objet(c, e, ph->ligne, ph->colonne);
        }
        /* « Quand on ouvre » : une fois, avant la première attente, avec sa propre reprise */
        const Noeud *qo = trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 4, "ouverture");
        if (qo) evenement_seul(c, ph, qo);
        /* « Toutes les 10 secondes dans l'écran X : » (3.03) : l'intervalle, en secondes, dans l'opérande de l'attente */
        const Noeud *qm = NULL;
        for (size_t q = 0; q < c->programme->nb && !qm; q++) {
            const Noeud *x = c->programme->phrases[q];
            if (x->type == P_QUAND && x->forme == 10 && x->texte3 && strcmp(x->texte3, e->texte) == 0) qm = x;
        }
        size_t tour = c->b->taille_code;
        relire_ecran(c, e, ph);
        if (qm) emettre(c, I_MINUTERIE, qm->enfants[2]->entier, ph->ligne, ph->colonne);   /* ÉCRAN_ATTENDRE n'a pas d'opérande */
        emettre(c, I_ECRAN_ATTENDRE, 0, ph->ligne, ph->colonne);
        emettre(c, I_ECRIRE_LOCAL, ev, ph->ligne, ph->colonne);
        emettre(c, I_ECRIRE_LOCAL, objet, ph->ligne, ph->colonne);
        emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
        emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, "0"), ph->ligne, ph->colonne);
        emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
        size_t vers_suite = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
        size_t vers_sortie = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
        bloc_corriger_saut(c->b, vers_suite, c->b->taille_code);
        size_t vers_rate = bloc_emettre_saut(c->b, I_ESSAYER, ph->ligne, ph->colonne);
        size_t *vers_apres = grym_allouer((6 * e->nb_enfants + 1) * sizeof *vers_apres);
        size_t nb_apres = 0;
        if (qm) {   /* l'échéance de la minuterie : code 30001, sans paramètre (3.03) */
            emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
            emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, "30001"), ph->ligne, ph->colonne);
            emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
            size_t autre = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
            long nomm = bloc_nom(c->b, qm->texte);
            if (nomm < 0) { free(vers_apres); trop_grand(c, ph); return; }
            bloc_emettre_appel(c->b, (uint16_t)nomm, 0, 0, ph->ligne, ph->colonne);
            vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
            bloc_corriger_saut(c->b, autre, c->b->taille_code);
        }
        for (size_t k = 0; k < e->nb_enfants; k++) {
            const Noeud *el = e->enfants[k];
            if (el->type == N_TEXTE_ECRAN || el->type == N_DISPOSITION || el->type == N_IMAGE_ECRAN) continue;   /* sans événement */
            if (el->type == N_CHOIX_LANGUE) continue;   /* 3.143 : la machine fait le geste seule, aucun événement du programme */
            if (el->type == N_CHERCHER && el->apercu) continue;   /* l'aperçu (3.76) : ni choix ni geste */
            const int ecoute = el->type == N_ECOUTE;
            const int par_poste = el->type == N_CHERCHER && el->ecoutes;   /* « les écoutes des postes conservés » (2.70) */
            const Noeud *q = trouver_quand(c->programme->phrases, c->programme->nb, e->texte,
                                           par_poste ? 7 : ecoute ? 6 : el->type == N_BOUTON ? 1 : el->type == N_NOM ? 3 : 2,
                                           el->texte);
            /* une écoute sans événement à son nom : celui de toutes les écoutes, « Quand une écoute capte » (2.69) */
            if (!q && ecoute) q = trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 6, "");
            /* un agenda (2.74) : « Quand on déplace une séance », code 10001 + k ; l'objet, seul paramètre */
            const Noeud *qd = el->type == N_CHERCHER && el->agenda
                            ? trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 8, el->texte) : NULL;
            if (qd) {
                char numd[24];
                snprintf(numd, sizeof numd, "%lu", (unsigned long)(k + 10001));
                emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
                emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, numd), ph->ligne, ph->colonne);
                emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
                size_t autre = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
                emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
                long nomd = bloc_nom(c->b, qd->texte);
                if (nomd < 0) { free(vers_apres); trop_grand(c, ph); return; }
                bloc_emettre_appel(c->b, (uint16_t)nomd, 1, 0, ph->ligne, ph->colonne);
                vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
                bloc_corriger_saut(c->b, autre, c->b->taille_code);
            }
            /* une ligne de temps (3.69) : « Quand on retaille un plan », code 40001 + k (30001 est la minuterie) ; l'objet, seul paramètre */
            const Noeud *qr = el->type == N_CHERCHER && el->agenda == 2
                            ? trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 11, el->texte) : NULL;
            if (qr) {
                char numr[24];
                snprintf(numr, sizeof numr, "%lu", (unsigned long)(k + 40001));
                emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
                emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, numr), ph->ligne, ph->colonne);
                emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
                size_t autre = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
                emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
                long nomr = bloc_nom(c->b, qr->texte);
                if (nomr < 0) { free(vers_apres); trop_grand(c, ph); return; }
                bloc_emettre_appel(c->b, (uint16_t)nomr, 1, 0, ph->ligne, ph->colonne);
                vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
                bloc_corriger_saut(c->b, autre, c->b->taille_code);
            }
            /* une ligne de temps à images clés (3.151) : « Quand on déplace une image clé d'un plan », code 60001 + k ;
               l'objet, seul paramètre */
            const Noeud *qk = el->type == N_CHERCHER && el->agenda == 2 && el->cles
                            ? trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 13, el->texte) : NULL;
            if (qk) {
                char numk[24];
                snprintf(numk, sizeof numk, "%lu", (unsigned long)(k + 60001));
                emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
                emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, numk), ph->ligne, ph->colonne);
                emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
                size_t autre = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
                emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
                long nomk = bloc_nom(c->b, qk->texte);
                if (nomk < 0) { free(vers_apres); trop_grand(c, ph); return; }
                bloc_emettre_appel(c->b, (uint16_t)nomk, 1, 0, ph->ligne, ph->colonne);
                vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
                bloc_corriger_saut(c->b, autre, c->b->taille_code);
            }
            /* une ligne de temps à fondus (3.124) : « Quand on fond un plan », code 50001 + k ; l'objet, seul paramètre */
            const Noeud *qf = el->type == N_CHERCHER && el->agenda == 2 && el->fondus
                            ? trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 12, el->texte) : NULL;
            if (qf) {
                char numf[24];
                snprintf(numf, sizeof numf, "%lu", (unsigned long)(k + 50001));
                emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
                emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, numf), ph->ligne, ph->colonne);
                emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
                size_t autre = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
                emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
                long nomf = bloc_nom(c->b, qf->texte);
                if (nomf < 0) { free(vers_apres); trop_grand(c, ph); return; }
                bloc_emettre_appel(c->b, (uint16_t)nomf, 1, 0, ph->ligne, ph->colonne);
                vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
                bloc_corriger_saut(c->b, autre, c->b->taille_code);
            }
            /* un agenda (2.75) : « Quand on choisit un créneau », code 20001 + k ; sans paramètre */
            const Noeud *qc = el->type == N_CHERCHER && el->agenda == 1
                            ? trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 9, "créneau") : NULL;
            if (qc) {
                char numc[24];
                snprintf(numc, sizeof numc, "%lu", (unsigned long)(k + 20001));
                emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
                emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, numc), ph->ligne, ph->colonne);
                emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
                size_t autre = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
                long nomc = bloc_nom(c->b, qc->texte);
                if (nomc < 0) { free(vers_apres); trop_grand(c, ph); return; }
                bloc_emettre_appel(c->b, (uint16_t)nomc, 0, 0, ph->ligne, ph->colonne);
                vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
                bloc_corriger_saut(c->b, autre, c->b->taille_code);
            }
            /* « , qui ferme l'écran » (3.22) : l'événement que le compilateur a fabriqué avec l'écran, sans P_QUAND */
            char *ferme = !q && el->type == N_BOUTON && (el->entier & 8192)
                        ? grym_formater("quand clic « %s » dans l'écran %s", el->texte, e->texte) : NULL;
            if (!q && !ferme) continue;   /* une liste sans « Quand on choisit » : le choix ne fait rien */
            char num[24];
            snprintf(num, sizeof num, "%lu", (unsigned long)(k + 1));
            emettre(c, I_LIRE_LOCAL, ev, ph->ligne, ph->colonne);
            emettre(c, I_CONSTANTE, bloc_constante(c->b, C_NOMBRE, num), ph->ligne, ph->colonne);
            emettre(c, I_EGAL, 0, ph->ligne, ph->colonne);
            size_t suivant = bloc_emettre_saut(c->b, I_SAUTER_SI_FAUX, ph->ligne, ph->colonne);
            if (ferme) {
                const long nf = bloc_nom(c->b, ferme);
                free(ferme);
                if (nf < 0) { free(vers_apres); trop_grand(c, ph); return; }
                bloc_emettre_appel(c->b, (uint16_t)nf, 0, 0, ph->ligne, ph->colonne);
                vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
                bloc_corriger_saut(c->b, suivant, c->b->taille_code);
                continue;
            }
            if (q->forme == 7) {   /* le poste capté, champ de l'écran que la machine vient d'écrire, puis le son (2.70) */
                int fem = 0;
                for (size_t m = 0; m < c->module->nb_classes; m++)
                    if (strcmp(c->module->classes[m].nom, el->texte) == 0) fem = c->module->classes[m].feminin;
                char *capte = grym_formater("%s %s", el->texte, fem ? "captée" : "capté");
                const long nc = bloc_nom(c->b, capte);
                free(capte);
                if (nc < 0) { free(vers_apres); trop_grand(c, ph); return; }
                emettre(c, I_ECRAN_OBJET, 0, ph->ligne, ph->colonne);
                emettre(c, I_LIRE_CHAMP, nc, ph->ligne, ph->colonne);
            }
            if (q->forme == 2 || q->forme == 6 || q->forme == 7) emettre(c, I_LIRE_LOCAL, objet, ph->ligne, ph->colonne);
            if (q->forme == 6)   /* « l'écoute » : son nom, le second paramètre (2.69) */
                emettre(c, I_CONSTANTE, bloc_constante(c->b, C_TEXTE, el->texte), ph->ligne, ph->colonne);
            long nom = bloc_nom(c->b, q->texte);
            if (nom < 0) { free(vers_apres); trop_grand(c, ph); return; }
            bloc_emettre_appel(c->b, (uint16_t)nom, (uint8_t)(q->forme >= 6 ? 2 : q->forme == 2 ? 1 : 0), 0, ph->ligne,
                               ph->colonne);
            vers_apres[nb_apres++] = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
            bloc_corriger_saut(c->b, suivant, c->b->taille_code);
        }
        for (size_t k = 0; k < nb_apres; k++) bloc_corriger_saut(c->b, vers_apres[k], c->b->taille_code);
        free(vers_apres);
        verifier_regles(c, ph->ligne, ph->colonne);   /* dans l'essai : une règle violée n'annule que l'événement */
        emettre(c, I_FIN_ESSAI, 0, ph->ligne, ph->colonne);
        size_t retour = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
        bloc_corriger_saut(c->b, retour, tour);
        bloc_corriger_saut(c->b, vers_rate, c->b->taille_code);
        emettre(c, I_ECRAN_ERREUR, 0, ph->ligne, ph->colonne);
        size_t retour2 = bloc_emettre_saut(c->b, I_SAUTER, ph->ligne, ph->colonne);
        bloc_corriger_saut(c->b, retour2, tour);
        bloc_corriger_saut(c->b, vers_sortie, c->b->taille_code);
        /* « Quand on ferme » : à la fermeture, qui ne se refuse pas ; un échec se montre, et l'écran se ferme quand même */
        const Noeud *qf = trouver_quand(c->programme->phrases, c->programme->nb, e->texte, 5, "fermeture");
        if (qf) evenement_seul(c, ph, qf);
        emettre(c, I_ECRAN_FERMER, 0, ph->ligne, ph->colonne);
        return;
    }
    case P_ECHEANCE: {
        /* « Chaque jour à 7:00 : » (3.50, § 23) : une action sans paramètre, sous un nom réservé que la clé complète ; le
         * programme ne l'appelle pas. Elle se compile pour que ses erreurs se voient et qu'un hôte puisse la jouer. */
        Noeud action = *ph;
        action.type = P_ACTION;
        action.texte = grym_formater("\x01échéance %s", ph->texte);
        action.texte2 = NULL;
        action.texte3 = NULL;
        action.forme = 1;
        if (action.nb_enfants > 2) action.nb_enfants = 2;   /* la messagerie (3.65) se compile à part */
        phrase(c, &action);
        free(action.texte);
        return;
    }
    case P_REGLE: {   /* son calcul, sous le nom réservé qui correspond à son rang (§ 16.14) */
        size_t k = 0;
        while (k < c->nb_regles && c->regles[k] != ph) k++;
        Noeud *calcul = ph->enfants[0];
        free(calcul->texte);
        calcul->texte = nom_regle(k);
        phrase(c, calcul);
        return;
    }
    case P_UTILISER: {
        /* Les déclarations d'un fichier utilisé se compilent ici, une seule fois par projet (§ 21). */
        const char *prec = c->fichier;
        if (ph->entier > 0 && (size_t)ph->entier <= c->programme->nb_fichiers)
            c->fichier = c->programme->fichiers[ph->entier - 1];
        if (ph->forme == 2 && !mode_scenario) {   /* « Ces scénarios éprouvent … » hors de « grym scenarios » (3.10) */
            long k = bloc_constante(c->b, C_TEXTE, "Un fichier de scénarios se joue avec « grym scenarios », jamais seul : il ne lance pas le programme qu'il éprouve.");
            emettre(c, I_CONSTANTE, k, ph->ligne, ph->colonne);
            emettre(c, I_REFUSER, 1, ph->ligne, ph->colonne);   /* l'opérande : le nombre de morceaux du message */
            c->fichier = prec;
            return;
        }
        if (ph->forme == 2) {   /* le programme éprouvé : ses déclarations seules (3.10) */
            Noeud **garde = grym_allouer((ph->nb_enfants ? ph->nb_enfants : 1) * sizeof *garde);
            size_t n = 0;
            for (size_t k = 0; k < ph->nb_enfants; k++)
                if (declaration_de_scenario(ph->enfants[k]->type)) garde[n++] = ph->enfants[k];
            phrases(c, garde, n);
            free(garde);
            c->fichier = prec;
            return;
        }
        phrases(c, ph->enfants, ph->nb_enfants);
        c->fichier = prec;
        return;
    }
    default:   /* P_REMARQUE : rien à exécuter */
        return;
    }
}

void compilateur_mode_exemples(int actif) { mode_exemples = actif; }

/* Ce qu'un scénario garde d'un programme : ses déclarations, ses écrans, ses formules (§ 9.7, 3.08), ses échéances, que rien
 * n'appelle encore (3.50), et ses créations de premier niveau (« La grille de l'agenda vaut … », 3.12), son état de départ,
 * dans l'ordre écrit. */
static int declaration_de_scenario(TypeNoeud t) {
    return t == P_CREATION || t == P_CLASSE || t == P_APTITUDE || t == P_CALCUL || t == P_ACTION || t == P_REGLE || t == P_UTILISER || t == P_STYLE
        || t == P_TYPE || t == P_CONTRAT || t == P_ECRAN || t == P_QUAND || t == P_XML || t == P_BIBLIOTHEQUE || t == P_INTERNE
        || t == P_ECHEANCE || t == P_ANNULABLE;
}
void compilateur_mode_messagerie(int actif) { mode_messagerie = actif; }

void compilateur_mode_echeance(const char *cle) {
    free(mode_echeance);
    mode_echeance = cle ? grym_dupliquer(cle) : NULL;
}
void compilateur_mode_publication(const char *ecran) {
    free(mode_publication);
    mode_publication = ecran ? grym_dupliquer(ecran) : NULL;
}

/* Ce que la publication garde d'un programme (3.56) : les déclarations d'un scénario, sans les créations de premier niveau
 * (elles s'exécuteraient), avec l'apparence des écrans et la marque de la base chiffrée. Les événements (P_QUAND) et les
 * échéances se compilent en blocs que rien n'appelle. */
static int declaration_de_publication(TypeNoeud t) {
    return (declaration_de_scenario(t) && t != P_CREATION) || t == P_APPARENCE || t == P_BASE_CHIFFREE;
}

/* L'ouverture d'un écran pour sa photographie (3.56) : ses filtres, ÉCRAN_OUVRIR, ce qu'il relit (relire_ecran, comme
 * avant chaque attente), une attente que l'interface de publication rend aussitôt, la fermeture. Ni valeurs de départ des
 * zones (une page fixe n'en a pas), ni « Quand on ouvre », ni boucle des événements, ni « Quand on ferme » : rien de ce que
 * « Ouvrir l'écran » compile autour (case P_OUVRIR) ne s'y trouve. L'objet et le code que l'attente empile vont dans deux
 * locaux du bloc 0, réservés ici. */
static void photographier_ecran(Compilation *c, const Noeud *e) {
    Noeud ouvrir = *e;   /* une position pour les instructions : celle de la déclaration de l'écran */
    ouvrir.type = P_OUVRIR;
    ouvrir.forme = 0;
    ouvrir.nb_enfants = 0;
    ouvrir.enfants = NULL;
    const long kd = description_ecran(c, e, &ouvrir);
    if (kd < 0) return;
    const int ev = c->b->nb_locaux;
    c->b->nb_locaux += 2;
    filtres_de_zones(c, e, &ouvrir);
    emettre(c, I_ECRAN_OUVRIR, kd, e->ligne, e->colonne);
    relire_ecran(c, e, &ouvrir);
    emettre(c, I_ECRAN_ATTENDRE, 0, e->ligne, e->colonne);
    emettre(c, I_ECRIRE_LOCAL, ev, e->ligne, e->colonne);
    emettre(c, I_ECRIRE_LOCAL, ev + 1, e->ligne, e->colonne);
    emettre(c, I_ECRAN_FERMER, 0, e->ligne, e->colonne);
}

void compilateur_mode_scenario(int rang) {
    mode_scenario = rang;
    if (rang < 0) { free(titre_scenario); titre_scenario = NULL; mode_scenario = 0; }   /* -1 : tout rendre */
}
int compilateur_nb_scenarios(void) { return nb_scenarios_vus; }
const char *compilateur_titre_scenario(void) { return titre_scenario; }

/* ---- Le catalogue des traductions (3.133, conception 7, § 3.2) ----
 * Les phrases « En allemand, « X » se dit « Y ». » puis le tableau de « Les traductions se lisent dans « t.csv ». », lus
 * ici, à la compilation : une application fabriquée ne dépend d'aucun fichier. La clé est le texte français tel qu'écrit ;
 * une même clé traduite deux fois dans une langue est refusée, avec les deux emplacements. Le tout devient une constante,
 * « clé␟fr␟de␟it␟en » par texte, ␞ entre deux textes, dans l'ordre où les clés apparaissent (phrases d'abord). */
typedef struct {
    char *cle;
    char *trad[4];    /* par Langue ; NULL : pas de traduction */
    long ou[4];       /* > 0 : la ligne de la phrase du programme ; < 0 : moins la ligne du tableau */
} EntreeCatalogue;

typedef struct {
    Compilation *c;
    const Noeud *phrase;          /* la phrase qu'un refus désigne : la phrase en cours, ou celle du tableau */
    const char *nom;              /* le tableau, tel qu'écrit */
    EntreeCatalogue *e;
    size_t nb, cap;
    size_t *cases, nb_cases;      /* table de hachage : rang + 1 dans e, 0 libre */
    int parlees[4];               /* les langues déclarées */
    int *colonnes;                /* par colonne du tableau : -2 la clé (Français), -1 ignorée, sinon la langue */
    size_t nb_colonnes, lignes;
} Catalogue;

static const char *const TITRES_LANGUES[4] = { "Français", "Allemand", "Italien", "Anglais" };

static void catalogue_refuser(Catalogue *k, char *message) {
    Compilation *c = k->c;
    if (c->echec) { free(message); return; }
    c->echec = 1;
    c->diag->message = message;
    c->diag->ligne = k->phrase->ligne;
    c->diag->colonne = k->phrase->colonne;
    c->diag->fichier = c->fichier ? grym_dupliquer(c->fichier) : NULL;
}

static size_t catalogue_hacher(const char *t) {
    size_t h = 2166136261u;
    for (const unsigned char *p = (const unsigned char *)t; *p; p++) h = (h ^ *p) * 16777619u;
    return h;
}

/* La case d'une clé : son entrée (rang + 1), ou la case libre où elle irait. */
static size_t *catalogue_case(Catalogue *k, const char *cle) {
    size_t i = catalogue_hacher(cle) & (k->nb_cases - 1);
    while (k->cases[i] && strcmp(k->e[k->cases[i] - 1].cle, cle) != 0) i = (i + 1) & (k->nb_cases - 1);
    return &k->cases[i];
}

static char *catalogue_ou(const Catalogue *k, long ou) {
    return ou > 0 ? grym_formater("ligne %ld du programme", ou) : grym_formater("ligne %ld de %s", -ou, k->nom);
}

/* Le premier caractère de commande (U+0000 à U+001F) du texte, ou -1 : il couperait le catalogue, ou s'afficherait mal.
 * lignes : le saut de ligne (U+000A) est permis, dans la ligne d'un texte français sur plusieurs lignes (3.163). */
static int catalogue_commande(const char *t, int lignes) {
    for (const unsigned char *p = (const unsigned char *)t; *p; p++)
        if (*p < 0x20 && !(lignes && *p == '\n')) return *p;
    return -1;
}

static int catalogue_ajouter(Catalogue *k, const char *cle, Langue l, const char *texte, long ou) {
    if (k->nb_cases < 2 * (k->nb + 1)) {   /* au plus à moitié pleine */
        size_t n = k->nb_cases ? k->nb_cases * 2 : 64;
        while (n < 2 * (k->nb + 1)) n *= 2;
        free(k->cases);
        k->cases = grym_allouer(n * sizeof *k->cases);
        memset(k->cases, 0, n * sizeof *k->cases);
        k->nb_cases = n;
        for (size_t q = 0; q < k->nb; q++) *catalogue_case(k, k->e[q].cle) = q + 1;
    }
    size_t *cs = catalogue_case(k, cle);
    if (!*cs) {
        if (k->nb == k->cap) {
            k->cap = k->cap ? k->cap * 2 : 16;
            EntreeCatalogue *t = grym_allouer(k->cap * sizeof *t);
            if (k->nb) memcpy(t, k->e, k->nb * sizeof *t);
            free(k->e);
            k->e = t;
        }
        EntreeCatalogue *x = &k->e[k->nb];
        memset(x, 0, sizeof *x);
        x->cle = grym_dupliquer(cle);
        *cs = ++k->nb;
    }
    EntreeCatalogue *x = &k->e[*cs - 1];
    if (x->trad[l]) {
        char *avant = catalogue_ou(k, x->ou[l]), *ici = catalogue_ou(k, ou);
        catalogue_refuser(k, grym_formater("« %s » est traduite deux fois en %s : %s, %s.", cle, langue_nom(l), avant, ici));
        free(avant);
        free(ici);
        return 0;
    }
    x->trad[l] = grym_dupliquer(texte);
    x->ou[l] = ou;
    return 1;
}

/* Vrai si le texte est de l'UTF-8 bien formé, au sens du lexeur (un tableau enregistré en « CSV » par Excel est en
 * Windows-1252). */
static int catalogue_utf8(const char *t) {
    char *x = texte_nfc(t);
    const int bon = x != NULL;
    free(x);
    return bon;
}

/* Une ligne du tableau (par csv_lignes) : la première, les titres ; les suivantes, une clé et ses traductions. */
static int catalogue_ligne(void *ctx, char **cellules, size_t nb, size_t premiere, size_t derniere) {
    (void)derniere;
    Catalogue *k = ctx;
    for (size_t q = 0; q < nb; q++)
        if (!catalogue_utf8(cellules[q])) {
            catalogue_refuser(k, grym_formater("« %s » ligne %lu : le texte n'est pas en UTF-8 (enregistre le tableau en "
                                               "« CSV UTF-8 »).", k->nom, (unsigned long)premiere));
            return 1;
        }
    if (k->lignes++ == 0) {   /* les titres, sans égard à la casse ni aux espaces autour */
        k->colonnes = grym_allouer((nb ? nb : 1) * sizeof *k->colonnes);
        k->nb_colonnes = nb;
        int cle = 0, vues[4] = { 0, 0, 0, 0 };
        for (size_t q = 0; q < nb; q++) {
            const int sens = textes_colonne(cellules[q]);   /* le même sens que l'atelier lui donne (atelier 1.128) */
            /* la colonne Où, une colonne sans titre ou d'un autre titre (« Remarques » : l'atelier les garde) : ignorées */
            if (sens < 0) { k->colonnes[q] = -1; continue; }
            const Langue l = (Langue)sens;
            if (vues[l]++) {
                catalogue_refuser(k, grym_formater("Le catalogue « %s » a deux colonnes « %s ».", k->nom, TITRES_LANGUES[l]));
                return 1;
            }
            if (l == LANGUE_FRANCAIS) cle = 1;
            k->colonnes[q] = l == LANGUE_FRANCAIS ? -2 : k->parlees[l] ? (int)l : -1;   /* une langue non déclarée : ignorée */
        }
        if (!cle) {
            catalogue_refuser(k, grym_formater("Le catalogue « %s » n'a pas de colonne « Français » : la clé de chaque ligne est "
                                               "le texte français.", k->nom));
            return 1;
        }
        return 0;
    }
    if (nb != k->nb_colonnes) {
        catalogue_refuser(k, grym_formater("« %s » ligne %lu : %lu cellule%s pour %lu colonne%s.", k->nom, (unsigned long)premiere,
                                           (unsigned long)nb, nb > 1 ? "s" : "", (unsigned long)k->nb_colonnes,
                                           k->nb_colonnes > 1 ? "s" : ""));
        return 1;
    }
    const char *cle = NULL;
    for (size_t q = 0; q < nb; q++)
        if (k->colonnes[q] == -2) cle = cellules[q];
    if (!*cle) return 0;   /* sans texte français, rien à traduire */
    /* 3.163 : un texte français sur plusieurs lignes (le texte suivant d'un courriel) se traduit sur plusieurs lignes : sa
     * ligne et ses traductions gardent leurs sauts de ligne (U+000A ; « \r\n » d'un tableur y devient « \n ») ; ailleurs, un
     * saut de ligne reste un caractère de commande */
    const int lignes = strchr(cle, '\n') != NULL || strchr(cle, '\r') != NULL;
    for (size_t q = 0; lignes && q < nb; q++) {
        char *e = cellules[q];
        for (const char *l = cellules[q]; *l; l++)
            if (!(l[0] == '\r' && l[1] == '\n')) *e++ = *l;
        *e = '\0';
    }
    for (size_t q = 0; q < nb; q++) {
        if (k->colonnes[q] == -1 || (k->colonnes[q] >= 0 && !*cellules[q])) continue;   /* une cellule vide : le français */
        const int x = catalogue_commande(cellules[q], lignes);
        if (x >= 0) {
            catalogue_refuser(k, grym_formater("« %s » ligne %lu : un caractère de commande (U+%04X) ne se met pas dans un texte "
                                               "affiché.", k->nom, (unsigned long)premiere, (unsigned)x));
            return 1;
        }
    }
    char *cle_nfc = texte_nfc(cle);   /* la clé comme le lexeur lit le texte du programme : « é » en NFD y devient NFC */
    int bon = 1;
    for (size_t q = 0; q < nb && bon; q++)
        if (k->colonnes[q] >= 0 && *cellules[q]) {
            char *t = texte_nfc(cellules[q]);
            bon = catalogue_ajouter(k, cle_nfc, (Langue)k->colonnes[q], t, -(long)premiere);
            free(t);
        }
    free(cle_nfc);
    return !bon;
}

/* Lit le tableau de la phrase ph dans k : marque d'ordre ignorée, « ; » entre les cellules, comme un tableau (§ 15.5). */
static void catalogue_lire(Catalogue *k, const Noeud *ph) {
    k->phrase = ph;
    k->nom = ph->texte;
    FILE *f = grym_fopen(ph->texte2, "rb");
    if (!f) {
        catalogue_refuser(k, grym_formater("Le catalogue « %s » est introuvable dans le dossier du programme.", ph->texte));
        return;
    }
    size_t taille = 0, cap = 4096, n;
    char *o = grym_allouer(cap);
    while ((n = fread(o + taille, 1, cap - taille, f)) > 0) {
        taille += n;
        if (taille == cap) {
            char *t = grym_allouer(cap * 2);
            memcpy(t, o, taille);
            free(o);
            o = t;
            cap *= 2;
        }
    }
    fclose(f);
    const char *s = o;
    if (taille >= 3 && memcmp(s, "\xEF\xBB\xBF", 3) == 0) s += 3;
    const size_t reste = taille - (size_t)(s - o);
    const char *nul = memchr(s, '\0', reste);
    if (nul) {   /* un octet nul couperait le texte : un caractère de commande comme un autre */
        size_t ligne = 1;
        for (const char *q = s; q < nul; q++) ligne += *q == '\n';
        catalogue_refuser(k, grym_formater("« %s » ligne %lu : un caractère de commande (U+0000) ne se met pas dans un texte "
                                           "affiché.", ph->texte, (unsigned long)ligne));
    } else if (csv_lignes(s, reste, ';', catalogue_ligne, k) < 0) {
        catalogue_refuser(k, grym_formater("« %s » : un guillemet n'est pas refermé.", ph->texte));
    } else if (!k->lignes) {
        catalogue_refuser(k, grym_formater("Le catalogue « %s » est vide : sa première ligne porte les titres, Français, Allemand…",
                                           ph->texte));
    }
    free(o);
}

/* Le texte affiché d'une valeur permise dans la langue l (3.138) : comme valeur_affichee dans vm.c, le catalogue, puis la
 * table livrée, puis le français. */
static const char *catalogue_affiche(Catalogue *k, Langue l, const char *francais) {
    if (k->nb) {
        const size_t cs = *catalogue_case(k, francais);
        if (cs && k->e[cs - 1].trad[l]) return k->e[cs - 1].trad[l];
    }
    const char *livre = libelle_livre(l, francais);
    return livre ? livre : francais;
}

/* Refuse un champ dont deux valeurs permises s'afficheraient pareil dans une langue déclarée, ou dont une valeur
 * s'afficherait comme le français d'une autre : la valeur reçue d'un menu ne reviendrait pas sûrement en français
 * (3.138, conception 7, § 4.2). */
static int permises_sans_ambiguite(void *ctx, const char *champ, const char *valeurs, const Noeud *ou) {
    Catalogue *k = ctx;
    size_t n = 1;
    for (const char *p = valeurs; *p; p++) n += *p == '\x1e';
    char **v = grym_allouer(n * sizeof *v);
    size_t nv = 0;
    for (const char *p = valeurs; p; ) {
        const char *f = strchr(p, '\x1e');
        v[nv++] = f ? grym_formater("%.*s", (int)(f - p), p) : grym_dupliquer(p);
        p = f ? f + 1 : NULL;
    }
    int refus = 0;
    for (int l = LANGUE_FRANCAIS + 1; l <= LANGUE_ANGLAIS && !refus; l++) {
        if (!k->parlees[l]) continue;
        for (size_t i = 0; i < nv && !refus; i++)
            for (size_t j = 0; j < nv && !refus; j++) {
                if (i == j) continue;
                const char *ai = catalogue_affiche(k, (Langue)l, v[i]), *aj = catalogue_affiche(k, (Langue)l, v[j]);
                /* deux valeurs montrées pareil (i < j), ou la traduction de i égale au français de j */
                if ((i < j && strcmp(ai, aj) == 0) || (strcmp(ai, v[i]) != 0 && strcmp(ai, v[j]) == 0)) {
                    k->phrase = ou;
                    catalogue_refuser(k, grym_formater("« %s » traduit deux valeurs permises de « %s » en %s : « %s » et « %s ».",
                                                       ai, champ, langue_nom((Langue)l), v[i < j ? i : j], v[i < j ? j : i]));
                    refus = 1;
                }
            }
    }
    for (size_t i = 0; i < nv; i++) free(v[i]);
    free(v);
    return refus;
}

/* 3.163 : « n'a aucun trou », « a 1 trou », « a 3 trous ». Alloué. */
static char *trous_dits(size_t n) {
    return n == 0 ? grym_dupliquer("n'a aucun trou") : grym_formater("a %lu trou%s", (unsigned long)n, n > 1 ? "s" : "");
}

/* Chaque traduction du gabarit cle, qui a nb trous ({1} à {nb}) : elle peut les déplacer et les répéter, mais ni en oublier,
 * ni en inventer, ni en écrire un plus grand (conception 7, § 3.2) ; le refus désigne la phrase k->phrase. */
static void gabarit_comparer(Catalogue *k, const char *cle, size_t nb) {
    static const char *const ADJECTIFS[4] = { "française", "allemande", "italienne", "anglaise" };
    if (!k->nb) return;
    const size_t cs = *catalogue_case(k, cle);
    if (!cs) return;
    for (int l = LANGUE_FRANCAIS + 1; l <= LANGUE_ANGLAIS && !k->c->echec; l++) {
        const char *t = k->e[cs - 1].trad[l];
        if (!t || !k->parlees[l]) continue;
        long *trous;
        const size_t n = message_trous(t, &trous);
        char *refus = NULL, *dits = trous_dits(nb);
        if (n != nb) refus = grym_formater("« %s » %s : la traduction %s en a %lu.", cle, dits, ADJECTIFS[l], (unsigned long)n);
        for (size_t q = 0; q < n && !refus; q++)
            if (trous[q] < 1 || trous[q] > (long)nb)
                refus = grym_formater("« %s » %s : la traduction %s écrit {%ld}.", cle, dits, ADJECTIFS[l], trous[q]);
        free(dits);
        free(trous);
        if (refus) catalogue_refuser(k, refus);
    }
}

/* Les gabarits du programme (3.163) : « la traduction de « … » avec … » partout, et le texte suivant de chaque courriel ;
 * chaque traduction a les trous de son français. Un texte suivant dont le texte brut écrit lui-même un trou (« {{1}} ») est
 * refusé : sa clé serait ambiguë. Les fichiers utilisés compris, chacun nommé dans le refus. */
static void gabarits_verifier(Catalogue *k, Noeud *const *ph, size_t nb) {
    Compilation *c = k->c;
    for (size_t q = 0; q < nb && !c->echec; q++) {
        const Noeud *n = ph[q];
        if (!n) continue;
        if (n->type == P_UTILISER && n->entier > 0 && (size_t)n->entier <= c->programme->nb_fichiers) {
            const char *avant = c->fichier;
            c->fichier = c->programme->fichiers[n->entier - 1];
            gabarits_verifier(k, n->enfants, n->nb_enfants);
            c->fichier = avant;
            continue;
        }
        if (n->type == N_TRADUCTION_DE) {
            k->phrase = n;
            gabarit_comparer(k, n->texte, (size_t)n->entier);
        } else if (n->type == P_COURRIEL && n->nb_enfants > 3 && n->enfants[3]->type == N_GABARIT) {
            const Noeud *g = n->enfants[3];
            k->phrase = g;
            char *cle = textes_cle_gabarit(g);
            if (!cle) {
                catalogue_refuser(k, grym_dupliquer("Le texte suivant d'un courriel se traduit d'un seul tenant, ses « {…} » "
                                                    "devenus « {1} », « {2} »… : il ne peut pas écrire lui-même « {{1}} »."));
                continue;
            }
            size_t trous = 0;
            for (size_t e = 0; e < g->nb_enfants; e++) trous += !(g->enfants[e]->type == N_TEXTE && g->enfants[e]->forme == 1);
            gabarit_comparer(k, cle, trous);
            free(cle);
        }
        gabarits_verifier(k, n->enfants, n->nb_enfants);
    }
}

/* phrases : celles du programme, ou celles du programme qu'un fichier de scénarios éprouve (3.143). */
static void compiler_catalogue(Compilation *c, Noeud *const *phrases, size_t nb) {
    Catalogue k;
    memset(&k, 0, sizeof k);
    k.c = c;
    for (size_t q = 0; q < nb; q++)
        if (phrases[q]->type == P_LANGUES)
            for (int r = 0; r < phrases[q]->nb_langues; r++) k.parlees[phrases[q]->langues[r]] = 1;
    const Noeud *tableau = NULL;
    for (size_t q = 0; q < nb && !c->echec; q++) {
        const Noeud *ph = phrases[q];
        if (ph->type == P_CATALOGUE) tableau = ph;
        if (ph->type != P_TRADUCTION) continue;
        k.phrase = ph;
        const int x = catalogue_commande(ph->texte2, 0) >= 0 ? catalogue_commande(ph->texte2, 0) : catalogue_commande(ph->texte, 0);
        if (x >= 0) catalogue_refuser(&k, grym_formater("Un caractère de commande (U+%04X) ne se met pas dans un texte affiché.",
                                                       (unsigned)x));
        else catalogue_ajouter(&k, ph->texte, ph->langues[0], ph->texte2, ph->ligne);
    }
    if (tableau && !c->echec) catalogue_lire(&k, tableau);
    if (!c->echec) permises_parcourir(phrases, nb, permises_sans_ambiguite, &k);   /* 3.138 */
    if (!c->echec) gabarits_verifier(&k, phrases, nb);   /* 3.163 */
    if (k.nb && !c->echec) {
        Chaine t = {0};
        for (size_t q = 0; q < k.nb; q++) {
            if (q) chaine_ajouter(&t, "\x1e");
            chaine_ajouter(&t, k.e[q].cle);
            for (int l = 0; l < 4; l++) {
                chaine_ajouter(&t, "\x1f");
                if (k.e[q].trad[l]) chaine_ajouter(&t, k.e[q].trad[l]);
            }
        }
        char *texte = chaine_rendre(&t);
        long n = bloc_constante(c->b, C_TEXTE, texte);
        free(texte);
        if (n < 0) trop_grand(c, k.phrase);
        else { emettre(c, I_CATALOGUE, n, 0, 0); c->traduit = 1; }
    }
    for (size_t q = 0; q < k.nb; q++) {
        free(k.e[q].cle);
        for (int l = 0; l < 4; l++) free(k.e[q].trad[l]);
    }
    free(k.e);
    free(k.cases);
    free(k.colonnes);
}

Module *compiler(const Programme *p, Diagnostic *diag) {
    Module *m = module_creer();
    Compilation c = { bloc_creer(), m, diag, 0, NULL, 0, 0, p, NULL, NULL, NULL, 0, 0, 0, 0, 0, 0, 0 };
    recenser_regles(&c, p->phrases, p->nb);
    c.b->nb_locaux = p->nb_locaux;
    module_ajouter(m, c.b);
    diag->message = NULL;
    diag->ligne = diag->colonne = 0;
    diag->fichier = NULL;
    diag->origine_ligne = diag->origine_colonne = 0;
    {   /* les sigles des noms (§ 2.4), avant toute phrase : les libellés les écriront en capitales */
        char *s = texte_sigles();
        if (*s) emettre(&c, I_SIGLES, bloc_constante(c.b, C_TEXTE, s), 0, 0);
        free(s);
    }
    /* les phrases où chercher « L'application parle … » : celles du programme ; dans un fichier de scénarios, celles du
     * programme qu'il éprouve (3.143 : ses langues et son catalogue valent pour ses scénarios) */
    Noeud *const *ou = p->phrases;
    size_t nb_ou = p->nb;
    for (size_t k = 0; k < p->nb; k++)
        if (p->phrases[k]->type == P_UTILISER && p->phrases[k]->forme == 2) { ou = p->phrases[k]->enfants; nb_ou = p->phrases[k]->nb_enfants; }
    for (size_t k = 0; k < nb_ou; k++)   /* « L'application parle … » (3.128) : les langues, avant toute phrase ; sans elle, rien */
        if (ou[k]->type == P_LANGUES) {
            Chaine codes = {0};
            for (int q = 0; q < ou[k]->nb_langues; q++) {
                if (q) chaine_ajouter(&codes, " ");
                chaine_ajouter(&codes, langue_code(ou[k]->langues[q]));
            }
            char *t = chaine_rendre(&codes);
            emettre(&c, I_LANGUES, bloc_constante(c.b, C_TEXTE, t), 0, 0);
            free(t);
            c.parle = 1;   /* 3.138 */
            compiler_catalogue(&c, ou, nb_ou);   /* 3.133 : juste après, s'il y a une traduction */
            break;
        }
    nb_scenarios_vus = 0;
    for (size_t k = 0; k < p->nb; k++) nb_scenarios_vus += p->phrases[k]->type == P_SCENARIO;
    if (mode_scenario) {   /* les déclarations, puis le scénario demandé, compilé comme une action et appelé (§ 9.7) */
        Noeud **garde = grym_allouer((p->nb ? p->nb : 1) * sizeof *garde);
        size_t n = 0;
        const Noeud *sc = NULL;
        int rang = 0;
        for (size_t k = 0; k < p->nb; k++) {
            TypeNoeud t = p->phrases[k]->type;
            if (declaration_de_scenario(t)) garde[n++] = p->phrases[k];
            if (t == P_SCENARIO && ++rang == mode_scenario) sc = p->phrases[k];
        }
        free(titre_scenario);
        titre_scenario = sc ? grym_dupliquer(sc->texte) : NULL;
        phrases(&c, garde, n);
        free(garde);
        if (sc) {
            Noeud vide;
            memset(&vide, 0, sizeof vide);
            vide.type = N_BLOC;
            vide.local = -1;
            Noeud *enf[2] = { &vide, sc->enfants[0] };
            Noeud action = *sc;
            action.type = P_ACTION;
            action.texte = grym_formater("scénario « %s »", sc->texte);
            action.texte2 = NULL;
            action.texte3 = NULL;
            action.enfants = enf;
            action.nb_enfants = 2;
            action.forme = 1;
            phrase(&c, &action);
            long nom = bloc_nom(c.b, action.texte);
            if (nom >= 0) bloc_emettre_appel(c.b, (uint16_t)nom, 0, 0, sc->ligne, sc->colonne);
            free(action.texte);
        }
    } else if (mode_echeance && mode_messagerie) {
        /* la messagerie d'une relève (3.65) : les déclarations et l'état de départ, puis son expression, sous un calcul
         * réservé, avec les cases locales de l'échéance, où l'analyseur l'a lue */
        const Noeud **liste = NULL;
        size_t nb = 0;
        echeances_de(p->phrases, p->nb, &liste, &nb);
        const Noeud *e = NULL;
        for (size_t k = 0; k < nb && !e; k++)
            if (strcmp(liste[k]->texte, mode_echeance) == 0) e = liste[k];
        free(liste);
        if (!e || e->forme != 9 || e->nb_enfants < 3) {
            c.echec = 1;
            diag->message = grym_formater("« %s » n'est pas la relève d'une messagerie du programme.", mode_echeance);
        } else {
            for (size_t k = 0; k < p->nb; k++)
                if (p->phrases[k]->type == P_BASE_CHIFFREE) m->base_chiffree = 1;
            Noeud **garde = grym_allouer((p->nb ? p->nb : 1) * sizeof *garde);
            size_t n = 0;
            for (size_t k = 0; k < p->nb; k++)
                if (declaration_de_scenario(p->phrases[k]->type)) garde[n++] = p->phrases[k];
            phrases(&c, garde, n);
            free(garde);
            Noeud *enf[2] = { e->enfants[0], e->enfants[2] };
            Noeud calcul = *e;
            calcul.type = P_CALCUL;
            calcul.texte = grym_formater("\x01messagerie %s", e->texte);
            calcul.texte2 = NULL;
            calcul.texte3 = NULL;
            calcul.enfants = enf;
            calcul.nb_enfants = 2;
            calcul.forme = 0;
            phrase(&c, &calcul);
            long kn = bloc_nom(c.b, calcul.texte);
            free(calcul.texte);
            if (kn >= 0) {
                bloc_emettre_appel(c.b, (uint16_t)kn, 0, 1, e->ligne, e->colonne);
                emettre(&c, I_MESSAGERIE, 0, e->ligne, e->colonne);
            } else trop_grand(&c, e);
        }
    } else if (mode_echeance) {
        /* une échéance seule (3.52) : la marque d'abord ; prise, les déclarations et l'état de départ, puis son bloc */
        const Noeud **liste = NULL;
        size_t nb = 0;
        echeances_de(p->phrases, p->nb, &liste, &nb);
        const Noeud *e = NULL;
        for (size_t k = 0; k < nb && !e; k++)
            if (strcmp(liste[k]->texte, mode_echeance) == 0) e = liste[k];
        free(liste);
        if (!e) {
            c.echec = 1;
            diag->message = grym_formater("« %s » n'est pas une échéance du programme.", mode_echeance);
        } else {
            /* « La base est chiffrée. » (2.37) : une marque du module, lue avant d'ouvrir la base ; sans elle, une échéance
             * ouvrait une base chiffrée comme une base en clair, et en faisait naître une en clair (corrigé en 3.53) */
            for (size_t k = 0; k < p->nb; k++)
                if (p->phrases[k]->type == P_BASE_CHIFFREE) m->base_chiffree = 1;
            emettre(&c, I_ECHEANCE, 5, e->ligne, e->colonne);
            size_t vers_fin = bloc_emettre_saut(c.b, I_SAUTER_SI_FAUX, e->ligne, e->colonne);
            Noeud **garde = grym_allouer((p->nb ? p->nb : 1) * sizeof *garde);
            size_t n = 0;
            for (size_t k = 0; k < p->nb; k++)
                if (declaration_de_scenario(p->phrases[k]->type)) garde[n++] = p->phrases[k];
            phrases(&c, garde, n);
            free(garde);
            char *nom = grym_formater("\x01échéance %s", e->texte);
            long kn = bloc_nom(c.b, nom);
            free(nom);
            if (kn >= 0) bloc_emettre_appel(c.b, (uint16_t)kn, 0, 0, e->ligne, e->colonne);
            else trop_grand(&c, e);
            bloc_corriger_saut(c.b, vers_fin, c.b->taille_code);
        }
    } else if (mode_publication) {
        /* un écran photographié (3.56) : les déclarations, puis son ouverture seule ; aucune phrase de premier niveau */
        const Noeud *e = *mode_publication ? trouver_ecran(p->phrases, p->nb, mode_publication) : NULL;
        if (!*mode_publication) {   /* 3.57 : les déclarations seules, pour les fiches (machine_publier_fiche) */
            for (size_t k = 0; k < p->nb; k++)
                if (p->phrases[k]->type == P_BASE_CHIFFREE) m->base_chiffree = 1;
            Noeud **garde = grym_allouer((p->nb ? p->nb : 1) * sizeof *garde);
            size_t n = 0;
            for (size_t k = 0; k < p->nb; k++)
                if (declaration_de_publication(p->phrases[k]->type)) garde[n++] = p->phrases[k];
            phrases(&c, garde, n);
            free(garde);
        } else if (!e) {
            c.echec = 1;
            diag->message = grym_formater("L'écran « %s » n'existe pas : il ne se publie pas.", mode_publication);
        } else if (strncmp(e->texte, "document ", 9) == 0) {
            c.echec = 1;
            diag->message = grym_formater("« le %s » est un document : il ne se publie pas (il s'imprime).", e->texte);
        } else if (e->texte3) {
            c.echec = 1;
            diag->message = grym_formater("L'écran %s montre un objet « %s » avec des zones liées : une page fixe ne modifie rien.",
                                          e->texte, e->texte3);
        } else {
            Noeud **garde = grym_allouer((p->nb ? p->nb : 1) * sizeof *garde);
            size_t n = 0;
            for (size_t k = 0; k < p->nb; k++)
                if (declaration_de_publication(p->phrases[k]->type)) garde[n++] = p->phrases[k];
            phrases(&c, garde, n);
            free(garde);
            photographier_ecran(&c, e);
        }
    } else if (mode_exemples) {   /* les déclarations et les exemples seulement : rien d'autre ne s'exécute (§ 9.6) */
        Noeud **garde = grym_allouer((p->nb ? p->nb : 1) * sizeof *garde);
        size_t n = 0;
        for (size_t k = 0; k < p->nb; k++) {
            TypeNoeud t = p->phrases[k]->type;
            if (t == P_CLASSE || t == P_APTITUDE || t == P_CALCUL || t == P_ACTION || t == P_REGLE || t == P_UTILISER
                || t == P_STYLE || t == P_EXEMPLE)
                garde[n++] = p->phrases[k];
        }
        phrases(&c, garde, n);
        free(garde);
    } else {
        phrases(&c, p->phrases, p->nb);
    }
    /* la fin du programme est celle de sa dernière phrase qui s'exécute ou se vérifie : « Le site montre l'écran … » (3.55)
     * ne compile rien, et n'ajoute pas sa ligne au module */
    size_t derniere = p->nb;
    while (derniere > 0 && (p->phrases[derniere - 1]->type == P_SITE || p->phrases[derniere - 1]->type == P_ANNULABLE
                           || p->phrases[derniere - 1]->type == P_LANGUES || p->phrases[derniere - 1]->type == P_TRADUCTION
                           || p->phrases[derniere - 1]->type == P_CATALOGUE)) derniere--;
    int ligne = derniere ? p->phrases[derniere - 1]->ligne : 0;
    c.b = m->blocs[0];
    /* la fin du programme valide tout (§ 16.14) ; un scénario aussi ; une publication n'écrit rien, n'a rien à valider */
    if (!mode_exemples && !mode_publication) verifier_regles(&c, ligne, 0);
    if (!mode_exemples && !mode_publication && c.nb_regles && !c.echec) {
        /* les mêmes vérifications, en action sous un nom réservé : la machine l'appelle là où elle valide elle-même
         * une saisie, hors du code compilé (« Modifier » d'une fiche déduite, § 22.3 ; docs/vm.md, § 3.3) */
        Bloc *r = bloc_creer();
        r->nom = grym_dupliquer(NOM_REGLES);
        r->sorte = B_ACTION;
        module_ajouter(m, r);
        Bloc *garde = c.b;
        c.b = r;
        verifier_regles(&c, ligne, 0);
        emettre(&c, I_RETOUR, 0, ligne, 0);
        c.b = garde;
    }
    free(c.boucles);
    free(c.regles);
    for (size_t k = 0; k < c.nb_regles; k++) free(c.cles[k]);
    free(c.cles);
    if (c.echec) {
        module_detruire(m);
        return NULL;
    }
    bloc_emettre(m->blocs[0], I_RETOUR, 0, ligne, 0);
    return m;
}
