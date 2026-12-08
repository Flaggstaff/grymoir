/* GrymoiR : les textes que la machine cherche dans le catalogue des traductions (grammaire 3.133). */
#include "textes.h"

#include <stdlib.h>
#include <string.h>

#include "lexeur.h"
#include "libelles.h"
#include "messages.h"
#include "imprimeur.h"
#include "texte.h"
#include "vm.h"

int textes_litteral(const Noeud *n) { return n->type == N_TEXTE; }
int textes_assemblage_d_ecran(const Noeud *n) { return n->type == N_COLLAGE; }

char *textes_cle_gabarit(const Noeud *g) {
    Chaine c = {0};
    chaine_ajouter(&c, "");
    unsigned long trou = 0;
    for (size_t k = 0; k < g->nb_enfants; k++) {
        const Noeud *e = g->enfants[k];
        if (e->type == N_TEXTE && e->forme == 1) {   /* un morceau brut : il ne doit pas écrire de trou lui-même */
            if (message_trous(e->texte, NULL)) { free(chaine_rendre(&c)); return NULL; }
            chaine_ajouter(&c, e->texte ? e->texte : "");
        } else {
            char *t = grym_formater("{%lu}", ++trou);
            chaine_ajouter(&c, t);
            free(t);
        }
    }
    return chaine_rendre(&c);
}

typedef struct {
    TexteVisible *t;
    size_t n, cap;
    const Programme *programme;
    const char *fichier;
    int parle;        /* 3.163 : le programme dit « L'application parle … » : le texte suivant d'un courriel est un gabarit */
} Collecte;

/* Un texte de plus, s'il n'y est pas déjà (le premier Où gagne) ; la clé est le texte en NFC. `ou` est pris. `livre` : la
 * machine le cherche ici par libelle_affiche (3.138) ; un texte qui revient ne le garde que si chaque fois le dit. */
static void collecter_ou(Collecte *c, const char *francais, char *ou, int livre) {
    if (!francais || !*francais) { free(ou); return; }
    char *cle = texte_nfc(francais);
    for (size_t k = 0; k < c->n; k++)
        if (strcmp(c->t[k].francais, cle) == 0) {
            c->t[k].livre &= livre;
            free(cle);
            free(ou);
            return;
        }
    if (c->n == c->cap) {
        c->cap = c->cap ? c->cap * 2 : 16;
        TexteVisible *t = grym_allouer(c->cap * sizeof *t);
        if (c->n) memcpy(t, c->t, c->n * sizeof *t);
        free(c->t);
        c->t = t;
    }
    c->t[c->n].francais = cle;
    c->t[c->n].ou = ou;
    c->t[c->n].livre = livre;
    c->n++;
}

static void collecter(Collecte *c, const char *francais, int ligne) {
    if (francais && *francais) collecter_ou(c, francais, grym_formater("%s:%d", c->fichier, ligne), 0);
}

/* Un texte d'élément d'écran que ecran_traduire cherche par libelle_affiche : bouton, texte fixe, groupe, onglet, menu. */
static void collecter_element(Collecte *c, const char *francais, int ligne) {
    if (francais && *francais) collecter_ou(c, francais, grym_formater("%s:%d", c->fichier, ligne), 1);
}

/* Un gabarit (3.163) : sa clé, et dans son Où la légende de ses trous, « actions.grym:468 (1 = le moyen de la pièce) »,
 * chaque valeur telle que le programme l'écrit. */
static void collecter_gabarit(Collecte *c, const char *cle, Noeud *const *valeurs, size_t nb, int ligne) {
    Chaine ou = {0};
    char *lieu = grym_formater("%s:%d", c->fichier, ligne);
    chaine_ajouter(&ou, lieu);
    free(lieu);
    for (size_t k = 0; k < nb; k++) {
        char *v = imprimer_expression(c->programme, valeurs[k]);
        char *x = grym_formater("%s%lu = %s", k ? ", " : " (", (unsigned long)k + 1, v);
        chaine_ajouter(&ou, x);
        free(x);
        free(v);
    }
    if (nb) chaine_ajouter(&ou, ")");
    collecter_ou(c, cle, chaine_rendre(&ou), 0);
}

