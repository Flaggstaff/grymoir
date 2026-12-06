/* GrymoiR : les textes que la machine cherche dans le catalogue des traductions (grammaire 3.133). */
#include "textes.h"

#include <stdlib.h>
#include <string.h>

#include "lexeur.h"
#include "texte.h"
#include "vm.h"

int textes_litteral(const Noeud *n) { return n->type == N_TEXTE; }
int textes_assemblage_d_ecran(const Noeud *n) { return n->type == N_COLLAGE; }

typedef struct {
    TexteVisible *t;
    size_t n, cap;
    const Programme *programme;
    const char *fichier;
} Collecte;

/* Un texte de plus, s'il n'y est pas déjà (le premier Où gagne) ; la clé est le texte en NFC. */
static void collecter(Collecte *c, const char *francais, int ligne) {
    if (!francais || !*francais) return;
    char *cle = texte_nfc(francais);
    for (size_t k = 0; k < c->n; k++)
        if (strcmp(c->t[k].francais, cle) == 0) { free(cle); return; }
    if (c->n == c->cap) {
        c->cap = c->cap ? c->cap * 2 : 16;
        TexteVisible *t = grym_allouer(c->cap * sizeof *t);
        if (c->n) memcpy(t, c->t, c->n * sizeof *t);
        free(c->t);
        c->t = t;
    }
    c->t[c->n].francais = cle;
    c->t[c->n].ou = grym_formater("%s:%d", c->fichier, ligne);
    c->n++;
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
            if (el->forme == 3 || el->forme == 6 || el->forme == 7) collecter(c, el->texte, el->ligne);
            break;
        case N_TEXTE_ECRAN: {   /* un texte calculé porte « … » en guise de texte : seuls ses morceaux littéraux se traduisent */
            int calcule = 0;
            for (size_t q = 0; q < el->nb_enfants; q++) calcule |= el->enfants[q]->type == N_SI_ECRAN && el->enfants[q]->forme == 4;
            if (!calcule) collecter(c, el->texte, el->ligne);
            break;
        }
        case N_BOUTON:
            collecter(c, el->texte, el->ligne);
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
            continue;
        case P_AFFICHAGE: case P_REFUSER: case P_SIGNALER:
            for (size_t q = 0; q < n->nb_enfants; q++)
                if (textes_litteral(n->enfants[q])) collecter(c, n->enfants[q]->texte, n->enfants[q]->ligne);
            continue;
        default:
            parcourir(c, n->enfants, n->nb_enfants);
        }
    }
}

int textes_extraire(const Programme *programme, const char *chemin, TexteVisible **sortie, size_t *n) {
    Collecte c = { NULL, 0, 0, programme, chemin };
    parcourir(&c, programme->phrases, programme->nb);
    *sortie = c.t;
    *n = c.n;
    return 1;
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
