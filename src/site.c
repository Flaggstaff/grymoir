/* GrymoiR : le site (3.55, grammaire § 24). Voir site.h.
 *
 * On part de l'écran que la phrase désigne, on suit les boutons dont l'événement est exactement « Ouvrir l'écran X. », et
 * pour chaque écran atteint on dit ce qu'une page fixe ne saurait pas faire : une zone de saisie, une écoute, une
 * minuterie, un événement qui écrit ou qui imprime, un texte qui lit une variable, l'utilisateur connecté, une zone ou une
 * ligne choisie ; et (3.56) ce qu'elle ne reproduirait pas : l'heure, le hasard, une question, un envoi, une commande, une
 * fonction C, un port. Tout se lit dans l'arbre, rien ne s'exécute. Un écran dont un bouton ouvre un écran qui ne se publie pas
 * ne se publie pas non plus : on le calcule jusqu'à ce que plus rien ne change.
 */
#include "site.h"
#include "arbre.h"
#include "texte.h"

#include <stdlib.h>
#include <string.h>

typedef struct { const Noeud *n; const char *fichier; } Ref;
typedef struct { Ref *v; size_t n, cap; } Refs;

typedef struct { const Noeud *bouton; size_t cible; } Lien;
typedef struct {
    Ref r;
    int atteint, mauvais, propre;   /* propre : le nombre d'avertissements que l'écran se donne lui-même */
    Lien *liens; size_t nl, capl;
} EcranS;

typedef struct {
    const Programme *p;
    Refs quand, calculs, actions;
    EcranS *ecrans; size_t ne, cape;
    AvertissementSite *av; size_t nav, capav;
} Site;

static void refs_ajouter(Refs *r, const Noeud *n, const char *fichier) {
    if (r->n == r->cap) {
        r->cap = r->cap ? r->cap * 2 : 16;
        r->v = realloc(r->v, r->cap * sizeof *r->v);
        if (!r->v) abort();
    }
    r->v[r->n].n = n; r->v[r->n].fichier = fichier; r->n++;
}

static void indexer(Site *s, Noeud *const *ph, size_t nb, const char *fichier) {
    for (size_t k = 0; k < nb; k++) {
        const Noeud *n = ph[k];
        switch (n->type) {
        case P_ECRAN:
            if (s->ne == s->cape) {
                s->cape = s->cape ? s->cape * 2 : 16;
                s->ecrans = realloc(s->ecrans, s->cape * sizeof *s->ecrans);
                if (!s->ecrans) abort();
            }
            memset(&s->ecrans[s->ne], 0, sizeof s->ecrans[0]);
            s->ecrans[s->ne].r.n = n; s->ecrans[s->ne].r.fichier = fichier;
            s->ne++;
            break;
        case P_QUAND: refs_ajouter(&s->quand, n, fichier); break;
        case P_CALCUL: refs_ajouter(&s->calculs, n, fichier); break;
        case P_ACTION: refs_ajouter(&s->actions, n, fichier); break;
        case P_UTILISER: {
            const char *f = n->entier >= 1 && (size_t)n->entier <= s->p->nb_fichiers ? s->p->fichiers[n->entier - 1] : fichier;
            indexer(s, n->enfants, n->nb_enfants, f);
            break;
        }
        default: break;
        }
    }
}

static void avertir(Site *s, const char *fichier, const Noeud *n, char *message) {
    if (s->nav == s->capav) {
        s->capav = s->capav ? s->capav * 2 : 16;
        s->av = realloc(s->av, s->capav * sizeof *s->av);
        if (!s->av) abort();
    }
    s->av[s->nav].fichier = fichier;
    s->av[s->nav].ligne = n->ligne;
    s->av[s->nav].colonne = n->colonne;
    s->av[s->nav].message = message;
    s->nav++;
}

const char *site_ecran(const Programme *p) {
    for (size_t k = 0; k < p->nb; k++)
        if (p->phrases[k]->type == P_SITE && p->phrases[k]->forme == 0) return p->phrases[k]->texte;
    return NULL;
}

/* « l'écran des œuvres » : le nom tel qu'on l'écrit, sigles rendus. Le nom est à libérer. */
static char *dire(const char *nom) { return texte_avec_sigles(nom); }

static const Noeud *chercher(const Refs *r, const char *nom) {
    for (size_t k = 0; k < r->n; k++)
        if (r->v[k].n->texte && strcmp(r->v[k].n->texte, nom) == 0) return r->v[k].n;
    return NULL;
}

/* ------------------------------------------------------------------ */
/* Ce qu'une expression lit                                            */
/* ------------------------------------------------------------------ */

/* Voyelle ou h muet au début d'un nom : « l'œuvre », « l'état » (assez bon pour choisir l'article). */
static int voyelle_initiale(const char *s) {
    const unsigned char c = (unsigned char)s[0];
    if (c == 0) return 0;
    if (strchr("aeiouyhAEIOUYH", c)) return 1;
    if (c == 0xC3) return (unsigned char)s[1] != 0xA7;      /* é, à, ô… mais pas ç */
    if (c == 0xC5) return (unsigned char)s[1] == 0x93;      /* œ */
    return 0;
}

/* Le champ « projet choisi » / « tâche choisie » d'une liste d'écran (§ 22.1) : la ligne qu'on y a choisie. */
static int est_choisi(const Noeud *n) {
    if (n->type != N_CHAMP || n->nb_enfants == 0 || n->enfants[0]->type != N_ECRAN || !n->texte) return 0;
    const size_t l = strlen(n->texte);
    return (l > 7 && strcmp(n->texte + l - 7, " choisi") == 0) || (l > 8 && strcmp(n->texte + l - 8, " choisie") == 0);
}