/* Le texte suivant d'un courriel (3.163) : un gabarit, ses « {expression} » devenus « {1} », « {2} »… */
static void collecter_texte_suivant(Collecte *c, const Noeud *g) {
    char *cle = textes_cle_gabarit(g);
    if (!cle) return;   /* refusé à la compilation */
    Noeud **valeurs = grym_allouer((g->nb_enfants ? g->nb_enfants : 1) * sizeof *valeurs);
    size_t nb = 0;
    for (size_t k = 0; k < g->nb_enfants; k++)
        if (!(g->enfants[k]->type == N_TEXTE && g->enfants[k]->forme == 1)) valeurs[nb++] = g->enfants[k];
    collecter_gabarit(c, cle, valeurs, nb, g->ligne);
    free(valeurs);
    free(cle);
}

/* Le texte d'un écran ou d'un titre calculé : chaque morceau littéral, la valeur jointe non (comme expression_d_ecran). */
static void morceaux(Collecte *c, const Noeud *n) {
    if (textes_assemblage_d_ecran(n)) {
        morceaux(c, n->enfants[0]);
        morceaux(c, n->enfants[1]);
    } else if (textes_litteral(n)) {
        collecter(c, n->texte, n->ligne);
    }
}

/* Un écran ou un document : ce que ÉCRAN_OUVRIR traduit (ecran_traduire), puis les textes calculés. */
static void ecran(Collecte *c, const Noeud *e) {
    if (e->titre_calcule) {   /* le titre calculé remplace le titre : seuls ses morceaux se regardent */
        morceaux(c, e->titre_calcule);
    } else if (e->texte2 && *e->texte2) {
        collecter(c, e->texte2, e->ligne);
    } else if (e->texte) {
        char *t = ecran_titre_defaut(e->texte);
        collecter(c, t, e->ligne);
        free(t);
    }
    for (size_t k = 0; k < e->nb_enfants; k++) {
        const Noeud *el = e->enfants[k];
        switch (el->type) {
        case N_DISPOSITION:   /* un groupe (3), un onglet (6), un menu (7) : leur titre */
            if (el->forme == 3 || el->forme == 6 || el->forme == 7) collecter_element(c, el->texte, el->ligne);
            break;
        case N_TEXTE_ECRAN: {   /* un texte calculé porte « … » en guise de texte : seuls ses morceaux littéraux se traduisent */
            int calcule = 0;
            for (size_t q = 0; q < el->nb_enfants; q++) calcule |= el->enfants[q]->type == N_SI_ECRAN && el->enfants[q]->forme == 4;
            if (!calcule) collecter_element(c, el->texte, el->ligne);
            break;
        }
        case N_BOUTON:
            collecter_element(c, el->texte, el->ligne);
            collecter(c, el->indication, el->ligne);
            if (el->confirmation) {
                collecter(c, el->confirmation, el->ligne);
                collecter(c, el->confirmation_mot, el->ligne);
            }
            break;
        case N_NOM:   /* une zone garde son libellé ; son indication et son unité se traduisent */
            collecter(c, el->indication, el->ligne);
            collecter(c, el->unite, el->ligne);
            break;
        default:
            break;
        }
        for (size_t q = 0; q < el->nb_enfants; q++)   /* le texte calculé (« le texte « Total : » suivi de x ») */
            if (el->enfants[q]->type == N_SI_ECRAN && el->enfants[q]->forme == 4) morceaux(c, el->enfants[q]->enfants[0]);
    }
}

