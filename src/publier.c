/* GrymoiR : « grym publier » (3.57, grammaire § 24.5 à 24.8). Voir publier.h.
 *
 * Le parcours, de proche en proche : l'écran du site d'abord ; chaque écran se photographie avec la vraie machine (3.56,
 * § 24.4), base en lecture seule ; ses boutons « Ouvrir l'écran X. » ajoutent X à la file (un ensemble « déjà vu » arrête
 * les boucles), ses lignes dont le choix ouvre la fiche ajoutent leur objet à l'ensemble des objets publiés. Puis la page de
 * chaque objet, sa fiche : ses liens mènent à la page d'un objet publié, sinon restent du texte ; une fiche n'ajoute jamais
 * d'objet (rien ne fuit de lien en lien). Les adresses ne dépendent que du programme et des identifiants ; les pages, que
 * de la base et du jour (« aujourd'hui », fixé une fois au départ).
 *
 * 3.58 (§ 24.9) : les fichiers que les pages montrent (images, sons, fichiers des fiches, l'image d'un écran, le logo, la
 * signature, la police) sont copiés une fois chacun sous fichiers/<empreinte>.<extension>, l'empreinte étant le SHA-256 de
 * leur contenu ; la feuille d'un écran en position libre s'écrit à côté de sa page (index.css, ecran/<nom>.css) ; une page
 * qui a lu le jour dit « Publié le … » en pied. Tout se calcule en mémoire d'abord : le dossier ne naît qu'une fois le site
 * entier fait, si rien n'a été refusé.
 */
#include "publier.h"
#include "arbre.h"
#include "chemins.h"
#include "compilateur.h"
#include "date.h"
#include "echeances.h"
#include "empreinte.h"
#include "serveur.h"
#include "site.h"
#include "texte.h"
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct { char *entite; long id; } ObjetPublie;
typedef struct { char *adresse; unsigned char *octets; size_t taille; } Ecrit;   /* un fichier du site, en mémoire */
typedef struct { char empreinte[65]; size_t ecrit; } Copie;   /* un fichier copié : son empreinte, son rang dans les écrits */

typedef struct {
    const Programme *p;
    const char *accueil;
    const char *ecran;            /* l'écran photographié ; NULL pendant une fiche */
    int profondeur;               /* 0 : la page est à la racine (index.html) ; 1 : dans un sous-dossier */
    char **ecrans; size_t nb_ecrans;   /* la file des écrans, dans l'ordre de découverte ; « déjà vu » */
    ObjetPublie *objets; size_t nb_objets, nb_tries;   /* triés et sans doublon jusqu'à nb_tries */
    long *cibles; char **cibles_entites; size_t nb_cibles;   /* l'objet de chaque élément de la fiche en cours */
    char *provisoire;             /* « dossier.provisoire » */
    char **ecrits; size_t nb_ecrits;   /* les fichiers écrits, relatifs au provisoire, pour tout défaire */
    char **dossiers; size_t nb_dossiers;
    long limite;
    Ecrit *site; size_t nb_site;  /* 3.58 : les pages et les fichiers, en mémoire jusqu'à l'écriture */
    Copie *copies; size_t nb_copies;
    const char *page;             /* l'adresse de la page en cours (sa feuille des places en dépend) */
    long jour;                    /* « aujourd'hui », fixé une fois */
    Machine *machine;             /* la machine de la page en cours ; le jour qu'elle a lu dit « Publié le » */
    unsigned long lus_avant;      /* le compte de machine_aujourdhui_lus avant la page */
    int lus_porte;                /* les déclarations ont lu le jour (une fiche : avant sa page) */
} Publication;

static void *agrandir(void *t, size_t n, size_t taille) {
    void *r = realloc(t, (n + 1) * taille);
    if (!r) abort();
    return r;
}

/* ---- Les adresses (§ 24.7) ---- */