static char *dit_choisi(const Noeud *n) {
    const size_t l = strlen(n->texte);
    const int feminin = n->texte[l - 1] == 'e';
    const size_t cut = l - (feminin ? 8 : 7);
    char *entite = grym_formater("%.*s", (int)cut, n->texte);
    char *nom = dire(entite);
    const char *de = voyelle_initiale(entite) ? "de l'" : feminin ? "de la " : "du ";
    char *r = grym_formater("dépend %s%s %s de l'écran : une page fixe n'a pas de choix.", de, nom,
                            feminin ? "choisie" : "choisi");
    free(nom); free(entite);
    return r;
}

/* Ce qu'une expression fait et qu'une page fixe ne reproduirait pas, dit en deux temps : ce qu'elle fait (« tire au
 * hasard »), puis, après lui, pourquoi une page fixe ne le peut pas (« : une page fixe … » ou « , ce que … ») ; NULL : rien.
 * La publication refuse de même ces instructions à leur ligne (3.56, machine_mode_publication). */
typedef struct { const char *fait, *raison; } Impurete;
static int impurete(const Noeud *n, Impurete *i) {
    switch (n->type) {
    case N_CONNECTE: i->fait = "lit « l'utilisateur connecté »"; i->raison = " : une page fixe n'a pas d'utilisateur."; return 1;
    case N_MAINTENANT: i->fait = "lit « maintenant »"; i->raison = " : une page fixe n'a pas d'heure (« aujourd'hui » se lit)."; return 1;
    case N_HASARD: i->fait = "tire au hasard"; i->raison = " : une page fixe montre toujours la même chose."; return 1;
    case N_REPONSE: i->fait = "pose une question"; i->raison = " : personne n'est là pour répondre."; return 1;
    case N_ENVOI: i->fait = "fait un envoi"; i->raison = " : une page fixe ne lit rien sur le réseau."; return 1;
    case N_COMMANDE: i->fait = "lance une commande"; i->raison = ", ce que la publication ne fait pas."; return 1;
    case N_NATIF: i->fait = "appelle une fonction C"; i->raison = ", ce que la publication ne fait pas."; return 1;
    case N_PORTS: case N_PORT_SERIE: case N_WSJTX:
        i->fait = "interroge un port"; i->raison = ", ce que la publication ne fait pas."; return 1;
    default: return 0;
    }
}

/* Dans le corps d'un calcul appelé : ce qui ne se calcule pas sans l'exécution. Rend la ligne et *i, 0 sinon. Les variables
 * du programme n'y sont pas lisibles (grammaire § 9.4), ni l'heure, ni le hasard, ni une question, ni une commande (l'analyse
 * les refuse dans un calcul) : restent l'utilisateur connecté, un envoi, une fonction C, un port et les appels imbriqués. */
static int calcul_impur(const Site *s, const Noeud *n, const Noeud **pile, int profondeur, Impurete *i) {
    if (impurete(n, i)) return n->ligne;
    if (n->type == N_APPEL && profondeur < 32) {
        const Noeud *c = chercher(&s->calculs, n->texte);
        if (c) {
            for (int k = 0; k < profondeur; k++) if (pile[k] == c) return 0;
            pile[profondeur] = c;
            for (size_t k = 0; k < c->nb_enfants; k++) {
                const int l = calcul_impur(s, c->enfants[k], pile, profondeur + 1, i);
                if (l) return l;
            }
        }
    }
    for (size_t k = 0; k < n->nb_enfants; k++) {
        const int l = calcul_impur(s, n->enfants[k], pile, profondeur, i);
        if (l) return l;
    }
    return 0;
}

/* Ce que l'expression lit et qu'une page fixe n'a pas, dit pour suivre le sujet (« Le titre de l'écran x (ligne 2) »), ou
 * NULL si elle se calcule seule. À libérer. */
static char *lecture(const Site *s, const Noeud *n) {
    switch (n->type) {
    case N_NOM:
        if (n->local < 0) {
            char *nom = dire(n->texte);
            char *r = grym_formater("lit « %s », une variable du programme : sa valeur n'existe qu'en exécutant le programme, "
                                    "ce que la publication ne fait pas.", nom);
            free(nom);
            return r;
        }
        break;
    case N_ECRAN:
        return grym_dupliquer("lit « l'écran » : une page fixe n'a pas de zone.");
    case N_CHAMP:
        if (est_choisi(n)) return dit_choisi(n);
        break;
    case N_APPEL: {
        const Noeud *pile[32];
        const Noeud *c = chercher(&s->calculs, n->texte);
        if (c) {
            pile[0] = c;
            for (size_t k = 0; k < c->nb_enfants; k++) {
                Impurete i;
                const int l = calcul_impur(s, c->enfants[k], pile, 1, &i);
                if (l) {
                    char *nom = dire(n->texte);
                    char *r = grym_formater("appelle le calcul « %s », qui %s (ligne %d).", nom, i.fait, l);
                    free(nom);
                    return r;
                }
            }
        }
        break;
    }
    default: {
        Impurete i;
        if (impurete(n, &i)) return grym_formater("%s%s", i.fait, i.raison);
        break;
    }
    }
    for (size_t k = 0; k < n->nb_enfants; k++) {
        char *r = lecture(s, n->enfants[k]);
        if (r) return r;
    }
    return NULL;
}

/* L'élément e d'un écran : s'il lit ce qu'une page fixe n'a pas, un avertissement « sujet + lecture ». */
static void purete(Site *s, const char *fichier, const Noeud *el, const Noeud *ou, const char *sujet) {
    for (size_t k = 0; k < el->nb_enfants; k++) {
        char *r = lecture(s, el->enfants[k]);
        if (!r) continue;
        char *m = grym_formater("%s %s", sujet, r);
        free(r);
        avertir(s, fichier, ou, m);
        return;   /* une seule fois par élément : la première lecture suffit à le refuser */
    }
}

