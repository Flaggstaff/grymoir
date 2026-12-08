/* GrymoiR : arbre syntaxique, v0.1 */
#include "arbre.h"
#include "texte.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Noeud *noeud_creer(TypeNoeud type, int ligne, int colonne, size_t debut) {
    Noeud *n = grym_allouer(sizeof *n);
    memset(n, 0, sizeof *n);   /* tout champ ajouté naît à zéro, même oublié plus bas */
    n->type = type;
    n->op = 0;
    n->negation = 0;
    n->forme = 0;
    n->crochets = 0;
    n->local = -1;
    n->entier = 0;
    n->ligne_fin = ligne;
    n->article = ART_AUCUN;
    n->texte = NULL;
    n->texte2 = NULL;
    n->texte3 = NULL;
    n->enfants = NULL;
    n->nb_enfants = 0;
    n->ligne = ligne;
    n->colonne = colonne;
    n->op_ligne = ligne;
    n->op_colonne = colonne;
    n->debut = debut;
    n->fin = debut;
    n->place[0] = n->place[1] = n->place[2] = n->place[3] = 0;
    n->place_dite = 0;
    n->article_a_deviner = 0;
    n->graphique = 0;
    n->ecoutes = 0;
    n->taille_titre = 0;
    n->indication = NULL;
    n->unite = NULL;
    n->confirmation = NULL;
    n->confirmation_mot = NULL;
    n->coupe = NULL;
    n->confirmation_si_modifie = 0;
    n->raccourci = 0;
    n->touche = 0;
    n->destructif = 0;
    n->agenda = 0;
    n->couleurs = NULL;
    n->transcrit_de = NULL;
    n->ancien = NULL;
    n->borne_min = n->borne_max = NULL;
    n->pas = NULL;
    n->titre_calcule = NULL;
    n->genre_appel = 0;
    return n;
}

void noeud_ajouter(Noeud *parent, Noeud *enfant) {
    Noeud **e = realloc(parent->enfants, (parent->nb_enfants + 1) * sizeof *e);
    if (!e) {
        fputs("GrymoiR : mémoire épuisée\n", stderr);
        exit(EXIT_FAILURE);
    }
    parent->enfants = e;
    parent->enfants[parent->nb_enfants++] = enfant;
    if (enfant && enfant->hauteur + 1 > parent->hauteur) parent->hauteur = enfant->hauteur + 1;
}

static char *dup_ou_nul(const char *s) { return s ? grym_dupliquer(s) : NULL; }

Noeud *noeud_copier(const Noeud *n) {
    if (!n) return NULL;
    Noeud *c = grym_allouer(sizeof *c);
    memcpy(c, n, sizeof *c);
    c->texte = dup_ou_nul(n->texte);
    c->texte2 = dup_ou_nul(n->texte2);
    c->texte3 = dup_ou_nul(n->texte3);
    c->indication = dup_ou_nul(n->indication);
    c->unite = dup_ou_nul(n->unite);
    c->confirmation = dup_ou_nul(n->confirmation);
    c->confirmation_mot = dup_ou_nul(n->confirmation_mot);
    c->coupe = dup_ou_nul(n->coupe);
    c->couleurs = dup_ou_nul(n->couleurs);
    c->transcrit_de = dup_ou_nul(n->transcrit_de);
    c->ancien = dup_ou_nul(n->ancien);
    c->borne_min = dup_ou_nul(n->borne_min);
    c->borne_max = dup_ou_nul(n->borne_max);
    c->pas = dup_ou_nul(n->pas);
    c->titre_calcule = noeud_copier(n->titre_calcule);
    c->enfants = NULL;
    c->nb_enfants = 0;
    for (size_t k = 0; k < n->nb_enfants; k++) noeud_ajouter(c, noeud_copier(n->enfants[k]));
    return c;
}

void noeud_liberer(Noeud *n) {
    if (!n) return;
    for (size_t i = 0; i < n->nb_enfants; i++) noeud_liberer(n->enfants[i]);
    free(n->enfants);
    free(n->texte);
    free(n->texte2);
    free(n->texte3);
    free(n->indication);
    free(n->unite);
    free(n->confirmation);
    free(n->confirmation_mot);
    free(n->coupe);
    free(n->couleurs);
    free(n->transcrit_de);
    free(n->ancien);
    free(n->borne_min);
    free(n->borne_max);
    free(n->pas);
    noeud_liberer(n->titre_calcule);
    free(n);
}

static const char *symbole(char op) {
    switch (op) {
    case '+': return "+";
    case '-': return "−";
    case '*': return "×";
    case '/': return "÷";
    case '^': return "^";
    default:  return "?";
    }
}

static void decrire_noeud(const Noeud *n, Chaine *c);

/* La place d'un élément en position libre (§ 22.9) : « (bouton « OK » @96,16 l240 h80) », avant la parenthèse. */
static void decrire(const Noeud *n, Chaine *c) {
    if (!n->place_dite && !n->graphique) { decrire_noeud(n, c); return; }
    Chaine x = {0};
    decrire_noeud(n, &x);
    char *d = chaine_rendre(&x);
    const size_t l = strlen(d);
    const int parenthese = l && d[l - 1] == ')';
    if (parenthese) d[l - 1] = 0;
    chaine_ajouter(c, d);
    free(d);
    char *p = NULL;
    if (n->place_dite) { p = grym_formater(" @%d,%d", n->place[0], n->place[1]); chaine_ajouter(c, p); free(p); }
    if (n->place_dite & 2) { p = grym_formater(" l%d", n->place[2]); chaine_ajouter(c, p); free(p); }
    if (n->place_dite & 4) { p = grym_formater(" h%d", n->place[3]); chaine_ajouter(c, p); free(p); }
    if (n->graphique) {   /* « graphique par état », « … somme montant », « … secteurs » (§ 22.11) */
        chaine_ajouter(c, " graphique");
        for (const char *q = n->texte3 ? n->texte3 : ""; *q;) {
            const char *f = strchr(q, '\x1e');
            if (!f) f = q + strlen(q);
            const char *sep = memchr(q, '\x1d', (size_t)(f - q));
            char *ch = sep ? grym_formater("%.*s", (int)(f - sep - 1), sep + 1) : grym_dupliquer("");
            for (char *x = ch; *x; x++) if (*x == '\x1f') *x = '.';
            chaine_ajouter(c, q == n->texte3 ? " par " : " somme ");
            chaine_ajouter(c, ch);
            free(ch);
            q = *f ? f + 1 : f;
        }
        if (n->graphique & 2) chaine_ajouter(c, " secteurs");
    }
    if (parenthese) chaine_ajouter(c, ")");
}