static void parcourir(Collecte *c, Noeud *const *ph, size_t nb) {
    for (size_t k = 0; k < nb; k++) {
        const Noeud *n = ph[k];
        switch (n->type) {
        case P_SCENARIO:   /* un scénario ne se joue que sous « grym scenarios » : le compilateur n'y met pas de TRADUIRE */
            continue;
        case P_UTILISER: {
            if (n->forme == 2) continue;   /* « Ces scénarios éprouvent … » : jamais compilé hors de « grym scenarios » */
            const char *avant = c->fichier;
            if (n->entier > 0 && (size_t)n->entier <= c->programme->nb_fichiers) c->fichier = c->programme->fichiers[n->entier - 1];
            parcourir(c, n->enfants, n->nb_enfants);
            c->fichier = avant;
            continue;
        }
        case P_ECRAN:
            ecran(c, n);
            parcourir(c, n->enfants, n->nb_enfants);   /* 3.163 : les gabarits de ses textes calculés */
            continue;
        case P_AFFICHAGE: case P_REFUSER: case P_SIGNALER:
            for (size_t q = 0; q < n->nb_enfants; q++)
                if (textes_litteral(n->enfants[q])) collecter(c, n->enfants[q]->texte, n->enfants[q]->ligne);
            parcourir(c, n->enfants, n->nb_enfants);   /* 3.163 : les gabarits */
            continue;
        case N_TRADUCTION_DE:   /* 3.163 : la clé et la légende de ses trous, puis ce que ses valeurs contiennent */
            collecter_gabarit(c, n->texte, n->enfants, n->nb_enfants, n->ligne);
            parcourir(c, n->enfants, n->nb_enfants);
            continue;
        case P_COURRIEL:   /* 3.163 : son texte suivant, un gabarit, quand l'application déclare ses langues */
            if (c->parle && n->nb_enfants > 3 && n->enfants[3]->type == N_GABARIT) {
                for (size_t q = 0; q < 3; q++) parcourir(c, &n->enfants[q], 1);   /* l'objet d'abord, dans l'ordre écrit */
                collecter_texte_suivant(c, n->enfants[3]);
                parcourir(c, n->enfants + 3, n->nb_enfants - 3);
                continue;
            }
            parcourir(c, n->enfants, n->nb_enfants);
            continue;
        default:
            parcourir(c, n->enfants, n->nb_enfants);
        }
    }
}

/* ---- 3.138 : ce que GrymoiR déduit des noms (conception 7, étape 3) ---- */

/* Un libellé déduit : sa clé est le libellé tel qu'il s'affiche (libelle_capitale), son Où nomme ce dont il vient. */
static void deduit(Collecte *c, char *cle, const char *gabarit, const char *nom) {
    char *montre = texte_avec_sigles(nom);
    collecter_ou(c, cle, grym_formater(gabarit, montre), 1);
    free(montre);
    free(cle);
}

/* Un champ de déclaration (N_NOM d'une classe ou d'une aptitude), ni aptitude adoptée ni champ abandonné. */
static int champ_declare(const Noeud *ch) { return ch->type == N_NOM && !(ch->entier & ABANDONNE); }

/* Le programme contient-il, hors des scénarios, un nœud de ce type ? Pour N_NOUVEAU : un objet « saisi » (§ 19). */
static int contient(Noeud *const *ph, size_t nb, int type) {
    for (size_t k = 0; k < nb; k++) {
        const Noeud *n = ph[k];
        if (!n || n->type == P_SCENARIO || (n->type == P_UTILISER && n->forme == 2)) continue;
        if ((int)n->type == type && (type != N_NOUVEAU || n->op == 'S')) return 1;
        if (contient(n->enfants, n->nb_enfants, type)) return 1;
    }
    return 0;
}

typedef struct {
    int fiche;      /* « Afficher la fiche de … » : le nom de l'entité titre la fiche */
    int demande;    /* une fiche, « Saisir à nouveau », « … saisi » : les champs d'une classe ordinaire se montrent aussi */
    char **classes; /* les classes et aptitudes déclarées (noms), pour reconnaître un lien */
    size_t nb_classes;
} Deductions;

static void classes_relever(Deductions *d, Noeud *const *ph, size_t nb) {
    for (size_t k = 0; k < nb; k++) {
        const Noeud *n = ph[k];
        if (n->type == P_UTILISER && n->forme != 2) classes_relever(d, n->enfants, n->nb_enfants);
        if (n->type != P_CLASSE && n->type != P_APTITUDE) continue;
        for (int x = 0; x < 2; x++) {
            const char *nom = x ? (n->type == P_APTITUDE ? n->texte2 : NULL) : n->texte;
            if (!nom) continue;
            char **t = grym_allouer((d->nb_classes + 1) * sizeof *t);
            if (d->nb_classes) memcpy(t, d->classes, d->nb_classes * sizeof *t);
            free(d->classes);
            d->classes = t;
            d->classes[d->nb_classes++] = grym_dupliquer(nom);
        }
    }
}

static int est_classe(const Deductions *d, const char *nom) {
    for (size_t k = 0; nom && k < d->nb_classes; k++)
        if (strcmp(d->classes[k], nom) == 0) return 1;
    return 0;
}