static char *adresse_ecran(const Publication *P, const char *ecran) {
    if (strcmp(ecran, P->accueil) == 0) return grym_dupliquer("index.html");
    char *n = site_nom_de_fichier(ecran, 1), *a = grym_formater("ecran/%s.html", n);
    free(n);
    return a;
}

static char *adresse_objet(const char *entite, long id) {
    char *n = site_nom_de_fichier(entite, 0), *a = grym_formater("%s/%ld.html", n, id);
    free(n);
    return a;
}

/* Une adresse vue de la page en cours : relative, pour un dossier ouvert depuis le disque ou déposé dans un sous-dossier. */
static char *relative(const Publication *P, char *adresse) {
    if (!P->profondeur) return adresse;
    char *r = grym_formater("../%s", adresse);
    free(adresse);
    return r;
}

/* ---- Les objets publiés ---- */

static int comparer_objets(const void *a, const void *b) {
    const ObjetPublie *x = a, *y = b;
    const int c = strcmp(x->entite, y->entite);
    return c ? c : x->id < y->id ? -1 : x->id > y->id;
}

static void ranger_objets(Publication *P) {
    if (P->nb_objets > 1) qsort(P->objets, P->nb_objets, sizeof *P->objets, comparer_objets);
    size_t n = 0;
    for (size_t k = 0; k < P->nb_objets; k++) {
        if (n && comparer_objets(&P->objets[n - 1], &P->objets[k]) == 0) { free(P->objets[k].entite); continue; }
        P->objets[n++] = P->objets[k];
    }
    P->nb_objets = P->nb_tries = n;
}

static int objet_publie(void *contexte, const char *entite, long id) {
    const Publication *P = contexte;
    const ObjetPublie cle = { (char *)entite, id };
    return P->nb_tries && bsearch(&cle, P->objets, P->nb_tries, sizeof *P->objets, comparer_objets) != NULL;
}

/* ---- Les rappels de la page fixe (serveur.h, OptionsPage) ---- */

/* Un fichier du site, gardé en mémoire (une copie des octets) ; une adresse déjà gardée ne l'est pas deux fois. */
static void garder(Publication *P, const char *adresse, const unsigned char *octets, size_t taille) {
    for (size_t k = 0; k < P->nb_site; k++) if (strcmp(P->site[k].adresse, adresse) == 0) return;
    P->site = agrandir(P->site, P->nb_site, sizeof *P->site);
    P->site[P->nb_site].adresse = grym_dupliquer(adresse);
    P->site[P->nb_site].octets = grym_allouer(taille ? taille : 1);
    if (taille) memcpy(P->site[P->nb_site].octets, octets, taille);
    P->site[P->nb_site].taille = taille;
    P->nb_site++;
}

/* L'extension d'un fichier copié (3.58) : celle de son type reconnu (image, son, police, feuille) ; pour un autre fichier,
 * celle de son nom si c'est celle d'un document courant, sans contenu actif ; sinon aucune : un hébergeur ne servira jamais
 * comme une page (.html, .svg, .js, .php…) un fichier venu d'un champ. Les lettres en minuscules. */