static void decrire_noeud(const Noeud *n, Chaine *c) {
    switch (n->type) {
    case N_NOMBRE:
        chaine_ajouter(c, n->texte);
        return;
    case N_NOM:
        chaine_ajouter(c, "[");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        return;
    case N_TEXTE:
        chaine_ajouter(c, "«");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "»");
        return;
    case N_NEGATION:
        chaine_ajouter(c, "(− ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_OPERATION:
        chaine_ajouter(c, "(");
        chaine_ajouter(c, symbole(n->op));
        chaine_ajouter(c, " ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_GROUPE:
        chaine_ajouter(c, "(groupe ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_CREATION:
    case P_MODIFICATION:
        chaine_ajouter(c, n->type == P_CREATION ? "(créer [" : "(modifier [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_EFFACER:
        chaine_ajouter(c, "(effacer-écran)");
        return;
    case P_ECRAN:   /* (écran [des compositeurs] (liste …) (bouton « Nouveau »)) */
        chaine_ajouter(c, "(écran [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        if (n->texte2) { chaine_ajouter(c, " « "); chaine_ajouter(c, n->texte2); chaine_ajouter(c, " »"); }
        if (n->texte3) { chaine_ajouter(c, " pour ["); chaine_ajouter(c, n->texte3); chaine_ajouter(c, "]"); }   /* 3.25 */
        for (size_t k = 0; k < n->nb_enfants; k++) {
            const Noeud *el = n->enfants[k];
            chaine_ajouter(c, " ");
            decrire(el, c);
            if (el->type == N_BOUTON && (el->entier & 32768)) chaine_ajouter(c, " (enregistre-ferme)");   /* 3.25 */
            if (el->type != N_NOM) continue;   /* zone : ses options et ses états (§ 22.6) */
            if (el->entier & 65536) chaine_ajouter(c, " (liée)");          /* 3.25 */
            if (el->entier & 16384) chaine_ajouter(c, " (non-liée)");
            if (el->entier & 2) chaine_ajouter(c, " (plusieurs-lignes)");
            if (el->entier & 4) chaine_ajouter(c, " (lecture-seule)");
            for (size_t q = 0; q < el->nb_enfants; q++)
                if (el->enfants[q]->type == N_SI_ECRAN) { chaine_ajouter(c, " "); decrire(el->enfants[q], c); }
        }
        chaine_ajouter(c, ")");
        return;
    case N_ENVOI:   /* (envoi url « clé » v …) ou (lecture url …) (2.42) */
        chaine_ajouter(c, n->forme ? "(lecture" : "(envoi");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case N_XML:   /* (xml « xml de facture ») (2.46) */
        chaine_ajouter(c, "(xml « ");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, " »)");
        return;
    case P_XML:   /* (attribut « n » v), (contenu v), (élément « n » …) (2.46) */
        chaine_ajouter(c, n->op == 'a' ? "(attribut « " : n->op == 'c' ? "(contenu" : "(élément « ");
        if (n->op != 'c') { chaine_ajouter(c, n->texte ? n->texte : ""); chaine_ajouter(c, " »"); }
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case N_JSON_LISTE:   /* (liste-json « a » r), (nombre-json « a » r) (2.60) */
        chaine_ajouter(c, n->forme == 1 ? "(nombre-json « " : "(liste-json « ");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, " » ");
        if (n->nb_enfants) decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_CHAMP_JSON:   /* (champ « a.b » r) (2.42) */
        chaine_ajouter(c, "(champ « ");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, " » ");
        if (n->nb_enfants) decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_DOCUMENTS_SORTIS:
        chaine_ajouter(c, "(documents-sortis)");
        return;
    case N_PRESSE_PAPIERS:   /* 3.75 */
        chaine_ajouter(c, "(presse-papiers)");
        return;
    case N_POSTES:
        chaine_ajouter(c, "(plusieurs-postes)");
        return;
    case N_COURRIEL_RECU:   /* (courriel-reçu objet) (3.65) */
        chaine_ajouter(c, "(courriel-reçu ");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, ")");
        return;
    case N_PREVUE:   /* (date-prévue), (heure-prévue) (3.50) */
        chaine_ajouter(c, n->forme == 2 ? "(fichier-arrivé)" : n->forme ? "(heure-prévue)" : "(date-prévue)");   /* 3.54 */
        return;
    case N_CONNECTE:
        chaine_ajouter(c, "(utilisateur-connecté)");
        return;
    case N_NATIF:   /* (fonction-c « f » de « bibliothèque ») (3.14) */
        chaine_ajouter(c, "(fonction-c « ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " » de « ");
        chaine_ajouter(c, n->texte2 ? n->texte2 : "");
        chaine_ajouter(c, " »)");
        return;
    case N_COMMANDE:   /* (commande p [arguments]) (§ 15.10) */
        chaine_ajouter(c, "(commande ");
        decrire(n->enfants[0], c);
        if (n->nb_enfants > 1) { chaine_ajouter(c, " "); decrire(n->enfants[1], c); }
        chaine_ajouter(c, ")");
        return;
    case N_LIGNES: case N_JSON_ECRIT:   /* (lignes x), (json x) (§ 15.9) */
        chaine_ajouter(c, n->type == N_JSON_ECRIT ? "(json " : n->forme == 1 ? "(segments " : n->forme == 2 ? "(voix " : "(lignes ");
        decrire(n->enfants[0], c);   /* segments : 3.39 ; voix : 3.40 */
        if (n->nb_enfants > 1) { chaine_ajouter(c, " "); decrire(n->enfants[1], c); }
        chaine_ajouter(c, ")");
        return;
    case N_LOCAL:
        chaine_ajouter(c, "(case)");
        return;
    case N_TRI:   /* (tri l), (tri-décroissant l nom), (tri l calcul poids) (§ 13.12) ; le genre écrit n'y paraît pas */
        chaine_ajouter(c, n->forme & 1 ? "(tri-décroissant " : "(tri ");
        decrire(n->enfants[0], c);
        if (n->forme & 16) chaine_ajouter(c, " calcul");
        if (n->texte) { chaine_ajouter(c, " "); chaine_ajouter(c, n->texte); }
        chaine_ajouter(c, ")");
        return;
    case N_MATH: {   /* (racine x), (plus-grand a b), (somme l)… (§ 3.7) */
        static const char *const NOMS[] = { "racine", "plus-grand", "plus-petit", "somme", "moyenne", "plus-grand-élément",
                                            "plus-petit-élément" };
        chaine_ajouter(c, "(");
        chaine_ajouter(c, n->forme >= 0 && n->forme <= 6 ? NOMS[n->forme] : "?");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    }
    case N_TRADUCTION_DE:   /* (traduction «, en {1}.» [moyen]) (3.163) */
        chaine_ajouter(c, "(traduction «");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "»");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case N_GABARIT:   /* (gabarit «Bonjour » [prénom] «,») (§ 4.7) */
        chaine_ajouter(c, "(gabarit");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case N_TABLE: case N_TABLE_LIRE: case N_TABLE_ECRIRE: case N_TABLE_LISTE: {   /* (table k v …), (valeur k t), (dans t k vaut v)… */
        const char *nom = n->type == N_TABLE ? "table" : n->type == N_TABLE_LIRE ? "valeur"
                        : n->type == N_TABLE_LISTE ? (n->forme ? "valeurs" : "clés")
                        : n->forme == 0 ? "vaut-dans" : n->forme == 1 ? "devient-dans" : "perd-clé";
        chaine_ajouter(c, "(");
        chaine_ajouter(c, nom);
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    }
    case N_EXTRAIRE: {   /* (caractère t k), (début t n), (avant t x)… (§ 4.6) */
        static const char *const NOMS[] = { "caractère", "caractère", "premier-caractère", "dernier-caractère", "début", "fin",
                                            "caractères", "après", "avant", "position", "morceaux" };
        chaine_ajouter(c, "(");
        chaine_ajouter(c, n->forme >= 0 && n->forme <= 10 ? NOMS[n->forme] : "?");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    }
    case N_RANG:   /* (rang l k), (premier l), (dernier l) (§ 13.10) */
        chaine_ajouter(c, n->forme == 2 ? "(premier " : n->forme == 3 ? "(dernier " : n->forme == 4 ? "(premiers "
                          : n->forme == 5 ? "(derniers " : n->forme == 6 ? "(tranche " : "(rang ");
        decrire(n->enfants[0], c);
        for (size_t k = 1; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case N_WSJTX:   /* (décodages-wsjt [p]) (2.88) */
        chaine_ajouter(c, "(décodages-wsjt");
        if (n->nb_enfants) { chaine_ajouter(c, " "); decrire(n->enfants[0], c); }
        chaine_ajouter(c, ")");
        return;
    case N_LANGUE:   /* (langue t) (2.86) */
        chaine_ajouter(c, "(langue ");
        if (n->nb_enfants) decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_HISTORIQUE:   /* (historique x) ou (historique-base) (2.85) */
        if (n->forme) { chaine_ajouter(c, "(historique-base)"); return; }
        chaine_ajouter(c, "(historique ");
        if (n->nb_enfants) decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_DERNIERE_SAUVEGARDE:   /* (dernière-sauvegarde p) (2.85) */
        chaine_ajouter(c, "(dernière-sauvegarde ");
        if (n->nb_enfants) decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_CODE_QR:   /* (code-qr t) ou (code-qr-suisse t) */
        chaine_ajouter(c, n->forme ? "(code-qr-suisse " : "(code-qr ");
        if (n->nb_enfants) decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_DOCUMENT:   /* (document « document de quittance ») */
        chaine_ajouter(c, "(document « ");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, " »)");
        return;
    case N_SI_ECRAN:
        chaine_ajouter(c, n->forme == 1 ? "(actif-si " : n->forme == 3 ? "(image-de " : n->forme == 4 ? "(texte-de " : "(visible-si ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_QUAND:   /* (quand clic « Nouveau » [des compositeurs] corps) */
        chaine_ajouter(c, n->forme == 1 ? "(quand clic « " : n->forme == 2 ? "(quand choix [" : n->forme == 3 ? "(quand change ["
                          : n->forme == 4 ? "(quand ouvre [" : n->forme == 6 ? "(quand capte « "
                          : n->forme == 7 ? "(quand capte-par [" : n->forme == 11 ? "(quand retaille ["
                          : n->forme == 12 ? "(quand fond [" : n->forme == 13 ? "(quand clé [" : "(quand ferme [");   /* 12 : 3.124 ; 13 : 3.151 */
        chaine_ajouter(c, n->enfants[2]->texte);
        chaine_ajouter(c, n->forme == 1 || n->forme == 6 ? " » [" : "] [");
        chaine_ajouter(c, n->texte3);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case P_OUVRIR:
        if (n->forme == 1) {
            chaine_ajouter(c, "(ouvrir-fiche ");
            decrire(n->enfants[0], c);
            chaine_ajouter(c, ")");
            return;
        }
        if (!n->texte) {   /* « Ouvrir le n. » : un fichier ou une adresse (2.26, 2.41) ; l'outil plantait */
            chaine_ajouter(c, "(ouvrir-valeur ");
            if (n->nb_enfants) decrire(n->enfants[0], c);
            chaine_ajouter(c, ")");
            return;
        }
        chaine_ajouter(c, "(ouvrir [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        if (n->forme == 4) { chaine_ajouter(c, " pour "); decrire(n->enfants[0], c); }   /* 3.25 */
        chaine_ajouter(c, ")");
        return;
    case P_FERMER:
        chaine_ajouter(c, "(fermer-écran)");
        return;
    case N_ECRAN:
        chaine_ajouter(c, "(écran-en-cours)");
        return;
    case N_DISPOSITION:
        chaine_ajouter(c, n->forme == 1 ? "(côte-à-côte" : n->forme == 2 ? "(l'un-sous-l'autre"
                          : n->forme == 3 ? "(groupe « " : n->forme == 4 ? "(position-libre" : n->forme == 5 ? "(onglets"
                          : n->forme == 6 ? "(onglet « " : "(fin-bloc)");
        if (n->forme == 3 || n->forme == 6) { chaine_ajouter(c, n->texte); chaine_ajouter(c, " »"); }
        if (n->forme) chaine_ajouter(c, ")");
        return;
    case N_BOUTON:
        chaine_ajouter(c, "(bouton « ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " »");
        for (size_t q = 0; q < n->nb_enfants; q++) { chaine_ajouter(c, " "); decrire(n->enfants[q], c); }
        chaine_ajouter(c, ")");
        return;
    case N_ECOUTE:   /* « (écoute « Stryker » 3) » (2.69) */
        chaine_ajouter(c, "(écoute « ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " »");
        if (n->entier) {
            char s[24];
            snprintf(s, sizeof s, " %d", n->entier);
            chaine_ajouter(c, s);
        }
        for (size_t q = 0; q < n->nb_enfants; q++) { chaine_ajouter(c, " "); decrire(n->enfants[q], c); }
        chaine_ajouter(c, ")");
        return;
    case N_IMAGE_ECRAN:   /* « (image « plan.png ») » ; calculée : « (image (image-de …)) » (§ 22.8) */
        if (n->texte) {
            chaine_ajouter(c, "(image « ");
            chaine_ajouter(c, n->texte);
            chaine_ajouter(c, " »");
        } else
            chaine_ajouter(c, "(image");
        for (size_t q = 0; q < n->nb_enfants; q++) { chaine_ajouter(c, " "); decrire(n->enfants[q], c); }
        chaine_ajouter(c, ")");
        return;
    case N_CHOIX_LANGUE:   /* « (choix-langue) » (3.143) */
        chaine_ajouter(c, "(choix-langue");
        for (size_t q = 0; q < n->nb_enfants; q++) { chaine_ajouter(c, " "); decrire(n->enfants[q], c); }
        chaine_ajouter(c, ")");
        return;
    case N_TEXTE_ECRAN:
        chaine_ajouter(c, "(texte « ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " »");
        for (size_t q = 0; q < n->nb_enfants; q++) { chaine_ajouter(c, " "); decrire(n->enfants[q], c); }
        chaine_ajouter(c, ")");
        return;
    case P_UTILISER:   /* (utiliser « données ») : ses déclarations ne se décrivent pas ici (§ 21) */
        chaine_ajouter(c, n->forme == 1 ? "(utiliser la bibliothèque « " : "(utiliser « ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " »");
        if (n->forme == 1) { chaine_ajouter(c, " version "); chaine_ajouter(c, n->texte2); }
        chaine_ajouter(c, ")");
        return;
    case P_INTERNE:   /* (interne) (2.62) */
        chaine_ajouter(c, "(interne)");
        return;
    case P_BIBLIOTHEQUE:   /* (bibliothèque « Suisse santé » version 2) (2.61) */
        chaine_ajouter(c, "(bibliothèque « ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " » version ");
        chaine_ajouter(c, n->texte2);
        chaine_ajouter(c, ")");
        return;
    case N_SORTE:
        chaine_ajouter(c, "(sorte-échec)");
        return;
    case N_MOTIF:
        chaine_ajouter(c, "(motif)");
        return;
    case N_COLLAGE:
        chaine_ajouter(c, "(suivi ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_ELISION:
        chaine_ajouter(c, n->op == 'q' ? "(que " : "(de ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_FICHE:
        chaine_ajouter(c, "(fiche ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_RESAISIR:
        chaine_ajouter(c, "(saisir-à-nouveau ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_SITE:   /* (site [des œuvres]) (3.55) ; (site-cache [membre] [courriel]), (site-publie [membre] [courriel]) (3.57) */
        if (n->forme == 1 || n->forme == 2) {
            chaine_ajouter(c, n->forme == 1 ? "(site-cache [" : "(site-publie [");
            chaine_ajouter(c, n->texte ? n->texte : "");
            chaine_ajouter(c, "] [");
            chaine_ajouter(c, n->texte2 ? n->texte2 : "");
            chaine_ajouter(c, "])");
            return;
        }
        chaine_ajouter(c, "(site [");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, "])");
        return;
    case P_ECHEANCE:   /* (échéance «chaque jour à 07:00» (bloc …)) (3.50) : la clé dit la sorte et le moment */
        chaine_ajouter(c, "(échéance «");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, "» ");
        if (n->forme == 9 && n->nb_enfants > 2) {   /* la messagerie (3.65) */
            decrire(n->enfants[2], c);
            chaine_ajouter(c, " ");
        }
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case P_SCENARIO:   /* (scénario «titre» (bloc …)) (§ 9.7) */
        chaine_ajouter(c, "(scénario «");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, "» ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_GESTE: {   /* (geste clic «OK» de saisie), (geste écrit [nom] de saisie «Ana») (3.08) */
        static const char *const S[] = { "", "écrit", "choisit", "clic", "ferme", "confirme", "renonce", "créneau", "déplace", "voit", "jour",
                                         "attend", "rallume", "échec", "dépose", "", "annule", "refait", "place", "retaille",
                                         "fond", "déplace-clé", "langue" };   /* 21 : « On déplace X de l'image clé … » (3.151) ; 22 : le choix de langue (3.143) */   /* 11 à 13 : le temps qui passe (3.52) ; 14 (3.54) ; 20 : « On fond … » (3.124) */
        if (n->forme == 14) {   /* (geste dépose «essais/a.wav» «à traiter») (3.54) */
            chaine_ajouter(c, "(geste dépose «");
            chaine_ajouter(c, n->texte ? n->texte : "");
            chaine_ajouter(c, "» «");
            chaine_ajouter(c, n->texte3 ? n->texte3 : "");
            chaine_ajouter(c, "»)");
            return;
        }
        chaine_ajouter(c, "(geste ");
        chaine_ajouter(c, n->forme >= 1 && n->forme < (int)(sizeof S / sizeof *S) ? S[n->forme] : "?");
        const int guillemets = n->forme == 3 || n->forme == 9 || n->forme == 13;
        if (n->texte) { chaine_ajouter(c, guillemets ? " «" : " ["); chaine_ajouter(c, n->texte); chaine_ajouter(c, guillemets ? "»" : "]"); }
        chaine_ajouter(c, " ");
        chaine_ajouter(c, n->texte3 ? n->texte3 : "");
        for (size_t q = 0; q < n->nb_enfants; q++) { chaine_ajouter(c, " "); decrire(n->enfants[q], c); }
        chaine_ajouter(c, ")");
        return;
    }
    case P_VERIFIER:   /* (vérifier condition) */
        chaine_ajouter(c, "(vérifier ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_CONTRAT:   /* (contrat payable calcul [montant dû] ([chose])) (§ 13.7 bis) */
        chaine_ajouter(c, "(contrat ");
        chaine_ajouter(c, n->texte2 ? n->texte2 : "");
        chaine_ajouter(c, n->forme == 1 ? " calcul " : " action ");
        chaine_ajouter(c, "[");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] (");
        for (size_t k = 0; k < n->enfants[0]->nb_enfants; k++) {   /* comme les paramètres d'une formule */
            if (k) chaine_ajouter(c, " ");
            decrire(n->enfants[0]->enfants[k], c);
        }
        chaine_ajouter(c, "))");
        return;
    case P_TYPE:   /* (type état «à faire|en cours») (§ 16.16) */
        chaine_ajouter(c, "(type ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " «");
        for (const char *p = n->texte3 ? n->texte3 : ""; *p; p++) {
            if (*p == '\x1e') chaine_ajouter(c, "|");
            else { char u[2] = { *p, 0 }; chaine_ajouter(c, u); }
        }
        chaine_ajouter(c, "»)");
        return;
    case P_COURRIEL:   /* (courriel a o m t) (§ 22.27) */
        chaine_ajouter(c, "(courriel");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case P_CAS_ECHEC:   /* décrit par son P_ESSAYER ; seul, son bloc */
        decrire(n->enfants[0], c);
        return;
    case P_ESSAYER:   /* (essayer corps échec bloc) ; (essayer corps échec-de réseau|fichier bloc échec bloc) (§ 18.2) */
        chaine_ajouter(c, "(essayer ");
        decrire(n->enfants[0], c);
        for (size_t k = 1; k < n->nb_enfants; k++) {
            const Noeud *e = n->enfants[k];
            if (e->texte) { chaine_ajouter(c, " échec-de "); chaine_ajouter(c, e->texte); chaine_ajouter(c, " "); }
            else chaine_ajouter(c, " échec ");
            decrire(e->enfants[0], c);
        }
        chaine_ajouter(c, ")");
        return;
    case P_STYLE:
        chaine_ajouter(c, n->entier == 0 ? "(style suisse)" : n->entier == 1 ? "(style française)" : "(style sans)");
        return;
    case P_SIGNER:   /* (signer t) (2.87) */
        chaine_ajouter(c, "(signer ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_ECOUTER:   /* (écouter x [d f]), (arrêter-écoute) (3.41) */
        if (n->forme == 2) { chaine_ajouter(c, "(arrêter-écoute)"); return; }
        chaine_ajouter(c, "(écouter");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case P_COPIER:   /* (copier t) (3.73) */
        chaine_ajouter(c, "(copier ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_AMORCER:   /* (amorcer t) (2.80) */
        chaine_ajouter(c, n->forme ? "(amorcer-toute-langue " : "(amorcer ");
        decrire(n->enfants[0], c);
        if (n->forme == 2) { chaine_ajouter(c, " parmi "); decrire(n->enfants[1], c); }   /* 3.42 */
        chaine_ajouter(c, ")");
        return;
    case P_SIGNALER:   /* (signaler « … ») (§ 22.22) */
    case P_REFUSER:   /* (refuser « … ») (§ 18.1) */
        chaine_ajouter(c, n->type == P_SIGNALER ? "(signaler" : "(refuser");
        for (size_t i = 0; i < n->nb_enfants; i++) { chaine_ajouter(c, " "); decrire(n->enfants[i], c); }
        chaine_ajouter(c, ")");
        return;
    case P_REGLE:   /* (règle [écriture] (calcul …)) (§ 16.14) */
        chaine_ajouter(c, "(règle [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_APPARENCE: {   /* (apparence verte « logo.png ») */
        static const char *const C[] = { "bleue", "verte", "turquoise", "violette", "grise" };
        if (n->forme == 1) { chaine_ajouter(c, "(apparence sombre)"); return; }   /* 3.85 */
        if (n->forme == 2) { chaine_ajouter(c, "(boutons mobiles)"); return; }   /* 3.118 */
        chaine_ajouter(c, "(apparence");
        if (n->entier >= 0 && n->entier < 5) { chaine_ajouter(c, " "); chaine_ajouter(c, C[n->entier]); }
        if (n->texte2) { chaine_ajouter(c, " couleur « "); chaine_ajouter(c, n->texte2); chaine_ajouter(c, " »"); }
        if (n->texte3) { chaine_ajouter(c, " fond « "); chaine_ajouter(c, n->texte3); chaine_ajouter(c, " »"); }
        if (apparence_reglage(n, 0)) { chaine_ajouter(c, " police « "); chaine_ajouter(c, apparence_reglage(n, 0)); chaine_ajouter(c, " »"); }
        if (apparence_reglage(n, 1)) { chaine_ajouter(c, " signature « "); chaine_ajouter(c, apparence_reglage(n, 1)); chaine_ajouter(c, " »"); }
        if (n->texte) { chaine_ajouter(c, " « "); chaine_ajouter(c, n->texte); chaine_ajouter(c, " »"); }
        chaine_ajouter(c, ")");
        return;
    }
    case P_AFFICHAGE:
        chaine_ajouter(c, n->forme ? "(afficher-sans-ligne" : "(afficher");
        for (size_t i = 0; i < n->nb_enfants; i++) {
            chaine_ajouter(c, " ");
            decrire(n->enfants[i], c);
        }
        chaine_ajouter(c, ")");
        return;
    case P_REMARQUE:
        chaine_ajouter(c, "(remarque «");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "»)");
        return;
    case P_EXPRESSION:
        chaine_ajouter(c, "(évaluer ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_BOOLEEN:
        chaine_ajouter(c, n->texte);
        return;
    case N_COMPARAISON: {
        static const struct { char op; const char *nom; } R[] = {
            {'=', "="}, {'!', "≠"}, {'<', "<"}, {'>', ">"}, {'l', "≤"}, {'g', "≥"},
            {'P', "positif"}, {'N', "négatif"}, {'0', "nul"}, {'V', "vrai"}, {'F', "faux"}, {'A', "absent"}, {'R', "présent"}, {'p', "parmi"},
            {'c', "contient"}, {'d', "commence-par"}, {'f', "finit-par"}
        };
        const char *nom = "?";
        for (size_t k = 0; k < sizeof R / sizeof *R; k++) if (R[k].op == n->op) nom = R[k].nom;
        if (n->negation) chaine_ajouter(c, "(non ");
        chaine_ajouter(c, "(");
        chaine_ajouter(c, nom);
        for (size_t k = 0; k < n->nb_enfants; k++) {
            chaine_ajouter(c, " ");
            decrire(n->enfants[k], c);
        }
        chaine_ajouter(c, ")");
        if (n->negation) chaine_ajouter(c, ")");
        return;
    }
    case N_LOGIQUE:
        chaine_ajouter(c, n->op == 'e' ? "(et " : "(ou ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_BLOC:
        chaine_ajouter(c, "(bloc");
        for (size_t k = 0; k < n->nb_enfants; k++) {
            chaine_ajouter(c, " ");
            decrire(n->enfants[k], c);
        }
        chaine_ajouter(c, ")");
        return;
    case N_SUJET:
        chaine_ajouter(c, "(sujet)");
        return;
    case N_INTERVALLE:
        chaine_ajouter(c, "(entre ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case P_SORTIR:
        chaine_ajouter(c, "(sortir)");
        return;
    case P_PASSER:
        chaine_ajouter(c, "(passer)");
        return;
    case P_TANT_QUE:
    case P_REPETER:
    case P_SELON:
    case N_CAS:
        chaine_ajouter(c, n->type == P_TANT_QUE ? "(tant-que" : n->type == P_REPETER ? "(répéter"
                        : n->type == P_SELON ? "(selon" : n->forme ? "(autrement" : "(cas");
        for (size_t k = 0; k < n->nb_enfants; k++) {
            chaine_ajouter(c, " ");
            decrire(n->enfants[k], c);
        }
        chaine_ajouter(c, ")");
        return;
    case P_POUR_CHAQUE:
        chaine_ajouter(c, "(pour-chaque [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        for (size_t k = 0; k < n->nb_enfants; k++) {
            chaine_ajouter(c, " ");
            decrire(n->enfants[k], c);
        }
        chaine_ajouter(c, ")");
        return;
    case N_DATE:
        chaine_ajouter(c, "(date ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, ")");
        return;
    case N_AUJOURDHUI:
        chaine_ajouter(c, "aujourd'hui");
        return;
    case N_DUREE:
        chaine_ajouter(c, "(durée ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, ")");
        return;
    case N_CONVERSION:
        chaine_ajouter(c, "(en ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        chaine_ajouter(c, n->texte2);
        chaine_ajouter(c, ")");
        return;
    case N_COLONNE:
        chaine_ajouter(c, "(colonne ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case P_POUR_TABLEAU:
        chaine_ajouter(c, "(pour-chaque-ligne [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case P_EXEMPLE:
        chaine_ajouter(c, "(exemple ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_ENSEMBLE:
        chaine_ajouter(c, n->forme == 1 ? "(liste" : "(ensemble");
        for (size_t k = 0; k < n->nb_enfants; k++) { chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case N_AJOUT:
        chaine_ajouter(c, n->op == 'g' ? "(gagne " : "(perd ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_TAILLE:
        chaine_ajouter(c, "(nombre-de ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_REMPLACER:
        chaine_ajouter(c, "(remplacer ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[2], c);
        chaine_ajouter(c, ")");
        return;
    case N_MOTS:
        chaine_ajouter(c, n->forme ? "(nombre-mots " : "(mots ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_PORTS:
        chaine_ajouter(c, "(ports-série)");
        return;
    case N_PORT_SERIE:
        chaine_ajouter(c, "(port-série ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[2], c);
        chaine_ajouter(c, ")");
        return;
    case N_SANS:
        chaine_ajouter(c, "(sans ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_JOINDRE:
        chaine_ajouter(c, "(joindre ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_HEURE:
        chaine_ajouter(c, "(heure ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, ")");
        return;
    case N_MAINTENANT:
        chaine_ajouter(c, "maintenant");
        return;
    case N_ECART:
        chaine_ajouter(c, "(écart-");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_HASARD:
        chaine_ajouter(c, n->forme ? "(hasard-parmi " : "(hasard ");
        for (size_t k = 0; k < n->nb_enfants; k++) { if (k) chaine_ajouter(c, " "); decrire(n->enfants[k], c); }
        chaine_ajouter(c, ")");
        return;
    case N_RESTE:
        chaine_ajouter(c, "(reste ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_ARRONDI:
        chaine_ajouter(c, n->op == 'b' ? "(arrondi-bas " : n->op == 'h' ? "(arrondi-haut " : n->op == 'e' ? "(arrondi-pair " : "(arrondi ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_ABSENT:
        chaine_ajouter(c, "absent");
        return;
    case N_FICHIER:
        chaine_ajouter(c, "(fichier ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_CONSERVER:
    case P_SUPPRIMER:
        chaine_ajouter(c, n->type == P_CONSERVER ? "(conserver " : n->entier == 2 ? "(rétablir "
                          : n->entier == 1 ? "(supprimer-définitivement " : "(supprimer ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_GAGNER:   /* (gagner [genres] [o] [baroque]) (§ 16.13) */
        chaine_ajouter(c, n->forme ? "(perdre [" : "(gagner [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_CADRE:
        chaine_ajouter(c, "(sur ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, n->forme == 1 ? " gauche " : n->forme == 2 ? " droite " : " ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_REPONSE:
        chaine_ajouter(c, "(réponse ");
        chaine_ajouter(c, n->texte2);
        chaine_ajouter(c, " ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_SAUVEGARDER:
    case P_RESTAURER:
        chaine_ajouter(c, n->type == P_SAUVEGARDER ? (n->entier ? "(sauvegarder-par-jour " : "(sauvegarder ")
                                                   : n->entier ? "(vérifier-sauvegarde " : "(restaurer ");
        decrire(n->enfants[0], c);
        if (n->nb_enfants > 1) { chaine_ajouter(c, " "); decrire(n->enfants[1], c); }
        chaine_ajouter(c, ")");
        return;
    case P_BASE_CHIFFREE:
        chaine_ajouter(c, "(base chiffrée)");
        return;
    case P_PASSER_LANGUE:   /* (passer-langue allemand) (3.128) */
        chaine_ajouter(c, "(passer-langue ");
        chaine_ajouter(c, langue_nom(n->langues[0]));
        chaine_ajouter(c, ")");
        return;
    case N_LANGUE_APPLICATION:   /* 3.128 */
        chaine_ajouter(c, "(langue-application)");
        return;
    case N_PORTEE_LANGUE:   /* (dans-la-langue allemand (ouvrir …)), (dans-la-langue [x] (courriel …)) (3.158) */
        chaine_ajouter(c, "(dans-la-langue ");
        if (n->forme == 0) chaine_ajouter(c, langue_nom(n->langues[0]));
        else decrire(n->enfants[1], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_LANGUES:   /* (langues anglais français allemand) */
        chaine_ajouter(c, "(langues");
        for (int k = 0; k < n->nb_langues; k++) { chaine_ajouter(c, " "); chaine_ajouter(c, langue_nom(n->langues[k])); }
        chaine_ajouter(c, ")");
        return;
    case P_TRADUCTION:   /* (traduction allemand «Facture» «Rechnung») (3.133) */
        chaine_ajouter(c, "(traduction ");
        chaine_ajouter(c, langue_nom(n->langues[0]));
        chaine_ajouter(c, " «");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "» «");
        chaine_ajouter(c, n->texte2);
        chaine_ajouter(c, "»)");
        return;
    case P_CATALOGUE:   /* (traductions «traductions.csv») (3.133) : le nom tel qu'écrit, pas le chemin */
        chaine_ajouter(c, "(traductions «");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "»)");
        return;
    case P_ADJECTIF:   /* 3.28 */
        chaine_ajouter(c, "(adjectif [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] « ");
        chaine_ajouter(c, n->texte2);
        chaine_ajouter(c, " » ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_ADJECTIF:
        chaine_ajouter(c, n->negation ? "(n'est-pas « " : "(est « ");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, " »");
        if (n->forme == 1) { chaine_ajouter(c, " "); decrire(n->enfants[0], c); }
        chaine_ajouter(c, ")");
        return;
    case P_CONNEXION:
        chaine_ajouter(c, "(connexion)");
        return;
    case P_ANNULABLE:   /* (annulable [du montage]) (3.67) */
        chaine_ajouter(c, "(annulable [");
        chaine_ajouter(c, n->texte ? n->texte : "");
        chaine_ajouter(c, "])");
        return;
    case P_CHANGER_MDP:
        chaine_ajouter(c, "(changer le mot de passe ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case P_ENREGISTRER:
        if (n->forme == 1) {   /* « Enregistrer le salarié de l'écran. » (3.25) */
            chaine_ajouter(c, "(enregistrer-objet ");
            decrire(n->enfants[0], c);
            chaine_ajouter(c, ")");
            return;
        }
        chaine_ajouter(c, "(enregistrer ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_CHAMP_DONT:
        chaine_ajouter(c, "(champ-dont [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "])");
        return;
    case P_EXPORTER:
        chaine_ajouter(c, "(exporter ");
        decrire(n->enfants[0], c);
        if (n->enfants[0]->texte3) {
            chaine_ajouter(c, " (avec");
            for (const char *q = n->enfants[0]->texte3; *q;) {
                const char *fin = strchr(q, '\x1e');
                if (!fin) fin = q + strlen(q);
                const char *sep = memchr(q, '\x1d', (size_t)(fin - q));
                chaine_ajouter(c, " [");
                for (const char *p = sep ? sep + 1 : q; p < fin; p++) {
                    char x[2] = { *p == '\x1f' ? '.' : *p, 0 };
                    chaine_ajouter(c, x);
                }
                chaine_ajouter(c, "]");
                q = *fin ? fin + 1 : fin;
            }
            chaine_ajouter(c, ")");
        }
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_CHERCHER:
        if (n->forme >= 3 && n->forme <= 6) {   /* (somme-conservés [prix] des [pupitre] …), moyenne, plus-grand… (§ 16.4) */
            static const char *const A[] = { "(somme", "(moyenne", "(plus-grand", "(plus-petit" };
            chaine_ajouter(c, A[n->forme - 3]);
            chaine_ajouter(c, n->negation ? "-supprimés [" : "-conservés [");
            chaine_ajouter(c, n->texte2);
            chaine_ajouter(c, "] des ");
        }
        chaine_ajouter(c, n->forme >= 3 && n->forme <= 6 ? "[" : n->forme == 1 || n->forme == 7 ? (n->negation ? "(le-supprimé [" : "(le-conservé [")
                          : n->forme == 2 ? (n->negation ? "(nombre-supprimés [" : "(nombre-conservés [")
                          : n->negation ? "(supprimés [" : "(conservés [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        if (n->op == 'M') {   /* éléments d'un champ multiple (§ 16.13) */
            chaine_ajouter(c, " (parmi [");
            chaine_ajouter(c, n->texte3);
            chaine_ajouter(c, "] ");
            decrire(n->enfants[n->nb_enfants - 1], c);
            chaine_ajouter(c, ")");
        }
        if (n->op == 'I') {   /* relation inverse : l'objet en dernier enfant (§ 16.10) */
            chaine_ajouter(c, " (de ");
            decrire(n->enfants[n->nb_enfants - 1], c);
            chaine_ajouter(c, ")");
        }
        if (n->nb_enfants > (n->op == 'I' || n->op == 'M' ? 1u : 0u)) {
            chaine_ajouter(c, " (dont ");
            decrire(n->enfants[0], c);
            chaine_ajouter(c, ")");
        }
        if (n->forme == 7) {   /* « au plus grand solde » */
            chaine_ajouter(c, n->entier ? " (au-plus-grand [" : " (au-plus-petit [");
            chaine_ajouter(c, n->texte2);
            chaine_ajouter(c, "])");
        } else if (n->texte2 && (n->forme < 3 || n->forme > 6)) {
            chaine_ajouter(c, " (par [");
            chaine_ajouter(c, n->texte2);
            chaine_ajouter(c, n->entier ? "] décroissant)" : "])");
        }
        chaine_ajouter(c, ")");
        return;
    case P_POUR_CONSERVE:
        chaine_ajouter(c, "(pour-chaque-conservé [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_CHAMP:
        chaine_ajouter(c, "(champ [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case N_NOUVEAU:
        chaine_ajouter(c, n->op == 'S' ? "(nouveau-saisi [" : "(nouveau [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        for (size_t k = 0; k < n->nb_enfants; k++) {
            chaine_ajouter(c, " ");
            decrire(n->enfants[k], c);
        }
        chaine_ajouter(c, ")");
        return;
    case N_INIT:
        chaine_ajouter(c, "([");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_CLASSE:
    case P_APTITUDE:
        chaine_ajouter(c, n->type == P_APTITUDE ? "(aptitude [" : (n->forme & 32) ? "(entité [" : "(classe [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        if (n->texte3) {
            chaine_ajouter(c, " (pluriel ");
            chaine_ajouter(c, n->texte3);
            chaine_ajouter(c, ")");
        }
        if (n->type == P_CLASSE && n->texte2) {
            chaine_ajouter(c, " (est [");
            chaine_ajouter(c, n->texte2);
            chaine_ajouter(c, "])");
        }
        for (size_t k = 0; k < n->nb_enfants; k++) {
            const Noeud *ch = n->enfants[k];
            chaine_ajouter(c, " ");
            if (ch->type == N_NOM && ch->texte2) {   /* champ typé : [nom : texte], [licence : texte unique] */
                chaine_ajouter(c, "[");
                chaine_ajouter(c, ch->texte);
                chaine_ajouter(c, " : ");
                chaine_ajouter(c, ch->texte2);
                if (ch->op == 'U') chaine_ajouter(c, " unique");
                if (ch->entier & 1) chaine_ajouter(c, " facultatif");
                if (ch->entier & 2) chaine_ajouter(c, " disparaît-avec");
                if (ch->forme == 3) {   /* champ multiple : [genres : des genre] */
                    chaine_ajouter(c, " multiple");
                    if (ch->texte3) { chaine_ajouter(c, " singulier "); chaine_ajouter(c, ch->texte3); }
                }
                if (ch->nb_enfants) { chaine_ajouter(c, " départ "); decrire(ch->enfants[0], c); }
                chaine_ajouter(c, "]");
            } else {
                decrire(ch, c);
            }
        }
        chaine_ajouter(c, ")");
        return;
    case P_MODIF_CHAMP:
        chaine_ajouter(c, "(modifier-champ [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case N_APPEL:
    case P_APPEL:
        chaine_ajouter(c, n->type == N_APPEL ? "(appel [" : "(action-appel [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "]");
        for (size_t k = 0; k < n->nb_enfants; k++) {
            chaine_ajouter(c, " ");
            decrire(n->enfants[k], c);
        }
        if (n->texte2) { chaine_ajouter(c, " (comme ["); chaine_ajouter(c, n->texte2); chaine_ajouter(c, "])"); }
        chaine_ajouter(c, ")");
        return;
    case P_CALCUL:
    case P_ACTION:
        chaine_ajouter(c, n->type == P_CALCUL ? "(calcul [" : "(action [");
        chaine_ajouter(c, n->texte);
        chaine_ajouter(c, "] (");
        for (size_t k = 0; k < n->enfants[0]->nb_enfants; k++) {
            if (k) chaine_ajouter(c, " ");
            decrire(n->enfants[0]->enfants[k], c);
        }
        chaine_ajouter(c, ") ");
        decrire(n->enfants[1], c);
        chaine_ajouter(c, ")");
        return;
    case P_RENDRE:
        chaine_ajouter(c, "(rendre ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, ")");
        return;
    case P_SI:
        chaine_ajouter(c, "(si ");
        decrire(n->enfants[0], c);
        chaine_ajouter(c, " ");
        decrire(n->enfants[1], c);
        if (n->nb_enfants > 2) {
            chaine_ajouter(c, " (sinon ");
            decrire(n->enfants[2], c);
            chaine_ajouter(c, ")");
        }
        chaine_ajouter(c, ")");
        return;
    }
}

char *echeance_phrase(int forme, int minute, int valeur, int cle) {
    static const char *const JOURS[] = { "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi", "dimanche" };
    char heure[16];
    if (minute >= 0) snprintf(heure, sizeof heure, cle ? "%02d:%02d" : "%d:%02d", minute / 60, minute % 60);
    else heure[0] = '\0';
    const char *c = cle ? "c" : "C", *t = cle ? "t" : "T";
    switch (forme) {
    case 1: return grym_formater("%shaque jour à %s", c, heure);
    case 2: return grym_formater("%shaque jour ouvrable à %s", c, heure);
    case 3: return grym_formater("%shaque %s à %s", c, valeur >= 1 && valeur <= 7 ? JOURS[valeur - 1] : "?", heure);
    case 4: return grym_formater("%shaque heure", c);
    case 5: return valeur == 1 ? grym_formater("%soutes les minutes", t) : grym_formater("%soutes les %d minutes", t, valeur);
    case 6: return grym_formater("%soutes les %d heures", t, valeur);
    case 7: return grym_formater("%se %d%s de chaque mois à %s", cle ? "l" : "L", valeur, valeur == 1 ? "er" : "", heure);
    default: return grym_dupliquer("?");
    }
}

char *echeance_dossier_normal(const char *ecrit) {
    while (ecrit[0] == '.' && ecrit[1] == '/' && ecrit[2]) ecrit += 2;
    size_t l = strlen(ecrit);
    while (l > 1 && ecrit[l - 1] == '/') l--;
    return grym_formater("%.*s", (int)l, ecrit);
}

char *echeance_phrase_arrivee(const char *dossier, int cle) {
    return grym_formater("%cuand un fichier arrive dans « %s »", cle ? 'q' : 'Q', dossier);
}

char *echeance_phrase_courriel(const char *messagerie, int cle) {
    return grym_formater("%cuand un courriel arrive dans la messagerie %s", cle ? 'q' : 'Q', messagerie);
}

char *noeud_decrire(const Noeud *n) {
    Chaine c = {0};
    decrire(n, &c);
    return chaine_rendre(&c);
}