/* famille : 0 les libellés (zones, colonnes choisies, champs), 1 les titres de fiche, 2 les phrases de la fiche, 3 les
 * valeurs permises ; chaque famille dans l'ordre du programme, fichiers utilisés compris */
static void deduire(Collecte *c, const Deductions *d, Noeud *const *ph, size_t nb, int famille) {
    for (size_t k = 0; k < nb; k++) {
        const Noeud *n = ph[k];
        if (n->type == P_UTILISER && n->forme != 2) {
            deduire(c, d, n->enfants, n->nb_enfants, famille);
            continue;
        }
        if (n->type == P_ECRAN) {
            for (size_t q = 0; q < n->nb_enfants; q++) {
                const Noeud *el = n->enfants[q];
                if (famille == 0 && el->type == N_NOM && el->texte)   /* une zone : son nom en capitale */
                    deduit(c, libelle_capitale(el->texte), "libellé du champ « %s »", el->texte);
                if (famille == 0 && el->type == N_CHERCHER && el->texte3) {   /* « avec le titre et … » : les colonnes écrites */
                    for (const char *p = el->texte3; *p;) {
                        const char *fin = strchr(p, '\x1e');
                        if (!fin) fin = p + strlen(p);
                        /* « écrit ␝ chemin » (analyse) : l'écrit seul, comme description_ecran et la machine */
                        const char *sep = memchr(p, '\x1d', (size_t)(fin - p));
                        char *ecrit = grym_formater("%.*s", (int)((sep ? sep : fin) - p), p);
                        const char *sans = ecrit;   /* le titre : l'écrit sans son article, comme la machine */
                        if (!strncmp(sans, "le ", 3) || !strncmp(sans, "la ", 3)) sans += 3;
                        else if (!strncmp(sans, "l'", 2)) sans += 2;
                        deduit(c, libelle_capitale(sans), "libellé du champ « %s »", sans);
                        free(ecrit);
                        p = *fin ? fin + 1 : fin;
                    }
                }
                if (famille == 3 && el->type == N_NOM && el->texte && el->texte3) {   /* une zone à valeurs permises */
                    char *montre = texte_avec_sigles(el->texte);
                    for (const char *p = el->texte3; *p;) {
                        const char *fin = strchr(p, '\x1e');
                        if (!fin) fin = p + strlen(p);
                        char *v = grym_formater("%.*s", (int)(fin - p), p);
                        collecter_ou(c, v, grym_formater("valeur permise de « %s »", montre), 1);
                        free(v);
                        p = *fin ? fin + 1 : fin;
                    }
                    free(montre);
                }
            }
            continue;
        }
        if (n->type != P_CLASSE && n->type != P_APTITUDE) continue;
        const int entite = n->type == P_APTITUDE || (n->forme & 32);
        if (famille == 0 && (entite || d->demande)) {   /* chaque champ : son libellé (fiche, formulaire, colonnes) */
            for (size_t q = 0; q < n->nb_enfants; q++)
                if (champ_declare(n->enfants[q]) && n->enfants[q]->texte)
                    deduit(c, libelle_capitale(n->enfants[q]->texte), "libellé du champ « %s »", n->enfants[q]->texte);
        }
        if (famille == 1 && n->type == P_CLASSE && d->fiche && n->texte)   /* « Patient Ana » : le titre d'une fiche affichée */
            deduit(c, libelle_capitale(n->texte), "titre de fiche de « %s »", n->texte);
        if (famille == 2 && n->type == P_CLASSE && (n->forme & 32) && !(n->forme & 64) && n->texte) {
            int lien = 0;   /* un champ propre, simple, qui désigne une classe : sa liste dans la fiche de celle-ci */
            for (size_t q = 0; q < n->nb_enfants && !lien; q++) {
                const Noeud *ch = n->enfants[q];
                lien = champ_declare(ch) && ch->forme != 3 && est_classe(d, ch->texte2);
            }
            if (lien) {
                char *pl = libelle_pluriel(n->texte, n->texte3);
                deduit(c, libelle_capitale(pl), "titre de liste de « %s »", n->texte);
                free(pl);
                deduit(c, libelle_de_creation(n->texte, (n->forme & 3) == 2), "bouton de création de « %s »", n->texte);
            }
        }
        if (famille == 3) {   /* comme la déclaration de la classe : « texte␞à faire␞fini » */
            for (size_t q = 0; q < n->nb_enfants; q++) {
                const Noeud *ch = n->enfants[q];
                if (!champ_declare(ch) || !ch->texte3 || ch->forme == 3 || !ch->texte2) continue;
                char *montre = texte_avec_sigles(ch->texte);
                for (const char *p = ch->texte3; *p;) {
                    const char *fin = strchr(p, '\x1e');
                    if (!fin) fin = p + strlen(p);
                    char *v = grym_formater("%.*s", (int)(fin - p), p);
                    collecter_ou(c, v, grym_formater("valeur permise de « %s »", montre), 1);
                    free(v);
                    p = *fin ? fin + 1 : fin;
                }
                free(montre);
            }
        }
    }
}