static char *extension(const char *type, const char *nom) {
    static const char *const TYPES[][2] = {
        {"image/png", "png"}, {"image/jpeg", "jpg"}, {"image/gif", "gif"}, {"image/webp", "webp"}, {"image/svg+xml", "svg"},
        {"audio/wav", "wav"}, {"audio/mpeg", "mp3"}, {"audio/aac", "aac"}, {"audio/mp4", "m4a"}, {"audio/ogg", "ogg"},
        {"audio/webm", "webm"}, {"audio/flac", "flac"}, {"font/ttf", "ttf"}, {"font/otf", "otf"}, {"text/css", "css"} };
    static const char *const DOCUMENTS[] = {
        "pdf", "txt", "csv", "tsv", "rtf", "odt", "ods", "odp", "odg", "doc", "docx", "xls", "xlsx", "ppt", "pptx", "zip",
        "epub", "ics", "vcf", "gpx", "jpg", "jpeg", "png", "gif", "webp", "mp3", "wav", "ogg", "flac", "m4a", "mp4", "mov" };
    if (type) {
        for (size_t k = 0; k < sizeof TYPES / sizeof *TYPES; k++) if (strcmp(type, TYPES[k][0]) == 0) return grym_dupliquer(TYPES[k][1]);
        return NULL;
    }
    const char *point = nom ? strrchr(nom, '.') : NULL;
    if (!point || strchr(point, '/') || strchr(point, '\\')) return NULL;
    char e[9];
    size_t n = 0;
    for (const char *c = point + 1; *c; c++) {
        if (n == 8 || !((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))) return NULL;
        e[n++] = (char)(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
    }
    e[n] = 0;
    for (size_t k = 0; n && k < sizeof DOCUMENTS / sizeof *DOCUMENTS; k++) if (strcmp(e, DOCUMENTS[k]) == 0) return grym_dupliquer(e);
    return NULL;
}

/* « fichiers/<empreinte>.<extension> » : le fichier copié de ce contenu, gardé une fois ; un même contenu montré deux fois
 * (deux objets, deux écrans) garde l'adresse de sa première copie. À libérer. */
static char *copier_fichier(Publication *P, const unsigned char *octets, size_t taille, const char *type, const char *nom) {
    unsigned char h[32];
    char hex[65];
    sha256(octets, taille, h);
    for (size_t k = 0; k < 32; k++) snprintf(hex + 2 * k, 3, "%02x", h[k]);
    for (size_t k = 0; k < P->nb_copies; k++)
        if (memcmp(P->copies[k].empreinte, hex, 64) == 0) return grym_dupliquer(P->site[P->copies[k].ecrit].adresse);
    char *e = extension(type, nom);
    char *adresse = e ? grym_formater("fichiers/%s.%s", hex, e) : grym_formater("fichiers/%s", hex);
    free(e);
    garder(P, adresse, octets, taille);
    P->copies = agrandir(P->copies, P->nb_copies, sizeof *P->copies);
    memcpy(P->copies[P->nb_copies].empreinte, hex, 65);
    P->copies[P->nb_copies].ecrit = P->nb_site - 1;
    P->nb_copies++;
    return adresse;
}

/* Une image SVG n'est jamais un fichier du site : servie seule par un hébergeur, elle joue ses scripts comme une page,
 * dans le domaine du site (une signature, un logo calculé lus dans la base viennent d'un utilisateur). Mise dans la page
 * elle-même (data:), elle n'est plus qu'une image, où aucun navigateur ne joue de script (3.58). À libérer. */
static char *dans_la_page(const unsigned char *o, size_t n) {
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const char debut[] = "data:image/svg+xml;base64,";
    char *r = grym_allouer(sizeof debut + (n + 2) / 3 * 4);
    char *p = r + sizeof debut - 1;
    memcpy(r, debut, sizeof debut - 1);
    for (size_t k = 0; k < n; k += 3) {
        const unsigned long v = (unsigned long)o[k] << 16 | (k + 1 < n ? (unsigned long)o[k + 1] << 8 : 0)
                                | (k + 2 < n ? o[k + 2] : 0);
        *p++ = T[v >> 18 & 63];
        *p++ = T[v >> 12 & 63];
        *p++ = k + 1 < n ? T[v >> 6 & 63] : '=';
        *p++ = k + 2 < n ? T[v & 63] : '=';
    }
    *p = 0;
    return r;
}

static char *pub_fichier(void *contexte, const char *quoi, size_t element, const unsigned char *octets, size_t taille,
                         const char *type, const char *nom) {
    (void)element;
    Publication *P = contexte;
    if (strcmp(quoi, "style.css") == 0) return relative(P, grym_dupliquer("style.css"));
    if (!octets) return NULL;
    if (strcmp(quoi, "places") == 0) {   /* la feuille des places, à côté de sa page : index.css, ecran/<nom>.css */
        const char *page = P->page ? P->page : "index.html";
        const size_t l = strlen(page);
        char *a = l > 5 && strcmp(page + l - 5, ".html") == 0 ? grym_formater("%.*s.css", (int)(l - 5), page)
                                                                : grym_formater("%s.css", page);
        garder(P, a, octets, taille);
        return relative(P, a);
    }
    if (type && strcmp(type, "image/svg+xml") == 0) return dans_la_page(octets, taille);
    char *a = copier_fichier(P, octets, taille, type, nom);
    return strcmp(quoi, "police") == 0 ? a : relative(P, a);   /* la police : nommée par style.css, à la racine */
}

/* « Publié le 29.11.2026 » : seulement si la page a lu le jour (ce qu'elle montre change d'un jour à l'autre). */
static char *pub_pied(void *contexte) {
    const Publication *P = contexte;
    if (!P->machine || !P->jour || !(P->lus_porte || machine_aujourdhui_lus(P->machine) > P->lus_avant)) return NULL;
    char *j = date_suisse(P->jour), *r = grym_formater("Publié le %s", j);
    free(j);
    return r;
}

static char *pub_bouton(void *contexte, size_t element, const ElementEcran *bouton) {
    Publication *P = contexte;
    if (!P->ecran) {   /* une fiche : un lien vers la page de l'objet désigné */
        if (element >= P->nb_cibles || !P->cibles[element]) return NULL;
        return relative(P, adresse_objet(P->cibles_entites[element], P->cibles[element]));
    }
    const char *cible = bouton->texte ? site_cible_bouton(P->p, P->ecran, bouton->texte) : NULL;
    if (!cible) return NULL;   /* « Fermer l'écran. » : omis */
    int vu = 0;
    for (size_t k = 0; k < P->nb_ecrans && !vu; k++) vu = strcmp(P->ecrans[k], cible) == 0;
    if (!vu) {
        P->ecrans = agrandir(P->ecrans, P->nb_ecrans, sizeof *P->ecrans);
        P->ecrans[P->nb_ecrans++] = grym_dupliquer(cible);
    }
    return relative(P, adresse_ecran(P, cible));
}

static char *pub_ligne(void *contexte, size_t element, size_t ligne, long id, const char *entite) {
    (void)element; (void)ligne;
    Publication *P = contexte;
    if (!P->ecran || !entite || !*entite || id <= 0 || !site_ouvre_fiche(P->p, P->ecran, entite)) return NULL;
    P->objets = agrandir(P->objets, P->nb_objets, sizeof *P->objets);
    P->objets[P->nb_objets].entite = grym_dupliquer(entite);
    P->objets[P->nb_objets].id = id;
    P->nb_objets++;
    return relative(P, adresse_objet(entite, id));
}

static void pub_cibles(void *contexte, const long *ids, const char *const *entites, size_t n) {
    Publication *P = contexte;
    for (size_t k = 0; k < P->nb_cibles; k++) free(P->cibles_entites[k]);
    free(P->cibles);
    free(P->cibles_entites);
    P->cibles = grym_allouer((n ? n : 1) * sizeof *P->cibles);
    P->cibles_entites = grym_allouer((n ? n : 1) * sizeof *P->cibles_entites);
    for (size_t k = 0; k < n; k++) {
        P->cibles[k] = ids[k];
        P->cibles_entites[k] = entites[k] ? grym_dupliquer(entites[k]) : NULL;
    }
    P->nb_cibles = n;
}

static char *rien_a_recevoir(void *contexte, size_t *taille, int *interrompu) {
    (void)contexte; *taille = 0; *interrompu = 0; return NULL;
}
static void rien_a_envoyer(void *contexte, const char *donnees, size_t taille) { (void)contexte; (void)donnees; (void)taille; }

/* ---- L'écriture, dans le dossier provisoire ---- */

static int comparer_ecrits(const void *a, const void *b) {
    return strcmp(((const Ecrit *)a)->adresse, ((const Ecrit *)b)->adresse);
}

static int ecrire(Publication *P, const char *relatif, const unsigned char *contenu, size_t n, char **erreur) {
    char *plein = grym_formater("%s/%s", P->provisoire, relatif);
    const char *barre = strchr(relatif, '/');
    if (barre) {   /* un sous-dossier, créé une fois et retenu pour être défait */
        char *sous = grym_formater("%.*s", (int)(barre - relatif), relatif);
        int connu = 0;
        for (size_t k = 0; k < P->nb_dossiers && !connu; k++) connu = strcmp(P->dossiers[k], sous) == 0;
        if (!connu) {
            P->dossiers = agrandir(P->dossiers, P->nb_dossiers, sizeof *P->dossiers);
            P->dossiers[P->nb_dossiers++] = grym_dupliquer(sous);
        }
        free(sous);
    }
    FILE *f = grym_creer_dossiers(plein) == 0 ? grym_fopen(plein, "wb") : NULL;
    int ok = f && (n == 0 || fwrite(contenu, 1, n, f) == n);
    if (f && fclose(f) != 0) ok = 0;
    if (f || ok) {
        P->ecrits = agrandir(P->ecrits, P->nb_ecrits, sizeof *P->ecrits);
        P->ecrits[P->nb_ecrits++] = grym_dupliquer(relatif);
    }
    if (!ok) *erreur = grym_formater("Impossible d'écrire « %s ».", plein);
    free(plein);
    return ok;
}

/* Un échec : tout ce qui a été écrit s'efface, le dossier provisoire aussi ; rien ne reste qui aurait l'air d'un site. */
static void defaire(Publication *P) {
    for (size_t k = 0; k < P->nb_ecrits; k++) {
        char *c = grym_formater("%s/%s", P->provisoire, P->ecrits[k]);
        grym_supprimer(c);
        free(c);
    }
    for (size_t k = 0; k < P->nb_dossiers; k++) {
        char *c = grym_formater("%s/%s", P->provisoire, P->dossiers[k]);
        grym_supprimer_dossier(c);
        free(c);
    }
    grym_supprimer_dossier(P->provisoire);
}

/* ---- Une machine de publication ---- */

typedef struct { Machine *m; Serveur *s; Interface i; OptionsPage o; } Photographe;

static void photographe_ouvrir(Photographe *ph, Publication *P, const char *chemin, const char *base, const char *mdp, long jour) {
    Transport t = { NULL, rien_a_recevoir, rien_a_envoyer };
    const char *nom = strrchr(chemin, '/');
    ph->s = serveur_creer(0, "publication", nom ? nom + 1 : chemin, t);
    ph->o.contexte = P;
    ph->o.adresse_fichier = pub_fichier;
    ph->o.adresse_bouton = pub_bouton;
    ph->o.adresse_ligne = pub_ligne;
    ph->o.pied = pub_pied;
    ph->i = serveur_interface_publication(ph->s, &ph->o);
    ph->m = machine_creer();
    machine_interface(ph->m, &ph->i);
    machine_mode_publication(ph->m, 1);
    machine_identifiants(ph->m, serveur_identifiants);
    const char *barre = strrchr(chemin, '/');
    if (barre) {   /* les fichiers du programme partent de son dossier (§ 15.2) */
        char *dossier = grym_formater("%.*s", (int)(barre - chemin), chemin);
        machine_dossier(ph->m, *dossier ? dossier : "/");
        free(dossier);
    }
    machine_base(ph->m, base);
    if (mdp) machine_mot_de_passe_base(ph->m, mdp);
    machine_jour_fixe(ph->m, jour);
    const char **entites = NULL, **champs = NULL;
    unsigned char *montres = NULL;
    const size_t n = site_phrases(P->p, &entites, &champs, &montres);
    machine_champs_du_site(ph->m, entites, champs, montres, n);
    free(entites); free(champs); free(montres);
}

static void photographe_fermer(Photographe *ph) {
    machine_detruire(ph->m);
    serveur_fermer(ph->s);
}

static char *diagnostic_dit(const char *chemin, Diagnostic *d) {
    const char *f = d->fichier ? d->fichier : chemin;
    char *r = d->ligne ? grym_formater("%s:%d:%d : %s", f, d->ligne, d->colonne, d->message ? d->message : "")
                       : grym_formater("%s", d->message ? d->message : "");
    diagnostic_liberer(d);
    return r;
}

/* La page d'un écran : 1 et *page, ou 0 et *pourquoi. */
static int photographier(Publication *P, const char *chemin, const char *base, const char *mdp, long jour, const char *ecran,
                         char **page, char **feuille, char **pourquoi) {
    *page = NULL;
    Diagnostic d;
    compilateur_mode_publication(ecran);
    Module *b = compiler(P->p, &d);
    compilateur_mode_publication(NULL);
    if (!b) { *pourquoi = diagnostic_dit(chemin, &d); return 0; }
    Photographe ph;
    photographe_ouvrir(&ph, P, chemin, base, mdp, jour);
    Chaine sortie = {0};
    P->ecran = ecran;
    P->profondeur = strcmp(ecran, P->accueil) != 0;
    P->machine = ph.m;
    P->lus_avant = 0;
    P->lus_porte = 0;
    if (!machine_executer(ph.m, b, &sortie, &d)) *pourquoi = diagnostic_dit(chemin, &d);
    else if (!(*page = serveur_page_publiee(ph.s))) *pourquoi = grym_dupliquer("L'écran ne s'est pas montré.");
    if (*page && feuille && !*feuille) {   /* la feuille commune, une fois, à la racine ; sa police copiée */
        P->profondeur = 0;
        *feuille = serveur_feuille(ph.s, &ph.o);
    }
    P->machine = NULL;
    P->ecran = NULL;
    free(sortie.d);
    photographe_fermer(&ph);
    module_detruire(b);
    return *page != NULL;
}

static long limite_de_pages(void) {
    const char *e = getenv("GRYM_PAGES_AU_PLUS");
    char *fin = NULL;
    const long n = e && *e ? strtol(e, &fin, 10) : 0;
    return n > 0 && fin && !*fin ? n : PUBLICATION_PAGES_AU_PLUS;
}

static char *dire_ecran(const char *nom) {
    char *n = texte_avec_sigles(nom), *r = grym_formater("l'écran %s", n);
    free(n);
    return r;
}

/* Le dossier demandé : absent, ou un dossier vide (jamais un lien, jamais un fichier) ; le provisoire, absent. */
static int dossier_libre(const char *dossier, const char *provisoire, char **erreur) {
    EntreeDossier e;
    if (grym_etat_fichier(dossier, &e)) {
        if (e.sorte == ENTREE_LIEN) {
            *erreur = grym_formater("« %s » est un lien : la publication n'écrit que dans un vrai dossier.", dossier);
            return 0;
        }
        if (e.sorte != ENTREE_DOSSIER) {
            *erreur = grym_formater("« %s » existe et n'est pas un dossier : rien n'est écrit.", dossier);
            return 0;
        }
        EntreeDossier *l = NULL;
        size_t n = 0;
        const int lu = grym_lister_dossier(dossier, &l, &n);
        grym_liberer_dossier(l, n);
        if (!lu || n) {
            *erreur = grym_formater("Le dossier « %s » existe et n'est pas vide : la publication écrit dans un dossier neuf ou vide, "
                                    "sans rien toucher à ce qu'il contient (republier un site viendra). Choisis un autre "
                                    "dossier (--dossier).", dossier);
            return 0;
        }
    }
    if (grym_etat_fichier(provisoire, &e)) {
        *erreur = grym_formater("« %s » existe déjà (une publication interrompue ?) : supprime-le, puis publie de nouveau.",
                                provisoire);
        return 0;
    }
    return 1;
}

int publier_site(const Programme *p, const char *chemin, const char *base, const char *dossier_demande, const char *mdp,
                 size_t *pages, char **erreur) {
    *erreur = NULL;
    *pages = 0;
    char *dossier = grym_dupliquer(dossier_demande);
    for (size_t l = strlen(dossier); l > 1 && (dossier[l - 1] == '/' || dossier[l - 1] == '\\'); l--) dossier[l - 1] = 0;
    Publication P;
    memset(&P, 0, sizeof P);
    P.p = p;
    P.accueil = site_ecran(p);
    P.limite = limite_de_pages();
    P.provisoire = grym_formater("%s.provisoire", dossier);
    if (!P.accueil || !*dossier || !dossier_libre(dossier, P.provisoire, erreur)) {
        if (!*erreur) *erreur = grym_dupliquer(P.accueil ? "Aucun dossier où publier." : "Ce programme n'a pas d'écran du site.");
        free(P.provisoire);
        free(dossier);
        return 0;
    }
    /* « aujourd'hui », fixé une fois : toutes les pages disent le même jour (GRYM_HORLOGE le fixe pour les essais) */
    long jour = 0;
    {
        time_t t;
        Moment mo;
        char *e = NULL;
        if (!echeances_maintenant(&t, &e)) { *erreur = e; free(P.provisoire); free(dossier); return 0; }
        if (moment_local(t, &mo)) jour = mo.jour;
    }
    P.jour = jour;
    int ok = 1;
    char *feuille = NULL;
    P.ecrans = agrandir(NULL, 0, sizeof *P.ecrans);
    P.ecrans[P.nb_ecrans++] = grym_dupliquer(P.accueil);
    /* les écrans, de proche en proche ; les pages et leurs fichiers se gardent en mémoire (3.58) */
    for (size_t k = 0; ok && k < P.nb_ecrans; k++) {
        char *page = NULL, *pourquoi = NULL, *adresse = adresse_ecran(&P, P.ecrans[k]);
        P.page = adresse;
        if (!photographier(&P, chemin, base, mdp, jour, P.ecrans[k], &page, &feuille, &pourquoi)) {
            char *qui = dire_ecran(P.ecrans[k]);
            *erreur = grym_formater("La page « %s » (%s) ne se publie pas : %s Rien n'est écrit.", adresse, qui, pourquoi);
            free(qui);
            ok = 0;
        } else garder(&P, adresse, (const unsigned char *)page, strlen(page));
        P.page = NULL;
        free(page); free(pourquoi); free(adresse);
        ranger_objets(&P);
        if (ok && (long)(P.nb_ecrans + P.nb_objets) > P.limite) {
            *erreur = grym_formater("Le site dépasse %ld pages, la limite de la publication : rien n'est écrit. Allège ses listes "
                                    "(« dont … »), ou publie-le en plusieurs sites.", P.limite);
            ok = 0;
        }
    }
    /* la page de chaque objet publié, dans l'ordre des adresses */
    if (ok && P.nb_objets) {
        Diagnostic d;
        compilateur_mode_publication("");
        Module *b = compiler(p, &d);
        compilateur_mode_publication(NULL);
        if (!b) { *erreur = grym_formater("Le programme ne se déclare pas : %s", d.message); diagnostic_liberer(&d); ok = 0; }
        Photographe ph;
        if (ok) {
            photographe_ouvrir(&ph, &P, chemin, base, mdp, jour);
            Chaine sortie = {0};
            if (!machine_executer(ph.m, b, &sortie, &d)) {
                char *pourquoi = diagnostic_dit(chemin, &d);
                *erreur = grym_formater("Les fiches ne se publient pas : %s Rien n'est écrit.", pourquoi);
                free(pourquoi);
                ok = 0;
            }
            P.profondeur = 1;
            P.machine = ph.m;
            P.lus_porte = machine_aujourdhui_lus(ph.m) > 0;   /* les déclarations ont lu le jour : toutes les fiches le disent */
            for (size_t k = 0; ok && k < P.nb_objets; k++) {
                char *pourquoi = NULL, *page = NULL, *adresse = adresse_objet(P.objets[k].entite, P.objets[k].id);
                P.page = adresse;
                P.lus_avant = machine_aujourdhui_lus(ph.m);
                if (machine_publier_fiche(ph.m, P.objets[k].entite, P.objets[k].id, objet_publie, pub_cibles, &P, &sortie, &pourquoi)
                    && (page = serveur_page_publiee(ph.s))) garder(&P, adresse, (const unsigned char *)page, strlen(page));
                else {
                    char *e = texte_avec_sigles(P.objets[k].entite);
                    *erreur = grym_formater("La page « %s » (l'objet n° %ld, %s) ne se publie pas : %s Rien n'est écrit.", adresse,
                                            P.objets[k].id, e, pourquoi ? pourquoi : "la fiche ne s'est pas montrée.");
                    free(e);
                    ok = 0;
                }
                P.page = NULL;
                free(pourquoi); free(page); free(adresse);
            }
            P.machine = NULL;
            free(sortie.d);
            photographe_fermer(&ph);
        }
        module_detruire(b);
    }
    if (ok) {   /* la feuille commune, et le pied « Publié le » qu'elle seule met en forme (grym servir n'en a pas) */
        Chaine c = {0};
        chaine_ajouter(&c, feuille ? feuille : "");
        chaine_ajouter(&c, "footer.publie{max-width:960px;margin:0 auto;padding:8px 24px 24px;color:var(--texte-2);font-size:.875rem}\n");
        garder(&P, "style.css", (const unsigned char *)c.d, c.n);
        free(c.d);
        static const char MARQUE[] = "Ce dossier est un site publié par GrymoiR (grym publier) : chaque publication le remplace en "
                                     "entier ; ce qui s'y ajoute à la main se perdra.\n";
        garder(&P, ".grym-site", (const unsigned char *)MARQUE, sizeof MARQUE - 1);
    }
    /* tout est fait, rien n'est refusé : le dossier provisoire naît, les fichiers s'y écrivent dans l'ordre des adresses */
    int ok_creation = 0;
    if (ok) {
        if (P.nb_site > 1) qsort(P.site, P.nb_site, sizeof *P.site, comparer_ecrits);
        char *cree = grym_formater("%s/", P.provisoire);
        ok_creation = grym_creer_dossiers(cree) == 0;
        free(cree);
        ok = ok_creation;
        if (!ok) *erreur = grym_formater("Impossible de créer « %s ».", P.provisoire);
        for (size_t k = 0; ok && k < P.nb_site; k++) ok = ecrire(&P, P.site[k].adresse, P.site[k].octets, P.site[k].taille, erreur);
    }
    if (ok) {   /* tout est écrit : le provisoire prend la place du dossier demandé (vide, ou absent) */
        EntreeDossier e;
        if (grym_etat_fichier(dossier, &e) && grym_supprimer_dossier(dossier) != 0) {
            *erreur = grym_formater("Le dossier « %s » ne se remplace pas : rien n'est écrit.", dossier);
            ok = 0;
        } else if (grym_renommer(P.provisoire, dossier) != 0) {
            *erreur = grym_formater("« %s » ne se renomme pas en « %s » : rien n'est écrit.", P.provisoire, dossier);
            ok = 0;
        }
    }
    if (!ok && ok_creation) defaire(&P);
    *pages = P.nb_ecrans + P.nb_objets;
    free(feuille);
    for (size_t k = 0; k < P.nb_ecrans; k++) free(P.ecrans[k]);
    free(P.ecrans);
    for (size_t k = 0; k < P.nb_objets; k++) free(P.objets[k].entite);
    free(P.objets);
    for (size_t k = 0; k < P.nb_cibles; k++) free(P.cibles_entites[k]);
    free(P.cibles);
    free(P.cibles_entites);
    for (size_t k = 0; k < P.nb_ecrits; k++) free(P.ecrits[k]);
    free(P.ecrits);
    for (size_t k = 0; k < P.nb_dossiers; k++) free(P.dossiers[k]);
    free(P.dossiers);
    for (size_t k = 0; k < P.nb_site; k++) { free(P.site[k].adresse); free(P.site[k].octets); }
    free(P.site);
    free(P.copies);
    free(P.provisoire);
    free(dossier);
    return ok;
}