/* ------------------------------------------------------------------ */
/* Ce qu'un événement fait                                             */
/* ------------------------------------------------------------------ */

enum { EFFET_ECRIT = 1, EFFET_IMPRIME = 2 };

static int effets(const Site *s, const Noeud *n, const Noeud **pile, int profondeur) {
    int e = 0;
    switch (n->type) {
    case P_CONSERVER: case P_SUPPRIMER: case P_MODIF_CHAMP: case P_GAGNER: case P_CHANGER_MDP:
        e |= EFFET_ECRIT;
        break;
    case P_RESTAURER:
        if (n->entier != 1) e |= EFFET_ECRIT;
        break;
    case P_AFFICHAGE: case P_FICHE: case P_EFFACER:
        e |= EFFET_IMPRIME;
        break;
    case P_OUVRIR:
        if (n->texte && strncmp(n->texte, "document ", 9) == 0) e |= EFFET_IMPRIME;
        break;
    case P_APPEL:
        if (profondeur < 32) {
            const Noeud *a = chercher(&s->actions, n->texte);
            int deja = 0;
            for (int k = 0; a && k < profondeur; k++) if (pile[k] == a) deja = 1;
            if (a && !deja) {
                pile[profondeur] = a;
                for (size_t k = 0; k < a->nb_enfants; k++) e |= effets(s, a->enfants[k], pile, profondeur + 1);
            }
        }
        break;
    default: break;
    }
    for (size_t k = 0; k < n->nb_enfants; k++) e |= effets(s, n->enfants[k], pile, profondeur);
    return e;
}

static const char *cause(int e) {
    return (e & EFFET_ECRIT) ? "modifie la base" : (e & EFFET_IMPRIME) ? "imprime" : NULL;
}

/* La seule phrase d'un événement, ou NULL. */
static const Noeud *seule_phrase(const Noeud *quand) {
    const Noeud *b = quand->nb_enfants > 1 ? quand->enfants[1] : NULL;
    return b && b->type == N_BLOC && b->nb_enfants == 1 ? b->enfants[0] : NULL;
}

static const Noeud *ecran_ouvert(const Noeud *ph) {   /* « Ouvrir l'écran X. » tout seul : son nom, sinon NULL */
    return ph && ph->type == P_OUVRIR && ph->forme == 0 && ph->nb_enfants == 0 && ph->texte
           && strncmp(ph->texte, "document ", 9) != 0 ? ph : NULL;
}

static long ecran_indice(const Site *s, const char *nom) {
    for (size_t k = 0; k < s->ne; k++)
        if (s->ecrans[k].r.n->texte && strcmp(s->ecrans[k].r.n->texte, nom) == 0) return (long)k;
    return -1;
}

static void lien_ajouter(EcranS *e, const Noeud *bouton, size_t cible) {
    if (e->nl == e->capl) {
        e->capl = e->capl ? e->capl * 2 : 4;
        e->liens = realloc(e->liens, e->capl * sizeof *e->liens);
        if (!e->liens) abort();
    }
    e->liens[e->nl].bouton = bouton; e->liens[e->nl].cible = cible; e->nl++;
}

/* ------------------------------------------------------------------ */
/* Un écran                                                            */
/* ------------------------------------------------------------------ */

static void refuser(Site *s, const char *fichier, const Noeud *ou, const char *ecran, char *suite) {
    char *nom = dire(ecran);
    char *m = grym_formater("L'écran %s ne se publie pas : %s", nom, suite);
    free(nom); free(suite);
    avertir(s, fichier, ou, m);
}

/* « L'écran e a une minuterie… » : la phrase est celle de l'écran, sans « ne se publie pas » */
static void dire_ecran(Site *s, const char *fichier, const Noeud *ou, const char *ecran, char *suite) {
    char *nom = dire(ecran);
    char *m = grym_formater("L'écran %s %s", nom, suite);
    free(nom); free(suite);
    avertir(s, fichier, ou, m);
}

/* « Le bouton « X » de l'écran e (ligne n) » */
static char *sujet(const char *quoi, const char *intitule, const char *ecran, int ligne) {
    char *nom = dire(ecran);
    char *r = intitule ? grym_formater("%s « %s » de l'écran %s (ligne %d)", quoi, intitule, nom, ligne)
                       : grym_formater("%s de l'écran %s (ligne %d)", quoi, nom, ligne);
    free(nom);
    return r;
}

static void bouton(Site *s, size_t ie, const Noeud *b) {
    EcranS *e = &s->ecrans[ie];
    const char *fichier = e->r.fichier, *ecran = e->r.n->texte;
    char *su = sujet("Le bouton", b->texte, ecran, b->ligne);
    purete(s, fichier, b, b, su);
    free(su);
    /* l'événement du bouton */
    const Ref *ev = NULL;
    for (size_t k = 0; k < s->quand.n && !ev; k++) {
        const Noeud *q = s->quand.v[k].n;
        if (q->forme == 1 && strcmp(q->texte3, ecran) == 0 && q->nb_enfants > 2 && q->enfants[2]->texte
            && strcmp(q->enfants[2]->texte, b->texte) == 0) ev = &s->quand.v[k];
    }
    if (!ev) {
        if (b->entier & 32768)   /* « qui enregistre et ferme l'écran » */
            refuser(s, fichier, b, ecran, grym_formater("le bouton « %s » (ligne %d) modifie la base, ce qu'une page fixe ne sait "
                                                        "pas faire.", b->texte, b->ligne));
        return;   /* « qui ferme l'écran » : le bouton n'est pas écrit dans la page, le navigateur a son retour */
    }
    const Noeud *q = ev->n, *ph = seule_phrase(q);
    if (ph && ph->type == P_FERMER) return;   /* « Fermer l'écran. » : omis, sans refus */
    if (ecran_ouvert(ph)) {
        const long c = ecran_indice(s, ph->texte);
        if (c < 0) return;
        if (b->destructif) {
            char *cible = dire(ph->texte);
            refuser(s, fichier, b, ecran, grym_formater("le bouton « %s » (ligne %d) est destructif et ne fait qu'ouvrir l'écran %s : "
                                                        "une page fixe ne détruit rien.", b->texte, b->ligne, cible));
            free(cible);
        }
        lien_ajouter(e, b, (size_t)c);
        return;
    }
    const Noeud *pile[32];
    const int fx = q->nb_enfants > 1 ? effets(s, q->enfants[1], pile, 0) : 0;
    const char *c = cause(fx);
    refuser(s, ev->fichier, q, ecran,
            c ? grym_formater("l'événement « %s » (ligne %d) %s, ce qu'une page fixe ne sait pas faire.", b->texte, q->ligne, c)
              : grym_formater("l'événement « %s » (ligne %d) fait autre chose qu'ouvrir un écran, ce qu'une page fixe ne sait pas "
                              "faire.", b->texte, q->ligne));
}