void textes_extraire(const Programme *programme, const char *chemin, TexteVisible **sortie, size_t *n) {
    Collecte c = { NULL, 0, 0, programme, chemin, 0 };
    for (size_t k = 0; k < programme->nb; k++) c.parle |= programme->phrases[k]->type == P_LANGUES;
    parcourir(&c, programme->phrases, programme->nb);
    Deductions d = { 0, 0, NULL, 0 };
    d.fiche = contient(programme->phrases, programme->nb, P_FICHE);
    d.demande = d.fiche || contient(programme->phrases, programme->nb, P_RESAISIR)
                || contient(programme->phrases, programme->nb, N_NOUVEAU);
    classes_relever(&d, programme->phrases, programme->nb);
    for (int famille = 0; famille < 4; famille++) deduire(&c, &d, programme->phrases, programme->nb, famille);
    for (size_t k = 0; k < d.nb_classes; k++) free(d.classes[k]);
    free(d.classes);
    *sortie = c.t;
    *n = c.n;
}

int textes_traduit(const CatalogueLu *k, const TexteVisible *t, Langue l) {
    return textes_traduction(k, t->francais, l) != NULL || (t->livre && libelle_livre(l, t->francais) != NULL);
}

void textes_liberer(TexteVisible *t, size_t n) {
    for (size_t k = 0; k < n; k++) {
        free(t[k].francais);
        free(t[k].ou);
    }
    free(t);
}

int textes_colonne(const char *titre) {
    while (*titre == ' ') titre++;
    size_t n = strlen(titre);
    while (n && titre[n - 1] == ' ') n--;
    if (!n) return -1;
    char *t = grym_formater("%.*s", (int)n, titre);
    char *bas = texte_minuscules(t);
    free(t);
    Langue l = langue_par_nom(bas);
    if (l != LANGUE_AUCUNE && strcmp(langue_nom(l), bas) != 0) l = LANGUE_AUCUNE;   /* les noms, pas les codes */
    const int ou = strcmp(bas, "où") == 0;
    free(bas);
    return ou ? TEXTES_COLONNE_OU : (int)l;
}

int textes_langues(const Programme *programme, Langue langues[4]) {
    int n = 0;
    for (size_t q = 0; q < programme->nb; q++) {
        if (programme->phrases[q]->type != P_LANGUES) continue;
        for (int r = 0; r < programme->phrases[q]->nb_langues; r++) {
            const Langue l = programme->phrases[q]->langues[r];
            int deja = l == LANGUE_FRANCAIS;
            for (int i = 0; i < n; i++) deja |= langues[i] == l;
            if (!deja && n < 4) langues[n++] = l;
        }
    }
    return n;
}

/* ---- Le catalogue d'un module compilé : « clé ␟ fr ␟ de ␟ it ␟ en », lignes séparées par ␞ ---- */

struct CatalogueLu {
    char **cles;
    char *(*trad)[4];
    size_t n;
};