/* Les événements de l'écran qui ne sont pas des clics de bouton : choix, changement, ouverture, fermeture, minuterie… */
static void evenements(Site *s, size_t ie) {
    const EcranS *e = &s->ecrans[ie];
    const char *ecran = e->r.n->texte;
    for (size_t k = 0; k < s->quand.n; k++) {
        const Noeud *q = s->quand.v[k].n;
        const char *fichier = s->quand.v[k].fichier;
        if (!q->texte3 || strcmp(q->texte3, ecran) != 0) continue;
        char *libelle = NULL;
        switch (q->forme) {
        case 4:
            dire_ecran(s, fichier, q, ecran, grym_formater("a un événement à l'ouverture (ligne %d) : il ne s'exécute pas à la publication.", q->ligne));
            continue;
        case 5:
            dire_ecran(s, fichier, q, ecran, grym_formater("a un événement à la fermeture (ligne %d) : il ne s'exécute pas à la publication.", q->ligne));
            continue;
        case 10:
            dire_ecran(s, fichier, q, ecran, grym_formater("a une minuterie (ligne %d) : une page fixe ne bat pas.", q->ligne));
            continue;
        case 2: {   /* « Quand on choisit une œuvre » : seule « Ouvrir la fiche de l'œuvre. » se publie */
            const Noeud *ph = seule_phrase(q);
            if (ph && ph->type == P_OUVRIR && ph->forme == 1 && ph->nb_enfants && ph->enfants[0]->type == N_NOM) continue;
            if (ph && ph->type == P_OUVRIR && ph->forme == 1) {
                refuser(s, fichier, q, ecran, grym_dupliquer("l'événement ouvre la fiche d'un autre objet que la ligne choisie : à venir."));
                continue;
            }
            libelle = grym_dupliquer("choix d'une ligne");
            break;
        }
        case 3: libelle = grym_formater("changement de %s", q->enfants[2]->texte ? q->enfants[2]->texte : "une zone"); break;
        case 8: libelle = grym_dupliquer("déplacement d'un rendez-vous"); break;
        case 9: libelle = grym_dupliquer("choix d'un créneau"); break;
        default: continue;   /* 1 : un bouton, vu avec lui ; 6 et 7 : une écoute, vue avec elle */
        }
        const Noeud *pile[32];
        const int fx = q->nb_enfants > 1 ? effets(s, q->enfants[1], pile, 0) : 0;
        const char *c = cause(fx);
        refuser(s, fichier, q, ecran,
                c ? grym_formater("l'événement « %s » (ligne %d) %s, ce qu'une page fixe ne sait pas faire.", libelle, q->ligne, c)
                  : grym_formater("l'événement « %s » (ligne %d) fait autre chose qu'ouvrir un écran, ce qu'une page fixe ne sait pas "
                                  "faire.", libelle, q->ligne));
        free(libelle);
    }
}

static void examiner(Site *s, size_t ie) {
    EcranS *e = &s->ecrans[ie];
    const Noeud *ec = e->r.n;
    const char *fichier = e->r.fichier;
    const size_t avant = s->nav;
    if (ec->texte3) {   /* « L'écran du salarié, pour un salarié, montre : » */
        char *nom = dire(ec->texte), *obj = dire(ec->texte3);
        avertir(s, fichier, ec, grym_formater("L'écran %s montre un objet « %s » avec des zones liées : une page fixe ne modifie rien.", nom, obj));
        free(nom); free(obj);
    }
    if (ec->titre_calcule) {
        char *su = sujet("Le titre", NULL, ec->texte, ec->ligne);
        char *r = lecture(s, ec->titre_calcule);
        if (r) avertir(s, fichier, ec, grym_formater("%s %s", su, r));
        free(r); free(su);
    }
    for (size_t k = 0; k < ec->nb_enfants; k++) {
        const Noeud *el = ec->enfants[k];
        switch (el->type) {
        case N_NOM: {
            char *genre = grym_dupliquer(el->forme == 2 ? "une" : "un");
            char *nom = dire(el->texte);
            refuser(s, fichier, el, ec->texte,
                    grym_formater("« %s %s (%s) » (ligne %d) est une zone de saisie, qu'une page fixe ne peut pas recevoir.",
                                  genre, nom, el->texte2 ? el->texte2 : "texte", el->ligne));
            free(genre); free(nom);
            break;
        }
        case N_ECOUTE: {
            char *nom = dire(ec->texte);
            avertir(s, fichier, el, grym_formater("L'écran %s capte le son d'un poste : une page fixe n'écoute rien.", nom));
            free(nom);
            break;
        }
        case N_CHERCHER: {
            if (el->agenda) {
                char *nom = dire(ec->texte);
                avertir(s, fichier, el, grym_formater(el->agenda == 2
                    ? "La ligne de temps de l'écran %s (ligne %d) ne se publie pas : elle se manie à la souris."
                    : "L'agenda de l'écran %s (ligne %d) ne se publie pas encore : sa grille se déplace à la souris.", nom, el->ligne));
                free(nom);
            } else if (el->ecoutes) {
                char *nom = dire(ec->texte);
                avertir(s, fichier, el, grym_formater("L'écran %s capte le son d'un poste : une page fixe n'écoute rien.", nom));
                free(nom);
            } else {
                char *su = sujet((el->graphique & 1) ? "Le graphique" : "La liste", NULL, ec->texte, el->ligne);
                purete(s, fichier, el, el, su);
                free(su);
            }
            break;
        }
        case N_TEXTE_ECRAN: {
            char *su = sujet("Le texte", NULL, ec->texte, el->ligne);
            purete(s, fichier, el, el, su);
            free(su);
            break;
        }
        case N_IMAGE_ECRAN: {
            char *su = sujet("L'image", NULL, ec->texte, el->ligne);
            purete(s, fichier, el, el, su);
            free(su);
            break;
        }
        case N_BOUTON: bouton(s, ie, el); break;
        default: break;
        }
    }
    evenements(s, ie);
    e->propre = (int)(s->nav - avant);
}

static int comparer(const void *a, const void *b) {
    const AvertissementSite *x = a, *y = b;
    if ((x->fichier != NULL) != (y->fichier != NULL)) return x->fichier ? 1 : -1;
    if (x->fichier && y->fichier) { const int c = strcmp(x->fichier, y->fichier); if (c) return c; }
    if (x->ligne != y->ligne) return x->ligne < y->ligne ? -1 : 1;
    if (x->colonne != y->colonne) return x->colonne < y->colonne ? -1 : 1;
    return 0;
}

size_t site_impubliable(const Programme *p, AvertissementSite **sortie) {
    *sortie = NULL;
    const char *accueil = site_ecran(p);
    if (!accueil) return 0;
    Site s;
    memset(&s, 0, sizeof s);
    s.p = p;
    indexer(&s, p->phrases, p->nb, NULL);
    const long debut = ecran_indice(&s, accueil);
    if (debut >= 0) {
        /* les écrans atteints, un par un : les liens se découvrent en les examinant */
        size_t *file = malloc((s.ne + 1) * sizeof *file);
        if (!file) abort();
        size_t tete = 0, queue = 0;
        file[queue++] = (size_t)debut;
        s.ecrans[debut].atteint = 1;
        while (tete < queue) {
            const size_t ie = file[tete++];
            examiner(&s, ie);
            for (size_t k = 0; k < s.ecrans[ie].nl; k++) {
                EcranS *c = &s.ecrans[s.ecrans[ie].liens[k].cible];
                if (!c->atteint) { c->atteint = 1; file[queue++] = s.ecrans[ie].liens[k].cible; }
            }
        }
        free(file);
        for (size_t k = 0; k < s.ne; k++) s.ecrans[k].mauvais = s.ecrans[k].atteint && s.ecrans[k].propre > 0;
        for (int change = 1; change;) {   /* un écran qui ouvre un écran refusé est refusé */
            change = 0;
            for (size_t k = 0; k < s.ne; k++) {
                if (!s.ecrans[k].atteint || s.ecrans[k].mauvais) continue;
                for (size_t q = 0; q < s.ecrans[k].nl; q++)
                    if (s.ecrans[s.ecrans[k].liens[q].cible].mauvais) { s.ecrans[k].mauvais = 1; change = 1; break; }
            }
        }
        for (size_t k = 0; k < s.ne; k++) {
            if (!s.ecrans[k].atteint) continue;
            for (size_t q = 0; q < s.ecrans[k].nl; q++) {
                const Lien *l = &s.ecrans[k].liens[q];
                if (!s.ecrans[l->cible].mauvais) continue;
                char *cible = dire(s.ecrans[l->cible].r.n->texte);
                refuser(&s, s.ecrans[k].r.fichier, l->bouton, s.ecrans[k].r.n->texte,
                        grym_formater("le bouton « %s » (ligne %d) ouvre l'écran %s, qui ne se publie pas.", l->bouton->texte,
                                      l->bouton->ligne, cible));
                free(cible);
            }
        }
    }
    for (size_t k = 0; k < s.ne; k++) free(s.ecrans[k].liens);
    free(s.ecrans); free(s.quand.v); free(s.calculs.v); free(s.actions.v);
    if (s.nav > 1) qsort(s.av, s.nav, sizeof *s.av, comparer);
    *sortie = s.av;
    return s.nav;
}

void site_liberer(AvertissementSite *a, size_t n) {
    for (size_t k = 0; k < n; k++) free(a[k].message);
    free(a);
}

/* ------------------------------------------------------------------ */
/* La publication (3.57, grammaire § 24.5 à 24.8)                      */
/* ------------------------------------------------------------------ */

/* Les déclarations du programme et de ses fichiers utilisés : classes, aptitudes, écrans, événements, phrases du site. */
typedef struct { Refs classes, aptitudes, ecrans, quand, phrases; } Decl;