CatalogueLu *textes_catalogue_lire(const Module *m) {
    if (!m || !m->nb || !m->blocs[0]) return NULL;
    const Bloc *b = m->blocs[0];
    const char *texte = NULL;
    for (size_t i = 0; i < b->taille_code; i += instruction_taille((CodeInstruction)b->code[i])) {
        if (b->code[i] != I_CATALOGUE) continue;
        const size_t op = (size_t)(b->code[i + 1] | (b->code[i + 2] << 8));
        if (op < b->nb_constantes) texte = b->constantes[op].texte;
        break;
    }
    if (!texte) return NULL;
    CatalogueLu *k = grym_allouer(sizeof *k);
    k->n = 1;
    for (const char *p = texte; *p; p++) k->n += *p == '\x1e';
    k->cles = grym_allouer(k->n * sizeof *k->cles);
    k->trad = grym_allouer(k->n * sizeof *k->trad);
    size_t r = 0;
    const char *p = texte;
    while (r < k->n) {
        const char *fin = strchr(p, '\x1e');
        if (!fin) fin = p + strlen(p);
        const char *q = p;
        for (int champ = 0; champ < 5; champ++) {
            const char *f = memchr(q, '\x1f', (size_t)(fin - q));
            if (!f) f = fin;
            char *v = grym_formater("%.*s", (int)(f - q), q);
            if (champ == 0) k->cles[r] = v;
            else k->trad[r][champ - 1] = v;
            q = f < fin ? f + 1 : fin;
        }
        r++;
        p = *fin ? fin + 1 : fin;
    }
    return k;
}

void textes_catalogue_liberer(CatalogueLu *k) {
    if (!k) return;
    for (size_t r = 0; r < k->n; r++) {
        free(k->cles[r]);
        for (int l = 0; l < 4; l++) free(k->trad[r][l]);
    }
    free(k->cles);
    free(k->trad);
    free(k);
}

static const char *ligne_du_catalogue(const CatalogueLu *k, const char *cle, size_t *rang) {
    for (size_t r = 0; k && r < k->n; r++)
        if (strcmp(k->cles[r], cle) == 0) { *rang = r; return k->cles[r]; }
    return NULL;
}

const char *textes_traduction(const CatalogueLu *k, const char *cle, Langue l) {
    size_t r;
    if (l < 0 || l > 3 || !ligne_du_catalogue(k, cle, &r)) return NULL;
    return k->trad[r][l][0] ? k->trad[r][l] : NULL;
}

char *textes_tableau(const Programme *programme, const char *chemin, const Module *m, char **probleme) {
    Langue langues[4];
    const int nl = textes_langues(programme, langues);
    if (!nl) {
        *probleme = grym_formater("« %s » ne parle qu'une langue : écris « L'application parle français et allemand. » (par "
                                  "exemple) en tête du programme, puis relance.", chemin);
        return NULL;
    }
    TexteVisible *t;
    size_t n;
    textes_extraire(programme, chemin, &t, &n);
    CatalogueLu *k = textes_catalogue_lire(m);
    Chaine c = {0};
    chaine_ajouter(&c, "Français");
    for (int i = 0; i < nl; i++) {
        char *nom = grym_dupliquer(langue_nom(langues[i]));
        if (nom[0] >= 'a' && nom[0] <= 'z') nom[0] = (char)(nom[0] - 32);
        chaine_ajouter(&c, ";");
        csv_cellule(&c, nom);
        free(nom);
    }
    chaine_ajouter(&c, ";Où\n");
    for (size_t r = 0; r < n; r++) {
        csv_cellule(&c, t[r].francais);
        for (int i = 0; i < nl; i++) {
            const char *x = textes_traduction(k, t[r].francais, langues[i]);
            chaine_ajouter(&c, ";");
            if (x) csv_cellule(&c, x);
        }
        chaine_ajouter(&c, ";");
        csv_cellule(&c, t[r].ou);
        chaine_ajouter(&c, "\n");
    }
    for (size_t r = 0; k && r < k->n; r++) {   /* les lignes que le programme n'appelle plus, en dernier */
        int vu = 0;
        for (size_t q = 0; q < n && !vu; q++) vu = strcmp(t[q].francais, k->cles[r]) == 0;
        if (vu) continue;
        csv_cellule(&c, k->cles[r]);
        for (int i = 0; i < nl; i++) {
            chaine_ajouter(&c, ";");
            if (k->trad[r][langues[i]][0]) csv_cellule(&c, k->trad[r][langues[i]]);
        }
        chaine_ajouter(&c, ";périmé\n");
    }
    textes_catalogue_liberer(k);
    textes_liberer(t, n);
    return chaine_rendre(&c);
}