static void declarer(Decl *d, const Programme *p, Noeud *const *ph, size_t nb, const char *fichier) {
    for (size_t k = 0; k < nb; k++) {
        const Noeud *n = ph[k];
        switch (n->type) {
        case P_CLASSE: refs_ajouter(&d->classes, n, fichier); break;
        case P_APTITUDE: refs_ajouter(&d->aptitudes, n, fichier); break;
        case P_ECRAN: refs_ajouter(&d->ecrans, n, fichier); break;
        case P_QUAND: refs_ajouter(&d->quand, n, fichier); break;
        case P_SITE: if (n->forme && n->texte && n->texte2) refs_ajouter(&d->phrases, n, fichier); break;
        case P_UTILISER: {
            const char *f = n->entier >= 1 && (size_t)n->entier <= p->nb_fichiers ? p->fichiers[n->entier - 1] : fichier;
            declarer(d, p, n->enfants, n->nb_enfants, f);
            break;
        }
        default: break;
        }
    }
}

static void decl_liberer(Decl *d) {
    free(d->classes.v); free(d->aptitudes.v); free(d->ecrans.v); free(d->quand.v); free(d->phrases.v);
}

/* La classe de ce nom (la première déclaration), ou NULL. */
static const Noeud *classe_nommee(const Decl *d, const char *nom) {
    for (size_t k = 0; k < d->classes.n; k++)
        if (d->classes.v[k].n->texte && strcmp(d->classes.v[k].n->texte, nom) == 0) return d->classes.v[k].n;
    return NULL;
}

/* La classe c descend-elle de a (ou est-elle a) ? */
static int descend_de(const Decl *d, const char *c, const char *a) {
    for (int garde = 0; c && garde < 64; garde++) {
        if (strcmp(c, a) == 0) return 1;
        const Noeud *n = classe_nommee(d, c);
        c = n ? n->texte2 : NULL;
    }
    return 0;
}

static const Noeud *ecran_nomme(const Decl *d, const char *nom) {
    for (size_t k = 0; k < d->ecrans.n; k++)
        if (d->ecrans.v[k].n->texte && strcmp(d->ecrans.v[k].n->texte, nom) == 0) return d->ecrans.v[k].n;
    return NULL;
}

char *site_nom_de_fichier(const char *nom, int ecran) {
    static const char *const PREFIXES[] = { "de la ", "de l'", "des ", "du ", "de ", "d'" };
    if (ecran)
        for (size_t k = 0; k < sizeof PREFIXES / sizeof *PREFIXES; k++)
            if (strncmp(nom, PREFIXES[k], strlen(PREFIXES[k])) == 0 && nom[strlen(PREFIXES[k])]) { nom += strlen(PREFIXES[k]); break; }
    /* les lettres accentuées de deux octets (U+00C0 à U+00FF) : leur lettre sans accent ; 0 : un séparateur */
    static const char *const LATIN[64] = {
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", NULL, "o", "u", "u", "u", "u", "y", "th", "ss",
        "a", "a", "a", "a", "a", "a", "ae", "c", "e", "e", "e", "e", "i", "i", "i", "i",
        "d", "n", "o", "o", "o", "o", "o", NULL, "o", "u", "u", "u", "u", "y", "th", "y" };
    Chaine c = {0};
    int separe = 0;
    for (const unsigned char *s = (const unsigned char *)nom; *s;) {
        const char *ajout = NULL;
        char un[2] = { 0, 0 };
        if ((*s >= 'a' && *s <= 'z') || (*s >= '0' && *s <= '9')) { un[0] = (char)*s; ajout = un; s++; }
        else if (*s >= 'A' && *s <= 'Z') { un[0] = (char)(*s - 'A' + 'a'); ajout = un; s++; }
        else if (*s == 0xC3 && s[1] >= 0x80 && s[1] <= 0xBF) { ajout = LATIN[s[1] - 0x80]; s += 2; }
        else if (*s == 0xC5 && (s[1] == 0x92 || s[1] == 0x93)) { ajout = "oe"; s += 2; }
        else {   /* un autre caractère : un séparateur ; une suite UTF-8 entière d'un coup */
            s++;
            while ((*s & 0xC0) == 0x80) s++;
        }
        if (!ajout) { separe = 1; continue; }
        if (separe && c.n) chaine_ajouter(&c, "-");
        separe = 0;
        chaine_ajouter(&c, ajout);
    }
    if (!c.n) chaine_ajouter(&c, ecran ? "ecran" : "objet");
    return chaine_rendre(&c);
}

/* La seule phrase « Ouvrir l'écran X. » de l'événement du bouton b de l'écran e : X ; sinon NULL. */
static const char *cible_de_bouton(const Decl *d, const char *ecran, const char *bouton) {
    for (size_t k = 0; k < d->quand.n; k++) {
        const Noeud *q = d->quand.v[k].n;
        if (q->forme != 1 || !q->texte3 || strcmp(q->texte3, ecran) != 0 || q->nb_enfants < 3 || !q->enfants[2]->texte
            || strcmp(q->enfants[2]->texte, bouton) != 0) continue;
        const Noeud *ph = ecran_ouvert(seule_phrase(q));
        return ph && ecran_nomme(d, ph->texte) ? ph->texte : NULL;
    }
    return NULL;
}

const char *site_cible_bouton(const Programme *p, const char *ecran, const char *bouton) {
    Decl d;
    memset(&d, 0, sizeof d);
    declarer(&d, p, p->phrases, p->nb, NULL);
    const char *r = cible_de_bouton(&d, ecran, bouton);
    decl_liberer(&d);
    return r;
}

/* L'entité dont « Quand on choisit un … dans l'écran e : Ouvrir la fiche de … » ouvre la fiche, ou NULL. */
static int ouvre_fiche(const Decl *d, const char *ecran, const char *entite) {
    for (size_t k = 0; k < d->quand.n; k++) {
        const Noeud *q = d->quand.v[k].n;
        if (q->forme != 2 || !q->texte3 || strcmp(q->texte3, ecran) != 0 || q->nb_enfants < 3 || !q->enfants[2]->texte) continue;
        const Noeud *ph = seule_phrase(q);
        if (!(ph && ph->type == P_OUVRIR && ph->forme == 1 && ph->nb_enfants && ph->enfants[0]->type == N_NOM)) continue;
        if (!entite || descend_de(d, entite, q->enfants[2]->texte)) return 1;
    }
    return 0;
}

int site_ouvre_fiche(const Programme *p, const char *ecran, const char *entite) {
    Decl d;
    memset(&d, 0, sizeof d);
    declarer(&d, p, p->phrases, p->nb, NULL);
    const int r = ouvre_fiche(&d, ecran, entite);
    decl_liberer(&d);
    return r;
}

size_t site_phrases(const Programme *p, const char ***entites, const char ***champs, unsigned char **montres) {
    Decl d;
    memset(&d, 0, sizeof d);
    declarer(&d, p, p->phrases, p->nb, NULL);
    const size_t n = d.phrases.n;
    *entites = malloc((n ? n : 1) * sizeof **entites);
    *champs = malloc((n ? n : 1) * sizeof **champs);
    *montres = malloc(n ? n : 1);
    if (!*entites || !*champs || !*montres) abort();
    for (size_t k = 0; k < n; k++) {
        (*entites)[k] = d.phrases.v[k].n->texte;
        (*champs)[k] = d.phrases.v[k].n->texte2;
        (*montres)[k] = d.phrases.v[k].n->forme == 2;
    }
    decl_liberer(&d);
    return n;
}

/* Les entités dont un objet se montre : celles des listes des écrans atteints depuis l'accueil, celles dont une ligne ouvre la
 * fiche, et leurs héritières. Les écrans atteints : comme site_impubliable, par les boutons « Ouvrir l'écran X. » ; les
 * éléments imbriqués sont lus aussi (plus large, donc plus prudent). */
static void entites_de(const Decl *d, const Noeud *n, const char *ecran, Refs *file, Refs *entites) {
    for (size_t k = 0; k < n->nb_enfants; k++) {
        const Noeud *el = n->enfants[k];
        if (el->type == N_CHERCHER && el->texte && !el->agenda) refs_ajouter(entites, el, NULL);
        if (el->type == N_BOUTON && el->texte) {
            const char *c = cible_de_bouton(d, ecran, el->texte);
            const Noeud *e = c ? ecran_nomme(d, c) : NULL;
            int vu = 0;
            for (size_t q = 0; e && q < file->n; q++) vu |= file->v[q].n == e;
            if (e && !vu) refs_ajouter(file, e, NULL);
        }
        if (el->type != N_CHERCHER) entites_de(d, el, ecran, file, entites);
    }
}

static int entite_montree(const Decl *d, const Refs *montrees, const char *classe) {
    for (size_t k = 0; k < montrees->n; k++) if (descend_de(d, classe, montrees->v[k].n->texte)) return 1;
    return 0;
}

static const char *phrase_de(const Decl *d, const char *classe, const char *champ) {
    for (int garde = 0; classe && garde < 64; garde++) {
        for (size_t k = 0; k < d->phrases.n; k++)
            if (strcmp(d->phrases.v[k].n->texte, classe) == 0 && strcmp(d->phrases.v[k].n->texte2, champ) == 0) return classe;
        const Noeud *n = classe_nommee(d, classe);
        classe = n ? n->texte2 : NULL;
    }
    return NULL;
}

static int type_sensible(const char *t) {
    return t && (strcmp(t, "courriel") == 0 || strcmp(t, "téléphone") == 0 || strcmp(t, "fichier") == 0
                 || strcmp(t, "image") == 0 || strcmp(t, "son") == 0);
}

/* « Le compositeur a un courriel : écris « Le site ne montre pas le courriel du compositeur. » ou … » */
static char *refus_sensible(const Noeud *entite, const Noeud *champ) {
    const int fe = (entite->forme & 3) == 2, fc = champ->forme == 2;
    const char *e = entite->texte, *c = champ->texte;
    const char *art_e = voyelle_initiale(e) ? "L'" : fe ? "La " : "Le ";
    const char *de = voyelle_initiale(e) ? "de l'" : fe ? "de la " : "du ";
    const char *art_c = voyelle_initiale(c) ? "l'" : fc ? "la " : "le ";
    char *ne = dire(e), *nc = dire(c);
    char *m = grym_formater("%s%s a %s %s : écris « Le site ne montre pas %s%s %s%s. » ou « Le site montre %s%s %s%s. ».",
                            art_e, ne, fc ? "une" : "un", nc, art_c, nc, de, ne, art_c, nc, de, ne);
    free(ne); free(nc);
    return m;
}

size_t site_champs_sans_phrase(const Programme *p, AvertissementSite **sortie) {
    *sortie = NULL;
    const char *accueil = site_ecran(p);
    Decl d;
    memset(&d, 0, sizeof d);
    declarer(&d, p, p->phrases, p->nb, NULL);
    Site s;   /* pour avertir() */
    memset(&s, 0, sizeof s);
    Refs file = {0}, montrees = {0};
    const Noeud *a = accueil ? ecran_nomme(&d, accueil) : NULL;
    if (a) refs_ajouter(&file, a, NULL);
    for (size_t k = 0; k < file.n; k++) {
        const Noeud *e = file.v[k].n;
        entites_de(&d, e, e->texte, &file, &montrees);
        for (size_t q = 0; q < d.quand.n; q++) {   /* « Quand on choisit une œuvre … : Ouvrir la fiche de l'œuvre. » */
            const Noeud *ev = d.quand.v[q].n;
            if (ev->forme == 2 && ev->texte3 && strcmp(ev->texte3, e->texte) == 0 && ev->nb_enfants > 2 && ev->enfants[2]->texte
                && classe_nommee(&d, ev->enfants[2]->texte)) {
                const Noeud *c = classe_nommee(&d, ev->enfants[2]->texte);
                refs_ajouter(&montrees, c, NULL);
            }
        }
    }
    Refs dits = {0};   /* les champs déjà dits : un champ hérité ne se dit qu'une fois */
    for (size_t k = 0; k < d.classes.n; k++) {
        const Noeud *c = d.classes.v[k].n;
        if (!(c->forme & 32) || !c->texte || classe_nommee(&d, c->texte) != c || !entite_montree(&d, &montrees, c->texte)) continue;
        /* ses champs : les siens (toutes ses déclarations), ceux de ses aptitudes, ceux de ses ancêtres */
        const char *x = c->texte;
        for (int garde = 0; x && garde < 64; garde++) {
            for (size_t q = 0; q < d.classes.n; q++) {
                const Noeud *decl = d.classes.v[q].n;
                if (!decl->texte || strcmp(decl->texte, x) != 0) continue;
                for (size_t r = 0; r < decl->nb_enfants; r++) {
                    const Noeud *ch = decl->enfants[r];
                    const Noeud *const *champs = &ch;
                    size_t nb = 1;
                    const Noeud *apt = NULL;
                    if (ch->type == N_TEXTE && ch->texte)   /* une aptitude adoptée : ses champs */
                        for (size_t t = 0; t < d.aptitudes.n && !apt; t++)
                            if (d.aptitudes.v[t].n->texte && strcmp(d.aptitudes.v[t].n->texte, ch->texte) == 0) apt = d.aptitudes.v[t].n;
                    if (apt) { champs = (const Noeud *const *)apt->enfants; nb = apt->nb_enfants; }
                    for (size_t t = 0; t < nb; t++) {
                        const Noeud *f = champs[t];
                        if (f->type != N_NOM || f->forme == 3 || !f->texte || !type_sensible(f->texte2)) continue;
                        if (phrase_de(&d, c->texte, f->texte)) continue;
                        int deja = 0;
                        for (size_t u = 0; u < dits.n; u++) deja |= dits.v[u].n == f;
                        if (deja) continue;
                        refs_ajouter(&dits, f, NULL);
                        const char *fichier = NULL;
                        for (size_t u = 0; u < d.classes.n; u++) if (d.classes.v[u].n == decl) fichier = d.classes.v[u].fichier;
                        if (apt) fichier = NULL;
                        avertir(&s, fichier, f, refus_sensible(c, f));
                    }
                }
            }
            const Noeud *n = classe_nommee(&d, x);
            x = n ? n->texte2 : NULL;
        }
    }
    free(dits.v);
    free(file.v);
    free(montrees.v);
    decl_liberer(&d);
    if (s.nav > 1) qsort(s.av, s.nav, sizeof *s.av, comparer);
    *sortie = s.av;
    return s.nav;
}

size_t site_collisions(const Programme *p, AvertissementSite **sortie) {
    *sortie = NULL;
    const char *accueil = site_ecran(p);
    Decl d;
    memset(&d, 0, sizeof d);
    declarer(&d, p, p->phrases, p->nb, NULL);
    Site s;
    memset(&s, 0, sizeof s);
    char **noms = malloc((d.ecrans.n + 1) * sizeof *noms);
    if (!noms) abort();
    for (size_t k = 0; k < d.ecrans.n; k++) {
        const Noeud *e = d.ecrans.v[k].n;
        noms[k] = NULL;
        if (!e->texte || e->op == 'P' || strncmp(e->texte, "document ", 9) == 0 || (accueil && strcmp(e->texte, accueil) == 0)) continue;
        noms[k] = site_nom_de_fichier(e->texte, 1);
        for (size_t q = 0; q < k; q++)
            if (noms[q] && strcmp(noms[q], noms[k]) == 0 && strcmp(d.ecrans.v[q].n->texte, e->texte) != 0) {
                char *a = dire(d.ecrans.v[q].n->texte), *b = dire(e->texte);
                avertir(&s, d.ecrans.v[k].fichier, e, grym_formater("L'écran %s et l'écran %s auraient la même adresse, « ecran/%s.html » : "
                                                                    "renomme l'un des deux.", a, b, noms[k]));
                free(a); free(b);
                break;
            }
    }
    for (size_t k = 0; k < d.ecrans.n; k++) free(noms[k]);
    free(noms);
    noms = malloc((d.classes.n + 1) * sizeof *noms);
    if (!noms) abort();
    for (size_t k = 0; k < d.classes.n; k++) {
        const Noeud *c = d.classes.v[k].n;
        noms[k] = NULL;
        if (!(c->forme & 32) || !c->texte || classe_nommee(&d, c->texte) != c) continue;
        noms[k] = site_nom_de_fichier(c->texte, 0);
        char *b = dire(c->texte);
        if (strcmp(noms[k], "ecran") == 0)
            avertir(&s, d.classes.v[k].fichier, c, grym_formater("L'entité « %s » aurait le dossier « ecran/ », celui des écrans : "
                                                                 "renomme-la.", b));
        for (size_t q = 0; q < k; q++)
            if (noms[q] && strcmp(noms[q], noms[k]) == 0) {
                char *a = dire(d.classes.v[q].n->texte);
                avertir(&s, d.classes.v[k].fichier, c, grym_formater("L'entité « %s » et l'entité « %s » auraient le même dossier, "
                                                                     "« %s/ » : renomme l'une des deux.", a, b, noms[k]));
                free(a);
                break;
            }
        free(b);
    }
    for (size_t k = 0; k < d.classes.n; k++) free(noms[k]);
    free(noms);
    decl_liberer(&d);
    if (s.nav > 1) qsort(s.av, s.nav, sizeof *s.av, comparer);
    *sortie = s.av;
    return s.nav;
}
