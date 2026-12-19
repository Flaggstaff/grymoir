#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
/* Tests du serveur local (docs/v2.md, § 5 et § 9) : chaque requête passe par un transport scripté,
 * sans réseau. Les règles de sécurité ont chacune leur attaque. */
#include "analyseur.h"
#include "compilateur.h"
#include "json.h"
#include "serveur.h"
#include "texte.h"
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>   /* _mkdir */
#endif
/* opendir et stat : POSIX, et fournis aussi par MinGW-w64 sous Windows (copier_dossier, les sauvegardes) */
#include <dirent.h>
#include <sys/stat.h>
#include <utime.h>   /* la publication : la date d'une base remise à une valeur connue, qu'aucune écriture ne garderait */

static int total = 0, echecs = 0;

#define PORT 4242
#define JETON "0123456789abcdef0123456789abcdef"
#define HOTE "Host: 127.0.0.1:4242\r\n"
#define COOKIE "Cookie: grym_4242=" JETON "\r\n"
#define ORIGINE "Origin: http://127.0.0.1:4242\r\n"

/* Transport scripté : les requêtes dans l'ordre ; chaque réponse est gardée. */
typedef struct {
    char **requetes;
    size_t n, i;
    char *reponses[64];
    size_t nr;
} Script;

static char *recevoir(void *contexte, size_t *taille, int *interrompu) {
    Script *s = contexte;
    *interrompu = 0;
    if (s->i == s->n) return NULL;
    *taille = strlen(s->requetes[s->i]);
    return grym_dupliquer(s->requetes[s->i++]);
}

static void envoyer(void *contexte, const char *donnees, size_t taille) {
    Script *s = contexte;
    if (s->nr < 64) s->reponses[s->nr++] = grym_formater("%.*s", (int)taille, donnees);
}

static char *get(const char *cible) {
    return grym_formater("GET %s HTTP/1.1\r\n" HOTE COOKIE "\r\n", cible);
}

static char *post(const char *corps) {
    return grym_formater("POST /reponse HTTP/1.1\r\n" HOTE COOKIE ORIGINE
                         "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: %lu\r\n\r\n%s",
                         (unsigned long)strlen(corps), corps);
}

#define PART(nom, valeur) "--XyZ\r\nContent-Disposition: form-data; name=\"" nom "\"\r\n\r\n" valeur "\r\n"
#define PARTF(nom, fichier, octets) "--XyZ\r\nContent-Disposition: form-data; name=\"" nom "\"; filename=\"" fichier \
    "\"\r\nContent-Type: application/octet-stream\r\n\r\n" octets "\r\n"
#define PNG "\x89PNG\r\n\x1a\nimage"

static char *post_multi(const char *corps) {
    return grym_formater("POST /reponse HTTP/1.1\r\n" HOTE COOKIE ORIGINE
                         "Content-Type: multipart/form-data; boundary=XyZ\r\nContent-Length: %lu\r\n\r\n%s",
                         (unsigned long)strlen(corps), corps);
}

static char *evenement_multi(const char *corps) {   /* un écran avec une zone de fichier : l'envoi est en multipart */
    return grym_formater("POST /evenement HTTP/1.1\r\n" HOTE COOKIE ORIGINE
                         "Content-Type: multipart/form-data; boundary=XyZ\r\nContent-Length: %lu\r\n\r\n%s",
                         (unsigned long)strlen(corps), corps);
}

/* Encodage « application/x-www-form-urlencoded » d'une valeur. */
static char *enc(const char *v) {
    Chaine c = {0};
    char t[4];
    for (const unsigned char *p = (const unsigned char *)v; *p; p++) {
        if ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9')) { t[0] = (char)*p; t[1] = 0; }
        else if (*p == ' ') { t[0] = '+'; t[1] = 0; }
        else snprintf(t, sizeof t, "%%%02X", *p);
        chaine_ajouter(&c, t);
    }
    return chaine_rendre(&c);
}

/* Réponse à la question suivante : « c0=…&c1=… » à partir des valeurs brutes, séparées par « | ». */
static long question_suivante;
/* Le mot de passe des bases chiffrées (2.37), pour les essais ; NULL : l'oublier (la page le demande alors). */
static void mot_de_passe_essais(const char *m) {
#ifdef _WIN32
    _putenv_s("GRYM_MOT_DE_PASSE_BASE", m ? m : "");
#else
    if (m) setenv("GRYM_MOT_DE_PASSE_BASE", m, 1);
    else unsetenv("GRYM_MOT_DE_PASSE_BASE");
#endif
}
static int fichier_present(const char *nom) {
    FILE *f = fopen(nom, "rb");
    if (f) fclose(f);
    return f != NULL;
}
static char *reponse(const char *valeurs) {
    Chaine c = {0};
    char *debut = grym_formater("q=%ld", ++question_suivante);
    chaine_ajouter(&c, debut);
    free(debut);
    int k = 0;
    for (const char *p = valeurs; ; k++) {
        const char *f = strchr(p, '|');
        char *v = grym_formater("%.*s", (int)(f ? (size_t)(f - p) : strlen(p)), p);
        char *e = enc(v);
        char *morceau = grym_formater("&c%d=%s", k, e);
        chaine_ajouter(&c, morceau);
        free(morceau);
        free(e);
        free(v);
        if (!f) break;
        p = f + 1;
    }
    chaine_ajouter(&c, "&action=envoyer");
    char *corps = chaine_rendre(&c);
    char *r = post(corps);
    free(corps);
    return r;
}

static const char *dossier_des_exemples;

/* Exécute src servi par le transport scripté ; les réponses restent dans *sc. */
static const char *accueil_essai = NULL;   /* 3.66 : l'adresse d'accueil qu'un aiguilleur donnerait à la session */

static void servir(const char *src, Script *sc) {
    Transport t = { sc, recevoir, envoyer };
    Serveur *s = serveur_creer(PORT, JETON, "essai.grym", t);
    if (accueil_essai) serveur_accueil(s, accueil_essai);
    Portee *portee = portee_creer();
    Machine *m = machine_creer();
    Interface i = serveur_interface(s);
    machine_interface(m, &i);
    serveur_machine(s, m);   /* comme grym servir (3.138) */
    if (dossier_des_exemples) machine_dossier(m, dossier_des_exemples);
    Programme p;
    Diagnostic d;
    Chaine sortie = {0};
    char *erreur = NULL;
    if (!analyser(src, strlen(src), portee, 0, &p, &d)) {
        erreur = grym_formater("ANALYSE %s", d.message);
        diagnostic_liberer(&d);
    } else {
        Module *b = compiler(&p, &d);
        if (!b || !machine_executer(m, b, &sortie, &d)) {
            char *motif = b ? machine_motif_affiche(m, d.message) : grym_dupliquer(d.message);   /* comme grym servir (3.148) */
            erreur = grym_formater("Erreur, ligne %d : %s", d.ligne, motif);
            free(motif);
            diagnostic_liberer(&d);
        }
        module_detruire(b);
        programme_liberer(&p);
    }
    char *annule = erreur ? machine_annulation(m, 0) : NULL;
    serveur_terminer(s, &sortie, erreur, annule);
    free(annule);
    free(erreur);
    free(sortie.d);
    machine_detruire(m);
    portee_detruire(portee);
    serveur_fermer(s);
}

static int pages_vues, pages_avec_style;
static void verifier(int ligne, const char *quoi, const char *reponse, const char *fragment, int present);

static void liberer(Script *sc) {
    /* 3.66 : aucune page servie n'écrit de style : la politique « style-src 'self' » le ferait ignorer par le navigateur
     * (vu dans Chrome le 1er décembre 2026 : l'agenda tombait en une colonne) */
    for (size_t k = 0; k < sc->nr; k++) {
        if (!sc->reponses[k] || !strstr(sc->reponses[k], "text/html")) continue;
        pages_vues++;
        if (strstr(sc->reponses[k], " style=\"") || strstr(sc->reponses[k], "<style")) {
            pages_avec_style++;
            verifier(__LINE__, "une page servie", sc->reponses[k], " style=\"", 0);
        }
    }
    for (size_t k = 0; k < sc->n; k++) free(sc->requetes[k]);
    free(sc->requetes);
    for (size_t k = 0; k < sc->nr; k++) free(sc->reponses[k]);
}

static void verifier(int ligne, const char *quoi, const char *reponse, const char *fragment, int present) {
    total++;
    int trouve = reponse && strstr(reponse, fragment) != NULL;
    if (trouve == present) return;
    echecs++;
    printf("ÉCHEC (test ligne %d) : %s\n  %s « %s »\n  réponse : %s\n", ligne, quoi,
           present ? "attendu" : "interdit", fragment, reponse ? reponse : "(aucune)");
}

static char *lire_tout(const char *chemin) {
    FILE *f = fopen(chemin, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *d = grym_allouer((size_t)n + 1);
    d[fread(d, 1, (size_t)n, f)] = '\0';
    fclose(f);
    return d;
}

/* Un exemple du dépôt, servi du début à la fin ; la dernière réponse est la page finale. */
static void exemple(int ligne, const char *nom, Script *sc, const char *const *fragments) {
    char *chemin = grym_formater("exemples/%s", nom);
    char *src = lire_tout(chemin);
    total++;
    if (!src) { echecs++; printf("ÉCHEC (test ligne %d) : %s introuvable\n", ligne, chemin); free(chemin); return; }
    dossier_des_exemples = "exemples";
    servir(src, sc);
    dossier_des_exemples = NULL;
    const char *fin = sc->nr ? sc->reponses[sc->nr - 1] : NULL;
    verifier(ligne, nom, fin, "Application terminée.", 1);
    verifier(ligne, nom, fin, "class=\"erreur\"", 0);
    for (size_t k = 0; fragments && fragments[k]; k++) verifier(ligne, nom, fin, fragments[k], 1);
    free(src);
    free(chemin);
}


static char *evenement(const char *corps) {
    return grym_formater("POST /evenement HTTP/1.1\r\n" HOTE COOKIE ORIGINE
                         "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: %lu\r\n\r\n%s",
                         (unsigned long)strlen(corps), corps);
}

/* Les jetons de couleur du serveur sont ceux du thème de l'atelier (docs/web.md, § 2.2). */
static void verifier_jetons(void) {
    char *texte = lire_tout("src/atelier/theme/grymoir-jetons.json");
    total++;
    if (!texte) { echecs++; printf("ÉCHEC : src/atelier/theme/grymoir-jetons.json introuvable\n"); return; }
    char *erreur = NULL;
    Json *j = json_lire(texte, strlen(texte), &erreur);
    free(texte);
    if (!j) { echecs++; printf("ÉCHEC : jetons illisibles : %s\n", erreur); free(erreur); return; }
    const char *const modes[] = { "clair", "sombre" };
    for (int m = 0; m < 2; m++) {
        char *chemin = grym_formater("couleurs.%s", modes[m]);
        const Json *c = json_chemin(j, chemin);
        free(chemin);
        for (size_t k = 0; c && k < c->nb; k++) {
            const char *attendu = json_texte(c->elements[k]), *vu = serveur_jeton(m, 0, c->cles[k]);
            total++;
            if (!vu || !attendu || strcmp(vu, attendu) != 0) {
                echecs++;
                printf("ÉCHEC : jeton %s (%s) : %s dans le serveur, %s dans le thème\n", c->cles[k], modes[m],
                       vu ? vu : "absent", attendu ? attendu : "?");
            }
        }
        for (int a = 0; a < 5; a++) {
            chemin = grym_formater("accents.%s.%s", serveur_palette(a), modes[m]);
            const Json *acc = json_chemin(j, chemin);
            free(chemin);
            total++;
            if (!acc) { echecs++; printf("ÉCHEC : accent %s absent du thème\n", serveur_palette(a)); continue; }
            for (size_t k = 0; k < acc->nb; k++) {
                const char *attendu = json_texte(acc->elements[k]);
                if (!attendu) continue;   /* « contrastes » : un objet, pas une couleur */
                const char *vu = serveur_jeton(m, a, acc->cles[k]);
                total++;
                if (!vu || strcmp(vu, attendu) != 0) {
                    echecs++;
                    printf("ÉCHEC : jeton %s de %s (%s) : %s dans le serveur, %s dans le thème\n", acc->cles[k],
                           serveur_palette(a), modes[m], vu ? vu : "absent", attendu);
                }
            }
        }
    }
    /* l'ordre de la palette est celui du thème : le rang que donne la machine désigne la même couleur */
    const Json *ordre = json_chemin(j, "accents._ordre");
    for (int a = 0; ordre && a < 5 && (size_t)a < ordre->nb; a++) {
        total++;
        if (strcmp(json_texte(ordre->elements[a]), serveur_palette(a)) != 0) {
            echecs++;
            printf("ÉCHEC : palette, rang %d : %s dans le serveur, %s dans le thème\n", a, serveur_palette(a),
                   json_texte(ordre->elements[a]));
        }
    }
    json_liberer(j);
}


/* Un projet du dépôt, servi comme grym servir le fait : les « Utiliser » partent de son dossier ; sa base est
 * une base d'essai, effacée avant et après (docs/atelier.md, § 5 quater). */
static void servir_projet_base(const char *chemin, const char *base, Script *sc, int garder);
static void servir_projet(const char *chemin, const char *base, Script *sc) { servir_projet_base(chemin, base, sc, 0); }

/* garder : 1, la base d'une exécution précédente sert (un second lancement) ; 2, la base reste après (20 octobre 2026). */
static void servir_projet_base(const char *chemin, const char *base, Script *sc, int garder) {
    if (!(garder & 1)) {
        remove(base);
        char *cles = grym_formater("%s.clés", base);   /* une base chiffrée (2.37) : ses clés partent avec elle */
        remove(cles);
        free(cles);
    }
    char *src = lire_tout(chemin);
    total++;
    if (!src) { echecs++; printf("ÉCHEC : %s introuvable\n", chemin); return; }
    Transport t = { sc, recevoir, envoyer };
    Serveur *s = serveur_creer(PORT, JETON, "projet", t);
    Portee *portee = portee_creer();
    portee_fichier(portee, chemin);
    Machine *m = machine_creer();
    Interface i = serveur_interface(s);
    machine_interface(m, &i);
    serveur_machine(s, m);   /* comme grym servir (3.138) */
    machine_demande_mot_de_passe(m, serveur_demander_mot_de_passe, s);   /* comme grym servir (2.37) */
    const char *barre = strrchr(chemin, '/');
    char *dossier = grym_formater("%.*s", (int)(barre - chemin), chemin);
    machine_dossier(m, dossier);
    machine_base(m, base);
    Programme p;
    Diagnostic d;
    Chaine sortie = {0};
    char *erreur = NULL;
    if (!analyser(src, strlen(src), portee, 0, &p, &d)) {
        erreur = grym_formater("ANALYSE %s", d.message);
        diagnostic_liberer(&d);
    } else {
        Module *b = compiler(&p, &d);
        if (!b || !machine_executer(m, b, &sortie, &d)) {
            char *motif = b ? machine_motif_affiche(m, d.message) : grym_dupliquer(d.message);   /* comme grym servir (3.148) */
            erreur = grym_formater("Erreur, ligne %d : %s", d.ligne, motif);
            free(motif);
            diagnostic_liberer(&d);
        }
        module_detruire(b);
        programme_liberer(&p);
    }
    char *annule = erreur ? machine_annulation(m, 0) : NULL;
    serveur_terminer(s, &sortie, erreur, annule);
    free(annule);
    free(erreur);
    free(sortie.d);
    free(dossier);
    free(src);
    machine_detruire(m);
    portee_detruire(portee);
    serveur_fermer(s);
    if (!(garder & 2)) {
        remove(base);
        char *cles = grym_formater("%s.clés", base);
        remove(cles);
        free(cles);
    }
}


/* Praxis et ses données d'essai (21 octobre 2026) : l'application livrée part vide ; les essais en font une copie,
 * « _essai_praxis », où les données d'essai (tests/praxis/essais.grym) sont branchées avant l'accueil. */
static int copier_fichier(const char *de, const char *vers) {
    FILE *a = fopen(de, "rb"), *b = a ? fopen(vers, "wb") : NULL;
    char tampon[65536];
    size_t n;
    int ok = a && b;
    while (ok && (n = fread(tampon, 1, sizeof tampon, a)) > 0) ok = fwrite(tampon, 1, n, b) == n;
    if (a) fclose(a);
    if (b) fclose(b);
    return ok;
}

static void copier_dossier(const char *de, const char *vers) {
#ifdef _WIN32
    _mkdir(vers);
#else
    mkdir(vers, 0755);
#endif
    DIR *d = opendir(de);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        const size_t l = strlen(e->d_name);
        if (strstr(e->d_name, ".grymd") || (l > 6 && !strcmp(e->d_name + l - 6, ".grymb"))) continue;   /* ni base ni clés */
        char a[1024], b[1024];
        snprintf(a, sizeof a, "%s/%s", de, e->d_name);
        snprintf(b, sizeof b, "%s/%s", vers, e->d_name);
        struct stat st;
        if (stat(a, &st) == 0 && S_ISDIR(st.st_mode)) {
            if (strcmp(e->d_name, "Sauvegardes") && strcmp(e->d_name, "Exports")) copier_dossier(a, b);
        } else {
            copier_fichier(a, b);
        }
    }
    closedir(d);
}

static void preparer_praxis(void) {
    copier_dossier("projets/Praxis/Nicolas", "_essai_praxis");
    copier_fichier("tests/praxis/essais.grym", "_essai_praxis/essais.grym");
    char *src = lire_tout("_essai_praxis/Praxis.grym");
    if (!src) return;
    Chaine c = {0};
    const char *u = strstr(src, "Utiliser « actions ».\n"), *r = strstr(src, "Remarque : l'accueil de la maquette");
    if (!u || !r || r < u) { free(src); return; }
    u += strlen("Utiliser « actions ».\n");
    const char garde_u = *u;
    *(char *)u = 0;
    chaine_ajouter(&c, src);
    *(char *)u = garde_u;
    chaine_ajouter(&c, "Utiliser « essais ».\n");
    const char garde_r = *r;
    *(char *)r = 0;
    chaine_ajouter(&c, u);
    *(char *)r = garde_r;
    chaine_ajouter(&c, "Si le nombre de patients conservés est nul, remplir les essais.\n\n");
    chaine_ajouter(&c, r);
    FILE *f = fopen("_essai_praxis/Praxis.grym", "wb");
    if (f) { fwrite(c.d, 1, strlen(c.d), f); fclose(f); }
    free(c.d);
    free(src);
}

#define CONTIENT(r, f)     verifier(__LINE__, #r, r, f, 1)
#define NE_CONTIENT_PAS(r, f) verifier(__LINE__, #r, r, f, 0)
#define REQUETES(...) do { char *liste[] = { __VA_ARGS__ }; sc.n = sizeof liste / sizeof *liste; \
    sc.requetes = malloc(sizeof liste); memcpy(sc.requetes, liste, sizeof liste); } while (0)

/* ---------------------------------------------------------------- */
/* La publication (3.56, grammaire § 24) : la photographie d'un écran */
/* ---------------------------------------------------------------- */

static char *rien_a_recevoir(void *contexte, size_t *taille, int *interrompu) {
    (void)contexte; *taille = 0; *interrompu = 0; return NULL;
}
static void rien_a_envoyer(void *contexte, const char *donnees, size_t taille) { (void)contexte; (void)donnees; (void)taille; }

/* Des adresses factices, que la commande du patch suivant remplacera : de quoi voir chaque lien dans la page. */
static char *pub_fichier(void *contexte, const char *quoi, size_t k, const unsigned char *octets, size_t taille,
                         const char *type, const char *nom) {
    (void)contexte; (void)octets; (void)taille; (void)type; (void)nom;
    if (strcmp(quoi, "image") == 0) return grym_formater("fichiers/image-%lu.png", (unsigned long)k);
    if (strcmp(quoi, "style.css") == 0) return grym_dupliquer("../style.css");
    return NULL;
}
static char *pub_bouton(void *contexte, size_t k, const ElementEcran *b) {
    (void)contexte; (void)k;
    return strcmp(b->texte, "Fermer") == 0 || strcmp(b->texte, "Retour") == 0 ? NULL : grym_formater("ecran/%s.html", b->texte);
}
static char *pub_ligne(void *contexte, size_t k, size_t r, long id, const char *entite) {
    (void)contexte; (void)r;
    return grym_formater("objet/%s/%ld.html?liste=%lu", entite, id, (unsigned long)k);
}

/* La page fixe de l'écran `ecran` de src, sur la base `base` ouverte en lecture seule ; NULL et *erreur sinon. */
static char *publier_ecran(const char *src, const char *base, const char *ecran, char **erreur) {
    *erreur = NULL;
    Portee *portee = portee_creer();
    Programme p;
    Diagnostic d;
    char *page = NULL;
    if (!analyser(src, strlen(src), portee, 0, &p, &d)) {
        *erreur = grym_formater("ANALYSE %s", d.message);
        diagnostic_liberer(&d);
        portee_detruire(portee);
        return NULL;
    }
    compilateur_mode_publication(ecran);
    Module *b = compiler(&p, &d);
    compilateur_mode_publication(NULL);
    if (!b) {
        *erreur = grym_formater("COMPILATION %s", d.message);
        diagnostic_liberer(&d);
    } else {
        Transport t = { NULL, rien_a_recevoir, rien_a_envoyer };
        Serveur *s = serveur_creer(PORT, JETON, "essai.grym", t);
        OptionsPage o = { NULL, pub_fichier, pub_bouton, pub_ligne, NULL };
        Interface i = serveur_interface_publication(s, &o);
        Machine *m = machine_creer();
        machine_interface(m, &i);
        machine_mode_publication(m, 1);
        machine_identifiants(m, serveur_identifiants);
        machine_base(m, base);
        Chaine sortie = {0};
        if (!machine_executer(m, b, &sortie, &d)) {
            *erreur = grym_formater("Erreur, ligne %d : %s", d.ligne, d.message);
            diagnostic_liberer(&d);
        } else page = serveur_page_publiee(s);
        free(sortie.d);
        machine_detruire(m);
        serveur_fermer(s);
        module_detruire(b);
    }
    programme_liberer(&p);
    portee_detruire(portee);
    return page;
}

/* Un programme ordinaire, mode publication ou non, sans écran ni navigateur : 1 s'il a réussi ; sinon *erreur. */
static int executer_sur(const char *src, const char *base, int publication, char **erreur) {
    *erreur = NULL;
    Portee *portee = portee_creer();
    Programme p;
    Diagnostic d;
    int ok = 0;
    if (!analyser(src, strlen(src), portee, 0, &p, &d)) {
        *erreur = grym_formater("ANALYSE %s", d.message);
        diagnostic_liberer(&d);
        portee_detruire(portee);
        return 0;
    }
    Module *b = compiler(&p, &d);
    if (b) {
        Transport t = { NULL, rien_a_recevoir, rien_a_envoyer };
        Serveur *s = serveur_creer(PORT, JETON, "essai.grym", t);
        OptionsPage o = { NULL, pub_fichier, pub_bouton, pub_ligne, NULL };
        Interface i = serveur_interface_publication(s, &o);
        Machine *m = machine_creer();
        if (publication) { machine_interface(m, &i); machine_mode_publication(m, 1); }
        machine_base(m, base);
        Chaine sortie = {0};
        ok = machine_executer(m, b, &sortie, &d);
        if (!ok) { *erreur = grym_formater("Erreur, ligne %d : %s", d.ligne, d.message); diagnostic_liberer(&d); }
        free(sortie.d);
        machine_detruire(m);
        serveur_fermer(s);
        module_detruire(b);
    } else {
        *erreur = grym_formater("COMPILATION %s", d.message);
        diagnostic_liberer(&d);
    }
    programme_liberer(&p);
    portee_detruire(portee);
    return ok;
}

/* L'empreinte d'une base : ses octets, sa date de modification (remise d'abord à une valeur connue, le 1er janvier 2020
 * à midi), et les fichiers du dossier courant dont le nom commence par le sien (ses voisins : -journal, -wal, -shm,
 * -echeance, -veilleur, .clés, copies). Deux empreintes égales : rien n'a changé, rien n'est né à côté. */
typedef struct { char *octets; long taille; long date; char *voisins; } Empreinte;
static void dater(const char *chemin) {
    struct utimbuf u;
    u.actime = u.modtime = (time_t)1577880000;
    utime(chemin, &u);
}
static Empreinte empreinte(const char *chemin) {
    Empreinte e = { NULL, -1, -1, NULL };
    FILE *f = fopen(chemin, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        e.taille = ftell(f);
        fseek(f, 0, SEEK_SET);
        e.octets = grym_allouer((size_t)e.taille + 1);
        if (fread(e.octets, 1, (size_t)e.taille, f) != (size_t)e.taille) e.taille = -2;
        fclose(f);
    }
    struct stat st;
    if (stat(chemin, &st) == 0) e.date = (long)st.st_mtime;
    Chaine v = {0};
    DIR *d = opendir(".");
    for (struct dirent *x; d && (x = readdir(d));)
        if (strncmp(x->d_name, chemin, strlen(chemin)) == 0) { chaine_ajouter(&v, x->d_name); chaine_ajouter(&v, "|"); }
    if (d) closedir(d);
    e.voisins = chaine_rendre(&v);
    return e;
}
static int meme_empreinte(Empreinte a, Empreinte b) {
    int ok = a.taille == b.taille && a.taille >= 0 && memcmp(a.octets, b.octets, (size_t)a.taille) == 0 && a.date == b.date
          && strcmp(a.voisins, b.voisins) == 0;
    if (!ok) printf("  empreintes : taille %ld/%ld, date %ld/%ld, voisins « %s » / « %s »\n", a.taille, b.taille, a.date, b.date,
                    a.voisins, b.voisins);
    free(a.octets); free(b.octets); free(a.voisins); free(b.voisins);
    return ok;
}
static void retirer_base(const char *chemin) {
    const char *suffixes[] = { "", "-journal", "-wal", "-shm", "-echeance", "-veilleur", ".clés", ".restaurer" };
    for (size_t k = 0; k < sizeof suffixes / sizeof *suffixes; k++) {
        char *c = grym_formater("%s%s", chemin, suffixes[k]);
        remove(c);
        free(c);
    }
}

#define VRAI(cond, quoi) do { total++; if (!(cond)) { echecs++; printf("ÉCHEC (test ligne %d) : %s\n", __LINE__, quoi); } } while (0)

#define OEUVRE "Une œuvre, conservée, a :\n    un titre (texte),\n    une année (nombre entier).\n"
#define REMPLIR OEUVRE \
    "Le a vaut une nouvelle œuvre :\n    Le titre vaut « Messe en si ».\n    L'année vaut 1749.\nConserver le a.\n" \
    "Le b vaut une nouvelle œuvre :\n    Le titre vaut « Art de la fugue ».\n    L'année vaut 1750.\nConserver le b.\n" \
    "Le c vaut une nouvelle œuvre :\n    Le titre vaut « Supprimée ».\n    L'année vaut 1700.\nConserver le c.\nSupprimer le c.\n"
/* L'écran publié : une liste d'objets conservés, un texte calculé, une image, deux états, un lien, un bouton qui ferme ;
 * un événement à l'ouverture et un premier niveau qui écriraient et afficheraient. */
#define PUBLIE OEUVRE \
    "L'écran des œuvres, « Partothèque », montre :\n" \
    "    le texte « Œuvres du répertoire », en petites capitales,\n" \
    "    la liste des œuvres conservées, par titre, avec le titre et l'année,\n" \
    "    le texte « Œuvres : » suivi du nombre d'œuvres conservées,\n" \
    "    l'image « exemples/pixel.png »,\n" \
    "    le texte « Caché », visible si le nombre d'œuvres conservées > 100,\n" \
    "    le texte « Montré », visible si le nombre d'œuvres conservées < 100,\n" \
    "    un bouton « Compositeurs »,\n" \
    "    un bouton « Fermer ».\n" \
    "L'écran des compositeurs montre :\n    le texte « Rien ».\n" \
    "Quand on ouvre l'écran des œuvres :\n" \
    "    Le i vaut une nouvelle œuvre :\n        Le titre vaut « Intruse ».\n        L'année vaut 2000.\n" \
    "    Conserver le i.\n    Afficher « ouvert ».\n" \
    "Quand on clique sur « Compositeurs » dans l'écran des œuvres :\n    Ouvrir l'écran des compositeurs.\n" \
    "Quand on clique sur « Fermer » dans l'écran des œuvres :\n    Fermer l'écran.\n" \
    "Le x vaut une nouvelle œuvre :\n    Le titre vaut « Premier niveau ».\n    L'année vaut 1999.\nConserver le x.\n" \
    "Afficher « premier niveau ».\nOuvrir l'écran des œuvres.\nLe site montre l'écran des œuvres.\n"

static void essais_publication(void) {
    const char *base = "_essai_pub.grymd";
    char *erreur = NULL;
    retirer_base(base);
    VRAI(executer_sur(REMPLIR, base, 0, &erreur), erreur ? erreur : "la base se remplit");
    free(erreur);

    {   /* la page fixe : le contenu attendu, rien de ce qui poste, rien des événements ni du premier niveau */
        dater(base);
        Empreinte avant = empreinte(base);
        char *page = publier_ecran(PUBLIE, base, "des œuvres", &erreur);
        VRAI(page != NULL, erreur ? erreur : "la page se publie");
        CONTIENT(page, "<!DOCTYPE html>");
        CONTIENT(page, "<title>Partothèque</title>");
        CONTIENT(page, "<h1>Partothèque</h1>");
        CONTIENT(page, "Œuvres du répertoire");
        CONTIENT(page, "Art de la fugue");
        CONTIENT(page, "Messe en si");
        CONTIENT(page, "1749");
        CONTIENT(page, "<p class=\"texte\">Œuvres :2</p>");   /* le texte calculé (« suivi de » colle), sur la base telle qu'elle est */
        CONTIENT(page, "<img src=\"fichiers/image-3.png\" alt=\"\">");   /* l'image, à l'adresse que l'appelant donne */
        CONTIENT(page, "Montré");                           /* « visible si » vrai */
        NE_CONTIENT_PAS(page, "Caché");                     /* « visible si » faux : absent de la page */
        CONTIENT(page, "<a class=\"bouton\" href=\"ecran/Compositeurs.html\">Compositeurs</a>");
        NE_CONTIENT_PAS(page, "Fermer");                    /* « Fermer l'écran. » : omis (le navigateur a son retour) */
        /* chaque ligne liée à la page de SON objet : la Messe est le 1, l'Art de la fugue le 2 */
        CONTIENT(page, "<a href=\"objet/œuvre/2.html?liste=1\">Art de la fugue</a>");
        CONTIENT(page, "<a href=\"objet/œuvre/1.html?liste=1\">Messe en si</a>");
        CONTIENT(page, "<link rel=\"stylesheet\" href=\"../style.css\">");
        NE_CONTIENT_PAS(page, "Supprimée");                 /* à la corbeille (§ 16.12) : absente */
        NE_CONTIENT_PAS(page, "Intruse");                   /* « Quand on ouvre » ne s'est pas exécuté */
        NE_CONTIENT_PAS(page, "ouvert");
        NE_CONTIENT_PAS(page, "Premier niveau");            /* ni le premier niveau */
        NE_CONTIENT_PAS(page, "premier niveau");
        NE_CONTIENT_PAS(page, "<form");
        NE_CONTIENT_PAS(page, "name=\"q\"");
        NE_CONTIENT_PAS(page, "/grym.js");
        NE_CONTIENT_PAS(page, "<script");
        NE_CONTIENT_PAS(page, "type=\"radio\"");
        NE_CONTIENT_PAS(page, "type=\"hidden\"");
        NE_CONTIENT_PAS(page, "<button");
        NE_CONTIENT_PAS(page, "<input");
        NE_CONTIENT_PAS(page, "method=\"post\"");
        NE_CONTIENT_PAS(page, JETON);
        NE_CONTIENT_PAS(page, "jeton");
        NE_CONTIENT_PAS(page, "/ecran-image/");
        NE_CONTIENT_PAS(page, "Affichage");
        VRAI(meme_empreinte(avant, empreinte(base)), "la base est identique octet pour octet, même date, aucun voisin né");
        free(page);
        free(erreur);
        /* et la base n'a rien reçu : un lancement ordinaire compte toujours deux œuvres */
        VRAI(executer_sur(OEUVRE "Si le nombre d'œuvres conservées ≠ 2, Refuser « compte faux ».\n", base, 0, &erreur),
             erreur ? erreur : "deux œuvres, toujours");
        free(erreur);
    }
    {   /* les autres formes : bouton à côté du titre, onglets (tous les panneaux, sans script), cartes liées à leurs
           objets, tuile, menu ; un bouton inactif ou qui ferme : omis ; un écran d'un objet : refusé */
        const char *src = OEUVRE
            "L'écran des formes, « Formes », montre :\n"
            "    un bouton « Compositeurs », à côté du titre,\n"
            "    les onglets :\n"
            "        l'onglet « Cartes » :\n"
            "            la liste des œuvres conservées, par titre, avec le titre et l'année, en cartes,\n"
            "        l'onglet « Tuiles » :\n"
            "            un bouton « Liste », en tuile, avec la description « Leur liste »,\n"
            "    un bouton « Inactif », actif si faux,\n"
            "    un bouton « Retour », qui ferme l'écran,\n"
            "    le menu « Aller » :\n"
            "        un bouton « Voir ».\n"
            "L'écran des compositeurs montre :\n    le texte « Rien ».\n"
            "Quand on clique sur « Compositeurs » dans l'écran des formes :\n    Ouvrir l'écran des compositeurs.\n"
            "Quand on clique sur « Inactif » dans l'écran des formes :\n    Ouvrir l'écran des compositeurs.\n"
            "Quand on clique sur « Liste » dans l'écran des formes :\n    Ouvrir l'écran des compositeurs.\n"
            "Quand on clique sur « Voir » dans l'écran des formes :\n    Ouvrir l'écran des compositeurs.\n";
        char *page = publier_ecran(src, base, "des formes", &erreur);
        VRAI(page != NULL, erreur ? erreur : "les formes se publient");
        CONTIENT(page, "<div class=\"entete\"><h1>Formes</h1><a class=\"bouton\" href=\"ecran/Compositeurs.html\">Compositeurs</a></div>");
        CONTIENT(page, "<section class=\"panneau actif\"><h2 class=\"onglet\">Cartes</h2>");
        CONTIENT(page, "<section class=\"panneau actif\"><h2 class=\"onglet\">Tuiles</h2>");
        CONTIENT(page, "<a class=\"carte\" href=\"objet/œuvre/2.html?liste=3\"><span class=\"tete\"><span class=\"grand\">Art de la fugue");
        CONTIENT(page, "<a class=\"tuile\" href=\"ecran/Liste.html\"><span class=\"tete\"><span class=\"titre\">Liste</span></span>"
                       "<span class=\"description\">Leur liste</span></a>");
        CONTIENT(page, "<details class=\"menu\"><summary>Aller</summary>");
        CONTIENT(page, "<a class=\"bouton\" href=\"ecran/Voir.html\">Voir</a>");
        NE_CONTIENT_PAS(page, "Inactif");
        NE_CONTIENT_PAS(page, "Retour");
        NE_CONTIENT_PAS(page, "<button");
        NE_CONTIENT_PAS(page, "<input");
        NE_CONTIENT_PAS(page, "role=\"tab\"");
        free(page);
        free(erreur);
        page = publier_ecran(OEUVRE "L'écran de l'œuvre, pour une œuvre, montre :\n    un titre (texte).\n", base, "de l'œuvre", &erreur);
        VRAI(page == NULL, "un écran d'un objet ne se publie pas");
        CONTIENT(erreur, "montre un objet « œuvre » avec des zones liées : une page fixe ne modifie rien.");
        free(erreur);
    }
    {   /* l'autre écran, que le lien désigne ; un écran qui n'existe pas, un document : refusés à la compilation */
        char *page = publier_ecran(PUBLIE, base, "des compositeurs", &erreur);
        CONTIENT(page, "Rien");
        free(page);
        free(erreur);
        page = publier_ecran(PUBLIE, base, "de saisie", &erreur);
        VRAI(page == NULL, "un écran absent ne se publie pas");
        CONTIENT(erreur, "L'écran « de saisie » n'existe pas");
        free(erreur);
        page = publier_ecran(OEUVRE "Le document de reçu montre :\n    le texte « Reçu ».\n", base, "document de reçu", &erreur);
        VRAI(page == NULL, "un document ne se publie pas");
        CONTIENT(erreur, "est un document : il ne se publie pas");
        free(erreur);
    }
    {   /* une base absente n'est pas créée ; une base qui demande une migration est refusée, intacte */
        const char *absente = "_essai_pub_absente.grymd";
        retirer_base(absente);
        char *page = publier_ecran(PUBLIE, absente, "des œuvres", &erreur);
        VRAI(page == NULL, "une base absente ne se publie pas");
        CONTIENT(erreur, "La base « _essai_pub_absente.grymd » n'existe pas : lance d'abord l'application");
        VRAI(!fichier_present(absente), "la base absente n'est pas créée");
        free(erreur);
        dater(base);
        Empreinte avant = empreinte(base);
        page = publier_ecran("Une œuvre, conservée, a :\n    un titre (texte),\n    une année (nombre entier),\n    un genre (texte), facultatif.\n"
                             "L'écran des œuvres montre :\n    la liste des œuvres conservées, par titre.\n", base, "des œuvres", &erreur);
        VRAI(page == NULL, "un champ ajouté : la base n'est pas à jour");
        CONTIENT(erreur, "n'est pas à jour pour ce programme : lance d'abord l'application une fois");
        free(erreur);
        page = publier_ecran(OEUVRE "Un genre, conservé, a :\n    un nom (texte).\n"
                             "L'écran des œuvres montre :\n    la liste des genres conservés, par nom.\n", base, "des œuvres", &erreur);
        VRAI(page == NULL, "une entité nouvelle : la base n'est pas à jour");
        CONTIENT(erreur, "n'est pas à jour pour ce programme");
        free(erreur);
        VRAI(meme_empreinte(avant, empreinte(base)), "refusée, la base est intacte");
    }
    {   /* une écriture tentée : refusée à sa ligne, en français, même par un module ordinaire en mode publication */
        dater(base);
        Empreinte avant = empreinte(base);
        VRAI(!executer_sur(OEUVRE "Le o vaut une nouvelle œuvre :\n    Le titre vaut « Ajout ».\n    L'année vaut 1.\nConserver le o.\n",
                           base, 1, &erreur), "« Conserver » échoue à la publication");
        CONTIENT(erreur, "Erreur, ligne 7 : « Conserver » ne se fait pas à la publication : la base est ouverte en lecture seule.");
        free(erreur);
        VRAI(!executer_sur(OEUVRE "Le o vaut l'œuvre conservée dont le titre est « Messe en si ».\nL'année du o devient 1.\n",
                           base, 1, &erreur), "un champ changé échoue à la publication");
        CONTIENT(erreur, "Erreur, ligne 5 : La base « _essai_pub.grymd » est ouverte en lecture seule : la publication n'y écrit rien.");
        free(erreur);
        VRAI(!executer_sur(OEUVRE "Supprimer l'œuvre conservée dont le titre est « Messe en si ».\n", base, 1, &erreur),
             "« Supprimer » échoue à la publication");
        CONTIENT(erreur, "Erreur, ligne 4 : « Supprimer » ne se fait pas à la publication");
        free(erreur);
        remove("_essai_pub_sortie.txt");
        VRAI(!executer_sur("Enregistrer « x » dans « _essai_pub_sortie.txt ».\n", base, 1, &erreur), "« Enregistrer » échoue");
        CONTIENT(erreur, "Erreur, ligne 1 : Un fichier ne s'écrit pas à la publication.");
        VRAI(!fichier_present("_essai_pub_sortie.txt"), "aucun fichier écrit");
        free(erreur);
        VRAI(meme_empreinte(avant, empreinte(base)), "après les écritures tentées, la base est intacte");
    }
    {   /* ce qu'une page fixe ne reproduirait pas : refusé à sa ligne ; « aujourd'hui » se lit */
        static const char *const CAS[][2] = {
            { "maintenant", "« maintenant » ne se lit pas à la publication" },
            { "un nombre au hasard de 1 à 6", "Le hasard ne se tire pas à la publication" },
            { "la sortie de la commande « date »", "Une commande ne se lance pas à la publication" },
            { "la réponse à « Nom ? »", "Une question ne se pose pas à la publication" },
            { "la lecture de « https://exemple.ch/a »", "Un envoi ne se fait pas à la publication" },
        };
        for (size_t k = 0; k < sizeof CAS / sizeof *CAS; k++) {
            char *src = grym_formater(OEUVRE "L'écran x montre :\n    le texte « T : » suivi de %s.\n", CAS[k][0]);
            char *page = publier_ecran(src, base, "x", &erreur);
            VRAI(page == NULL, CAS[k][0]);
            char *attendu = grym_formater("Erreur, ligne 5 : %s", CAS[k][1]);
            CONTIENT(erreur, attendu);
            free(attendu);
            free(erreur);
            free(page);
            free(src);
        }
        char *page = publier_ecran(OEUVRE "L'écran x montre :\n    le texte « Le » suivi de aujourd'hui.\n", base, "x", &erreur);
        VRAI(page != NULL, erreur ? erreur : "« aujourd'hui » se lit");
        free(page);
        free(erreur);
    }
    {   /* une base chiffrée : publiée avec son mot de passe, par la voie de servir (GRYM_MOT_DE_PASSE_BASE) ; sans lui, ou
           avec un faux, refusée ; dans tous les cas, ni la base ni ses clés ne changent */
        const char *chiffree = "_essai_pub_chiffree.grymd";
        retirer_base(chiffree);
        mot_de_passe_essais("sésame-de-test");
        VRAI(executer_sur("La base est chiffrée.\n" REMPLIR, chiffree, 0, &erreur), erreur ? erreur : "la base chiffrée se remplit");
        free(erreur);
        dater(chiffree);
        dater("_essai_pub_chiffree.grymd.clés");
        Empreinte avant = empreinte(chiffree), avant_cles = empreinte("_essai_pub_chiffree.grymd.clés");
        char *page = publier_ecran("La base est chiffrée.\n" PUBLIE, chiffree, "des œuvres", &erreur);
        CONTIENT(page, "Messe en si");
        free(page);
        free(erreur);
        mot_de_passe_essais("faux");
        page = publier_ecran("La base est chiffrée.\n" PUBLIE, chiffree, "des œuvres", &erreur);
        VRAI(page == NULL, "un mot de passe faux : refusée");
        CONTIENT(erreur, "Mot de passe faux.");
        free(erreur);
        mot_de_passe_essais(NULL);
        page = publier_ecran("La base est chiffrée.\n" PUBLIE, chiffree, "des œuvres", &erreur);
        VRAI(page == NULL, "sans mot de passe : refusée");
        CONTIENT(erreur, "Cette base est chiffrée : sans son mot de passe, rien ne s'ouvre.");
        free(erreur);
        page = publier_ecran(PUBLIE, chiffree, "des œuvres", &erreur);
        VRAI(page == NULL, "un programme qui ne la dit pas chiffrée : refusée");
        CONTIENT(erreur, "est chiffrée : écris « La base est chiffrée. » en tête du programme.");
        free(erreur);
        VRAI(meme_empreinte(avant, empreinte(chiffree)), "la base chiffrée est intacte");
        VRAI(meme_empreinte(avant_cles, empreinte("_essai_pub_chiffree.grymd.clés")), "ses clés sont intactes");
        retirer_base(chiffree);
    }
    retirer_base(base);
}

/* 3.143 : un programme écrit dans « _essai_langue/app.grym », servi sur la base « _essai_langue.grymd » ; garder comme
 * servir_projet_base. */
static void servir_langue(const char *src, Script *sc, int garder) {
#ifdef _WIN32
    _mkdir("_essai_langue");
#else
    mkdir("_essai_langue", 0755);
#endif
    FILE *f = fopen("_essai_langue/app.grym", "wb");
    if (f) { fputs(src, f); fclose(f); }
    servir_projet_base("_essai_langue/app.grym", "_essai_langue.grymd", sc, garder);
}

/* Les octets d'un fichier, ou NULL s'il n'existe pas (*taille, leur nombre). */
static char *octets_de(const char *chemin, long *taille) {
    FILE *f = fopen(chemin, "rb");
    *taille = -1;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *taille = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *o = grym_allouer((size_t)*taille + 1);
    if (fread(o, 1, (size_t)*taille, f) != (size_t)*taille) *taille = -2;
    fclose(f);
    return o;
}

static void poser_env(const char *nom, const char *valeur) {
#ifdef _WIN32
    _putenv_s(nom, valeur ? valeur : "");
#else
    if (valeur) setenv(nom, valeur, 1);
    else unsetenv(nom);
#endif
}

/* Conception 7, étape 4 (grammaire 3.143) : le chrome du navigateur suit la langue de session ; sans la déclaration, la page
 * reste, octet pour octet, celle d'avant (les essais français ailleurs dans ce fichier). */
static void essais_chrome(void) {
    Script sc;
    const char *src =
        "L'application parle français et allemand.\n"
        "En allemand, « effacer » se dit « löschen ».\n"
        "Un compositeur, conservé, a : un nom (texte), unique, un pays (texte).\n"
        "L'écran de recherche montre :\n    un choix de langue,\n    un pays (texte), « Suisse » au départ,\n"
        "    la liste des compositeurs conservés dont le pays est le pays de l'écran, par nom,\n"
        "    un bouton « Fermer »,\n    un bouton « Effacer », à confirmer par « Sûr ? » en tapant « effacer ».\n"
        "Quand on clique sur « Effacer » dans l'écran de recherche :\n    Afficher « ok ».\n"
        "Quand on clique sur « Fermer » dans l'écran de recherche :\n    Fermer l'écran.\n"
        "Ouvrir l'écran de recherche.\n";
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"),                                                                      /* 0 : en français */
             evenement("q=1&l0=de&z1=Suisse&valider=1"), get("/"),                          /* 1, 2 : en allemand */
             evenement("q=2&l0=de&z1=Suisse&clic=4"), get("/"),                              /* 3, 4 : la confirmation */
             evenement("q=2&l0=de&z1=Suisse&confirme=4&mot_confirmation=x&clic=4"), get("/"), /* 5, 6 : le mauvais mot */
             evenement("q=2&l0=de&z1=Suisse&clic=3"), get("/"));                              /* 7, 8 : Fermer */
    servir(src, &sc);
    CONTIENT(sc.reponses[0], "title=\"Obligatoire\"");
    CONTIENT(sc.reponses[0], "<td class=\"vide\" colspan=\"3\">Aucune ligne.</td>");
    CONTIENT(sc.reponses[0], "aria-label=\"Langue\"");
    CONTIENT(sc.reponses[0], "<noscript><div class=\"boutons\"><button name=\"valider\" value=\"1\">Valider les zones</button>");
    CONTIENT(sc.reponses[0], "<noscript><button name=\"valider\" value=\"1\">OK</button></noscript>");
    NE_CONTIENT_PAS(sc.reponses[0], "Pflichtfeld");
    CONTIENT(sc.reponses[2], "<html lang=\"de\">");
    CONTIENT(sc.reponses[2], "title=\"Pflichtfeld\"");
    NE_CONTIENT_PAS(sc.reponses[2], "Obligatoire");
    CONTIENT(sc.reponses[2], "Keine Zeile.");
    CONTIENT(sc.reponses[2], "aria-label=\"Sprache\"");
    CONTIENT(sc.reponses[2], "Felder bestätigen</button>");
    CONTIENT(sc.reponses[2], "title=\"Bildschirm schliessen\" aria-label=\"Bildschirm schliessen\"");
    NE_CONTIENT_PAS(sc.reponses[2], "Fermer l'écran");
    CONTIENT(sc.reponses[4], "Das lässt sich nicht rückgängig machen. Zur Bestätigung eingeben: „löschen“.");
    CONTIENT(sc.reponses[4], ">Abbrechen</button>");
    CONTIENT(sc.reponses[6], "Das eingegebene Wort stimmt nicht überein.");
    NE_CONTIENT_PAS(sc.reponses[6], "Le mot tapé");
    CONTIENT(sc.reponses[8], "Anwendung beendet.");
    CONTIENT(sc.reponses[8], "Sie können diesen Tab schliessen.");
    NE_CONTIENT_PAS(sc.reponses[8], "Application terminée.");
    liberer(&sc);
}

/* Le programme en allemand : la déclaration en tête, « Passer l'application en allemand. » avant l'ouverture de l'écran x
 * (ou avant « Saisir à nouveau », selon `avant`) ; à libérer. */
static char *en_allemand(const char *src, const char *avant) {
    const char *p = strstr(src, avant);
    const char *tete = "L'application parle français et allemand.\n", *passer = "Passer l'application en allemand.\n";
    char *r = malloc(strlen(tete) + strlen(src) + strlen(passer) + 1);
    if (!r || !p) { free(r); return NULL; }
    sprintf(r, "%s%.*s%s%s", tete, (int)(p - src), src, passer, p);
    return r;
}

/* Le reste du chrome du navigateur en allemand : « leeren », le résumé des erreurs, le graphique, l'agenda, les pages d'erreur. */
static void essais_chrome_suite(void) {
    Script sc;
    {   /* la case « vider » d'une question */
        char *src = en_allemand("Un contact, conservé, a : un nom (texte), une naissance (date), facultative.\n"
                                "Le c vaut un nouveau contact :\n    Le nom vaut « Ana ».\n    La naissance vaut 01.01.2000.\nConserver c.\n"
                                "Saisir à nouveau c.\nAfficher naissance du c.", "Saisir à nouveau");
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "name=\"v1\" value=\"1\"> leeren</label>");
        NE_CONTIENT_PAS(sc.reponses[0], "> vider");
        liberer(&sc);
        free(src);
    }
    {   /* le résumé des erreurs, au singulier puis au pluriel, et la page d'une image absente */
        char *src = en_allemand("L'écran de recherche montre :\n    un âge (nombre),\n    une taille (nombre),\n    un bouton « OK ».\n"
                                "Quand on clique sur « OK » dans l'écran de recherche :\n    Afficher « ok ».\n"
                                "Ouvrir l'écran de recherche.\n", "Ouvrir");
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&z0=abc&z1=2&clic=2"), get("/"), evenement("q=2&z0=xyz&z1=def&clic=2"), get("/"), get("/ecran-image/9/9"),
                 get("/inconnue"));
        servir(src, &sc);
        CONTIENT(sc.reponses[1], "<p>Es gibt ein Problem:</p>");
        NE_CONTIENT_PAS(sc.reponses[1], "Il y a");   /* le pluriel : l'essai des zones obligatoires, plus haut */
        CONTIENT(sc.reponses[4], "Bild nicht gefunden.");
        CONTIENT(sc.reponses[5], "Unbekannte Seite.");
        liberer(&sc);
        free(src);
    }
    {   /* le graphique, nommé pour un lecteur d'écran */
        char *src = en_allemand("Une tâche, conservée, a :\n    un nom (texte),\n    une échéance (date), facultative.\n"
                          "Le a vaut une nouvelle tâche :\n    Le nom vaut « a ».\n    L'échéance vaut 03.11.2026.\nConserver a.\n"
                          "L'écran x montre :\n    le graphique des tâches conservées, par mois de l'échéance,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", "Ouvrir l'écran x.\n");
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "role=\"img\" aria-label=\"Diagramm\"");
        NE_CONTIENT_PAS(sc.reponses[0], "aria-label=\"Graphique\"");
        liberer(&sc);
        free(src);
    }
    {   /* l'agenda : les jours abrégés, l'invite de déplacement */
        char *src = en_allemand("Une séance, conservée, a : une date (date), une heure (heure), une durée (nombre entier), un nom (texte).\n"
                                "La s vaut une nouvelle séance :\n    La date vaut 02.11.2026.\n    L'heure vaut 09:00.\n    La durée vaut 60.\n"
                                "    Le nom vaut « Anne ».\nConserver la s.\n"
                                "La grille vaut « 02.11.2026|08.11.2026|1 08:00-12:00|3 08:00-12:00 ».\n"
                                "L'écran x montre :\n    la liste des séances conservées, par date puis heure, avec la date, l'heure, la durée et le nom, "
                                "en agenda selon la grille,\n    un bouton « Fermer ».\n"
                                "Quand on déplace une séance dans l'écran x :\n    Signaler « déplacée ».\n"
                                "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", "Ouvrir l'écran x.\n");
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&deplacer=0.0"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<div class=\"jour gc-2 gr-1\">Mo. 2.11.</div>");
        CONTIENT(sc.reponses[0], ">Mi. 4.11.</div>");
        NE_CONTIENT_PAS(sc.reponses[0], "lun. 2.11.");
        CONTIENT(sc.reponses[2], "Verschieben: Wählen Sie eine Viertelstunde.");
        CONTIENT(sc.reponses[2], ">Abbrechen</button>");
        liberer(&sc);
        free(src);
    }
}

/* Conception 7, étape 4 (grammaire 3.143, vm 2.83) : « un choix de langue », la bascule sur-le-champ, la langue retenue. */
static void essais_choix_de_langue(void) {
    Script sc;
    const char *ecrans =
        "L'application parle français et allemand.\n"
        "En allemand, « Enregistrer » se dit « Speichern ».\nEn allemand, « Saisie » se dit « Eingabe ».\n"
        "En allemand, « Autre écran » se dit « Anderer Bildschirm ».\nEn allemand, « Fermer » se dit « Schliessen ».\n"
        "En allemand, « 4 lettres » se dit « 4 Buchstaben ».\n"
        "L'écran x, « Saisie », montre :\n    un choix de langue,\n    un nom (texte), facultatif, avec l'indication « 4 lettres »,\n"
        "    un bouton « Enregistrer »,\n    un bouton « Autre ».\n"
        "L'écran y, « Autre écran », montre :\n    un bouton « Fermer »,\n    un choix de langue.\n"
        "Quand on clique sur « Enregistrer » dans l'écran x :\n"
        "    Afficher « nom : » suivi du nom de l'écran suivi de « , » suivi de la langue de l'application.\n"
        "Quand on clique sur « Autre » dans l'écran x :\n    Ouvrir l'écran y.\n"
        "Quand on clique sur « Fermer » dans l'écran y :\n    Fermer l'écran.\n"
        "Ouvrir l'écran x.\n";
    {   /* le choix : un <select> des langues déclarées, chacune dans sa langue ; choisir « Deutsch » redessine la page en
           allemand, la valeur tapée reste (point 1) ; « clic=Enregistrer » vise toujours le français ; l'écran du dessous
           est redessiné aussi (point 2) */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=de&z1=Ana&valider=1"), get("/"),                          /* 0, 1, 2 */
                 evenement("q=2&l0=de&z1=Ana&clic=Enregistrer"), get("/"),                             /* 3, 4 */
                 evenement("q=3&l0=de&z1=Ana&clic=Autre"), get("/"),                                   /* 5, 6 */
                 evenement("q=4&l1=fr&valider=1"), get("/"),                                          /* 7, 8 */
                 evenement("q=5&l1=fr&clic=0"), get("/"));                                            /* 9, 10 */
        servir(ecrans, &sc);
        CONTIENT(sc.reponses[0], "<select name=\"l0\"");
        CONTIENT(sc.reponses[0], "<option value=\"fr\" selected>Français</option><option value=\"de\">Deutsch</option>");
        CONTIENT(sc.reponses[0], ">Enregistrer</button>");
        CONTIENT(sc.reponses[0], "<html lang=\"fr\">");
        CONTIENT(sc.reponses[2], "<html lang=\"de\">");
        CONTIENT(sc.reponses[2], ">Speichern</button>");
        NE_CONTIENT_PAS(sc.reponses[2], ">Enregistrer</button>");
        CONTIENT(sc.reponses[2], "<h1>Eingabe</h1>");
        CONTIENT(sc.reponses[2], "4 Buchstaben");
        CONTIENT(sc.reponses[2], "value=\"Ana\"");                                  /* point 1 */
        CONTIENT(sc.reponses[2], "<option value=\"fr\">Français</option><option value=\"de\" selected>Deutsch</option>");
        CONTIENT(sc.reponses[4], "nom :Ana,allemand");
        CONTIENT(sc.reponses[6], "<h1>Anderer Bildschirm</h1>");
        CONTIENT(sc.reponses[6], "<p class=\"fil\">Eingabe</p>");
        CONTIENT(sc.reponses[8], "<h1>Autre écran</h1>");
        CONTIENT(sc.reponses[8], "<p class=\"fil\">Saisie</p>");                    /* point 2 : celui du dessous */
        CONTIENT(sc.reponses[8], ">Fermer</button>");
        CONTIENT(sc.reponses[10], "<h1>Saisie</h1>");
        CONTIENT(sc.reponses[10], ">Enregistrer</button>");
        CONTIENT(sc.reponses[10], "4 lettres");
        CONTIENT(sc.reponses[10], "value=\"Ana\"");
        liberer(&sc);
    }
    {   /* la bascule retraduit tout ce que l'ouverture traduit, depuis le français : titres des colonnes et cellules d'une
           liste, valeurs permises d'un menu, unité, confirmation ; la ligne choisie garde son rang ; deux bascules, aller et
           retour, rendent la page d'avant */
        const char *src =
            "L'application parle français et allemand.\n"
            "En allemand, « payée » se dit « bezahlt ».\nEn allemand, « ouverte » se dit « offen ».\n"
            "En allemand, « francs » se dit « Franken ».\nEn allemand, « Tout effacer ? » se dit « Alles löschen? ».\n"
            "En allemand, « Numéro » se dit « Nummer ».\nEn allemand, « Remise » se dit « Rabatt ».\n"
            "Une facture, conservée, a :\n    un numéro (texte), unique,\n    un état (« ouverte » ou « payée »).\n"
            "La f vaut une nouvelle facture :\n    Le numéro vaut « F1 ».\n    L'état vaut « payée ».\nConserver la f.\n"
            "La g vaut une nouvelle facture :\n    Le numéro vaut « F2 ».\n    L'état vaut « ouverte ».\nConserver la g.\n"
            "L'écran x montre :\n    un choix de langue,\n    la liste des factures conservées, avec le numéro et l'état,\n"
            "    un état (« ouverte » ou « payée »), « payée » au départ,\n"
            "    une remise (nombre), facultative, avec l'unité « francs »,\n"
            "    un bouton « Effacer », à confirmer par « Tout effacer ? ».\n"
            "Quand on clique sur « Effacer » dans l'écran x :\n    Afficher « effacé ».\n"
            "Ouvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&s1=1&l0=de&valider=1"), get("/"),                            /* 0, 1, 2 */
                 evenement("q=2&s1=1&l0=fr&valider=1"), get("/"));                                    /* 3, 4 */
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<th>Numéro</th>");
        CONTIENT(sc.reponses[2], "<th>Nummer</th>");
        CONTIENT(sc.reponses[2], "bezahlt");
        CONTIENT(sc.reponses[2], ">offen<");
        CONTIENT(sc.reponses[2], "Franken");
        CONTIENT(sc.reponses[2], "<label for=\"z3\">Rabatt</label>");
        CONTIENT(sc.reponses[2], "<tr class=\"choisie\"><td class=\"selection\"><input type=\"radio\" name=\"s1\" value=\"1\"");                     /* la seconde ligne, toujours choisie */
        NE_CONTIENT_PAS(sc.reponses[2], ">payée<");
        NE_CONTIENT_PAS(sc.reponses[2], "francs");
        CONTIENT(sc.reponses[4], "<th>Numéro</th>");
        CONTIENT(sc.reponses[4], ">payée<");
        CONTIENT(sc.reponses[4], "francs");
        CONTIENT(sc.reponses[4], "<label for=\"z3\">Remise</label>");
        CONTIENT(sc.reponses[4], "<tr class=\"choisie\"><td class=\"selection\"><input type=\"radio\" name=\"s1\" value=\"1\"");
        NE_CONTIENT_PAS(sc.reponses[4], "Nummer");
        NE_CONTIENT_PAS(sc.reponses[4], "Franken");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=de&valider=1"), evenement("q=2&l0=de&clic=Effacer"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[3], "Alles löschen?");                                   /* la question, retraduite */
        liberer(&sc);
    }
    const char *base_prog =
        "L'application parle français et allemand.\n"
        "En allemand, « Enregistrer » se dit « Speichern ».\n"
        "Une note, conservée, a :\n    un texte (texte).\n"
        "L'écran x montre :\n    un choix de langue,\n    un bouton « Enregistrer ».\n"
        "Quand on clique sur « Enregistrer » dans l'écran x :\n    Afficher la langue de l'application.\n"
        "Ouvrir l'écran x.\n";
    {   /* la langue retenue : rangée dans la base, elle revient au lancement suivant ; GRYM_LANGUE l'emporte ; choisir
           la langue en cours n'écrit rien (point 5) */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue(base_prog, &sc, 2);
        CONTIENT(sc.reponses[0], ">Enregistrer</button>");
        liberer(&sc);
        long t1 = 0, t2 = 0;
        char *avant = octets_de("_essai_langue.grymd", &t1);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=fr&valider=1"), get("/"));
        servir_langue(base_prog, &sc, 3);
        CONTIENT(sc.reponses[2], ">Enregistrer</button>");
        liberer(&sc);
        char *apres = octets_de("_essai_langue.grymd", &t2);
        VRAI(avant && apres && t1 == t2 && t1 > 0 && memcmp(avant, apres, (size_t)t1) == 0,
             "point 5 : la langue en cours choisie, la base n'a pas changé d'un octet");
        free(avant);
        free(apres);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=de&valider=1"), get("/"));
        servir_langue(base_prog, &sc, 3);
        CONTIENT(sc.reponses[2], ">Speichern</button>");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=de&clic=Enregistrer"), get("/"));
        servir_langue(base_prog, &sc, 3);
        CONTIENT(sc.reponses[0], ">Speichern</button>");                           /* relancé : en allemand */
        CONTIENT(sc.reponses[0], "<html lang=\"de\">");
        CONTIENT(sc.reponses[2], "allemand");
        liberer(&sc);
        poser_env("GRYM_LANGUE", "français");                                      /* la variable l'emporte */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue(base_prog, &sc, 3);
        CONTIENT(sc.reponses[0], ">Enregistrer</button>");
        liberer(&sc);
        poser_env("GRYM_LANGUE", NULL);
        /* une langue rangée que l'application ne parle plus : la langue de départ, sans message (point 4) */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue("L'application parle français et italien.\nUne note, conservée, a :\n    un texte (texte).\n"
                      "L'écran x montre :\n    un choix de langue,\n    un bouton « Enregistrer ».\n"
                      "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc, 3);
        CONTIENT(sc.reponses[0], "<html lang=\"fr\">");
        CONTIENT(sc.reponses[0], ">Enregistrer</button>");
        CONTIENT(sc.reponses[0], "<option value=\"fr\" selected>Français</option><option value=\"it\">Italiano</option>");
        NE_CONTIENT_PAS(sc.reponses[0], "class=\"message\"");
        liberer(&sc);
        /* « Passer l'application en … » range aussi son choix */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue("L'application parle français et allemand.\nUne note, conservée, a :\n    un texte (texte).\n"
                      "Passer l'application en français.\nAfficher la langue de l'application.\n", &sc, 3);
        CONTIENT(sc.reponses[0], "français");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue(base_prog, &sc, 1);
        CONTIENT(sc.reponses[0], ">Enregistrer</button>");
        liberer(&sc);
    }
    {   /* un événement qui passe en allemand puis échoue : la session reste en allemand, et le choix se range quand même
           (le passage ne se défait pas, sa mémoire non plus) */
        const char *rate =
            "L'application parle français et allemand.\n"
            "En allemand, « Enregistrer » se dit « Speichern ».\n"
            "Une note, conservée, a :\n    un texte (texte).\n"
            "L'écran x montre :\n    un choix de langue,\n    un bouton « Enregistrer ».\n"
            "Quand on clique sur « Enregistrer » dans l'écran x :\n    Passer l'application en allemand.\n    Afficher 1 / 0.\n"
            "Ouvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=Enregistrer"), get("/"));
        servir_langue(rate, &sc, 2);
        CONTIENT(sc.reponses[2], ">Speichern</button>");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue(rate, &sc, 1);
        CONTIENT(sc.reponses[0], ">Speichern</button>");
        liberer(&sc);
    }
    {   /* grym servir --sessions : le choix vaut pour la session, rien ne se range */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue(base_prog, &sc, 2);
        liberer(&sc);
        poser_env("GRYM_SESSION", "1");
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=de&valider=1"), get("/"));
        servir_langue(base_prog, &sc, 3);
        CONTIENT(sc.reponses[2], ">Speichern</button>");
        liberer(&sc);
        poser_env("GRYM_SESSION", NULL);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_langue(base_prog, &sc, 1);
        CONTIENT(sc.reponses[0], ">Enregistrer</button>");
        liberer(&sc);
    }
    {   /* une base chiffrée : le réglage se lit après le mot de passe, que la page demande dans la langue de départ (point 3) */
        const char *chiffre =
            "La base est chiffrée.\nL'application parle français et allemand.\n"
            "En allemand, « Enregistrer » se dit « Speichern ».\n"
            "Une note, conservée, a :\n    un texte (texte).\n"
            "L'écran x montre :\n    un choix de langue,\n    un bouton « Enregistrer ».\n"
            "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        mot_de_passe_essais("essai-essai");
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=de&valider=1"), get("/"));
        servir_langue(chiffre, &sc, 2);
        CONTIENT(sc.reponses[2], ">Speichern</button>");
        liberer(&sc);
        mot_de_passe_essais(NULL);
        question_suivante = 0;
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), post("q=1&c0=essai-essai"), get("/"));
        servir_langue(chiffre, &sc, 1);
        CONTIENT(sc.reponses[0], "<html lang=\"fr\">");
        CONTIENT(sc.reponses[0], "type=\"password\"");
        CONTIENT(sc.reponses[2], ">Speichern</button>");
        liberer(&sc);
        mot_de_passe_essais("essai-essai");
    }
    {   /* sans « L'application parle … », la page ne change pas : ni choix, ni attribut autre que « fr » */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir("L'écran x montre :\n    un bouton « Enregistrer ».\n"
               "Quand on clique sur « Enregistrer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        NE_CONTIENT_PAS(sc.reponses[0], "<select");
        liberer(&sc);
    }
    remove("_essai_langue/app.grym");
    remove("_essai_langue");
}

int main(void) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
#ifndef _WIN32
    unsetenv("GRYM_LANGUE");   /* l'essai ne dépend pas de l'environnement de l'appelant */
#endif
    preparer_praxis();
    mot_de_passe_essais("essai-essai");   /* Praxis a sa base chiffrée (21 octobre 2026) */
    Script sc;

    /* Jeton : la première visite pose le cookie (nommé par le port) et nettoie l'adresse */
    memset(&sc, 0, sizeof sc);
    REQUETES(grym_dupliquer("GET /?jeton=" JETON " HTTP/1.1\r\n" HOTE "\r\n"),
             grym_dupliquer("GET /?jeton=ffffffffffffffffffffffffffffffff HTTP/1.1\r\n" HOTE "\r\n"),
             get("/"));
    servir("Afficher « bonjour ».", &sc);
    CONTIENT(sc.reponses[0], "HTTP/1.1 303 See Other");
    CONTIENT(sc.reponses[0], "Set-Cookie: grym_4242=" JETON "; HttpOnly; SameSite=Strict; Path=/");
    CONTIENT(sc.reponses[0], "Location: /\r\n");
    CONTIENT(sc.reponses[1], "403 Forbidden");
    NE_CONTIENT_PAS(sc.reponses[1], "Set-Cookie");
    CONTIENT(sc.reponses[2], "bonjour");
    CONTIENT(sc.reponses[2], "Application terminée.");
    liberer(&sc);

    /* conception 7, étape 1 (grammaire 3.128) : l'attribut lang de la page est la langue de session */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"));
    servir("Afficher « bonjour ».", &sc);
    CONTIENT(sc.reponses[0], "<html lang=\"fr\">");
    liberer(&sc);
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"));
    servir("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher « bonjour ».", &sc);
    CONTIENT(sc.reponses[0], "<html lang=\"de\">");
    NE_CONTIENT_PAS(sc.reponses[0], "<html lang=\"fr\">");
    liberer(&sc);

    /* conception 7, étape 2 (grammaire 3.133, vm 2.73) : un écran rendu en allemand ; « clic=Enregistrer » vise toujours
       le nom français (point d'attention 2) ; une traduction est du texte, échappée (point 1) ; deux boutons traduits
       « OK » gardent chacun leur événement (point 4) ; le mot à taper d'une confirmation est celui qui s'affiche */
    {
        const char *src = "L'application parle français et allemand.\n"
                          "En allemand, « Enregistrer » se dit « Speichern ».\nEn allemand, « Supprimer » se dit « Löschen ».\n"
                          "En allemand, « Fermer » se dit « Schliessen ».\nEn allemand, « Saisie » se dit « Eingabe ».\n"
                          "En allemand, « Attention » se dit « <script>x</script> & co ».\n"
                          "En allemand, « Oui » se dit « OK ».\nEn allemand, « Bien » se dit « OK ».\n"
                          "En allemand, « 4 chiffres » se dit « 4 Ziffern ».\n"
                          "En allemand, « Tout effacer ? » se dit « Alles löschen? ».\nEn allemand, « effacer » se dit « löschen ».\n"
                          "En allemand, « Effacer » se dit « Leeren ».\n"
                          "L'écran x, « Saisie », montre :\n    un nom (texte), facultatif, avec l'indication « 4 chiffres »,\n"
                          "    le texte « Attention »,\n"
                          "    un bouton « Enregistrer »,\n    un bouton « Supprimer »,\n    un bouton « Fermer »,\n"
                          "    un bouton « Oui »,\n    un bouton « Bien »,\n"
                          "    un bouton « Effacer », à confirmer par « Tout effacer ? » en tapant « effacer ».\n"
                          "Quand on clique sur « Enregistrer » dans l'écran x :\n    Le nom de l'écran devient « E ».\n"
                          "Quand on clique sur « Supprimer » dans l'écran x :\n    Le nom de l'écran devient « S ».\n"
                          "Quand on clique sur « Oui » dans l'écran x :\n    Le nom de l'écran devient « O ».\n"
                          "Quand on clique sur « Bien » dans l'écran x :\n    Le nom de l'écran devient « B ».\n"
                          "Quand on clique sur « Effacer » dans l'écran x :\n    Le nom de l'écran devient « X ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\n"
                          "Passer l'application en allemand.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=&clic=Enregistrer"), get("/"),                                 /* 0, 1, 2 */
                 evenement("q=2&z0=&clic=5"), get("/"), evenement("q=3&z0=&clic=6"), get("/"),                /* 3 à 6 */
                 evenement("q=4&z0=&clic=Supprimer"), get("/"),                                              /* 7, 8 */
                 evenement("q=5&z0=&clic=7"), get("/"),                                                      /* 9, 10 */
                 evenement("q=6&z0=&confirme=7&mot_confirmation=effacer&clic=7"), get("/"),                  /* 11, 12 */
                 evenement("q=6&z0=&clic=7"), evenement("q=6&z0=&confirme=7&mot_confirmation=l%C3%B6schen&clic=7"),
                 get("/"));                                                                                  /* 13, 14, 15 */
        servir(src, &sc);
        CONTIENT(sc.reponses[0], ">Speichern</button>");
        CONTIENT(sc.reponses[0], ">Löschen</button>");
        CONTIENT(sc.reponses[0], ">Schliessen</button>");
        CONTIENT(sc.reponses[0], ">Leeren</button>");
        CONTIENT(sc.reponses[0], "Eingabe");
        CONTIENT(sc.reponses[0], "4 Ziffern");
        NE_CONTIENT_PAS(sc.reponses[0], ">Enregistrer</button>");
        NE_CONTIENT_PAS(sc.reponses[0], ">Fermer</button>");
        NE_CONTIENT_PAS(sc.reponses[0], "<script>x</script>");                  /* point 1 */
        CONTIENT(sc.reponses[0], "&lt;script&gt;x&lt;/script&gt; &amp; co");
        CONTIENT(sc.reponses[2], "value=\"E\"");                                /* point 2 */
        CONTIENT(sc.reponses[4], "value=\"O\"");                                /* point 4 : le premier « OK » */
        CONTIENT(sc.reponses[6], "value=\"B\"");                                /* point 4 : le second */
        CONTIENT(sc.reponses[8], "value=\"S\"");
        CONTIENT(sc.reponses[10], "Alles löschen?");                            /* la question, en allemand */
        CONTIENT(sc.reponses[10], "„löschen“");                               /* le mot à taper, celui qui s'affiche */
        CONTIENT(sc.reponses[12], "Das eingegebene Wort stimmt nicht überein.");   /* le mot français ne vaut pas */
        NE_CONTIENT_PAS(sc.reponses[12], "value=\"X\"");
        CONTIENT(sc.reponses[15], "value=\"X\"");
        liberer(&sc);
    }
    {   /* 3.133 : un onglet, un menu et une unité traduits ; l'unité affichée, tapée avec la valeur, est ôtée */
        const char *src = "L'application parle français et allemand.\n"
                          "En allemand, « Notes » se dit « Notizen ».\nEn allemand, « Membres » se dit « Mitglieder ».\n"
                          "En allemand, « francs » se dit « Franken ».\nEn allemand, « Lire » se dit « Lesen ».\n"
                          "L'écran x montre :\n    le menu « Membres » :\n        un bouton « Lire »,\n"
                          "    les onglets :\n        l'onglet « Notes » :\n"
                          "            un montant (nombre), facultatif, avec l'unité « francs ».\n"
                          "Quand on clique sur « Lire » dans l'écran x :\n    Afficher « reçu : » puis le montant de l'écran + 1.\n"
                          "    Fermer l'écran.\n"
                          "Passer l'application en allemand.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z5=12%20Franken&clic=Lire"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<summary>Mitglieder</summary>");
        CONTIENT(sc.reponses[0], ">Lesen</button>");
        CONTIENT(sc.reponses[0], "aria-selected=\"true\" class=\"actif\">Notizen</button>");
        CONTIENT(sc.reponses[0], "<span class=\"unite\" aria-hidden=\"true\">Franken</span>");
        NE_CONTIENT_PAS(sc.reponses[0], ">Membres<");
        NE_CONTIENT_PAS(sc.reponses[0], ">Notes</button>");
        NE_CONTIENT_PAS(sc.reponses[0], ">francs<");
        CONTIENT(sc.reponses[2], "reçu : 13");
        liberer(&sc);
    }

    /* conception 7, étape 3 (grammaire 3.138, vm 2.78) : les libellés déduits et les mots de GrymoiR en allemand ;
       « clic=Supprimer » et « clic=Fermer » visent toujours le nom français, le choix d'une ligne ouvre la fiche (point 5) */
    {
        const char *corps =
            "Un patient, conservé, a : un nom (texte), unique, un numéro RCC (texte).\n"
            "Une séance, conservée, a : un patient (patient), un motif (texte), un prix (nombre).\n"
            "Un cabinet, conservé, a : un nom (texte), unique, des patients (patient).\n"
            "Le p vaut un nouveau patient :\n    Le nom vaut « Ana ».\n    Le numéro RCC vaut « Z123 ».\nConserver p.\n"
            "Le s vaut une nouvelle séance :\n    Le patient vaut p.\n    Le motif vaut « Massage ».\n    Le prix vaut 120.\n"
            "Conserver s.\n"
            "Le c vaut un nouveau cabinet :\n    Le nom vaut « Bulle ».\nConserver c.\n"
            "L'écran des patients montre :\n    la liste des patients conservés, par nom,\n    un bouton « Nouveau patient »,\n"
            "    un bouton « Supprimer »,\n    un bouton « Fermer ».\n"
            "Quand on choisit un patient dans l'écran des patients :\n    Ouvrir la fiche du patient.\n"
            "Quand on clique sur « Nouveau patient » dans l'écran des patients :\n    Afficher « nouveau ».\n"
            "Quand on clique sur « Supprimer » dans l'écran des patients :\n    Afficher « supprimer ».\n"
            "Quand on clique sur « Fermer » dans l'écran des patients :\n    Fermer l'écran.\n"
            "Ouvrir l'écran des patients.\nOuvrir la fiche de c.\n";
        const char *entete = "L'application parle français et allemand.\n"
                             "En allemand, « Nom » se dit « Name ».\nEn allemand, « Numéro RCC » se dit « ZSR-Nummer ».\n"
                             "En allemand, « Patients » se dit « Patienten ».\n"
                             "En allemand, « Nouveau patient » se dit « Neuer Patient ».\nPasser l'application en allemand.\n";
        char *src = grym_formater("%s%s", entete, corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=Supprimer"), get("/"),                       /* 0, 1, 2 */
                 evenement("q=2&choix=0.0"), get("/"),                                      /* 3, 4 */
                 evenement("q=3&clic=Fermer"), get("/"),                                    /* 5, 6 */
                 evenement("q=4&clic=Fermer"), get("/"));                                   /* 7, 8 */
        servir(src, &sc);
        free(src);
        CONTIENT(sc.reponses[0], "<h1>Patienten</h1>");
        CONTIENT(sc.reponses[0], "<th>Name</th><th>ZSR-Nummer</th>");
        CONTIENT(sc.reponses[0], ">Neuer Patient</button>");
        CONTIENT(sc.reponses[0], ">Löschen</button>");
        CONTIENT(sc.reponses[0], ">Schliessen</button>");
        NE_CONTIENT_PAS(sc.reponses[0], ">Supprimer</button>");
        NE_CONTIENT_PAS(sc.reponses[0], "<th>Nom</th>");
        CONTIENT(sc.reponses[2], "<h2 class=\"journal\">Anzeige</h2><pre class=\"sortie\">supprimer");   /* le clic a joué */
        CONTIENT(sc.reponses[4], "<h1>Ana</h1>");                                      /* la ligne choisie : sa fiche */
        CONTIENT(sc.reponses[4], "<p class=\"texte\">Name : Ana</p>");
        CONTIENT(sc.reponses[4], "<p class=\"texte\">ZSR-Nummer : Z123</p>");
        CONTIENT(sc.reponses[4], "Summe");
        NE_CONTIENT_PAS(sc.reponses[4], "Total");
        CONTIENT(sc.reponses[4], ">Schliessen</button>");
        CONTIENT(sc.reponses[4], ">Bearbeiten</button>");                              /* la table livrée (revue, I1) */
        NE_CONTIENT_PAS(sc.reponses[4], ">Modifier</button>");
        CONTIENT(sc.reponses[6], "<h1>Patienten</h1>");                                /* « clic=Fermer » a fermé la fiche */
        CONTIENT(sc.reponses[8], "<p class=\"texte\">Patienten: keine</p>");
        CONTIENT(sc.reponses[8], "<p class=\"texte\">Name : Bulle</p>");
        liberer(&sc);
        /* le même programme sans déclaration : la sortie d'avant l'étape 3 */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=Supprimer"), get("/"), evenement("q=2&choix=0.0"), get("/"),
                 evenement("q=3&clic=Fermer"), get("/"), evenement("q=4&clic=Fermer"), get("/"));
        servir(corps, &sc);
        CONTIENT(sc.reponses[0], "<h1>Patients</h1>");
        CONTIENT(sc.reponses[0], "<th>Nom</th><th>Numéro RCC</th>");
        CONTIENT(sc.reponses[0], ">Nouveau patient</button>");
        CONTIENT(sc.reponses[0], ">Supprimer</button>");
        CONTIENT(sc.reponses[0], ">Fermer</button>");
        CONTIENT(sc.reponses[2], "<h2 class=\"journal\">Affichage</h2><pre class=\"sortie\">supprimer");
        CONTIENT(sc.reponses[4], "<p class=\"texte\">Nom : Ana</p>");
        CONTIENT(sc.reponses[4], "<p class=\"texte\">Numéro RCC : Z123</p>");
        CONTIENT(sc.reponses[4], ">Total<");
        CONTIENT(sc.reponses[6], "<h1>Patients</h1>");
        CONTIENT(sc.reponses[8], "<p class=\"texte\">Patients : aucun</p>");
        liberer(&sc);
    }

    /* conception 7, étape 3, tâche 2 (grammaire 3.138, § 26.2) : les valeurs permises s'affichent traduites (boutons radio
       d'un écran, propositions et valeur actuelle d'un formulaire) et reviennent en français ; le français envoyé aussi */
    {
        const char *entete = "L'application parle français et allemand.\n"
                             "En allemand, « à payer » se dit « zu bezahlen ».\nEn allemand, « payée » se dit « bezahlt ».\n"
                             "Passer l'application en allemand.\n";
        const char *corps =
            "Une facture, conservée, a : un numéro (nombre entier), unique, un paiement (« à payer » ou « payée »), "
            "« à payer » au départ.\n"
            "Le f vaut une nouvelle facture :\n    Le numéro vaut 1.\n    Le paiement vaut « à payer ».\nConserver f.\n"
            "L'écran x montre :\n    un état (« à payer » ou « payée »), « à payer » au départ,\n    un bouton « OK ».\n"
            "Quand on clique sur « OK » dans l'écran x :\n    Afficher l'état de l'écran suivi de « ».\n    Fermer l'écran.\n"
            "Ouvrir l'écran x.\nSaisir à nouveau f.\nAfficher le paiement de f suivi de « ».\n";
        char *src = grym_formater("%s%s", entete, corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=bezahlt&clic=OK"), get("/"),                    /* 0, 1, 2 */
                 post("q=2&c0=1&c1=bezahlt&action=envoyer"), get("/"));                      /* 3, 4 */
        servir(src, &sc);
        free(src);
        CONTIENT(sc.reponses[0], "value=\"zu bezahlen\" checked");
        CONTIENT(sc.reponses[0], "value=\"bezahlt\"");
        NE_CONTIENT_PAS(sc.reponses[0], "payée");
        CONTIENT(sc.reponses[2], "<option value=\"zu bezahlen\" selected>zu bezahlen</option>"   /* le formulaire de f */
                                 "<option value=\"bezahlt\">bezahlt</option>");
        NE_CONTIENT_PAS(sc.reponses[2], "à payer");
        CONTIENT(sc.reponses[4], "payée\npayée");                                            /* l'écran, puis la base */
        NE_CONTIENT_PAS(sc.reponses[4], "Erreur");
        liberer(&sc);
        /* le français envoyé dans l'écran allemand revient tel quel */
        src = grym_formater("%s%s", entete, corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=pay%C3%A9e&clic=OK"), get("/"),
                 post("q=2&c0=1&c1=pay%C3%A9e&action=envoyer"), get("/"));
        servir(src, &sc);
        free(src);
        CONTIENT(sc.reponses[4], "payée\npayée");
        liberer(&sc);
        /* sans déclaration : le français, comme avant */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=pay%C3%A9e&clic=OK"), get("/"),
                 post("q=2&c0=1&c1=pay%C3%A9e&action=envoyer"), get("/"));
        servir(corps, &sc);
        CONTIENT(sc.reponses[0], "value=\"à payer\" checked");
        CONTIENT(sc.reponses[2], "<option value=\"payée\">");
        CONTIENT(sc.reponses[4], "payée\npayée");
        liberer(&sc);
    }

    /* revue de l'étape 3, I1 : « Modifier » de la fiche se montre « Bearbeiten » sans catalogue ; « clic=Modifier » vise
       toujours le français et ouvre le formulaire */
    {
        const char *src = "L'application parle français et allemand.\nPasser l'application en allemand.\n"
                          "Un patient, conservé, a : un nom (texte), unique.\n"
                          "Le p vaut un nouveau patient :\n    Le nom vaut « Ana ».\nConserver p.\nOuvrir la fiche de p.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=Modifier"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], ">Bearbeiten</button>");
        CONTIENT(sc.reponses[0], ">Schliessen</button>");
        CONTIENT(sc.reponses[2], "value=\"Ana\"");                                     /* le formulaire de p : le clic a joué */
        NE_CONTIENT_PAS(sc.reponses[2], ">Bearbeiten</button>");
        liberer(&sc);
    }

    /* revue de l'étape 3, M1 : « Affichage » suit l'ordre de § 26.2, le catalogue du développeur d'abord */
    {
        const char *corps = "Afficher « salut ».\nL'écran x montre :\n    un bouton « OK ».\n"
                            "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        char *src = grym_formater("L'application parle français et allemand.\nEn allemand, « Affichage » se dit « Ausgabe ».\n"
                                  "Passer l'application en allemand.\n%s", corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        free(src);
        CONTIENT(sc.reponses[0], "<h2 class=\"journal\">Ausgabe</h2><pre class=\"sortie\">salut");
        NE_CONTIENT_PAS(sc.reponses[0], "Anzeige");
        liberer(&sc);
        src = grym_formater("L'application parle français et allemand.\nPasser l'application en allemand.\n%s", corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        free(src);
        CONTIENT(sc.reponses[0], "<h2 class=\"journal\">Anzeige</h2><pre class=\"sortie\">salut");   /* la table livrée */
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(corps, &sc);
        CONTIENT(sc.reponses[0], "<h2 class=\"journal\">Affichage</h2><pre class=\"sortie\">salut");  /* sans déclaration */
        liberer(&sc);
    }

    /* revue de l'étape 3, M2 : un texte calculé d'écran qui contient une valeur permise (TRADUIRE_VALEUR) ; « suivi de »
       hors écran reste français */
    {
        const char *corps =
            "Une facture, conservée, a : un numéro (nombre entier), un paiement (« à payer » ou « payée »).\n"
            "Le f vaut une nouvelle facture :\n    Le numéro vaut 1.\n    Le paiement vaut « payée ».\n"
            "Afficher le paiement de f suivi de « ».\n"
            "L'écran x montre :\n    le texte « Status: » suivi du paiement de f,\n    un bouton « OK ».\n"
            "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        char *src = grym_formater("L'application parle français et allemand.\n"
                                  "En allemand, « à payer » se dit « zu bezahlen ».\nEn allemand, « payée » se dit « bezahlt ».\n"
                                  "Passer l'application en allemand.\n%s", corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        free(src);
        CONTIENT(sc.reponses[0], "Status:bezahlt");
        CONTIENT(sc.reponses[0], "<pre class=\"sortie\">payée");                      /* « suivi de » : le français */
        liberer(&sc);
        /* la déclaration, sans catalogue ni mot de la table livrée : exactement le français */
        src = grym_formater("L'application parle français et allemand.\nPasser l'application en allemand.\n%s", corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        free(src);
        CONTIENT(sc.reponses[0], "Status:payée");
        NE_CONTIENT_PAS(sc.reponses[0], "bezahlt");
        char *allemand = sc.reponses[0] ? grym_dupliquer(sc.reponses[0]) : NULL;
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(corps, &sc);
        CONTIENT(sc.reponses[0], "Status:payée");
        /* le même écran que le français, hors l'attribut lang et le titre du journal (« Anzeige ») */
        const char *a = allemand ? strstr(allemand, "Status:") : NULL, *f = sc.reponses[0] ? strstr(sc.reponses[0], "Status:") : NULL;
        total++;
        if (!a || !f || strncmp(a, f, strcspn(f, "<")) != 0) { echecs++; printf("ÉCHEC (ligne %d) : texte calculé sans catalogue\n", __LINE__); }
        free(allemand);
        liberer(&sc);
    }

    /* Attaques : autre hôte (DNS), sans cookie, mauvais cookie, envoi sans ou avec une autre origine */
    memset(&sc, 0, sizeof sc);
    REQUETES(grym_dupliquer("GET / HTTP/1.1\r\nHost: evil.example:4242\r\n" COOKIE "\r\n"),
             grym_dupliquer("GET / HTTP/1.1\r\n" HOTE "\r\n"),
             grym_dupliquer("GET / HTTP/1.1\r\n" HOTE "Cookie: grym_4242=0123456789abcdef0123456789abcdee\r\n\r\n"),
             grym_dupliquer("GET / HTTP/1.1\r\n" HOTE "Cookie: grym_4243=" JETON "\r\n\r\n"),
             grym_dupliquer("POST /reponse HTTP/1.1\r\n" HOTE COOKIE "Content-Length: 11\r\n\r\nq=1&c0=12&"),
             grym_dupliquer("POST /reponse HTTP/1.1\r\n" HOTE COOKIE "Origin: http://evil.example\r\n"
                            "Content-Length: 10\r\n\r\nq=1&c0=12&"),
             grym_dupliquer("POST /reponse HTTP/1.1\r\n" HOTE COOKIE "Origin: null\r\n"
                            "Content-Length: 10\r\n\r\nq=1&c0=12&"),
             grym_dupliquer("GET / HTTP/1.1\r\n" HOTE HOTE COOKIE "\r\n"),
             grym_dupliquer("n'importe quoi\r\n\r\n"),
             get("/ailleurs"),
             get("/style.css"),
             post("q=1&c0=12&action=envoyer"),
             get("/"));
    servir("Le x vaut la réponse en nombre à « Âge ? ».\nAfficher x + 1.", &sc);
    for (int k = 0; k < 7; k++) CONTIENT(sc.reponses[k], "403 Forbidden");
    CONTIENT(sc.reponses[7], "400 Bad Request");
    CONTIENT(sc.reponses[8], "400 Bad Request");
    CONTIENT(sc.reponses[9], "404 Not Found");
    CONTIENT(sc.reponses[10], "text/css");
    CONTIENT(sc.reponses[11], "303 See Other");
    CONTIENT(sc.reponses[12], "13");
    /* chaque réponse porte la politique de contenu stricte */
    for (size_t k = 0; k < sc.nr; k++) CONTIENT(sc.reponses[k], "Content-Security-Policy: default-src 'none'");
    /* un script ne vient que de la page elle-même : jamais en ligne, jamais d'ailleurs */
    for (size_t k = 0; k < sc.nr; k++) CONTIENT(sc.reponses[k], "script-src 'self';");
    for (size_t k = 0; k < sc.nr; k++) NE_CONTIENT_PAS(sc.reponses[k], "unsafe-inline");
    for (size_t k = 0; k < sc.nr; k++) CONTIENT(sc.reponses[k], "X-Content-Type-Options: nosniff");
    /* same-origin, jamais no-referrer : sinon un navigateur envoie « Origin: null » avec chaque formulaire */
    for (size_t k = 0; k < sc.nr; k++) CONTIENT(sc.reponses[k], "Referrer-Policy: same-origin\r\n");
    liberer(&sc);

    /* Une question : la page, un refus qui garde la saisie, puis la bonne réponse */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"), post("q=1&c0=douze&action=envoyer"), get("/"), post("q=1&c0=12&action=envoyer"), get("/"));
    servir("Afficher « Bienvenue ».\nLe x vaut la réponse en nombre à « Âge ? ».\nAfficher x + 1.", &sc);
    CONTIENT(sc.reponses[0], "<pre class=\"sortie\">Bienvenue\n</pre>");
    CONTIENT(sc.reponses[0], "<input type=\"hidden\" name=\"q\" value=\"1\">");
    CONTIENT(sc.reponses[0], "<label for=\"c0\">Âge ?</label>");
    CONTIENT(sc.reponses[0], "autofocus");
    CONTIENT(sc.reponses[2], "« douze » n&#39;est pas un nombre.");
    CONTIENT(sc.reponses[2], "value=\"douze\"");
    NE_CONTIENT_PAS(sc.reponses[2], "Tape « . »");   /* une convention de la console */
    CONTIENT(sc.reponses[4], "Bienvenue\n13");
    liberer(&sc);

    /* Numéros : une réponse à une question close ne répond à rien (décision 6) */
    memset(&sc, 0, sizeof sc);
    REQUETES(post("q=1&c0=a&action=envoyer"), post("q=1&c0=b&action=envoyer"), get("/"),
             post("q=2&c0=c&action=envoyer"), get("/"));
    servir("Le x vaut la réponse à « Un ? ».\nLe y vaut la réponse à « Deux ? ».\nAfficher x puis y.", &sc);
    CONTIENT(sc.reponses[2], "Cette question a déjà reçu sa réponse.");
    CONTIENT(sc.reponses[2], "value=\"2\"");
    CONTIENT(sc.reponses[4], "a c");
    liberer(&sc);

    /* Annuler : un bouton, rattrapé par Essayer comme le point de la console */
    memset(&sc, 0, sizeof sc);
    REQUETES(post("q=1&c0=&action=annuler"), get("/"));
    servir("Essayer :\n    Le x vaut la réponse à « ? ».\nEn cas d'échec, afficher le motif de l'échec.", &sc);
    CONTIENT(sc.reponses[1], "Saisie annulée.");
    liberer(&sc);

    /* Échappement : rien d'affiché ni de saisi ne devient du HTML */
    memset(&sc, 0, sizeof sc);
    REQUETES(post("q=1&c0=%3Cb%3Egras%3C%2Fb%3E%22&action=envoyer"), get("/"));
    servir("Afficher « <script>alert(1)</script> ».\nLe x vaut la réponse à « ? ».\nAfficher x.", &sc);
    CONTIENT(sc.reponses[1], "&lt;script&gt;alert(1)&lt;/script&gt;");
    CONTIENT(sc.reponses[1], "&lt;b&gt;gras&lt;/b&gt;&quot;");
    NE_CONTIENT_PAS(sc.reponses[1], "<script>");
    NE_CONTIENT_PAS(sc.reponses[1], "<b>");
    liberer(&sc);

    /* Formulaire d'une entité : les champs acceptés restent, en lecture seule */
    memset(&sc, 0, sizeof sc);
    REQUETES(post("q=1&c0=Ana&c1=x&action=envoyer"), get("/"), post("q=1&c1=21.09.1990&action=envoyer"), get("/"));
    servir("Un contact, conservé, a : un nom (texte), unique, une naissance (date).\n"
           "Le c vaut un nouveau contact saisi.\nConserver c.\nAfficher nom du c puis naissance du c.", &sc);
    CONTIENT(sc.reponses[1], "name=\"c0\" value=\"Ana\" readonly");
    CONTIENT(sc.reponses[1], "n&#39;est pas une date");
    CONTIENT(sc.reponses[3], "Ana 21.09.1990");
    liberer(&sc);

    /* Modifier : valeur actuelle préremplie, case « vider » pour un champ facultatif */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"), post("q=1&c0=Ana&c1=21.09.1990&v1=1&action=envoyer"), get("/"));
    servir("Un contact, conservé, a : un nom (texte), une naissance (date), facultative.\n"
           "Le c vaut un nouveau contact :\n    Le nom vaut « Ana ».\n    La naissance vaut 01.01.2000.\nConserver c.\n"
           "Saisir à nouveau c.\nAfficher naissance du c.", &sc);
    CONTIENT(sc.reponses[0], "value=\"01.01.2000\"");
    CONTIENT(sc.reponses[0], "name=\"v1\" value=\"1\"> vider");
    CONTIENT(sc.reponses[2], "absent");
    liberer(&sc);

    /* Effacer l'écran vide l'affichage ; une erreur s'affiche dans la page finale */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"));
    servir("Afficher « avant ».\nEffacer l'écran.\nAfficher « après ».\nAfficher 1 ÷ 0.", &sc);
    NE_CONTIENT_PAS(sc.reponses[0], "avant");
    CONTIENT(sc.reponses[0], "après");
    CONTIENT(sc.reponses[0], "Erreur, ligne 4 : Division par zéro.");
    liberer(&sc);

    /* Plus de requêtes pendant une question : la fin de l'entrée, comme en console */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"));
    servir("Le x vaut la réponse à « Nom ? ».", &sc);
    total++;
    if (sc.nr != 1) { echecs++; printf("ÉCHEC : une seule réponse attendue\n"); }
    liberer(&sc);

    /* Corps mal encodé : refusé comme une réponse vide, jamais comme un octet nul */
    memset(&sc, 0, sizeof sc);
    REQUETES(post("q=1&c0=a%00b&action=envoyer"), post("q=1&c0=ok&action=envoyer"), get("/"));
    servir("Le x vaut la réponse à « ? ».\nAfficher « [ » suivi de x suivi de « ] ».", &sc);
    CONTIENT(sc.reponses[2], "[ok]");
    NE_CONTIENT_PAS(sc.reponses[2], "[a");
    liberer(&sc);

    /* --- v2.0-b (docs/v2.md, § 10) --- */
#define COMPOSITEURS "Un compositeur, conservé, a : un nom (texte), unique.\nUne pièce, conservée, a : un titre (texte), " \
    "un compositeur (compositeur), une date (date), facultative, un prix (nombre), une édition (vrai ou faux), " \
    "un tirage (vrai ou faux), facultatif.\nPour mettre un nom :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut nom.\n" \
    "    Conserver c.\nMettre « Zoé ».\nMettre « Bach ».\nMettre « élodie ».\nMettre « Oublié ».\n" \
    "Supprimer le compositeur conservé dont le nom est « Oublié ».\n"
    /* liens : les clés en suggestions, ordre du dictionnaire, corbeille exclue ; oui/non ; pavé numérique */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"), post("q=1&c0=T&c1=Zoé&c2=&c3=12,5&c4=non&c5=&action=envoyer"), get("/"));
    servir(COMPOSITEURS "La p vaut une nouvelle pièce saisie.\nConserver p.\n"
           "Afficher nom du compositeur de p puis prix de p puis édition de p puis tirage de p.", &sc);
    CONTIENT(sc.reponses[0], "<select id=\"c1\" name=\"c1\"><option value=\"\" selected></option><option value=\"Bach\">Bach</option>"
                             "<option value=\"élodie\">élodie</option><option value=\"Zoé\">Zoé</option></select>");
    NE_CONTIENT_PAS(sc.reponses[0], "<datalist");
    /* la mémoire de saisie du navigateur, rangée par nom de champ (c0, c1…), mélangerait toutes les questions */
    CONTIENT(sc.reponses[0], "<form class=\"question\" method=\"post\" action=\"/reponse\" autocomplete=\"off\">");
    NE_CONTIENT_PAS(sc.reponses[0], "Oublié");
    CONTIENT(sc.reponses[0], "name=\"c3\" value=\"\" inputmode=\"decimal\"");
    CONTIENT(sc.reponses[0], "<select id=\"c4\" name=\"c4\"><option value=\"\" selected></option><option value=\"oui\">oui</option>");
    CONTIENT(sc.reponses[0], "<select id=\"c5\" name=\"c5\"><option value=\"\" selected></option>");
    CONTIENT(sc.reponses[2], "Zoé 12,5 faux absent");
    liberer(&sc);

    /* modifier : le lien actuel est choisi ; dans la corbeille, il reste proposé et choisi, jamais perdu */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"), post("q=1&c0=T&c1=Oublié&c2=&c3=1&c4=oui&c5=&action=envoyer"), get("/"));
    servir(COMPOSITEURS "Rétablir le compositeur supprimé dont le nom est « Oublié ».\n"
           "La p vaut une nouvelle pièce :\n    Le titre vaut « T ».\n"
           "    Le compositeur vaut le compositeur conservé dont le nom est « Oublié ».\n"
           "    Le prix vaut 1.\n    L'édition vaut vrai.\nConserver p.\n"
           "Supprimer le compositeur conservé dont le nom est « Oublié ».\n"
           "Saisir à nouveau p.\nAfficher nom du compositeur de p.", &sc);
    CONTIENT(sc.reponses[0], "<select id=\"c1\" name=\"c1\"><option value=\"\"></option>"
                             "<option value=\"Oublié\" selected>Oublié</option><option value=\"Bach\">Bach</option>");
    liberer(&sc);

    /* plus de 1000 objets : le champ texte à suggestions revient, avec les 1000 premières clés */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"));
    servir("Un compositeur, conservé, a : un nom (texte), unique.\nUne pièce, conservée, a : un compositeur (compositeur).\n"
           "Pour peupler :\n    Pour chaque i de 1 à 1001 :\n        Le c vaut un nouveau compositeur :\n"
           "            Le nom vaut « C » suivi de i.\n        Conserver c.\n"
           "Peupler.\nLa p vaut une nouvelle pièce saisie.", &sc);
    CONTIENT(sc.reponses[0], "list=\"l0\" autocomplete=\"off\"");
    NE_CONTIENT_PAS(sc.reponses[0], "<select");
    liberer(&sc);

    /* téléversement : jamais sur le disque, le nom réduit à son dernier segment, l'image affichée à sa place */
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"),
             post_multi(PART("q", "1") PARTF("c0", "", "") PART("action", "envoyer") "--XyZ--\r\n"),
             post_multi(PART("q", "1") PARTF("c0", "notes.txt", "du texte") PART("action", "envoyer") "--XyZ--\r\n"),
             get("/"),
             post_multi(PART("q", "1") PARTF("c0", "../../etc/a.png", PNG) PART("action", "envoyer") "--XyZ--\r\n"),
             get("/"), get("/image/1"), get("/image/2"), get("/image/x"));
    servir("Une fiche, conservée, a : une photo (image).\nLa f vaut une nouvelle fiche saisie.\nConserver f.\n"
           "Afficher « Voici » puis photo de f puis « : » puis nom de fichier de photo de f.", &sc);
    CONTIENT(sc.reponses[0], "enctype=\"multipart/form-data\"");
    CONTIENT(sc.reponses[0], "<input type=\"file\" id=\"c0\" name=\"c0\" accept=\"image/png,image/jpeg,image/gif,image/webp\"");
    CONTIENT(sc.reponses[3], "n&#39;est pas une image");
    CONTIENT(sc.reponses[5], "Voici <img src=\"/image/1\" alt=\"une image PNG de 13 octets\"> : a.png");
    CONTIENT(sc.reponses[6], "Content-Type: image/png\r\n");
    CONTIENT(sc.reponses[6], "Content-Length: 13\r\n");
    CONTIENT(sc.reponses[6], "\r\n\r\n" PNG);
    CONTIENT(sc.reponses[7], "404 Not Found");
    CONTIENT(sc.reponses[8], "404 Not Found");
    liberer(&sc);

    /* aucun fichier choisi : une réponse est attendue ; modifier garde le fichier actuel */
    {
        FILE *f = fopen("_essai_contrat.txt", "wb");
        if (f) { fputs("contrat", f); fclose(f); }
    }
    memset(&sc, 0, sizeof sc);
    REQUETES(post_multi(PART("q", "1") PARTF("c0", "", "") PART("action", "envoyer") "--XyZ--\r\n"), get("/"),
             post_multi(PART("q", "1") PART("action", "annuler") "--XyZ--\r\n"),
             get("/"), post_multi(PART("q", "2") PARTF("c0", "", "") PART("action", "envoyer") "--XyZ--\r\n"), get("/"));
    servir("Une fiche, conservée, a : un contrat (fichier).\nLa f vaut une nouvelle fiche :\n"
           "    Le contrat vaut le fichier « _essai_contrat.txt ».\nConserver f.\n"
           "Essayer :\n    La g vaut une nouvelle fiche saisie.\nEn cas d'échec, afficher le motif de l'échec.\n"
           "Saisir à nouveau f.\nAfficher nom de fichier de contrat de f.", &sc);
    CONTIENT(sc.reponses[1], "Une réponse est attendue.");
    CONTIENT(sc.reponses[3], "Saisie annulée.");
    CONTIENT(sc.reponses[3], "<span class=\"actuel\">actuel : _essai_contrat.txt</span>");
    CONTIENT(sc.reponses[5], "_essai_contrat.txt\n</pre>");
    liberer(&sc);
    remove("_essai_contrat.txt");

    /* un envoi mal formé ; « Effacer l'écran » retire les images du fil */
    memset(&sc, 0, sizeof sc);
    REQUETES(grym_formater("POST /reponse HTTP/1.1\r\n" HOTE COOKIE ORIGINE
                           "Content-Type: multipart/form-data; boundary=XyZ\r\nContent-Length: 9\r\n\r\ncharabia!"),
             post_multi(PART("q", "1") PARTF("c0", "a.png", PNG) PART("action", "envoyer") "--XyZ--\r\n"),
             get("/"), get("/image/1"));
    servir("Une fiche, conservée, a : une photo (image).\nLa f vaut une nouvelle fiche saisie.\n"
           "Afficher photo de f.\nEffacer l'écran.\nAfficher « vide ».", &sc);
    CONTIENT(sc.reponses[0], "400 Bad Request");
    NE_CONTIENT_PAS(sc.reponses[2], "<img");
    CONTIENT(sc.reponses[3], "404 Not Found");
    liberer(&sc);

    /* --- La fiche d'un objet : un tableau, une image servie à part, tout échappé (§ 20) --- */
    {
        FILE *f = fopen("_essai_fiche.png", "wb");
        if (f) { fputs(PNG, f); fclose(f); }
    }
    memset(&sc, 0, sizeof sc);
    REQUETES(get("/"), get("/image/1"));
    servir("Un membre, conservé, a : un nom (texte), une photo (image), un parrain (membre), facultatif.\n"
           "Le m vaut un nouveau membre :\n    Le nom vaut « <b>Ana</b> ».\n    La photo vaut le fichier « _essai_fiche.png ».\n"
           "Afficher « avant ».\nAfficher la fiche de m.\nAfficher « après ».", &sc);
    CONTIENT(sc.reponses[0], "avant\n</pre><table class=\"fiche\"><caption>Membre</caption>");
    CONTIENT(sc.reponses[0], "<tr><th>Nom</th><td>&lt;b&gt;Ana&lt;/b&gt;</td></tr>");
    CONTIENT(sc.reponses[0], "<tr><th>Photo</th><td><img src=\"/image/1\" alt=\"une image PNG de 13 octets\"></td></tr>");
    CONTIENT(sc.reponses[0], "<tr><th>Parrain</th><td>absent</td></tr></table><pre class=\"sortie\">après");
    NE_CONTIENT_PAS(sc.reponses[0], "<b>Ana");
    CONTIENT(sc.reponses[1], "Content-Type: image/png");
    liberer(&sc);
    remove("_essai_fiche.png");


    /* --- W1 : les écrans dans le navigateur (docs/web.md, § 3 et § 5) --- */
    verifier_jetons();
    {
        const char *src =
            "Un compositeur, conservé, a : un nom (texte), unique, une naissance (date), facultative.\n"
            "Pour remplir un nom :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut nom.\n    Conserver c.\n"
            "Remplir « Liszt ».\nRemplir « <script>alert(1)</script> ».\n"
            "L'écran des compositeurs montre :\n    le texte « Nos compositeurs »,\n"
            "    la liste des compositeurs conservés, par nom,\n    un bouton « Nouveau »,\n    un bouton « Échouer »,\n"
            "    un bouton « Fermer ».\n"
            "Quand on choisit un compositeur dans l'écran des compositeurs :\n    Ouvrir la fiche du compositeur.\n"
            "Quand on clique sur « Nouveau » dans l'écran des compositeurs :\n    Le c vaut un nouveau compositeur saisi.\n"
            "    Conserver c.\n"
            "Quand on clique sur « Échouer » dans l'écran des compositeurs :\n    Le e vaut un nouveau compositeur :\n"
            "        Le nom vaut « Fantôme ».\n    Conserver e.\n    Afficher 1 ÷ 0.\n"
            "Quand on clique sur « Fermer » dans l'écran des compositeurs :\n    Fermer l'écran.\n"
            "Ouvrir l'écran des compositeurs.\n"
            "Afficher le nombre de compositeurs conservés.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"),                                          /* 0 : l'écran, attente 1 */
                 evenement("q=1&choix=1.1"),                        /* 1 : Liszt → sa fiche par-dessus, attente 2 */
                 get("/"),                                          /* 2 : la fiche */
                 evenement("q=2&clic=3"),                           /* 3 : « Fermer » de la fiche, attente 3 */
                 get("/"),                                          /* 4 */
                 evenement("q=3&clic=2"),                           /* 5 : « Nouveau » : une question, n° 4 */
                 get("/"),                                          /* 6 : la question */
                 post("q=4&c0=Chopin&c1=&action=envoyer"),          /* 7 : attente 5 */
                 get("/"),                                          /* 8 */
                 evenement("q=5&clic=3"),                           /* 9 : « Échouer », attente 6 */
                 get("/"),                                          /* 10 */
                 evenement("q=1&clic=4"),                           /* 11 : un écran d'hier */
                 get("/"),                                          /* 12 */
                 grym_dupliquer("POST /evenement HTTP/1.1\r\n" HOTE COOKIE "Origin: http://evil.example\r\n"
                                "Content-Length: 10\r\n\r\nq=6&clic=4"),   /* 13 : autre origine */
                 evenement("q=6&fermer=1"),                         /* 14 : la croix : l'écran se ferme */
                 get("/"));                                         /* 15 : la page finale */
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<h1>Compositeurs</h1>");
        CONTIENT(sc.reponses[0], "<p class=\"texte\">Nos compositeurs</p>");
        CONTIENT(sc.reponses[0], "<form class=\"ecran\" method=\"post\" action=\"/evenement\" autocomplete=\"off\">"
                                 "<input type=\"hidden\" name=\"q\" value=\"1\">");
        CONTIENT(sc.reponses[0], "<th>Nom</th><th>Naissance</th>");
        /* par nom : « <script>… » avant « Liszt » ; échappé, jamais du HTML (docs/web.md, § 2.1) */
        CONTIENT(sc.reponses[0], "<button class=\"ligne\" name=\"choix\" value=\"1.0\">&lt;script&gt;alert(1)&lt;/script&gt;</button>");
        CONTIENT(sc.reponses[0], "<button class=\"ligne\" name=\"choix\" value=\"1.1\">Liszt</button>");
        NE_CONTIENT_PAS(sc.reponses[0], "<script>");
        CONTIENT(sc.reponses[0], "<div class=\"boutons\"><button name=\"clic\" value=\"2\">Nouveau</button>"
                                 "<button name=\"clic\" value=\"3\">Échouer</button><button name=\"clic\" value=\"4\">Fermer</button></div>");
        CONTIENT(sc.reponses[0], "<body class=\"accueil\">");
        NE_CONTIENT_PAS(sc.reponses[0], "<noscript>");   /* aucune zone : rien à valider */
        CONTIENT(sc.reponses[1], "303 See Other");
        /* la fiche, par-dessus : le fil rappelle l'écran du dessous */
        CONTIENT(sc.reponses[2], "<p class=\"fil\">Compositeurs</p>");
        CONTIENT(sc.reponses[2], "<h1>Liszt</h1>");
        CONTIENT(sc.reponses[2], "<p class=\"texte\">Nom : Liszt</p>");
        CONTIENT(sc.reponses[2], "<button name=\"clic\" value=\"3\">Fermer</button>");
        NE_CONTIENT_PAS(sc.reponses[2], "class=\"accueil\"");
        /* retour à l'écran : la ligne choisie le reste */
        CONTIENT(sc.reponses[4], "<tr class=\"choisie\"><td class=\"selection\"><input type=\"radio\" name=\"s1\" value=\"1\" "
                                 "aria-label=\"Sélectionner la ligne 2\" checked></td><td data-colonne=\"Nom\"><button class=\"ligne\" name=\"choix\" value=\"1.1\">Liszt");
        NE_CONTIENT_PAS(sc.reponses[4], "class=\"fil\"");
        CONTIENT(sc.reponses[6], "<form class=\"question\"");
        CONTIENT(sc.reponses[8], "value=\"1.1\">Chopin</button>");
        /* Chopin s'insère au-dessus de Liszt : le choix suit Liszt, pas son ancien rang */
        CONTIENT(sc.reponses[8], "<tr class=\"choisie\"><td class=\"selection\"><input type=\"radio\" name=\"s1\" value=\"2\" "
                                 "aria-label=\"Sélectionner la ligne 3\" checked></td><td data-colonne=\"Nom\"><button class=\"ligne\" name=\"choix\" value=\"1.2\">Liszt");
        /* l'événement raté : le message sous le titre, rien de conservé, l'écran reste ouvert */
        CONTIENT(sc.reponses[10], "<p class=\"message\" role=\"alert\">Division par zéro.</p>");
        NE_CONTIENT_PAS(sc.reponses[10], "Fantôme");
        CONTIENT(sc.reponses[11], "303 See Other");
        CONTIENT(sc.reponses[12], "<p class=\"avis\">Cet écran a changé depuis : voici son état actuel.</p>");
        CONTIENT(sc.reponses[13], "403 Forbidden");
        CONTIENT(sc.reponses[15], "Application terminée.");
        CONTIENT(sc.reponses[15], "3\n");
        NE_CONTIENT_PAS(sc.reponses[15], "class=\"erreur\"");
        liberer(&sc);
    }
    for (int sens = 0; sens < 2; sens++) {   /* « , par date puis heure » (2.66) : à date égale, l'heure ; « décroissant »
                                                 ne renverse que la date */
        char src[1024];
        snprintf(src, sizeof src,
            "Une séance, conservée, a : un nom (texte), une date (date), une heure (heure).\n"
            "Pour noter un nom et une date et une heure :\n    Le s vaut une nouvelle séance :\n        Le nom vaut nom.\n"
            "        La date vaut date.\n        L'heure vaut heure.\n    Conserver s.\n"
            "Noter « B-mardi-17 » et 03.11.2026 et 17:00.\nNoter « A-lundi » et 02.11.2026 et 18:00.\n"
            "Noter « C-mardi-09 » et 03.11.2026 et 09:00.\n"
            "L'écran des séances montre :\n    la liste des séances conservées, par date%s puis heure, avec le nom.\n"
            "Ouvrir l'écran des séances.\n", sens ? " décroissant" : "");
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        const char *r = sc.reponses[0];
        const char *x = strstr(r, sens ? "C-mardi-09" : "A-lundi");
        const char *y = x ? strstr(x, sens ? "B-mardi-17" : "C-mardi-09") : NULL;
        const char *z = y ? strstr(y, sens ? "A-lundi" : "B-mardi-17") : NULL;
        total++;
        if (!z) { echecs++; printf("ÉCHEC (test ligne %d) : par date%s puis heure\n", __LINE__, sens ? " décroissant" : ""); }
        liberer(&sc);
    }
    {   /* 3.67, § 22.30 : « L'écran … permet d'annuler. » : « Annuler » et « Refaire » sur la ligne du titre, éteints
           tant qu'il n'y a rien ; un geste se défait, se refait ; un écran qui ne le permet pas n'en montre rien */
        const char *src =
            "Un plan, conservé, a : un nom (texte), unique.\n"
            "L'écran du montage montre :\n    la liste des plans conservés, par nom,\n    un bouton « Ajouter »,\n"
            "    un bouton « Autre ».\n"
            "L'écran du montage permet d'annuler.\n"
            "Quand on clique sur « Ajouter » dans l'écran du montage :\n    Le p vaut un nouveau plan :\n"
            "        Le nom vaut « Ouverture ».\n    Conserver le p.\n"
            "L'écran sans retour montre :\n    le texte « Ici, rien ne se défait ».\n"
            "Quand on clique sur « Autre » dans l'écran du montage :\n    Ouvrir l'écran sans retour.\n"
            "Ouvrir l'écran du montage.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"),                              /* 0 : rien à défaire */
                 evenement("q=1&clic=1"),               /* 1 : « Ajouter » */
                 get("/"),                              /* 2 : un geste à défaire */
                 evenement("q=2&defaire=1"),            /* 3 */
                 get("/"),                              /* 4 : défait ; à refaire */
                 evenement("q=3&refaire=1"),            /* 5 */
                 get("/"),                              /* 6 : refait */
                 evenement("q=4&refaire=1"),            /* 7 : rien à refaire : l'écran le dit */
                 get("/"),                              /* 8 */
                 evenement("q=5&clic=2"),               /* 9 : l'écran sans retour, par-dessus */
                 get("/"),                              /* 10 */
                 evenement("q=6&fermer=1"),             /* 11 */
                 get("/"),                              /* 12 : de retour : le geste est toujours à défaire */
                 evenement("q=7&fermer=1"),
                 get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<button name=\"defaire\" value=\"1\" title=\"Rien à annuler\" disabled>Annuler</button>"
                                 "<button name=\"refaire\" value=\"1\" title=\"Rien à refaire\" disabled>Refaire</button>");
        NE_CONTIENT_PAS(sc.reponses[0], "Ouverture");
        CONTIENT(sc.reponses[2], "Ouverture");
        CONTIENT(sc.reponses[2], "<button name=\"defaire\" value=\"1\" title=\"Annuler le dernier geste\">Annuler</button>");
        CONTIENT(sc.reponses[2], "title=\"Rien à refaire\" disabled>Refaire</button>");
        NE_CONTIENT_PAS(sc.reponses[4], "Ouverture");
        CONTIENT(sc.reponses[4], "title=\"Rien à annuler\" disabled>Annuler</button>");
        CONTIENT(sc.reponses[4], "<button name=\"refaire\" value=\"1\" title=\"Refaire le geste annulé\">Refaire</button>");
        CONTIENT(sc.reponses[6], "Ouverture");
        CONTIENT(sc.reponses[8], "Rien à refaire.");
        CONTIENT(sc.reponses[8], "Ouverture");
        NE_CONTIENT_PAS(sc.reponses[10], "name=\"defaire\"");
        NE_CONTIENT_PAS(sc.reponses[10], "name=\"refaire\"");
        CONTIENT(sc.reponses[12], "<button name=\"defaire\" value=\"1\" title=\"Annuler le dernier geste\">Annuler</button>");
        liberer(&sc);
    }
    {   /* 3.67 : ce qu'un geste avait écrit a changé depuis (ici par une minuterie, qui n'est pas un geste ; ailleurs par un
           autre poste) : il ne se défait plus, rien n'est défait à moitié, et la pile se vide */
        const char *src =
            "Un plan, conservé, a : un nom (texte), unique, un début (nombre entier).\n"
            "L'écran du montage montre :\n    la liste des plans conservés, par nom, avec le nom et le début,\n"
            "    un bouton « Ajouter ».\n"
            "L'écran du montage permet d'annuler.\n"
            "Quand on clique sur « Ajouter » dans l'écran du montage :\n    Le p vaut un nouveau plan :\n"
            "        Le nom vaut « Ouverture ».\n        Le début vaut 7.\n    Conserver le p.\n"
            "    Le q vaut un nouveau plan :\n        Le nom vaut « Final ».\n        Le début vaut 9.\n    Conserver le q.\n"
            "Toutes les 10 secondes dans l'écran du montage :\n"
            "    Le p vaut le plan conservé dont le nom est « Final ».\n    Le début du p devient 4321.\n"
            "Ouvrir l'écran du montage.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"),
                 evenement("q=1&clic=1"),               /* 1 : « Ajouter » : deux plans */
                 get("/"),
                 evenement("q=2&minuterie=1"),          /* 3 : la minuterie change « Final » */
                 get("/"),                              /* 4 */
                 evenement("q=3&defaire=1"),            /* 5 : le geste ne se défait plus */
                 get("/"),                              /* 6 */
                 evenement("q=4&fermer=1"),
                 get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[4], "4321");
        CONTIENT(sc.reponses[4], "title=\"Annuler le dernier geste\">Annuler</button>");   /* la minuterie n'a rien empilé ni vidé */
        CONTIENT(sc.reponses[6], "Ce geste ne s&#39;annule plus : ce qu&#39;il avait écrit a changé depuis.");
        CONTIENT(sc.reponses[6], "Ouverture");   /* rien n'est défait à moitié : les deux plans sont là */
        CONTIENT(sc.reponses[6], "4321");
        CONTIENT(sc.reponses[6], "title=\"Rien à annuler\" disabled>Annuler</button>");
        liberer(&sc);
    }
    {   /* Zones : un envoi porte chaque zone modifiée, puis le bouton ; un changement refusé retient le bouton */
        const char *src =
            "Un compositeur, conservé, a : un nom (texte), unique, un pays (texte).\n"
            "Pour remplir un nom et un pays :\n    Le c vaut un nouveau compositeur :\n        Le nom vaut nom.\n"
            "        Le pays vaut pays.\n    Conserver c.\n"
            "Remplir « Bach » et « Allemagne ».\nRemplir « Chopin » et « Pologne ».\nRemplir « Schumann » et « Allemagne ».\n"
            "L'écran de recherche montre :\n    un pays (texte), « Suisse » au départ,\n    un âge (nombre), facultatif,\n"
            "    la liste des compositeurs conservés dont le pays est le pays de l'écran, par nom,\n"
            "    un bouton « Supprimer »,\n    un bouton « Fermer ».\n"
            "Quand on ouvre l'écran de recherche :\n    Le pays de l'écran devient « Allemagne ».\n"
            "Quand on change le pays dans l'écran de recherche :\n    Afficher « pays » puis le pays de l'écran.\n"
            "Quand on clique sur « Supprimer » dans l'écran de recherche :\n"
            "    Si le compositeur choisi de l'écran est présent, supprimer le compositeur choisi de l'écran.\n"
            "Quand on clique sur « Fermer » dans l'écran de recherche :\n    Fermer l'écran.\n"
            "Quand on ferme l'écran de recherche :\n    Afficher « fermé » puis l'âge de l'écran.\n"
            "Ouvrir l'écran de recherche.\nAfficher le nombre de compositeurs conservés.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"),                                                    /* 0 */
                 evenement("q=1&z0=Pologne&z1=&valider=1"),                   /* 1 : Entrée dans une zone */
                 get("/"),                                                    /* 2 */
                 evenement("q=2&z0=Pologne&z1=&choix=2.0"),                   /* 3 : Chopin choisi */
                 evenement("q=3&z0=Pologne&z1=abc&clic=3"),                   /* 4 : refusé : pas de suppression */
                 get("/"),                                                    /* 5 */
                 evenement("q=4&z0=Pologne&z1=12%2C5&clic=3"),                /* 6 : l'âge, puis la suppression */
                 get("/"),                                                    /* 7 */
                 evenement("q=5&z0=Pologne&z1=12%2C5&valider=1"),             /* 8 : rien n'a changé : rien ne part */
                 evenement("q=5&z0=Pologne&z1=12%2C5&clic=4"),                /* 9 : Fermer */
                 get("/"));                                                   /* 10 */
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<label for=\"z0\">Pays<span class=\"requis\" title=\"Obligatoire\"> *</span></label>"
                                 "<input type=\"text\" id=\"z0\" name=\"z0\" value=\"Allemagne\" aria-required=\"true\">");
        CONTIENT(sc.reponses[0], "name=\"z1\" value=\"\" inputmode=\"decimal\">");
        CONTIENT(sc.reponses[0], "value=\"2.1\">Schumann</button>");
        CONTIENT(sc.reponses[0], "<button class=\"invisible\" name=\"valider\"");
        /* un menu changé valide les zones par le script ; sans script, par un bouton visible */
        CONTIENT(sc.reponses[0], "<script src=\"/grym.js\" defer></script>");
        CONTIENT(sc.reponses[0], "<noscript><div class=\"boutons\"><button name=\"valider\" value=\"1\">Valider les zones</button>");
        CONTIENT(sc.reponses[2], "value=\"2.0\">Chopin</button>");
        CONTIENT(sc.reponses[2], "<pre class=\"sortie\">pays Pologne\n</pre>");
        CONTIENT(sc.reponses[5], "<div class=\"resume-erreurs\" role=\"alert\"><p>Il y a un problème :</p>"
                                 "<ul><li><a href=\"#z1\">« abc » n&#39;est pas un nombre.</a></li></ul></div>");
        CONTIENT(sc.reponses[5], "<p class=\"erreur-zone\" id=\"z1e\">« abc » n&#39;est pas un nombre.</p>");
        CONTIENT(sc.reponses[5], "aria-describedby=\"z1e\" aria-invalid=\"true\"");
        CONTIENT(sc.reponses[5], "value=\"2.0\">Chopin</button>");   /* toujours là : le clic n'est pas parti */
        CONTIENT(sc.reponses[7], "<td class=\"vide\" colspan=\"3\">Aucune ligne.</td>");
        CONTIENT(sc.reponses[7], "name=\"z1\" value=\"12,5\"");
        NE_CONTIENT_PAS(sc.reponses[7], "class=\"message\"");
        CONTIENT(sc.reponses[10], "fermé 12,5\n2\n");
        liberer(&sc);
    }
    {   /* Une case à cocher : décochée, elle n'envoie rien ; « …p » dit qu'elle était là */
        const char *src =
            "L'écran d'essai montre :\n    un actif (vrai ou faux),\n    un bouton « OK ».\n"
            "Quand on change l'actif dans l'écran d'essai :\n    Afficher « actif » puis l'actif de l'écran.\n"
            "Quand on clique sur « OK » dans l'écran d'essai :\n    Fermer l'écran.\n"
            "Ouvrir l'écran d'essai.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0p=1&z0=oui&valider=1"), get("/"), evenement("q=2&z0p=1&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<input type=\"hidden\" name=\"z0p\" value=\"1\"><label class=\"case\">"
                                 "<input type=\"checkbox\" name=\"z0\" value=\"oui\"> Actif</label>");
        CONTIENT(sc.reponses[2], "value=\"oui\" checked> Actif");
        CONTIENT(sc.reponses[4], "actif vrai\nactif faux\n");
        liberer(&sc);
        /* 3.148 : en allemand, la case garde son protocole (« oui » cochée, rien décochée) ; la valeur reste un booléen */
        char *de = grym_formater("L'application parle français et allemand.\nPasser l'application en allemand.\n%s", src);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0p=1&z0=oui&valider=1"), get("/"), evenement("q=2&z0p=1&valider=1"),
                 get("/"));
        servir(de, &sc);
        free(de);
        CONTIENT(sc.reponses[2], "actif wahr");
        CONTIENT(sc.reponses[4], "actif falsch");
        NE_CONTIENT_PAS(sc.reponses[4], "Antworten Sie");
        liberer(&sc);
    }
    {   /* États (§ 22.6), groupe et boutons radio (§ 22.7) : ce que la page montre, et ce qu'elle refuse d'envoyer */
        const char *src = "L'écran de saisie montre :\n"
                          "    le groupe « Statut » :\n"
                          "        un état (« actif », « suspendu » ou « retiré »), « actif » au départ,\n"
                          "    une remarque (texte), facultative, sur plusieurs lignes,\n"
                          "    un total (nombre), 0 au départ, en lecture seule,\n"
                          "    le texte « Caché », visible si faux,\n"
                          "    un bouton « Valider », actif si la remarque de l'écran est présente,\n"
                          "    un bouton « Fermer ».\n"
                          "Quand on clique sur « Valider » dans l'écran de saisie :\n    Afficher « validé ».\n"
                          "Quand on clique sur « Fermer » dans l'écran de saisie :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran de saisie.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z1=&clic=6"), get("/"), evenement("q=2&clic=7"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<fieldset class=\"groupe\"><legend>Statut</legend>");
        CONTIENT(sc.reponses[0], "</fieldset>");
        CONTIENT(sc.reponses[0], "<input type=\"radio\" name=\"z1\" value=\"actif\" checked aria-required=\"true\"> actif</label>");
        NE_CONTIENT_PAS(sc.reponses[0], "value=\"\">");   /* zone obligatoire : pas de « — » */
        CONTIENT(sc.reponses[0], "<textarea rows=\"4\" id=\"z3\" name=\"z3\">");
        CONTIENT(sc.reponses[0], "name=\"z4\" value=\"0\" inputmode=\"decimal\" readonly>");
        NE_CONTIENT_PAS(sc.reponses[0], "Caché");
        CONTIENT(sc.reponses[0], "<button name=\"clic\" value=\"6\" disabled>Valider</button>");
        NE_CONTIENT_PAS(sc.reponses[2], "validé");   /* un clic forgé sur un bouton inactif ne compte pas */
        CONTIENT(sc.reponses[4], "Application terminée.");
        liberer(&sc);
    }

    {   /* L'image (§ 22.8) : servie à part, à l'adresse de sa série ; une autre série ou un autre élément : 404 */
        const char *src = "L'écran x montre :\n    l'image « exemples/pixel.png »,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/ecran-image/1/0"), get("/ecran-image/2/0"), get("/ecran-image/1/1"), evenement("q=1&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<p class=\"image\"><img src=\"/ecran-image/1/0\" alt=\"\"></p>");
        CONTIENT(sc.reponses[1], "Content-Type: image/png");
        CONTIENT(sc.reponses[2], "404 Not Found");
        CONTIENT(sc.reponses[3], "404 Not Found");
        CONTIENT(sc.reponses[5], "Application terminée.");
        liberer(&sc);
    }

    {   /* Un son (§ 15.7) : un lecteur dans le fil et dans la fiche, servi avec son type ; une zone qui ouvre le micro */
        FILE *w = fopen("_essai_memo.wav", "wb");
        static const unsigned char WAV[] = { 'R', 'I', 'F', 'F', 36, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ' };
        if (w) { fwrite(WAV, 1, sizeof WAV, w); fclose(w); }
        const char *src = "Une visite, conservée, a :\n    un lieu (texte),\n    un mémo (son).\n"
                          "Le v vaut une nouvelle visite :\n    Le lieu vaut « Bulle ».\n    Le mémo vaut le fichier « _essai_memo.wav ».\n"
                          "Afficher le mémo de v.\nAfficher la fiche de v.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/image/1"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<audio controls preload=\"metadata\" src=\"/image/");
        CONTIENT(sc.reponses[0], "</audio></td>");   /* dans la fiche aussi */
        CONTIENT(sc.reponses[1], "audio/wav");
        CONTIENT(sc.reponses[0], "media-src 'self'");   /* sans elle, default-src 'none' bloquait tout lecteur */
        liberer(&sc);
        /* la fiche déduite (§ 22.3) : le lecteur aussi, servi comme les images de l'écran ; la page d'avant s'en va */
        const char *src3 = "Une visite, conservée, a :\n    un lieu (texte),\n    un mémo (son).\n"
                           "Le v vaut une nouvelle visite :\n    Le lieu vaut « Bulle ».\n    Le mémo vaut le fichier « _essai_memo.wav ».\n"
                           "Conserver v.\nOuvrir la fiche de v.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/ecran-image/1/1"), get("/ecran-image/1/0"), evenement("q=1&clic=3"), get("/"));
        servir(src3, &sc);
        CONTIENT(sc.reponses[0], "<p class=\"texte\">Mémo : <audio controls preload=\"metadata\" src=\"/ecran-image/1/1\" "
                                 "aria-label=\"un fichier de 16 octets\"></audio></p>");
        CONTIENT(sc.reponses[0], "<p class=\"texte\">Lieu : Bulle</p>");
        CONTIENT(sc.reponses[1], "audio/wav");
        CONTIENT(sc.reponses[2], "404 Not Found");   /* un texte sans octets ne se sert pas */
        liberer(&sc);
        remove("_essai_memo.wav");
        const char *src2 = "L'écran x montre :\n    un mémo (son),\n    un bouton « OK ».\n"
                           "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=1"), get("/"));
        servir(src2, &sc);
        CONTIENT(sc.reponses[0], "accept=\"audio/*\" capture");
        liberer(&sc);
    }

    {   /* Le graphique par mois (§ 22.11) : les tâches créées dans le désordre, les mois dans l'ordre du calendrier,
         * une échéance absente à la fin */
        const char *src = "Une tâche, conservée, a :\n    un nom (texte),\n    une échéance (date), facultative.\n"
                          "Le a vaut une nouvelle tâche :\n    Le nom vaut « a ».\n    L'échéance vaut 03.11.2026.\nConserver a.\n"
                          "Le b vaut une nouvelle tâche :\n    Le nom vaut « b ».\nConserver b.\n"
                          "Le c vaut une nouvelle tâche :\n    Le nom vaut « c ».\n    L'échéance vaut 20.09.2026.\nConserver c.\n"
                          "Le d vaut une nouvelle tâche :\n    Le nom vaut « d ».\n    L'échéance vaut 28.11.2026.\nConserver d.\n"
                          "L'écran x montre :\n    le graphique des tâches conservées, par mois de l'échéance,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=1"), get("/"));
        servir(src, &sc);
        const char *sep = strstr(sc.reponses[0], "septembre 2026"), *nov = sep ? strstr(sep, "novembre 2026") : NULL;
        CONTIENT(sc.reponses[0], "septembre 2026");
        CONTIENT(sep ? sep : "", "novembre 2026");   /* après septembre */
        CONTIENT(nov ? nov : "", "—");                /* l'échéance absente, à la fin */
        NE_CONTIENT_PAS(sc.reponses[0], "2026-11");     /* la clé triable ne se montre pas */
        liberer(&sc);
    }

    {   /* La fiche d'un membre (§ 16.1) : le mot de passe s'y montre « •••••• », jamais son empreinte */
        const char *src = "Un membre, conservé, a :\n    un nom (texte),\n    un code (mot de passe).\n"
                          "Le m vaut un nouveau membre :\n    Le nom vaut « Anne ».\n    Le code vaut « s3cret ».\nAfficher la fiche de m.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "••••••");
        NE_CONTIENT_PAS(sc.reponses[0], "pbkdf2");
        NE_CONTIENT_PAS(sc.reponses[0], "s3cret");
        liberer(&sc);
    }

    {   /* Une zone (mot de passe) : masquée d'elle-même (§ 16.1) */
        const char *src = "L'écran x montre :\n    un code (mot de passe),\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=a&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<input type=\"password\" id=\"z0\"");
        liberer(&sc);
    }

    {   /* Les étiquettes (§ 16.15) : une valeur permise colorée devient une étiquette dans une liste ; sans couleur, un texte.
         * La feuille porte leurs règles, et celles du résumé des erreurs (oubliées une fois) */
        const char *src = "Une cotisation, conservée, a :\n    un membre (texte),\n    un état (« payée » en vert, « en retard » en rouge ou « annulée »).\n"
                          "Le a vaut une nouvelle cotisation :\n    Le membre vaut « Anne ».\n    L'état vaut « payée ».\nConserver a.\n"
                          "Le b vaut une nouvelle cotisation :\n    Le membre vaut « Bruno ».\n    L'état vaut « en retard ».\nConserver b.\n"
                          "Le c vaut une nouvelle cotisation :\n    Le membre vaut « Cléa ».\n    L'état vaut « annulée ».\nConserver c.\n"
                          "L'écran x montre :\n    la liste des cotisations conservées, avec le membre et l'état,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), evenement("q=1&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<td data-colonne=\"État\"><span class=\"etiquette etiquette-v\">payée</span></td>");
        CONTIENT(sc.reponses[0], "<td data-colonne=\"État\"><span class=\"etiquette etiquette-r\">en retard</span></td>");
        CONTIENT(sc.reponses[0], "<td data-colonne=\"État\">annulée</td>");
        CONTIENT(sc.reponses[1], ".etiquette-v{background:#d7f0dd;color:#1e5b2e}");
        CONTIENT(sc.reponses[1], ".resume-erreurs{border-left:4px solid #b3261e;");
        CONTIENT(sc.reponses[1], ".zone .erreur-zone{color:#b3261e;");
        liberer(&sc);
    }

    {   /* Les fiches (§ 22.3, § 22.13, § 16.15) : l'état en étiquette, le courriel en lien d'écriture, le site en lien ;
         * dans la fiche affichée comme dans la fiche déduite. Un téléphone et un texte restent des textes. */
        const char *src = "Un contact, conservé, a :\n    un nom (texte),\n    un courriel (courriel),\n    un site (adresse web),\n"
                          "    un portable (téléphone),\n    un état (« actif » en vert ou « parti »).\n"
                          "Le a vaut un nouveau contact :\n    Le nom vaut « Anne ».\n    Le courriel vaut « anne+club@tilleul.ch ».\n"
                          "    Le site vaut « https://tilleul.ch/?a=1&b=2 ».\n    Le portable vaut « 079 123 45 67 ».\n"
                          "    L'état vaut « actif ».\nConserver a.\nAfficher la fiche de a.\nOuvrir la fiche de a.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=6"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[2], "<td><a href=\"mailto:anne+club@tilleul.ch\">anne+club@tilleul.ch</a></td>");
        CONTIENT(sc.reponses[2], "<td><a href=\"https://tilleul.ch/?a=1&amp;b=2\" target=\"_blank\" rel=\"noopener noreferrer\">");
        CONTIENT(sc.reponses[2], "<td><span class=\"etiquette etiquette-v\">actif</span></td>");
        CONTIENT(sc.reponses[2], "<td>079 123 45 67</td>");
        CONTIENT(sc.reponses[0], "<p class=\"texte\">Courriel : <a href=\"mailto:anne+club@tilleul.ch\">");
        CONTIENT(sc.reponses[0], "<p class=\"texte\">Site : <a href=\"https://tilleul.ch/?a=1&amp;b=2\"");
        CONTIENT(sc.reponses[0], "<p class=\"texte\">État : <span class=\"etiquette etiquette-v\">actif</span></p>");
        CONTIENT(sc.reponses[0], "<p class=\"texte\">Portable : 079 123 45 67</p>");
        CONTIENT(sc.reponses[0], "<p class=\"texte\">Nom : Anne</p>");
        liberer(&sc);
    }

    {   /* Le résumé des erreurs (§ 22.6) : un événement qui lit deux zones obligatoires vides les signale toutes deux d'un
         * coup, en haut et sous chacune ; « Fermer », qui n'en lit aucune, n'est pas bloqué */
        const char *src = "L'écran x montre :\n    un nom (texte),\n    une ville (texte),\n    une note (texte), facultative,\n"
                          "    un bouton « OK »,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher le nom de l'écran puis la ville de l'écran.\n"
                          "    Afficher la note de l'écran.\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=3"), get("/"), evenement("q=2&clic=4"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[2], "<p>Il y a 2 problèmes :</p><ul><li><a href=\"#z0\">Remplis « Nom » : cette zone est obligatoire.</a></li>"
                                 "<li><a href=\"#z1\">Remplis « Ville » : cette zone est obligatoire.</a></li></ul>");
        CONTIENT(sc.reponses[2], "<p class=\"erreur-zone\" id=\"z1e\">Remplis « Ville » : cette zone est obligatoire.</p>");
        NE_CONTIENT_PAS(sc.reponses[2], "id=\"z2e\"");   /* la note, facultative, n'est pas en faute */
        CONTIENT(sc.reponses[4], "Application terminée.");   /* Fermer, qui ne lit aucune zone, passe */
        liberer(&sc);
        /* 3.148 (étape 5, qui lève la décision de l'étape 3) : en allemand, le message de la machine est en allemand et
           cite le libellé traduit, sous chaque zone comme dans le résumé */
        char *de = grym_formater("L'application parle français et allemand.\nEn allemand, « Nom » se dit « Name ».\n"
                                 "En allemand, « Ville » se dit « Stadt ».\nPasser l'application en allemand.\n%s", src);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=3"), get("/"));
        servir(de, &sc);
        free(de);
        CONTIENT(sc.reponses[0], ">Name<span class=\"requis\"");
        CONTIENT(sc.reponses[2], "<p>Es gibt 2 Probleme:</p><ul><li><a href=\"#z0\">Füllen Sie „Name“ aus: Dieses Feld ist "
                                 "obligatorisch.</a></li><li><a href=\"#z1\">Füllen Sie „Stadt“ aus: Dieses Feld ist "
                                 "obligatorisch.</a></li></ul>");
        CONTIENT(sc.reponses[2], "<p class=\"erreur-zone\" id=\"z1e\">Füllen Sie „Stadt“ aus: Dieses Feld ist obligatorisch.</p>");
        NE_CONTIENT_PAS(sc.reponses[2], "Remplis");
        NE_CONTIENT_PAS(sc.reponses[2], "Fehler im Programm");
        liberer(&sc);
    }
    {   /* 3.148 : l'unicité refusée en allemand cite la valeur tapée et le libellé traduit (point 4) ; une erreur de
           programmation s'affiche enveloppée en allemand, nue en français, sur l'écran comme à la fin */
        const char *corps =
            "Un client, conservé, a : un nom (texte), unique.\n"
            "Le a vaut un nouveau client :\n    Le nom vaut « Ana ».\nConserver a.\n"
            "L'écran x montre :\n    un nom (texte),\n    un bouton « OK »,\n    un bouton « Diviser »,\n    un bouton « Fermer ».\n"
            "Quand on clique sur « OK » dans l'écran x :\n    Le c vaut un nouveau client :\n        Le nom vaut le nom de l'écran.\n"
            "    Conserver c.\n"
            "Quand on clique sur « Diviser » dans l'écran x :\n    Afficher 1 ÷ 0.\n"
            "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\n"
            "Ouvrir l'écran x.\nAfficher 1 ÷ 0.\n";
        char *de = grym_formater("L'application parle français et allemand.\nEn allemand, « Nom » se dit « Name ».\n"
                                 "Passer l'application en allemand.\n%s", corps);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=Ana&clic=OK"), get("/"), evenement("q=2&clic=Diviser"), get("/"),
                 evenement("q=3&clic=Fermer"), get("/"));
        servir(de, &sc);
        free(de);
        CONTIENT(sc.reponses[2], "„Name“ ist eindeutig: Ein anderer Eintrag hat bereits „Ana“.");
        NE_CONTIENT_PAS(sc.reponses[2], "Fehler im Programm");
        CONTIENT(sc.reponses[4], "Fehler im Programm (Meldung für den Entwickler): Division par zéro.");
        CONTIENT(sc.reponses[6], "Fehler im Programm (Meldung für den Entwickler): Division par zéro.");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=Ana&clic=OK"), get("/"), evenement("q=2&clic=Diviser"), get("/"),
                 evenement("q=3&clic=Fermer"), get("/"));
        servir(corps, &sc);
        CONTIENT(sc.reponses[2], "« nom » est unique : un autre client conservé a déjà « Ana ».");
        CONTIENT(sc.reponses[4], "Division par zéro.");
        NE_CONTIENT_PAS(sc.reponses[4], "Fehler");
        CONTIENT(sc.reponses[6], "Division par zéro.");
        NE_CONTIENT_PAS(sc.reponses[6], "Fehler");
        liberer(&sc);
    }
    {   /* 3.138 : le formulaire d'une interface (« Nouvelle séance » de la fiche) en allemand */
        const char *src = "L'application parle français et allemand.\nEn allemand, « Nom » se dit « Name ».\n"
                          "En allemand, « Prix » se dit « Preis ».\nPasser l'application en allemand.\n"
                          "Un client, conservé, a :\n    un nom (texte), unique.\n"
                          "Une séance, conservée, a :\n    un client (client),\n    un prix (nombre).\n"
                          "Le n vaut un nouveau client :\n    Le nom vaut « Ana ».\nConserver le n.\n"
                          "Ouvrir la fiche du n.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=Nouvelle+s%C3%A9ance"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[2], "<label for=\"c0\">Preis</label>");
        NE_CONTIENT_PAS(sc.reponses[2], ">Prix</label>");
        liberer(&sc);
    }

    {   /* L'unité (§ 22.6) : de part ou d'autre du champ ; tapée avec la valeur (« 12 CHF »), elle est ôtée */
        const char *src = "L'écran x montre :\n    un montant (nombre), avec l'unité « CHF » devant,\n"
                          "    une remise (nombre), facultative, avec l'unité « % »,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher « reçu : » puis le montant de l'écran + 1.\n"
                          "    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=12%20CHF&clic=2"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<span class=\"avec-unite\"><span class=\"unite\" aria-hidden=\"true\">CHF</span><input type=\"text\" id=\"z0\"");
        CONTIENT(sc.reponses[0], "aria-label=\"Montant, CHF\"");
        CONTIENT(sc.reponses[0], "><span class=\"unite\" aria-hidden=\"true\">%</span></span>");
        CONTIENT(sc.reponses[2], "reçu : 13");
        liberer(&sc);
    }

    {   /* Courriel, téléphone (§ 16.1) : le bon clavier, sans bloquer l'envoi ; une forme fausse refusée, une juste acceptée */
        const char *src = "L'écran x montre :\n    un courriel (courriel),\n    un portable (téléphone), facultatif,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher « reçu : » puis le courriel de l'écran.\n"
                          "    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=anne"), get("/"), evenement("q=2&z0=anne%40tilleul.ch&clic=2"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<input type=\"text\" id=\"z0\" name=\"z0\" value=\"\" inputmode=\"email\" autocomplete=\"email\"");
        CONTIENT(sc.reponses[0], "<input type=\"tel\" id=\"z1\"");
        NE_CONTIENT_PAS(sc.reponses[0], "type=\"email\"");
        CONTIENT(sc.reponses[2], "« anne » n&#39;est pas un courriel (nom@domaine.ch).");
        CONTIENT(sc.reponses[4], "reçu : anne@tilleul.ch");
        liberer(&sc);
    }

    {   /* Le masque (§ 22.6) : un champ de mot de passe ; la valeur ne revient jamais dans la page ; vide, il n'efface rien */
        const char *src = "L'écran x montre :\n    un code (texte), masqué,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher « gardé : » puis le code de l'écran.\n"
                          "    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=s3cret"), get("/"), evenement("q=2&z0=&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<input type=\"password\" id=\"z0\" name=\"z0\" value=\"\"");
        NE_CONTIENT_PAS(sc.reponses[2], "s3cret");   /* jamais renvoyée dans la page */
        CONTIENT(sc.reponses[2], "placeholder=\"••••••\"");
        CONTIENT(sc.reponses[4], "gardé : s3cret");   /* le champ renvoyé vide ne l'a pas effacée */
        liberer(&sc);
    }

    {   /* Les bornes (§ 22.6) : hors bornes, refusé avec la règle ; dedans, accepté ; un texte a sa longueur de frappe */
        const char *src = "L'écran x montre :\n    une quantité (nombre), de 1 à 99,\n    un code (texte), au plus 4 caractères,\n"
                          "    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher « reçu : » puis la quantité de l'écran.\n"
                          "    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=150&z1=1700"), get("/"), evenement("q=2&z0=12&z1=1700&clic=2"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "name=\"z1\" value=\"\" aria-required=\"true\" maxlength=\"4\"");
        CONTIENT(sc.reponses[2], "« Quantité » va de 1 à 99.");
        CONTIENT(sc.reponses[4], "reçu : 12");
        liberer(&sc);
    }

    {   /* La recherche (§ 22.6) : demandée, un champ relié à ses propositions ; une saisie désigne l'objet. Puis automatique,
         * au-delà de vingt objets, sans rien écrire */
        const char *src = "Un membre, conservé, a :\n    un nom (texte), unique.\n"
                          "Le a vaut un nouveau membre :\n    Le nom vaut « Anne ».\nConserver a.\n"
                          "Le b vaut un nouveau membre :\n    Le nom vaut « Bruno ».\nConserver b.\n"
                          "L'écran x montre :\n    un membre (membre), avec recherche,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher « trouvé : » puis le nom du membre de l'écran.\n"
                          "    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=Bruno&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<input type=\"text\" id=\"z0\" name=\"z0\" list=\"z0l\" value=\"\"");
        CONTIENT(sc.reponses[0], "<datalist id=\"z0l\"><option value=\"Anne\"><option value=\"Bruno\"></datalist>");
        CONTIENT(sc.reponses[2], "trouvé : Bruno");
        liberer(&sc);
        Chaine p = {0};
        chaine_ajouter(&p, "Un membre, conservé, a :\n    un nom (texte), unique.\n");
        for (int i = 1; i <= 21; i++) {
            char l[160];
            snprintf(l, sizeof l, "Le m%d vaut un nouveau membre :\n    Le nom vaut « M%02d ».\nConserver m%d.\n", i, i, i);
            chaine_ajouter(&p, l);
        }
        chaine_ajouter(&p, "L'écran x montre :\n    un membre (membre),\n    un bouton « OK ».\n"
                           "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n");
        char *src2 = chaine_rendre(&p);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=1"), get("/"));
        servir(src2, &sc);
        CONTIENT(sc.reponses[0], "list=\"z0l\"");   /* 21 objets : la recherche d'elle-même */
        NE_CONTIENT_PAS(sc.reponses[0], "<select");
        liberer(&sc);
        free(src2);
    }

    {   /* L'indication (§ 22.6) : sous le libellé, désignée par le champ ; ses lettres (« mpsi ») ne deviennent pas des options */
        const char *src = "L'écran x montre :\n    un code (texte), avec l'indication « mpsi : 4 chiffres »,\n"
                          "    un actif (vrai ou faux), avec l'indication « coché : visible »,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=1700&clic=2"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "</label><p class=\"indication\" id=\"z0i\">mpsi : 4 chiffres</p><input type=\"text\" id=\"z0\" name=\"z0\"");
        CONTIENT(sc.reponses[0], "aria-describedby=\"z0i\"");
        NE_CONTIENT_PAS(sc.reponses[0], "<textarea");                  /* le « m » n'a pas fait une zone sur plusieurs lignes */
        NE_CONTIENT_PAS(sc.reponses[0], "z0\" value=\"\" readonly"); /* ni le « s » une lecture seule */
        CONTIENT(sc.reponses[0], "<p class=\"indication\" id=\"z1i\">coché : visible</p>");
        CONTIENT(sc.reponses[2], "Application terminée.");
        liberer(&sc);
    }

    {   /* La taille du titre (§ 22.5) : une classe sur le titre, sa règle dans la feuille */
        const char *src = "L'écran x, « Recherche » en grand, montre :\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), evenement("q=1&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<h1 class=\"titre-grand\">Recherche</h1>");
        CONTIENT(sc.reponses[1], ".entete h1.titre-grand{font-size:40px;line-height:46px;font-weight:700}");   /* 2.17 */
        liberer(&sc);
    }

    {   /* Des choix multiples (§ 22.1) : une case par genre conservé ; cocher deux cases ; l'événement lit « Pour chaque genre
         * de l'écran » et « le nombre de genres de l'écran », en mémoire (un écran n'est jamais conservé) */
        const char *src = "Un genre, conservé, a :\n    un nom (texte), unique.\n"
                          "Le a vaut un nouveau genre :\n    Le nom vaut « baroque ».\nConserver a.\n"
                          "Le b vaut un nouveau genre :\n    Le nom vaut « sacré ».\nConserver b.\n"
                          "Le c vaut un nouveau genre :\n    Le nom vaut « fugue ».\nConserver c.\n"
                          "L'écran x montre :\n    des genres (genre),\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Pour chaque genre de l'écran :\n"
                          "        Afficher « choisi : » puis le nom du genre.\n    Afficher le nombre de genres de l'écran.\n"
                          "    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0p=1&z0=baroque&z0=fugue"), get("/"), evenement("q=2&z0p=1&z0=baroque&z0=fugue&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<div class=\"choix-multiples\" role=\"group\"><label class=\"case\"><input type=\"checkbox\" name=\"z0\" value=\"baroque\">");
        CONTIENT(sc.reponses[2], "value=\"baroque\" checked>");   /* la valeur revient cochée */
        CONTIENT(sc.reponses[2], "value=\"sacré\">");
        CONTIENT(sc.reponses[2], "value=\"fugue\" checked>");
        CONTIENT(sc.reponses[4], "choisi : baroque");
        CONTIENT(sc.reponses[4], "choisi : fugue");
        NE_CONTIENT_PAS(sc.reponses[4], "choisi : sacré");
        CONTIENT(sc.reponses[4], "2");
        liberer(&sc);
    }

    {   /* L'interrupteur (§ 22.6) : une case annoncée comme un interrupteur ; la bascule change la zone */
        const char *src = "L'écran x montre :\n    un actif (vrai ou faux), en interrupteur,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher l'actif de l'écran.\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), evenement("q=1&z0p=1&z0=oui&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<label class=\"case interrupteur\"><input type=\"checkbox\" role=\"switch\" name=\"z0\"");
        CONTIENT(sc.reponses[1], ".interrupteur input:checked{background:var(--accent)}");
        CONTIENT(sc.reponses[3], "vrai");
        liberer(&sc);
    }

    {   /* Le curseur (3.141) : le champ reste la zone ; un curseur, sans nom, le suit par grym.js ; ce qui part est le champ */
        const char *src = "L'écran x montre :\n    une lumière (nombre), 0,2 au départ, de −0,6 à 0,6, en curseur, par 0,05,\n"
                          "    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher la lumière de l'écran.\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/grym.js"), evenement("q=1&z0=%E2%88%920%2C35&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<input type=\"range\" class=\"curseur\" min=\"-0.6\" max=\"0.6\" step=\"0.05\" value=\"0.2\" data-zone=\"z0\"");
        CONTIENT(sc.reponses[0], "name=\"z0\" value=\"0,2\"");
        CONTIENT(sc.reponses[1], "input.curseur");
        CONTIENT(sc.reponses[3], "−0,35");
        liberer(&sc);
    }

    {   /* Une zone d'image : un champ de fichier (images seules), l'envoi en multipart ; le fichier choisi devient la valeur de
         * la zone, son nom s'affiche ; un fichier qui n'est pas une image est refusé, l'écran le dit */
        const char *src = "L'écran x montre :\n    une photo (image), facultative,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher la photo de l'écran.\n    Fermer l'écran.\n"
                          "Ouvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement_multi(PART("q", "1") PARTF("z0", "notes.txt", "pas une image") "--XyZ--\r\n"), get("/"),
                 evenement_multi(PART("q", "2") PARTF("z0", "plan.png", PNG) "--XyZ--\r\n"), get("/"),
                 evenement_multi(PART("q", "3") PARTF("z0", "", "") PART("clic", "1") "--XyZ--\r\n"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "enctype=\"multipart/form-data\"");
        CONTIENT(sc.reponses[0], "<input type=\"file\" id=\"z0\" name=\"z0\" accept=\"image/png,image/jpeg,image/gif,image/webp\"");
        CONTIENT(sc.reponses[2], "« notes.txt » n&#39;est pas une image (PNG, JPEG, GIF ou WebP).");
        CONTIENT(sc.reponses[4], "<span class=\"fichier-actuel\">une image PNG de 13 octets</span>");   /* le fichier choisi, gardé */
        CONTIENT(sc.reponses[6], "alt=\"une image PNG de 13 octets\"");   /* aucun nouveau choix : l'image reste */
        CONTIENT(sc.reponses[6], "Application terminée.");
        liberer(&sc);
    }

    {   /* Une heure comme valeur de départ (§ 14.7) : la zone s'ouvre à 8 h ; l'événement la lit */
        const char *src = "L'écran x montre :\n    un début (heure), 08:00 au départ,\n    un bouton « OK ».\n"
                          "Quand on clique sur « OK » dans l'écran x :\n    Afficher le début de l'écran.\n    Fermer l'écran.\n"
                          "Ouvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=08:00&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<input type=\"text\" id=\"z0\" name=\"z0\" value=\"08:00\"");
        CONTIENT(sc.reponses[2], "8:00");
        liberer(&sc);
    }

    {   /* Le menu (§ 22.12) : en tête de page même écrit en dernier, un <details> par menu ; ses boutons déclenchent leurs
         * événements ; « actif si » s'y applique */
        const char *src = "L'écran x montre :\n    le texte « t »,\n    le menu « Membres » :\n"
                          "        un bouton « Bonjour »,\n        un bouton « Fermer », actif si vrai.\n"
                          "Quand on clique sur « Bonjour » dans l'écran x :\n    Afficher « salut ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=2"), get("/"), evenement("q=2&clic=3"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "</div>\n<nav class=\"menus\">\n<details class=\"menu\"><summary>Membres</summary>\n");   /* sous le titre */
        CONTIENT(sc.reponses[0], "<button name=\"clic\" value=\"2\">Bonjour</button>");
        CONTIENT(sc.reponses[0], "</details>\n</nav>\n<p class=\"texte\">t</p>");
        CONTIENT(sc.reponses[2], "salut");
        CONTIENT(sc.reponses[4], "Application terminée.");
        liberer(&sc);
    }

    {   /* Le graphique (§ 22.11) : compté par état, dans l'ordre d'apparition, « — » pour un état vide ; additionné en
         * secteurs ; un tableau pour les lecteurs d'écran ; pas de style dans la page */
        const char *src = "Un état, conservé, a :\n    un nom (texte), unique.\n"
                          "Une tâche, conservée, a :\n    un titre (texte),\n    un état (état), facultatif,\n    une durée (nombre).\n"
                          "Le a vaut un nouvel état :\n    Le nom vaut « à faire ».\nConserver a.\n"
                          "Le f vaut un nouvel état :\n    Le nom vaut « fait ».\nConserver f.\n"
                          "Le t1 vaut une nouvelle tâche :\n    Le titre vaut « un ».\n    L'état vaut a.\n    La durée vaut 3.\nConserver t1.\n"
                          "Le t2 vaut une nouvelle tâche :\n    Le titre vaut « deux ».\n    L'état vaut f.\n    La durée vaut 3.\nConserver t2.\n"
                          "Le t3 vaut une nouvelle tâche :\n    Le titre vaut « trois ».\n    L'état vaut a.\n    La durée vaut 0.\nConserver t3.\n"
                          "Le t4 vaut une nouvelle tâche :\n    Le titre vaut « quatre ».\n    La durée vaut 0.\nConserver t4.\n"
                          "L'écran x montre :\n    le graphique des tâches conservées, par état,\n"
                          "    le graphique des tâches conservées, par état, avec la somme de la durée, en secteurs,\n"
                          "    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=2"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<table class=\"lecteur\"><tr><th>à faire</th><td>2</td></tr><tr><th>fait</th><td>1</td></tr>"
                                 "<tr><th>—</th><td>1</td></tr></table>");
        CONTIENT(sc.reponses[0], "<tr><th>à faire</th><td>3</td></tr><tr><th>fait</th><td>3</td></tr><tr><th>—</th><td>0</td></tr>");
        CONTIENT(sc.reponses[0], "<path d=\"M100,100 L100.00,10.00 A90,90 0 0,1 100.00,190.00 Z\"");   /* la moitié : de midi à six heures */
        CONTIENT(sc.reponses[0], "<rect x=\"140\" y=\"10\" width=\"260.0\" height=\"20\"");   /* la plus grande barre : toute la largeur */
        NE_CONTIENT_PAS(sc.reponses[0], "style=");
        CONTIENT(sc.reponses[2], "Application terminée.");
        liberer(&sc);
    }

    {   /* L'image calculée (§ 22.8) : celle de la ligne choisie ; absente, rien ; son adresse porte une version qui change
         * avec ses octets ; une version périmée : 404 */
        const char *src = "Un compositeur, conservé, a :\n    un nom (texte), unique,\n    un portrait (image), facultatif.\n"
                          "Le b vaut un nouveau compositeur :\n    Le nom vaut « Bach ».\n    Le portrait vaut le fichier « exemples/pixel.png ».\n"
                          "Conserver b.\n"
                          "Le c vaut un nouveau compositeur :\n    Le nom vaut « Chopin ».\nConserver c.\n"
                          "L'écran x montre :\n    la liste des compositeurs conservés, par nom,\n"
                          "    l'image du portrait du compositeur choisi de l'écran,\n    un bouton « Fermer ».\n"
                          "Quand on choisit un compositeur dans l'écran x :\n    Afficher le nom du compositeur.\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&choix=0.0"), get("/"), get("/ecran-image/1/1/1"), get("/ecran-image/1/1/0"),
                 evenement("q=2&choix=0.1"), get("/"), evenement("q=3&clic=2"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<p class=\"image\"></p>");
        CONTIENT(sc.reponses[2], "<img src=\"/ecran-image/1/1/1\" alt=\"\">");
        CONTIENT(sc.reponses[3], "Content-Type: image/png");
        CONTIENT(sc.reponses[4], "404 Not Found");
        CONTIENT(sc.reponses[6], "<p class=\"image\"></p>");
        CONTIENT(sc.reponses[8], "Application terminée.");
        liberer(&sc);
    }

    {   /* La position libre (§ 22.9) : chaque élément dans sa boîte, placée par /ecran-style/série ; pas de style dans
         * la page ; les boutons du bloc ne se rangent pas en ligne ; une autre série : 404 */
        const char *src = "L'écran x montre :\n    en position libre :\n"
                          "        un nom (texte), facultatif, à 96 de la gauche et 16 du haut, large de 240,\n"
                          "        un bouton « A », à 8 de la gauche et 72 du haut,\n"
                          "        un bouton « Fermer », à 120 de la gauche et 72 du haut, haut de 40,\n    le texte « t ».\n"
                          "Quand on clique sur « A » dans l'écran x :\n    Afficher 1.\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/ecran-style/1"), get("/ecran-style/2"), evenement("q=1&clic=3"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<link rel=\"stylesheet\" href=\"/ecran-style/1\">");
        CONTIENT(sc.reponses[0], "<div class=\"libre\">");
        CONTIENT(sc.reponses[0], "<div class=\"place\" id=\"p1\"><div class=\"zone\">");
        CONTIENT(sc.reponses[0], "<div class=\"place\" id=\"p2\"><button name=\"clic\" value=\"2\">A</button></div>");
        NE_CONTIENT_PAS(sc.reponses[0], "class=\"boutons\"><button name=\"clic\" value=\"2\"");
        NE_CONTIENT_PAS(sc.reponses[0], "style=");
        CONTIENT(sc.reponses[1], "Content-Type: text/css");
        CONTIENT(sc.reponses[1], "#p1{margin:16px 0 0 96px;width:240px}");
        CONTIENT(sc.reponses[1], "#p3{margin:72px 0 0 120px;height:40px}");
        CONTIENT(sc.reponses[1], "@media (max-width:400px)");
        CONTIENT(sc.reponses[2], "404 Not Found");
        CONTIENT(sc.reponses[4], "Application terminée.");
        liberer(&sc);
    }

    {   /* Les onglets (§ 22.10) : la barre, les panneaux, le premier actif ; le choix voyage dans « o0 » et se retient
         * d'un envoi à l'autre ; une zone d'un onglet caché garde sa valeur */
        const char *src = "L'écran x montre :\n    les onglets :\n        l'onglet « Identité » :\n            un nom (texte), facultatif,\n"
                          "        l'onglet « Notes » :\n            le texte « n »,\n    un bouton « Lire »,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Lire » dans l'écran x :\n    Afficher le nom de l'écran.\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&o0=1&z2=Ada&clic=8"), get("/"), evenement("q=2&clic=9"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<div class=\"onglets\"><input type=\"hidden\" name=\"o0\" value=\"0\"><div class=\"barre\" role=\"tablist\">"
                                 "<button type=\"button\" role=\"tab\" data-i=\"0\" aria-selected=\"true\" class=\"actif\">Identité</button>"
                                 "<button type=\"button\" role=\"tab\" data-i=\"1\" aria-selected=\"false\">Notes</button></div>");
        CONTIENT(sc.reponses[0], "<section class=\"panneau actif\" role=\"tabpanel\" data-i=\"0\">");
        CONTIENT(sc.reponses[2], "<input type=\"hidden\" name=\"o0\" value=\"1\">");
        CONTIENT(sc.reponses[2], "<section class=\"panneau actif\" role=\"tabpanel\" data-i=\"1\">");
        CONTIENT(sc.reponses[2], "Ada");
        CONTIENT(sc.reponses[4], "Application terminée.");
        liberer(&sc);
    }

    {   /* Un bloc placé dans un bloc libre (1.81) : sa boîte l'entoure et se ferme avec lui ; il remplit sa taille */
        const char *src = "L'écran x montre :\n    en position libre :\n"
                          "        le groupe « G », à 8 de la gauche et 0 du haut, large de 300 :\n            le texte « a »,\n"
                          "        un bouton « Fermer », à 8 de la gauche et 120 du haut.\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/ecran-style/1"), evenement("q=1&clic=4"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<div class=\"place\" id=\"p1\"><fieldset class=\"groupe\"><legend>G</legend>\n"
                                 "<p class=\"texte\">a</p>\n</fieldset>\n</div>\n<div class=\"place\" id=\"p4\">");
        CONTIENT(sc.reponses[1], "#p1{margin:0px 0 0 8px;width:300px}");
        CONTIENT(sc.reponses[1], "#p1>fieldset{box-sizing:border-box;width:100%;height:100%}");
        CONTIENT(sc.reponses[3], "Application terminée.");
        liberer(&sc);
    }

    {   /* Le thème : la couleur choisie dans la feuille, clair et sombre ; le logo servi à /logo */
        const char *src = "Les écrans ont la couleur verte et le logo « exemples/pixel.png ».\n"
                          "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), get("/logo"), get("/grym.js"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<img src=\"/logo\" alt=\"\"><h1>Accueil</h1>");
        char *clair = grym_formater("--accent:%s;", serveur_jeton(0, 1, "accent"));
        char *sombre = grym_formater("--accent:%s;", serveur_jeton(1, 1, "accent"));
        CONTIENT(sc.reponses[1], clair);
        CONTIENT(sc.reponses[1], sombre);
        CONTIENT(sc.reponses[1], "@media (prefers-color-scheme:dark)");
        free(clair);
        free(sombre);
        CONTIENT(sc.reponses[2], "Content-Type: image/png");
        CONTIENT(sc.reponses[3], "Content-Type: text/javascript");
        CONTIENT(sc.reponses[3], "button[name=valider]");
        CONTIENT(sc.reponses[5], "Application terminée.");
        liberer(&sc);
    }


    {   /* 3.85 : « Les écrans sont sombres. » : la feuille n'a que les jetons sombres, sans attendre le système */
        const char *src = "Les écrans ont la couleur verte.\nLes écrans sont sombres.\n"
                          "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        char *clair = grym_formater("--accent:%s;", serveur_jeton(0, 1, "accent"));
        char *sombre = grym_formater("--accent:%s;", serveur_jeton(1, 1, "accent"));
        CONTIENT(sc.reponses[1], sombre);
        NE_CONTIENT_PAS(sc.reponses[1], clair);
        NE_CONTIENT_PAS(sc.reponses[1], "prefers-color-scheme");
        CONTIENT(sc.reponses[1], "color-scheme:dark}");
        free(clair);
        free(sombre);
        liberer(&sc);
    }

    {   /* Le thème libre (2.13) : les jetons dérivés dans la feuille, sans mode sombre (un fond est donné), la police
           servie à /police et déclarée, le logo SVG servi en image/svg+xml, les polices permises par la CSP */
        const char *src = "Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police "
                          "« vendor/atkinson/AtkinsonHyperlegibleNext-Regular.ttf » et le logo « vendor/lucide/check.svg ».\n"
                          "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), get("/logo"), get("/police"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[1], "--fond:#E8E2D6;");
        CONTIENT(sc.reponses[1], "--accent:#46433B;");
        CONTIENT(sc.reponses[1], "--accent-doux:#CEC9BD;");
        NE_CONTIENT_PAS(sc.reponses[1], "prefers-color-scheme:dark");
        CONTIENT(sc.reponses[1], "@font-face{font-family:\"Police de l'application\";src:url(/police)}");
        CONTIENT(sc.reponses[2], "Content-Type: image/svg+xml");
        CONTIENT(sc.reponses[3], "Content-Type: font/ttf");
        CONTIENT(sc.reponses[3], "font-src 'self'");
        CONTIENT(sc.reponses[5], "Application terminée.");
        liberer(&sc);
    }

    {   /* 2.19 : une liste en cartes : un bouton de choix par ligne, la première colonne en grand, la deuxième en nom */
        const char *src = "Une séance, conservée, a :\n    une heure (heure),\n    un nom (texte),\n    un soin (texte).\n"
                          "Pour semer :\n    La s vaut une nouvelle séance :\n        L'heure vaut 9:00.\n        Le nom vaut « Anne ».\n"
                          "        Le soin vaut « EPI ».\n    Conserver la s.\n"
                          "Si le nombre de séances conservées est nul, semer.\n"
                          "L'écran d'accueil montre :\n    le texte « Aujourd'hui », en petites capitales,\n"
                          "    la liste des séances conservées, par heure, avec l'heure, le nom et le soin, en cartes.\n"
                          "Quand on choisit une séance dans l'écran d'accueil :\n    Fermer l'écran.\nOuvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&choix=1.0"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<p class=\"texte capitales\">Aujourd&#39;hui</p>");   /* 2.20 */
        CONTIENT(sc.reponses[0], "<div class=\"cartes\"><button class=\"carte\" name=\"choix\" value=\"1.0\"><span class=\"tete\">"
                                 "<span class=\"grand\">09:00</span><span class=\"etiquettes\"></span></span><span class=\"nom\">Anne</span>"
                                 "<span class=\"detail\">EPI</span></button></div>");
        CONTIENT(sc.reponses[2], "Application terminée.");
        liberer(&sc);
    }

    {   /* 3.76 : l'aperçu, dans le navigateur, est une phrase ; la ligne de temps reste une liste */
        const char *src = "Un plan, conservé, a :\n    un nom (texte),\n    une piste (nombre entier),\n    un début (nombre entier),\n"
                          "    une durée (nombre entier),\n    un chemin (texte),\n    une entrée (nombre entier).\n"
                          "L'écran du montage montre :\n"
                          "    la liste des plans conservés, avec la piste, le début, la durée et le nom, en ligne de temps,\n"
                          "    l'aperçu de la ligne de temps, avec le chemin et l'entrée, à la tête,\n"
                          "    une tête (nombre entier),\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\nOuvrir l'écran du montage.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<p class=\"apercu\">Aperçu : dans l'atelier seulement.</p>");
        liberer(&sc);
    }

    {   /* 3.91 : les pistes nommées ; dans le navigateur, la ligne de temps reste une liste, le nom de la piste en dernière colonne */
        const char *src = "Une piste, conservée, a : un rang (nombre entier), un nom (texte).\n"
                          "Un plan, conservé, a : une piste (piste), un début (nombre entier), une durée (nombre entier), un nom (texte).\n"
                          "La v vaut une nouvelle piste :\n    Le rang vaut 2.\n    Le nom vaut « V1 Vidéo ».\nConserver la v.\n"
                          "Le p vaut un nouveau plan :\n    La piste vaut la v.\n    Le début vaut 0.\n    La durée vaut 30.\n"
                          "    Le nom vaut « rush ».\nConserver le p.\n"
                          "L'écran du montage montre :\n"
                          "    la liste des plans conservés, avec le rang de la piste, le début, la durée et le nom, en ligne de temps, "
                          "les pistes nommées par le nom de la piste,\n"
                          "    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\nOuvrir l'écran du montage.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "rush");
        CONTIENT(sc.reponses[0], "V1 Vidéo");
        liberer(&sc);
    }

    {   /* 3.97 : les couleurs selon un champ ; dans le navigateur, la nature est la dernière colonne, en étiquette */
        const char *src = "Un plan, conservé, a : une piste (nombre entier), un début (nombre entier), une durée (nombre entier), un nom (texte), "
                          "une nature (« vidéo » en bleu ou « image » en turquoise).\n"
                          "Le p vaut un nouveau plan :\n    La piste vaut 1.\n    Le début vaut 0.\n    La durée vaut 30.\n"
                          "    Le nom vaut « photo ».\n    La nature vaut « image ».\nConserver le p.\n"
                          "L'écran du montage montre :\n"
                          "    la liste des plans conservés, avec la piste, le début, la durée et le nom, en ligne de temps, "
                          "les couleurs selon la nature,\n"
                          "    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran du montage :\n    Fermer l'écran.\nOuvrir l'écran du montage.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "photo");
        CONTIENT(sc.reponses[0], "image");
        liberer(&sc);
    }

    {   /* 2.17 : un bouton à côté du titre, dans l'en-tête, avant la croix ; pas une seconde fois plus bas */
        const char *src = "L'écran d'accueil, « Bonjour » en grand, montre :\n    un bouton « Nouvelle », principal, à côté du titre,\n"
                          "    un bouton « Fermer ».\n"
                          "Quand on clique sur « Nouvelle » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\nOuvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<h1 class=\"titre-grand\">Bonjour</h1><button name=\"clic\" value=\"0\" class=\"principal\">Nouvelle</button><button name=\"fermer\"");
        NE_CONTIENT_PAS(sc.reponses[0], "<div class=\"boutons\"><button name=\"clic\" value=\"0\"");
        CONTIENT(sc.reponses[2], "Application terminée.");
        liberer(&sc);
    }

    {   /* 2.72 : un bouton destructif, en rouge ; 2.71 : un signal sous le titre après un clic réussi */
        const char *src = "L'écran x montre :\n    un bouton « Payer »,\n    un bouton « Supprimer », destructif.\n"
                          "Quand on clique sur « Payer » dans l'écran x :\n    Signaler « Payé. ».\n"
                          "Quand on clique sur « Supprimer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=0"), get("/"), evenement("q=2&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<button name=\"clic\" value=\"1\" class=\"destructif\">Supprimer</button>");
        NE_CONTIENT_PAS(sc.reponses[0], "class=\"signal\"");
        CONTIENT(sc.reponses[2], "<p class=\"signal\" role=\"status\">Payé.</p>");
        liberer(&sc);
    }

    {   /* 2.74, 2.75 : l'agenda sans JavaScript ; un créneau ; « Déplacer » puis un créneau dépose la ligne mise de côté */
        const char *src = "Une séance, conservée, a : une date (date), une heure (heure), une durée (nombre entier), un nom (texte).\n"
                          "La s vaut une nouvelle séance :\n    La date vaut 02.11.2026.\n    L'heure vaut 09:00.\n    La durée vaut 60.\n"
                          "    Le nom vaut « Anne ».\nConserver la s.\n"
                          "La grille vaut « 02.11.2026|08.11.2026|1 08:00-12:00|3 08:00-12:00 ».\n"
                          "L'écran x montre :\n    la liste des séances conservées, par date puis heure, avec la date, l'heure, la durée et le nom, "
                          "en agenda selon la grille,\n    un bouton « Fermer ».\n"
                          "Quand on choisit un créneau dans l'écran x :\n"
                          "    Signaler « créneau » puis la date d'arrivée de l'écran puis l'heure d'arrivée de l'écran.\n"
                          "Quand on déplace une séance dans l'écran x :\n"
                          "    La date de la séance devient la date d'arrivée de l'écran.\n"
                          "    L'heure de la séance devient l'heure d'arrivée de l'écran.\n"
                          "    Signaler « déplacée » puis la date de la séance puis l'heure de la séance.\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&creneau=0%7C02.11.2026%7C10%3A30"), get("/"), evenement("q=2&deplacer=0.0"), get("/"),
                 evenement("q=2&creneau=0%7C04.11.2026%7C14%3A15"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<div class=\"agenda agc-2 agr-");   /* deux jours ; les rangs : des classes de /style.css */
        CONTIENT(sc.reponses[0], "<div class=\"jour gc-2 gr-1\">lun. 2.11.</div>");
        CONTIENT(sc.reponses[0], "class=\"creneau gc-2 gr-");
        CONTIENT(sc.reponses[0], "<div class=\"rdv gc-2 gr-");
        CONTIENT(sc.reponses[0], ">lun. 2.11.</div>");
        CONTIENT(sc.reponses[0], ">mer. 4.11.</div>");
        NE_CONTIENT_PAS(sc.reponses[0], ">mar. 3.11.</div>");   /* sans plage : pas montré */
        CONTIENT(sc.reponses[0], "name=\"creneau\" value=\"0|02.11.2026|08:00\"");
        CONTIENT(sc.reponses[0], "class=\"creneau gc-2 gr-2 hors\" name=\"creneau\" value=\"0|02.11.2026|07:00\"");
        CONTIENT(sc.reponses[0], "name=\"choix\" value=\"0.0\"><span class=\"nom\">09:00 Anne");
        CONTIENT(sc.reponses[2], "<p class=\"signal\" role=\"status\">créneau 02.11.2026 10:30</p>");
        CONTIENT(sc.reponses[4], "Déplacement : choisis un quart d'heure.");
        NE_CONTIENT_PAS(sc.reponses[4], "class=\"signal\"");   /* le message d'avant ne reste pas */
        CONTIENT(sc.reponses[6], "<p class=\"signal\" role=\"status\">déplacée 04.11.2026 14:15</p>");
        liberer(&sc);
    }

    {   /* 3.66 : la largeur en caractères et la grille de l'agenda viennent de /style.css, en classes : la page n'écrit aucun
         * style, que la politique ferait ignorer (une seule colonne dans Chrome, vu le 1er décembre 2026) */
        const char *src = "L'écran x montre :\n    un code (texte), large de 12 caractères,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), evenement("q=1&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "size=\"12\" class=\"lc-12\"");
        CONTIENT(sc.reponses[1], ".lc-12{width:calc(12ch + 2em);max-width:100%}");
        CONTIENT(sc.reponses[1], ".lc-200{width:calc(200ch + 2em);max-width:100%}");
        CONTIENT(sc.reponses[1], ".agc-42{grid-template-columns:3.5rem repeat(42,minmax(6rem,1fr))}");
        CONTIENT(sc.reponses[1], ".agr-96{grid-template-rows:auto repeat(96,0.8rem)}");
        CONTIENT(sc.reponses[1], ".gc-43{grid-column-start:43}");
        CONTIENT(sc.reponses[1], ".gr-97{grid-row-start:97}");
        CONTIENT(sc.reponses[1], ".gs-96{grid-row-end:span 96}");
        /* le petit écran et le doigt (3.66, plan 4, A3) */
        CONTIENT(sc.reponses[1], "@media (max-width:600px){");
        CONTIENT(sc.reponses[1], "table.liste td::before{content:attr(data-colonne);");
        CONTIENT(sc.reponses[1], "@media (pointer:coarse){");
        CONTIENT(sc.reponses[1], "min-height:44px");
        liberer(&sc);
    }

    {   /* 3.66 (plan 4, A4) : sur l'écran d'accueil d'un téléphone. Derrière l'aiguilleur, qui donne à la session son adresse
         * d'accueil, chaque page annonce un manifeste ; /manifeste le sert, avec l'adresse à jeton pour départ. Sans
         * aiguilleur, rien : 127.0.0.1 n'est pas sur un téléphone. */
        const char *src = "Les écrans ont le logo « exemples/pixel.png ».\nL'écran x montre :\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        accueil_essai = "/?jeton=0123456789abcdef0123456789abcdef";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/manifeste"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        accueil_essai = NULL;
        CONTIENT(sc.reponses[0], "<link rel=\"manifest\" href=\"/manifeste\" crossorigin=\"use-credentials\">");
        CONTIENT(sc.reponses[0], "<link rel=\"apple-touch-icon\" href=\"/logo\">");
        CONTIENT(sc.reponses[0], "manifest-src 'self'");
        CONTIENT(sc.reponses[1], "Content-Type: application/manifest+json");
        CONTIENT(sc.reponses[1], "\"name\":\"essai.grym\"");
        CONTIENT(sc.reponses[1], "\"start_url\":\"/?jeton=0123456789abcdef0123456789abcdef\"");
        CONTIENT(sc.reponses[1], "\"display\":\"standalone\"");
        CONTIENT(sc.reponses[1], "\"icons\":[{\"src\":\"/logo\"");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/manifeste"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        NE_CONTIENT_PAS(sc.reponses[0], "rel=\"manifest\"");
        CONTIENT(sc.reponses[1], "404 Not Found");
        liberer(&sc);
    }

    {   /* 3.66 : chaque cellule d'une liste porte le titre de sa colonne, échappé : sur un téléphone, la ligne devient une
         * fiche « Colonne : valeur » */
        const char *src = "Une note, conservée, a : un titre (texte), une date d'entrée (date).\n"
                          "La n vaut une nouvelle note :\n    Le titre vaut « <T> ».\n    La date d'entrée vaut 02.11.2026.\nConserver la n.\n"
                          "L'écran x montre :\n    la liste des notes conservées, avec le titre et la date d'entrée,\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<td data-colonne=\"Titre\"><button class=\"ligne\" name=\"choix\" value=\"0.0\">&lt;T&gt;</button>");
        CONTIENT(sc.reponses[0], "<td data-colonne=\"Date d&#39;entrée\">02.11.2026</td>");
        liberer(&sc);
    }

    {   /* 2.16 : la signature en bandeau, servie à /signature ; le logo ne se pose plus près du titre */
        const char *src = "Les écrans ont le logo « exemples/pixel.png » et la signature « vendor/lucide/check.svg ».\n"
                          "L'écran d'accueil montre :\n    un bouton « Fermer ».\n"
                          "Quand on clique sur « Fermer » dans l'écran d'accueil :\n    Fermer l'écran.\nOuvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/signature"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<header class=\"bandeau\"><img src=\"/signature\" alt=\"\"></header>");
        NE_CONTIENT_PAS(sc.reponses[0], "<img src=\"/logo\"");
        CONTIENT(sc.reponses[1], "Content-Type: image/svg+xml");
        CONTIENT(sc.reponses[3], "Application terminée.");
        liberer(&sc);
    }

    {   /* 2.14, 2.15 : le bouton principal et les tuiles, une grille, l'image servie comme celle d'un écran */
        const char *src = "L'écran d'accueil montre :\n    un bouton « Nouvelle », principal,\n"
                          "    un bouton « Clients », en tuile, avec la description « Fiches », avec l'image « exemples/pixel.png »,\n"
                          "    un bouton « Soins », en tuile.\n"
                          "Quand on clique sur « Nouvelle » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Quand on clique sur « Clients » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Quand on clique sur « Soins » dans l'écran d'accueil :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), get("/style.css"), evenement("q=1&clic=0"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<button name=\"clic\" value=\"0\" class=\"principal\">Nouvelle</button>");
        CONTIENT(sc.reponses[0], "<div class=\"tuiles\"><button class=\"tuile\" name=\"clic\" value=\"1\"><span class=\"tete\">"
                                 "<span class=\"titre\">Clients</span><img src=\"/ecran-image/");
        CONTIENT(sc.reponses[0], "<span class=\"description\">Fiches</span></button><button class=\"tuile\" name=\"clic\" value=\"2\">");
        CONTIENT(sc.reponses[1], ".tuiles{display:grid;");
        CONTIENT(sc.reponses[3], "Application terminée.");
        liberer(&sc);
    }

    {   /* L'application « Gestion de projet » (projets/), de bout en bout dans le navigateur */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=5"),                                       /* 0 : Bilan */
                 get("/"),                                                      /* 1 */
                 evenement("q=2&clic=1"),                                       /* 2 : Tâches */
                 get("/"),                                                      /* 3 */
                 evenement("q=3&z0=Site+de+l%27association&s1=1&clic=5"),       /* 4 : « Écrire les textes », Terminer */
                 get("/"),                                                      /* 5 */
                 evenement("q=4&z0=Site+de+l%27association&clic=4"),            /* 6 : Commencer, sans ligne */
                 get("/"),                                                      /* 7 */
                 evenement("q=5&fermer=1"),                                     /* 8 : retour à l'accueil */
                 evenement("q=6&clic=2"),                                       /* 9 : En retard */
                 get("/"),                                                      /* 10 */
                 evenement("q=7&clic=1"),                                       /* 11 : Fermer */
                 evenement("q=8&clic=5"),                                       /* 12 : Bilan */
                 evenement("q=9&clic=6"),                                       /* 13 : Fermer l'accueil */
                 get("/"));                                                     /* 14 */
        servir_projet("projets/Gestion de projet/Gestion de projet.grym", "_essai_gestion.grymd", &sc);
        CONTIENT(sc.reponses[1], "Site de l&#39;association : 1 tâche(s) terminée(s) sur 3, fin prévue le ");
        CONTIENT(sc.reponses[1], "en retard : Écrire les textes (5 jour(s))");
        /* le projet pré-choisi à l'ouverture ; la liste le suit */
        CONTIENT(sc.reponses[3], "<option value=\"Site de l&#39;association\" selected>");
        CONTIENT(sc.reponses[3], "value=\"1.1\">Écrire les textes</button>");
        NE_CONTIENT_PAS(sc.reponses[3], "class=\"message\"");
        /* sélectionnée par le bouton radio, terminée par le bouton, sans ouvrir sa fiche */
        CONTIENT(sc.reponses[5], "Écrire les textes</button></td><td data-colonne=\"Nom du responsable\">Louis Bapst</td><td data-colonne=\"Nom de l&#39;état\">Terminée</td>");
        CONTIENT(sc.reponses[5], "<h1>Tâches d&#39;un projet</h1>");
        /* la ligne terminée a changé de contenu : plus rien n'est sélectionné, et « Commencer » le refuse */
        CONTIENT(sc.reponses[7], "<p class=\"message\" role=\"alert\">Choisis d&#39;abord une tâche dans la liste.</p>");
        NE_CONTIENT_PAS(sc.reponses[7], " checked>");
        CONTIENT(sc.reponses[10], "<td class=\"vide\" colspan=\"5\">Aucune ligne.</td>");
        CONTIENT(sc.reponses[14], "2 tâche(s) terminée(s) sur 3");
        NE_CONTIENT_PAS(sc.reponses[14], "class=\"erreur\"");
        CONTIENT(sc.reponses[14], "Application terminée.");
        liberer(&sc);
    }

    {   /* « Modifier » d'une fiche déduite vérifie les règles (§ 16.14, 2.22) : refusée, la saisie s'annule et la fiche
           le dit ; acceptée, elle est conservée */
        const char *src = "Un cabinet, conservé, a :\n    un nom (texte), unique,\n    un numéro GLN (texte), facultatif.\n"
            "Chaque cabinet conservé dont le numéro GLN est présent vérifie :\n    la longueur du numéro GLN du cabinet = 13,\n"
            "    sinon « Le GLN » puis le numéro GLN du cabinet puis « est faux. ».\n"
            "Si le nombre de cabinets conservés est nul :\n    Le n vaut un nouveau cabinet :\n        Le nom vaut « N ».\n    Conserver le n.\n"
            "Le c vaut le cabinet conservé.\nOuvrir la fiche du c.\nAfficher le numéro GLN du c.\n";
        memset(&sc, 0, sizeof sc);
        question_suivante = 1;
        char *faux = reponse("N|123");
        question_suivante = 3;
        char *juste = reponse("N|1234567890123");
        REQUETES(get("/"), evenement("q=1&clic=2"), faux, get("/"), evenement("q=3&clic=2"), juste, get("/"),
                 evenement("q=5&fermer=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[3], "<p class=\"message\" role=\"alert\">Le GLN 123 est faux.</p>");
        CONTIENT(sc.reponses[3], "<p class=\"texte\">Numéro GLN : </p>");   /* rien n'est resté de la saisie refusée */
        CONTIENT(sc.reponses[6], "<p class=\"texte\">Numéro GLN : 1234567890123</p>");
        NE_CONTIENT_PAS(sc.reponses[6], "role=\"alert\"");
        CONTIENT(sc.reponses[8], "1234567890123\n");
        CONTIENT(sc.reponses[8], "Application terminée.");
        NE_CONTIENT_PAS(sc.reponses[8], "class=\"erreur\"");
        liberer(&sc);
    }

    {   /* « Nouvelle … » sous le tableau d'une fiche : la règle de l'entité créée se vérifie aussi (2.22) */
        const char *src = "Un client, conservé, a :\n    un nom (texte), unique.\n"
            "Une séance, conservée, a :\n    un client (client),\n    un prix (nombre).\n"
            "Chaque séance conservée vérifie :\n    le prix de la séance ≥ 0,\n    sinon « Le prix est négatif. ».\n"
            "Si le nombre de clients conservés est nul :\n    Le n vaut un nouveau client :\n        Le nom vaut « Ana ».\n    Conserver le n.\n"
            "Le c vaut le client conservé.\nOuvrir la fiche du c.\nAfficher le nombre de séances conservées.\n";
        memset(&sc, 0, sizeof sc);
        question_suivante = 1;
        char *negatif = reponse("-5");
        REQUETES(get("/"), evenement("q=1&clic=3"), get("/"), negatif, get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[2], "<label for=\"c0\">Prix</label>");
        CONTIENT(sc.reponses[4], "<p class=\"message\" role=\"alert\">Le prix est négatif.</p>");
        CONTIENT(sc.reponses[4], "<td class=\"vide\" colspan=\"2\">Aucune ligne.</td>");   /* la séance n'est pas restée */
        liberer(&sc);
    }

    {   /* un événement qui ferme son écran puis viole une règle : annulé, l'écran reste ouvert avec le motif */
        const char *src = "Un cabinet, conservé, a :\n    un nom (texte), unique,\n    un numéro GLN (texte), facultatif.\n"
            "Chaque cabinet conservé dont le numéro GLN est présent vérifie :\n    la longueur du numéro GLN du cabinet = 13,\n"
            "    sinon « Le GLN est faux. ».\n"
            "Si le nombre de cabinets conservés est nul :\n    Le n vaut un nouveau cabinet :\n        Le nom vaut « N ».\n    Conserver le n.\n"
            "L'écran d'accueil montre :\n    un numéro GLN (texte), facultatif,\n    un bouton « Enregistrer ».\n"
            "Quand on clique sur « Enregistrer » dans l'écran d'accueil :\n    Le c vaut le cabinet conservé.\n"
            "    Le numéro GLN du c devient le numéro GLN de l'écran.\n    Fermer l'écran.\n"
            "Ouvrir l'écran d'accueil.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&z0=123&clic=1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[1], "<p class=\"message\" role=\"alert\">Le GLN est faux.</p>");
        CONTIENT(sc.reponses[1], "<h1>Accueil</h1>");
        liberer(&sc);
    }

    /* L'écran du cabinet, en trois colonnes depuis le 27 octobre 2026 : prénom z11, téléphone z12 … ASCA z17, IBAN z20,
       les interrupteurs z21 à z24 (la gestion du personnel z24, 3 novembre 2026), le logo z25, la signature z26, le canton z27, le lien Twint z28 (30 octobre 2026),
       son interrupteur z29, le natel Twint perso z30 et son interrupteur z31 (31 octobre 2026) ; la quittance différée z32 ; « Enregistrer » 36, « Fermer » 37 (3 novembre 2026). */
    {   /* Cabinet (N2a) : le cabinet, un seul, créé au lancement ; son écran depuis celui des soins ; ses sigles ;
           la règle du GLN vérifiée à « Enregistrer » */
        memset(&sc, 0, sizeof sc);
#define CAB_ZONES "z2=Nicolas+Seydoux&z3=Rue+X&z4=1&z5=&z6=1700&z7=Fribourg&z8=Suisse&z12=&z13=&z14=Z123456&z16=&z17="
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Configuration"), get("/"), evenement("q=3&clic=0"), get("/"),
                 evenement("q=4&" CAB_ZONES "&z15=760100000000&clic=36"), get("/"),
                 evenement("q=5&" CAB_ZONES "&z15=7601000000000&clic=36"), get("/"),
                 evenement("q=6&clic=0"), get("/"), evenement("q=7&clic=37"), evenement("q=8&clic=1"), get("/"));
#undef CAB_ZONES
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet3.grymd", &sc);
        CONTIENT(sc.reponses[2], "<h1>Configuration</h1>");   /* le cabinet, les soins, les rubriques */
        CONTIENT(sc.reponses[13], "<th>Code tarifaire</th>");
        CONTIENT(sc.reponses[4], "<h1>Le cabinet</h1>");
        CONTIENT(sc.reponses[4], "value=\"Nicolas Seydoux\"");
        CONTIENT(sc.reponses[4], ">Numéro RCC</label>");   /* le sigle garde ses capitales (2.21) */
        CONTIENT(sc.reponses[4], ">Numéro ASCA</label>");
        CONTIENT(sc.reponses[4], "name=\"z21\" value=\"oui\" aria-describedby=\"z21i\"> Facturation des absences</label>");   /* l'interrupteur, éteint au départ (20 octobre 2026) */
        NE_CONTIENT_PAS(sc.reponses[4], "name=\"z21\" value=\"oui\" checked");
        CONTIENT(sc.reponses[6], "Le numéro GLN 760100000000 n&#39;a pas treize chiffres.");
        CONTIENT(sc.reponses[6], "<h1>Le cabinet</h1>");   /* l'écran reste ouvert, rien n'est écrit */
        CONTIENT(sc.reponses[8], "<h1>Configuration</h1>");
        CONTIENT(sc.reponses[10], "value=\"7601000000000\"");
        CONTIENT(sc.reponses[10], "value=\"Fribourg\"");
        NE_CONTIENT_PAS(sc.reponses[10], "class=\"erreur\"");
        liberer(&sc);
        remove("_essai_cabinet3.grymd");
    }

    {   /* Cabinet : la comptabilité de l'année (recettes, frais, résultat) ; un frais saisi entre dans les comptes ; une
           quittance, un document, ne se fabrique pas dans le navigateur (19 octobre 2026). Le frais est daté du jour et
           les recettes lues à l'écran : l'essai vaut à toute date, même en janvier, quand les séances d'essai tombent
           dans l'année d'avant. */
        char jour[11], ev_frais[200];
        const time_t maintenant = time(NULL);
        strftime(jour, sizeof jour, "%d.%m.%Y", localtime(&maintenant));
        snprintf(ev_frais, sizeof ev_frais, "q=5&z1=%s&z2=80&z3=Huiles+de+massage&z4=Mat%%C3%%A9riel&z5=carte&clic=Enregistrer", jour);
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), get("/"), evenement("q=2&clic=Comptabilit%C3%A9"), get("/"), evenement("q=3&clic=Frais"), evenement("q=4&clic=3"), get("/"),
                 evenement(ev_frais), get("/"),
                 evenement("q=6&clic=4"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet8.grymd", &sc);
        CONTIENT(sc.reponses[1], "Comptabilité</span></span><span class=\"description\">Recettes, frais, rappels, journal</span>");
        CONTIENT(sc.reponses[3], "<p class=\"texte\">Frais : CHF 0,00</p>");
        CONTIENT(sc.reponses[6], "Libellé");
        CONTIENT(sc.reponses[8], "<td data-colonne=\"Libellé\">Huiles de massage</td>");
        CONTIENT(sc.reponses[10], "<p class=\"texte\">Frais : CHF 80,00</p>");
        {   /* le résultat : les recettes lues avant, moins les 80 du frais */
            const char *r = sc.reponses[3] ? strstr(sc.reponses[3], "Recettes encaissées : CHF ") : NULL;
            long recettes = -1;
            if (r) sscanf(r + strlen("Recettes encaissées : CHF "), "%ld", &recettes);
            CONTIENT(sc.reponses[3], "Recettes encaissées : CHF ");
            char attendu[80];
            snprintf(attendu, sizeof attendu, "<p class=\"texte\">Résultat : CHF %ld,00</p>", recettes - 80);   /* les prix d'essai sont ronds */
            CONTIENT(sc.reponses[10], attendu);
        }
        liberer(&sc);
        remove("_essai_cabinet8.grymd");
        /* les listes suivent l'année choisie (21 octobre 2026) : celle de la séance payée il y a quatre jours, choisie
           dans le menu de la Comptabilité, pour valoir aussi les premiers jours de janvier */
        char ev_annee[40], titre[40], ev[5][48];
        {
            const time_t maintenant = time(NULL), il_y_a = maintenant - 4 * 86400;
            char an[5], cette_annee[5];
            strftime(an, sizeof an, "%Y", localtime(&il_y_a));
            strftime(cette_annee, sizeof cette_annee, "%Y", localtime(&maintenant));
            snprintf(ev_annee, sizeof ev_annee, "q=4&z0=%s&valider=1", an);   /* l'année, dans l'écran des quittances */
            snprintf(titre, sizeof titre, "<h1>Quittances %s</h1>", an);
            /* 3.31 : l'écran s'ouvre sur l'année des comptes (« la période de … » appelle enfin le calcul) ; choisir cette
               même année ne change rien, et ne fait pas de tour : les tours suivants commencent un cran plus tôt */
            const int q = strcmp(an, cette_annee) == 0 ? 4 : 5;
            snprintf(ev[0], sizeof ev[0], "q=%d&choix=3.0", q);
            snprintf(ev[1], sizeof ev[1], "q=%d&clic=Quittance", q + 1);
            snprintf(ev[2], sizeof ev[2], "q=%d&z1=Sophie+Cl%%C3%%A9ment", q + 2);
            snprintf(ev[3], sizeof ev[3], "q=%d&z1=Personne", q + 3);
            snprintf(ev[4], sizeof ev[4], "q=%d&z1=", q + 4);
        }
        memset(&sc, 0, sizeof sc);
        /* les quittances, depuis la tuile Facturation (31 octobre 2026 : la Comptabilité ne garde que les comptes) */
        REQUETES(evenement("q=1&clic=Continuer"), get("/"), evenement("q=2&clic=Facturation"), evenement("q=3&clic=Quittances"),
                 evenement(ev_annee), get("/"),                                                                /* 4, 5 */
                 evenement(ev[0]), evenement(ev[1]), get("/"),                                                 /* 6, 7, 8 */
                 evenement(ev[2]), get("/"), evenement(ev[3]), get("/"),                                       /* 9 à 12 */
                 evenement(ev[4]), get("/"));                                                                  /* 13, 14 */
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet9.grymd", &sc);
        CONTIENT(sc.reponses[5], titre);
        CONTIENT(sc.reponses[5], "<td data-colonne=\"Nom du patient\">Sophie Clément</td>");   /* payée par virement il y a quatre jours, sans quittance */
        CONTIENT(sc.reponses[5], "<td data-colonne=\"Nom du patient\">Anne Rochat</td>");
        /* un patient choisi dans la liste (30 octobre 2026) : toutes les années, ses seules séances ; un nom qui n'est pas
           un patient : refusé ; vide : l'année */
        CONTIENT(sc.reponses[10], "<h1>Quittances, toutes les années</h1>");
        CONTIENT(sc.reponses[10], "<td data-colonne=\"Nom du patient\">Sophie Clément</td>");
        NE_CONTIENT_PAS(sc.reponses[10], "<td>Anne Rochat</td>");
        CONTIENT(sc.reponses[12], "Aucun patient conservé n&#39;a « Personne » pour nom.");
        CONTIENT(sc.reponses[14], titre);
        CONTIENT(sc.reponses[14], "<td data-colonne=\"Nom du patient\">Anne Rochat</td>");
        CONTIENT(sc.reponses[8], "Un document se fabrique dans l&#39;atelier ou dans une application fabriquée.");
        liberer(&sc);
        remove("_essai_cabinet9.grymd");
    }

    {   /* Séances (30 octobre 2026) : du jour, à venir, passées ; « Nouvelle séance » en haut ; une séance à venir ne se
           règle pas ; « À encaisser » montre les séances dues jusqu'à aujourd'hui, la prévue du jour comprise ; la tuile
           Facturation ; la nouvelle séance sans paiement */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), get("/"),                                          /* 0, 1 */
                 evenement("q=2&clic=S%C3%A9ances"), get("/"),                                     /* 2, 3 */
                 evenement("q=3&z2=%C3%80+venir&valider=1"), get("/"),                             /* 4, 5 */
                 evenement("q=4&z2=Pass%C3%A9es&valider=1"), get("/"),                             /* 6, 7 */
                 evenement("q=5&z2=%C3%80+venir&valider=1"), get("/"),                             /* 8, 9 */
                 get("/"), evenement("q=6&z2=%C3%80+venir&s5=0&clic=Twint"), get("/"),                    /* 10, 11, 12 */
                 evenement("q=7&clic=Nouvelle+s%C3%A9ance"), get("/"),                             /* 13, 14 */
                 evenement("q=8&clic=Fermer"), evenement("q=9&clic=Fermer"),                       /* 15, 16 */
                 evenement("q=10&clic=Facturation"), get("/"),                                     /* 17, 18 */
                 evenement("q=11&clic=%C3%80+encaisser"), get("/"),                                /* 19, 20 */
                 evenement("q=12&choix=0.0"), get("/"));                                           /* 21, 22 */
        servir_projet("_essai_praxis/Praxis.grym", "_essai_seances.grymd", &sc);
        CONTIENT(sc.reponses[1], ">Séances</span>");
        CONTIENT(sc.reponses[1], ">Facturation</span>");
        {   /* la tuile Facturation en troisième, entre Séances et Comptabilité (31 octobre 2026) */
            const char *s1 = strstr(sc.reponses[1], ">Séances</span>");
            const char *s2 = s1 ? strstr(s1, ">Facturation</span>") : NULL;
            const char *s3 = s2 ? strstr(s2, ">Comptabilité</span>") : NULL;
            total++;
            if (!s3) { echecs++; printf("ÉCHEC (test ligne %d) : l'ordre des tuiles de l'accueil\n", __LINE__); }
        }
        CONTIENT(sc.reponses[3], "<h1>Séances</h1>");
        CONTIENT(sc.reponses[3], ">Nouvelle séance</button>");
        CONTIENT(sc.reponses[3], "Louis Bapst");
        NE_CONTIENT_PAS(sc.reponses[3], "Sophie Clément");
        CONTIENT(sc.reponses[5], "Sophie Clément");
        NE_CONTIENT_PAS(sc.reponses[5], "Julien Pasquier");
        CONTIENT(sc.reponses[7], "Julien Pasquier");
        NE_CONTIENT_PAS(sc.reponses[7], ">14:30<");   /* la prévue du jour n'est pas passée */
        NE_CONTIENT_PAS(sc.reponses[10], "<h1>Séance</h1>");   /* une ligne cochée est choisie, sa fiche ne s'ouvre pas (31 octobre 2026) */
        CONTIENT(sc.reponses[10], ">Fiche</button>");
        CONTIENT(sc.reponses[12], "Une séance à venir se règle le jour venu.");

        CONTIENT(sc.reponses[14], "<legend>Prix proposé</legend>");
        NE_CONTIENT_PAS(sc.reponses[14], ">Paiement</label>");
        NE_CONTIENT_PAS(sc.reponses[14], ">Offerte</label>");
        CONTIENT(sc.reponses[18], "<h1>Facturation</h1>");
        CONTIENT(sc.reponses[20], "<h1>À encaisser</h1>");
        CONTIENT(sc.reponses[20], "Marc Dupraz");
        NE_CONTIENT_PAS(sc.reponses[20], "Sophie Clément");
        CONTIENT(sc.reponses[22], "<h1>Séance</h1>");   /* choisie dans la liste, le double-clic de l'atelier : sa fiche */
        liberer(&sc);
        remove("_essai_seances.grymd");
    }

    {   /* Factures : le patient dans une liste déroulante (30 octobre 2026) ; choisi, ses factures de toutes les années */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Facturation"), evenement("q=3&clic=Factures"),
                 get("/"), evenement("q=4&z2=Anne+Rochat&valider=1"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_factures_patient.grymd", &sc);
        CONTIENT(sc.reponses[3], ">Patient</label>");
        CONTIENT(sc.reponses[3], "<option value=\"Anne Rochat\">Anne Rochat</option>");
        CONTIENT(sc.reponses[5], "<h1>Factures, toutes les années</h1>");
        NE_CONTIENT_PAS(sc.reponses[5], "class=\"erreur\"");
        liberer(&sc);
        remove("_essai_factures_patient.grymd");
    }

    {   /* Cabinet : une séance offerte, depuis « À encaisser » de la tuile Facturation (30 octobre 2026), s'enregistre « offert » ; une rubrique de frais ajoutée puis renommée
           (19 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=0"),
                 evenement("q=3&z3=Anne+Rochat&z6=EPI&z7=01.01.2020&z8=&z9=&z13=0&clic=20"),
                 evenement("q=4&clic=Facturation"), evenement("q=5&clic=%C3%80+encaisser"),
                 evenement("q=6&s0=0&clic=Offert"), evenement("q=7&clic=Fermer"),
                 evenement("q=8&clic=Fermer"), evenement("q=9&clic=9"), evenement("q=10&choix=2.0"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet10.grymd", &sc);
        CONTIENT(sc.reponses[10], "<h1>Patient</h1>");
        CONTIENT(sc.reponses[10], ">offert</span>");
        liberer(&sc);
        remove("_essai_cabinet10.grymd");
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Configuration"), evenement("q=3&clic=2"), get("/"),
                 evenement("q=4&z2=Supervision&clic=3"), get("/"), evenement("q=5&choix=0.7"), get("/"),
                 evenement("q=6&z0=Supervision+clinique&clic=2"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet11.grymd", &sc);
        CONTIENT(sc.reponses[3], ">Loyer</button>");   /* les rubriques de départ */
        CONTIENT(sc.reponses[5], ">Supervision</button>");
        CONTIENT(sc.reponses[7], "<h1>Rubrique</h1>");
        CONTIENT(sc.reponses[9], ">Supervision clinique</button>");
        NE_CONTIENT_PAS(sc.reponses[9], ">Supervision</button>");
        liberer(&sc);
        remove("_essai_cabinet11.grymd");
    }

    {   /* Cabinet : les rappels, par facture échue ; dessous, les séances dues depuis trente jours sans facture, que
           « Facturer » facture ; « Rappel » sans facture choisie est refusé ; la facture et le journal sont des
           documents : refusés dans le navigateur, sans rien numéroter ni dater (20 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Comptabilit%C3%A9"), evenement("q=3&clic=Rappels"), get("/"),
                 evenement("q=4&clic=Rappel"), get("/"), evenement("q=5&s5=0&clic=Facturer"), get("/"), evenement("q=6&clic=Fermer"),
                 evenement("q=7&clic=Journal+de+l%27ann%C3%A9e"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet12.grymd", &sc);
        CONTIENT(sc.reponses[3], "<h1>Rappels</h1>");
        CONTIENT(sc.reponses[3], "Factures échues");
        CONTIENT(sc.reponses[3], "<td data-colonne=\"Nom du patient\">Marc Dupraz</td>");          /* ses deux séances faites il y a 45 et 38 jours */
        NE_CONTIENT_PAS(sc.reponses[3], "<td>Anne Rochat</td>");   /* sa séance à payer date d'hier */
        NE_CONTIENT_PAS(sc.reponses[3], "<td>Claire Monney</td>"); /* son absence : le cabinet ne facture pas les absences */
        CONTIENT(sc.reponses[5], "Choisis d&#39;abord une facture dans la liste.");
        CONTIENT(sc.reponses[7], "Un document se fabrique dans l&#39;atelier ou dans une application fabriquée.");
        CONTIENT(sc.reponses[10], "Un document se fabrique dans l&#39;atelier ou dans une application fabriquée.");
        liberer(&sc);
        remove("_essai_cabinet12.grymd");
    }

    /* 27 octobre 2026 : le canton en fin d'écran du cabinet (« Enregistrer » 30, « Fermer » 31) ; le sexe, le numéro AVS, le
       cas et le diagnostic en fin de zones du patient (inscription : « Enregistrer » 27 ; page : la liste des séances 28,
       « Enregistrer » 30) ; la tuile « Assurances » dans la Comptabilité, après « Factures » (« Journal » 11). */
    /* L'écran du soin, depuis le 27 octobre 2026 : ses actes (le titre, leur total, leur liste) avant la position tarifaire ;
       « Enregistrer » est l'élément 12. */
    {   /* Praxis 2, chantier A (23 octobre 2026) : un soin sur ordonnance se facture à l'assurance ; sans ordonnance qui la
           couvre, sa séance est refusée ; l'ordonnance saisie dans la page du patient, la séance s'y rattache, payée
           « assurance », et l'ordonnance en compte une sur neuf */
        memset(&sc, 0, sizeof sc);
        const char *seance = "z3=Anne+Rochat&z6=EPI&z7=05.10.2026&z8=&z9=&z13=130&clic=20";
        char q11[200], q18[200];
        snprintf(q11, sizeof q11, "q=11&%s", seance);
        snprintf(q18, sizeof q18, "q=18&%s", seance);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Configuration"), evenement("q=3&clic=1"),
                 evenement("q=4&choix=0.0"), evenement("q=5&z0=EPI&z1=130&z2=70&z3=60&z4=1003&z5=oui&z5p=1&z6=patient&clic=12"),
                 evenement("q=6&clic=Fermer"), evenement("q=7&clic=Fermer"), evenement("q=8&clic=Patients"),
                 evenement("q=9&z0=Anne+Rochat&clic=-1"), evenement("q=10&clic=Nouvelle+s%C3%A9ance"),
                 evenement(q11), get("/"),
                 evenement("q=12&clic=Fermer"), evenement("q=12&confirme=Fermer&clic=Fermer"),
                 evenement("q=13&clic=Ordonnances"), evenement("q=14&clic=Nouvelle+ordonnance"),
                 evenement("q=15&z0=01.10.2026&z1=Dre+Morel&z2=&z3=&z4=9&z5=maladie&z7=&clic=Enregistrer"), get("/"),
                 evenement("q=16&clic=Fermer"), evenement("q=17&clic=Nouvelle+s%C3%A9ance"), evenement(q18), get("/"),
                 evenement("q=19&clic=Ordonnances"), evenement("q=20&choix=1.0"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_ordonnance.grymd", &sc);
        CONTIENT(sc.reponses[11], "Pas d&#39;ordonnance valable pour Anne Rochat à cette date");
        CONTIENT(sc.reponses[17], ">Dre Morel</td>");
        CONTIENT(sc.reponses[21], "<h1>Patient</h1>");
        CONTIENT(sc.reponses[21], ">assurance</");
        NE_CONTIENT_PAS(sc.reponses[21], "class=\"erreur\"");
        CONTIENT(sc.reponses[24], "Séances : 1 sur 9.");
        liberer(&sc);
        remove("_essai_ordonnance.grymd");
        remove("_essai_ordonnance.grymd.clés");
    }

    {   /* « l'écran des ordonnances » et « l'écran de l'ordonnance » : deux écrans, pas un (23 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&choix=0.0"), get("/"), evenement("q=2&clic=Fermer"), get("/"));
        servir("Une ordonnance, conservée, a :\n    un médecin (texte), unique.\n"
               "La o vaut une nouvelle ordonnance :\n    Le médecin vaut « Dre Morel ».\nConserver la o.\n"
               "L'ouverte vaut la o.\n"
               "L'écran des ordonnances, « Liste », montre :\n    la liste des ordonnances conservées, avec le médecin,\n    un bouton « Quitter ».\n"
               "L'écran de l'ordonnance, « Une », montre :\n    le texte le médecin de l'ouverte,\n    un bouton « Fermer ».\n"
               "Quand on choisit une ordonnance dans l'écran des ordonnances :\n    L'ouverte devient l'ordonnance choisie de l'écran.\n"
               "    Ouvrir l'écran de l'ordonnance.\n"
               "Quand on clique sur « Fermer » dans l'écran de l'ordonnance :\n    Fermer l'écran.\n"
               "Quand on clique sur « Quitter » dans l'écran des ordonnances :\n    Fermer l'écran.\n"
               "Ouvrir l'écran des ordonnances.\n", &sc);
        CONTIENT(sc.reponses[2], "<h1>Une</h1>");
        NE_CONTIENT_PAS(sc.reponses[2], "class=\"erreur\"");
        CONTIENT(sc.reponses[4], "<h1>Liste</h1>");
        NE_CONTIENT_PAS(sc.reponses[4], "class=\"erreur\"");
        liberer(&sc);
    }

    {   /* un calcul appelé depuis le texte d'un écran ouvert par-dessus une liste (23 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&choix=0.0"), get("/"), evenement("q=2&clic=Fermer"), get("/"));
        servir("Une fiche, conservée, a :\n    un nom (texte), unique.\n"
               "Une trace, conservée, a :\n    un parent (fiche),\n    une valeur (nombre).\n"
               "La f vaut une nouvelle fiche :\n    Le nom vaut « A ».\nConserver la f.\n"
               "L'usage d'une fiche :\n    Le x vaut la fiche.\n"
               "    Rendre \"lignes : \" suivi du nombre de traces conservées dont le parent = le x.\n"
               "La choisie vaut la f.\n"
               "L'écran des fiches montre :\n    la liste des fiches conservées, avec le nom,\n    un bouton « Quitter ».\n"
               "L'écran de la fiche montre :\n    le texte l'usage de la choisie,\n    un bouton « Fermer ».\n"
               "Quand on choisit une fiche dans l'écran des fiches :\n    La choisie devient la fiche choisie de l'écran.\n"
               "    Ouvrir l'écran de la fiche.\n"
               "Quand on clique sur « Fermer » dans l'écran de la fiche :\n    Fermer l'écran.\n"
               "Quand on clique sur « Quitter » dans l'écran des fiches :\n    Fermer l'écran.\n"
               "Ouvrir l'écran des fiches.\n", &sc);
        CONTIENT(sc.reponses[2], "lignes : 0");
        NE_CONTIENT_PAS(sc.reponses[2], "class=\"erreur\"");
        CONTIENT(sc.reponses[4], ">A</button>");
        NE_CONTIENT_PAS(sc.reponses[4], "class=\"erreur\"");
        liberer(&sc);
    }

    {   /* après une liste à colonnes « … et c », un texte calculé est l'élément suivant, pas une colonne (2.50) */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir("Une séance, conservée, a :\n    une date (date),\n    un prix (nombre).\n"
               "La s vaut une nouvelle séance :\n    La date vaut 01.10.2026.\n    Le prix vaut 12.\nConserver la s.\n"
               "La note vaut « valeur du point : 1,10 ».\n"
               "L'écran x montre :\n    la liste des séances conservées, avec la date et le prix,\n    le texte la note,\n    un bouton « Fermer ».\n"
               "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], "valeur du point : 1,10");
        NE_CONTIENT_PAS(sc.reponses[0], "class=\"erreur\"");
        liberer(&sc);
    }

    {   /* un menu lié relu (3 novembre 2026) : un objet conservé après l'ouverture de l'écran s'y voit au retour */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=1"), get("/"));
        servir("Un poste, conservé, a :\n    un nom (texte), unique.\n"
               "L'écran x montre :\n    un seul poste (poste), facultatif,\n    un bouton « Ajouter »,\n    un bouton « Fermer ».\n"
               "Quand on clique sur « Ajouter » dans l'écran x :\n    Le p vaut un nouveau poste :\n        Le nom vaut « Stryker ».\n    Conserver le p.\n"
               "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        NE_CONTIENT_PAS(sc.reponses[0], ">Stryker<");
        CONTIENT(sc.reponses[2], "<option value=\"Stryker\">Stryker</option>");
        liberer(&sc);
    }

    {   /* les choix filtrés d'une zone (2.48) : « (patient dont l'archivage est absent) » ne propose pas l'archivé */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir("Un patient, conservé, a :\n    un nom (texte), unique,\n    un archivage (date), facultatif.\n"
               "Le a vaut un nouveau patient :\n    Le nom vaut « Anne ».\nConserver le a.\n"
               "Le b vaut un nouveau patient :\n    Le nom vaut « Bruno ».\nL'archivage du b devient 01.01.2026.\nConserver le b.\n"
               "L'écran x montre :\n    un patient (patient dont l'archivage est absent), facultatif,\n    un bouton « Fermer ».\n"
               "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], ">Anne<");
        NE_CONTIENT_PAS(sc.reponses[0], "Bruno");
        liberer(&sc);
    }

    {   /* une colonne qui traverse trois objets : la séance, son soin, la position du soin (23 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir("Une position, conservée, a : un code (texte), unique.\n"
               "Un soin, conservé, a : un nom (texte), unique, une position (position), facultative.\n"
               "Une séance, conservée, a : une date (date), un soin (soin).\n"
               "La p vaut une nouvelle position :\n    Le code vaut « 7601 ».\nConserver la p.\n"
               "Le s vaut un nouveau soin :\n    Le nom vaut « Ergo ».\nLa position du s devient la p.\nConserver le s.\n"
               "Le t vaut un nouveau soin :\n    Le nom vaut « Sans ».\nConserver le t.\n"
               "La a vaut une nouvelle séance :\n    La date vaut 01.10.2026.\n    Le soin vaut le s.\nConserver la a.\n"
               "La b vaut une nouvelle séance :\n    La date vaut 02.10.2026.\n    Le soin vaut le t.\nConserver la b.\n"
               "L'écran x montre :\n    la liste des séances conservées, par date, avec la date, le code de la position du soin et le nom du soin.\n"
               "Ouvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], "<td data-colonne=\"Code de la position du soin\">7601</td><td data-colonne=\"Nom du soin\">Ergo</td>");
        CONTIENT(sc.reponses[0], "<td data-colonne=\"Code de la position du soin\"></td><td data-colonne=\"Nom du soin\">Sans</td>");
        liberer(&sc);
    }

    {   /* Praxis 2, chantier B (23 octobre 2026) : « Facturer à l'assurance » vérifie d'abord tout ce que la facture tiers
           payant doit montrer ; tout y est (essais.grym), il ne reste que le PDF, que seuls l'atelier et une application
           fabriquée savent faire (le parcours complet : test_atelier) ; la liste des factures aux assurances, vide */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Patients"), evenement("q=3&z0=Claire+Monney&clic=-1"),
                 evenement("q=4&clic=Ordonnances"), evenement("q=5&clic=Nouvelle+ordonnance"),
                 evenement("q=6&z0=01.10.2026&z1=Dre+Morel&z2=&z3=&z4=9&z5=maladie&z7=&clic=Enregistrer"),
                 evenement("q=7&clic=Fermer"), evenement("q=8&clic=Nouvelle+s%C3%A9ance"),
                 evenement("q=9&z3=Claire+Monney&z6=Ergoth%C3%A9rapie&z7=05.10.2026&z8=&z9=60&z13=105%2C6&clic=20"),
                 evenement("q=10&clic=Ordonnances"), evenement("q=11&choix=1.0"),
                 evenement("q=12&clic=Facturer+%C3%A0+l%27assurance"), get("/"),
                 evenement("q=13&clic=Fermer"), evenement("q=14&clic=Fermer"), evenement("q=15&clic=Fermer"), evenement("q=16&clic=Fermer"),
                 get("/"), evenement("q=17&clic=Facturation"), get("/"), evenement("q=18&clic=Assurances"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_tiers_payant.grymd", &sc);
        CONTIENT(sc.reponses[12], "Un document se fabrique dans l&#39;atelier ou dans une application fabriquée.");
        NE_CONTIENT_PAS(sc.reponses[17], ">Assurances<");   /* pas sur l'accueil : dans la Facturation (31 octobre 2026) */
        CONTIENT(sc.reponses[19], ">Assurances<");
        CONTIENT(sc.reponses[21], "<h1>Factures aux assurances</h1>");
        liberer(&sc);
        remove("_essai_tiers_payant.grymd");
        remove("_essai_tiers_payant.grymd.clés");
    }

    {   /* une zone obligatoire d'écran devient absente sans faute à l'ouverture : la suite de l'événement s'exécute
           (24 octobre 2026 ; l'ouverture échouait tout entière, avec « … n'est pas facultatif … ») */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=&z1=x&clic=2"), get("/"));
        servir("Une fiche, conservée, a :\n    un nom (texte), unique,\n    un surnom (texte), facultatif.\n"
               "La f vaut une nouvelle fiche :\n    Le nom vaut « A ».\nConserver la f.\n"
               "L'écran x montre :\n    un nom (texte),\n    un autre (texte), facultatif,\n    un bouton « Valider »,\n    un bouton « Fermer ».\n"
               "Quand on clique sur « Valider » dans l'écran x :\n    Afficher le nom de l'écran.\n"
               "Quand on ouvre l'écran x :\n    Le nom de l'écran devient le surnom de la f.\n    L'autre de l'écran devient « vu ».\n"
               "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], "value=\"vu\"");
        NE_CONTIENT_PAS(sc.reponses[0], "n&#39;est pas facultatif");
        CONTIENT(sc.reponses[2], "Obligatoire");   /* à la validation, l'obligation tient toujours */
        liberer(&sc);
    }

    {   /* les parties (2.56) : une même partie dans deux écrans ; ses zones sont celles de chaque écran */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=Anne&clic=2"), get("/"));
        servir("La partie « en-tête » montre :\n    le texte « Cabinet Seydoux »,\n    un nom (texte), facultatif.\n"
               "L'écran x montre :\n    la partie « en-tête »,\n    un bouton « Suite »,\n    un bouton « Fermer ».\n"
               "L'écran y montre :\n    la partie « en-tête »,\n    un bouton « Fermer ».\n"
               "Quand on clique sur « Suite » dans l'écran x :\n    La personne vaut le nom de l'écran.\n    Ouvrir l'écran y.\n"
               "Quand on ouvre l'écran y :\n    Le nom de l'écran devient « Bonjour ».\n"
               "Quand on clique sur « Fermer » dans l'écran y :\n    Fermer l'écran.\n"
               "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], "Cabinet Seydoux");
        CONTIENT(sc.reponses[2], "Cabinet Seydoux");
        CONTIENT(sc.reponses[2], "value=\"Bonjour\"");
        liberer(&sc);
    }

    {   /* « , au clavier « N » » (2.68) : dans le navigateur, la touche d'accès du bouton, en minuscule */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir("L'écran x montre :\n    un bouton « Nouveau », au clavier « N »,\n    un bouton « Fermer ».\n"
               "Quand on clique sur « Nouveau » dans l'écran x :\n    Afficher « n ».\n"
               "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], "value=\"0\" accesskey=\"n\">Nouveau</button>");
        NE_CONTIENT_PAS(sc.reponses[0], "value=\"1\" accesskey");
        liberer(&sc);
    }

    {   /* un bouton à confirmer (2.65) : le clic montre la question, Annuler la retire sans rien faire ; le clic qui
           revient de la confirmation compte ; avec un mot à taper, seul le bon mot (espaces et majuscules ASCII tolérés) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&z0=&clic=1"), get("/"), evenement("q=1&z0=&annuler_confirmation=1&confirme=1"), get("/"),
                 evenement("q=1&z0=&clic=1"), evenement("q=1&z0=&confirme=1&clic=1"), get("/"),
                 evenement("q=2&z0=S&clic=2"), evenement("q=2&z0=S&confirme=2&mot_confirmation=efface&clic=2"), get("/"),
                 evenement("q=2&z0=S&confirme=1&clic=2"), get("/"),
                 evenement("q=2&z0=S&clic=2"), evenement("q=2&z0=S&confirme=2&mot_confirmation=+Effacer+&clic=2"), get("/"));
        servir("L'écran x montre :\n    un nom (texte), facultatif,\n"
               "    un bouton « Supprimer », à confirmer par « Supprimer ce patient ? »,\n"
               "    un bouton « Effacer », à confirmer par « Effacer pour toujours ? » en tapant « effacer ».\n"
               "Quand on clique sur « Supprimer » dans l'écran x :\n    Le nom de l'écran devient « S ».\n"
               "Quand on clique sur « Effacer » dans l'écran x :\n    Le nom de l'écran devient « E ».\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[1], "Supprimer ce patient ?");
        CONTIENT(sc.reponses[1], "name=\"confirme\" value=\"1\"");
        CONTIENT(sc.reponses[1], ">Annuler</button>");
        NE_CONTIENT_PAS(sc.reponses[3], "question-confirmation");
        NE_CONTIENT_PAS(sc.reponses[3], "value=\"S\"");
        CONTIENT(sc.reponses[6], "value=\"S\"");
        NE_CONTIENT_PAS(sc.reponses[6], "question-confirmation");
        CONTIENT(sc.reponses[9], "Effacer pour toujours ?");
        CONTIENT(sc.reponses[9], "Le mot tapé ne correspond pas.");
        CONTIENT(sc.reponses[9], "tape « effacer »");
        NE_CONTIENT_PAS(sc.reponses[11], "value=\"E\"");   /* la confirmation d'un autre bouton ne vaut pas pour celui-ci */
        CONTIENT(sc.reponses[14], "value=\"E\"");
        liberer(&sc);
    }

    {   /* « … si l'écran est modifié » (2.67) : pas de question sans saisie ; une saisie apportée par le clic même la pose ;
           un événement qui écrit dans la base (« Enregistrer ») lève la marque ; un événement qui n'écrit rien la laisse */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&z0=&clic=2"), get("/"),                                          /* 0, 1 */
                 evenement("q=2&z0=Anne&clic=2"), get("/"),                                      /* 2, 3 */
                 evenement("q=3&z0=Anne&clic=1"), evenement("q=4&z0=Anne&clic=2"), get("/"),     /* 4, 5, 6 */
                 evenement("q=5&z0=Bea&clic=3"), evenement("q=6&z0=Bea&clic=2"), get("/"),       /* 7, 8, 9 */
                 evenement("q=6&z0=Bea&confirme=2&clic=2"), get("/"));                           /* 10, 11 */
        servir("Un patient, conservé, a :\n    un nom (texte).\n"
               "L'écran x montre :\n    un nom (texte), facultatif,\n    un bouton « Enregistrer »,\n"
               "    un bouton « Quitter », à confirmer par « Quitter sans enregistrer ? » si l'écran est modifié,\n"
               "    un bouton « Rien ».\n"
               "Quand on clique sur « Enregistrer » dans l'écran x :\n    Le p vaut un nouveau patient :\n"
               "        Le nom vaut le nom de l'écran.\n    Conserver le p.\n"
               "Quand on clique sur « Quitter » dans l'écran x :\n    Le nom de l'écran devient « Q ».\n"
               "Quand on clique sur « Rien » dans l'écran x :\n    Le compte vaut 1.\nOuvrir l'écran x.\n", &sc);
        NE_CONTIENT_PAS(sc.reponses[1], "question-confirmation");   /* rien de saisi : le clic part */
        CONTIENT(sc.reponses[1], "value=\"Q\"");
        CONTIENT(sc.reponses[3], "Quitter sans enregistrer ?");     /* la saisie arrive avec le clic */
        CONTIENT(sc.reponses[3], "value=\"Anne\"");
        NE_CONTIENT_PAS(sc.reponses[6], "question-confirmation");   /* enregistrée : plus de question */
        CONTIENT(sc.reponses[6], "value=\"Q\"");
        CONTIENT(sc.reponses[9], "Quitter sans enregistrer ?");     /* « Rien » n'écrit rien : la marque reste */
        CONTIENT(sc.reponses[11], "value=\"Q\"");                   /* confirmé : le clic compte */
        liberer(&sc);
    }

    {   /* une action pour deux écrans (2.58) : « , dans l'écran a ou l'écran b » ; elle remplit la zone de celui qui l'appelle */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&z0=&clic=1"), get("/"), evenement("q=2&z0=A&clic=2"), evenement("q=3&z0=&clic=1"), get("/"));
        servir("L'écran a montre :\n    un nom (texte), facultatif,\n    un bouton « Remplir »,\n    un bouton « Vers b ».\n"
               "L'écran b montre :\n    un nom (texte), facultatif,\n    un bouton « Remplir »,\n    un bouton « Fermer ».\n"
               "Pour remplir le nom avec un texte, dans l'écran a ou l'écran b :\n    Le nom de l'écran devient texte.\n"
               "Quand on clique sur « Remplir » dans l'écran a :\n    Remplir le nom avec « A ».\n"
               "Quand on clique sur « Vers b » dans l'écran a :\n    Ouvrir l'écran b.\n"
               "Quand on clique sur « Remplir » dans l'écran b :\n    Remplir le nom avec « B ».\n"
               "Quand on clique sur « Fermer » dans l'écran b :\n    Fermer l'écran.\nOuvrir l'écran a.\n", &sc);
        CONTIENT(sc.reponses[1], "value=\"A\"");
        CONTIENT(sc.reponses[4], "value=\"B\"");
        liberer(&sc);
    }

    {   /* une action qui travaille dans un écran (2.55) : « Pour remplir …, dans l'écran x : » lit et écrit ses zones ;
           ailleurs, « l'écran » reste refusé */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=B&clic=1"), get("/"));
        servir("L'écran x montre :\n    un nom (texte), facultatif,\n    un bouton « Doubler »,\n    un bouton « Fermer ».\n"
               "Pour remplir le nom avec un texte, dans l'écran x :\n    Le nom de l'écran devient texte.\n"
               "Pour doubler le nom, dans l'écran x :\n    Le nom de l'écran devient le nom de l'écran suivi du nom de l'écran.\n"
               "Quand on ouvre l'écran x :\n    Remplir le nom avec « A ».\n"
               "Quand on clique sur « Doubler » dans l'écran x :\n    Doubler le nom.\n"
               "Quand on clique sur « Fermer » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], "value=\"A\"");
        CONTIENT(sc.reponses[2], "value=\"BB\"");
        liberer(&sc);
    }

    {   /* deux séances au même moment (31 octobre 2026) : la Nouvelle séance avertit dès la date et l'heure choisies */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=0"),
                 evenement("q=3&z3=Anne+Rochat&z6=EPI&z7=03.12.2030&z8=10%3A00&z9=&z13=100&clic=20"),
                 evenement("q=4&clic=0"), get("/"),
                 evenement("q=5&z3=Anne+Rochat&z6=EPI&z7=03.12.2030&z8=10%3A00&z9=&z13=100"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_horaire.grymd", &sc);
        NE_CONTIENT_PAS(sc.reponses[4], "a déjà une séance le");
        CONTIENT(sc.reponses[6], "Attention : Anne Rochat a déjà une séance le 03.12.2030 à 10:00 (");   /* sur sa durée (2 novembre 2026) */
        liberer(&sc);
        remove("_essai_horaire.grymd");
    }

    {   /* l'accueil règle les séances du jour ; Séances, un jour précis ; la quittance différée du cabinet (31 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), get("/"), evenement("q=2&clic=Esp%C3%A8ces"), get("/"),
                 evenement("q=3&clic=S%C3%A9ances"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_accueil_jour.grymd", &sc);
        CONTIENT(sc.reponses[1], ">Espèces</button>");
        CONTIENT(sc.reponses[1], ">Twint</button>");
        CONTIENT(sc.reponses[3], "Choisis d&#39;abord une séance du jour : un clic sur sa carte.");
        CONTIENT(sc.reponses[5], ">Jour</label>");
        liberer(&sc);
        remove("_essai_accueil_jour.grymd");
    }

    {   /* le nom et le prénom (24 octobre 2026) : saisis à part, réunis dans la clé « Prénom Nom » ; un homonyme est refusé */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Patients"), evenement("q=3&clic=4"),
                 evenement("q=4&z1=Thi%C3%A9mard&z2=Alain&z3=Rue+de+Gruy%C3%A8re&z4=65&z5=&z7=1630&z8=Bulle&z6=Suisse&z20=&clic=28"),
                 get("/"), evenement("q=5&fermer=1"), get("/"), evenement("q=6&clic=4"),
                 evenement("q=7&z1=Thi%C3%A9mard&z2=Alain&z3=&z4=&z5=&z7=&z8=&z6=Suisse&z20=&clic=28"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_prenom.grymd", &sc);
        /* inscrit depuis « Patients », il s'ouvre sur sa page (31 octobre 2026), puis la liste le montre */
        CONTIENT(sc.reponses[4], "<h1>Patient</h1>");
        CONTIENT(sc.reponses[4], "value=\"Thiémard\"");
        CONTIENT(sc.reponses[6], ">Alain Thiémard</button>");
        CONTIENT(sc.reponses[9], "Il y a déjà un patient « Alain Thiémard »");
        liberer(&sc);
        remove("_essai_prenom.grymd");
        remove("_essai_prenom.grymd.clés");
    }

    {   /* quitter (24 octobre 2026) : « Fermer l'application » ferme l'accueil, et une copie chiffrée part dans « Sauvegardes » */
        memset(&sc, 0, sizeof sc);
        if (system("rm -rf _essai_praxis/Sauvegardes") != 0) { /* rien à effacer */ }
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Fermer+l%27application"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_quitter.grymd", &sc);
        NE_CONTIENT_PAS(sc.reponses[2], "class=\"erreur\"");
        int coffre = 0;
        DIR *dd = opendir("_essai_praxis/Sauvegardes");
        if (dd) {
            for (struct dirent *x; (x = readdir(dd)) != NULL;) coffre |= strstr(x->d_name, ".coffre") != NULL;
            closedir(dd);
        }
        total++;
        if (!coffre) { echecs++; printf("ÉCHEC (ligne %d) : pas de copie chiffrée dans _essai_praxis/Sauvegardes\n", __LINE__); }
        liberer(&sc);
        if (system("rm -rf _essai_praxis/Sauvegardes") != 0) { /* rien à effacer */ }
        remove("_essai_quitter.grymd");
        remove("_essai_quitter.grymd.clés");
    }

    {   /* la version neutre (projets/Praxis/Praxis, 23 octobre 2026) : un cabinet sans nom propre, sans soin, Praxis 2 éteint */
        memset(&sc, 0, sizeof sc);
        copier_dossier("projets/Praxis/Praxis", "_essai_neutre_projet");
        REQUETES(evenement("q=1&clic=Continuer"), get("/"), evenement("q=2&clic=Configuration"), get("/"));
        servir_projet("_essai_neutre_projet/Praxis.grym", "_essai_neutre.grymd", &sc);
        CONTIENT(sc.reponses[1], ">Patients<");
        NE_CONTIENT_PAS(sc.reponses[1], "class=\"erreur\"");
        NE_CONTIENT_PAS(sc.reponses[1], "Nicolas");
        CONTIENT(sc.reponses[3], "<h1>Configuration</h1>");
        NE_CONTIENT_PAS(sc.reponses[3], ">Rendez-vous<");
        liberer(&sc);
        remove("_essai_neutre.grymd");
        remove("_essai_neutre.grymd.clés");
    }

    {   /* Praxis 1 chez Nicolas (23 octobre 2026) : les deux interrupteurs de la fiche du cabinet éteints, plus rien de
           Praxis 2 ne se voit : ni Rendez-vous, SMS, Assureurs, Tarif dans la Configuration, ni Assurances ni Agenda OneDoc
           sur l'accueil, ni l'assurance et les ordonnances dans la page du patient */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Configuration"), evenement("q=3&clic=0"),
                 evenement("q=4&z2=Cabinet+essai&z3=Rue+X&z4=1&z5=&z6=1700&z7=Fribourg&z8=Suisse&z12=&z13=&z14=&z15=&z16=&z17="
                           "&z22p=1&z23p=1&z24p=1&clic=36"), get("/"),
                 evenement("q=5&clic=Fermer"), get("/"), evenement("q=6&clic=Patients"), evenement("q=7&z0=Anne+Rochat&clic=-1"),
                 get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_eteint.grymd", &sc);
        CONTIENT(sc.reponses[4], "<h1>Configuration</h1>");
        NE_CONTIENT_PAS(sc.reponses[4], ">Rendez-vous<");
        NE_CONTIENT_PAS(sc.reponses[4], ">SMS<");
        CONTIENT(sc.reponses[4], ">Assureurs<");   /* 24 octobre 2026 : les caisses se saisissent partout */
        NE_CONTIENT_PAS(sc.reponses[4], ">Tarif des assurances<");
        NE_CONTIENT_PAS(sc.reponses[6], ">Assurances<");
        NE_CONTIENT_PAS(sc.reponses[6], ">Agenda OneDoc<");
        CONTIENT(sc.reponses[9], "<h1>Patient</h1>");
        NE_CONTIENT_PAS(sc.reponses[9], ">Ordonnances<");
        CONTIENT(sc.reponses[9], "uméro d&#39;assuré");   /* 24 octobre 2026 : l'assurance se note partout ; seule sa facturation reste éteinte */
        liberer(&sc);
        remove("_essai_eteint.grymd");
        remove("_essai_eteint.grymd.clés");
    }

    {   /* Praxis 2, les SMS (23 octobre 2026) : la page « SMS » ; sans identifiant ni clé, rien ne part ; la clé enregistrée
           ne se relit pas ; le navigateur de grym n'envoie pas, il le dit */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Configuration"), evenement("q=3&clic=SMS"), get("/"),
                 evenement("q=4&clic=V%C3%A9rifier+le+compte"), get("/"),
                 evenement("q=5&z0=essai-cle&z1=secret-api-9&z3=Praxis&z4=&clic=Enregistrer"), get("/"),
                 evenement("q=6&z0=essai-cle&z1=&z3=Praxis&z4=&clic=V%C3%A9rifier+le+compte"), get("/"),
                 evenement("q=7&z0=essai-cle&z1=&z3=AnExpediteurTropLong&z4=&clic=Enregistrer"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_sms.grymd", &sc);
        CONTIENT(sc.reponses[3], "<h1>SMS</h1>");
        CONTIENT(sc.reponses[3], "Aucun essai encore.");
        CONTIENT(sc.reponses[3], "Aucune clé ASPSMS enregistrée.");   /* le témoin de la clé, qui ne s'affiche jamais (31 octobre 2026) */
        CONTIENT(sc.reponses[5], "Enregistre d&#39;abord l&#39;identifiant et la clé.");
        CONTIENT(sc.reponses[7], "Enregistré.");
        NE_CONTIENT_PAS(sc.reponses[7], "secret-api-9");
        CONTIENT(sc.reponses[7], "Une clé ASPSMS est enregistrée ; en taper une autre la remplace.");
        CONTIENT(sc.reponses[9], "Un envoi sur internet se fait dans l&#39;atelier ou dans une application fabriquée.");
        CONTIENT(sc.reponses[11], "L&#39;expéditeur a 11 caractères au plus.");
        liberer(&sc);
        remove("_essai_sms.grymd");
        remove("_essai_sms.grymd.clés");
    }

    {   /* Le cabinet de Lorianne (projets/Praxis/Lorianne, 22 octobre 2026) : sa copie se fonde à son nom, à Bulle, avec
           l'agenda Calendly (28 octobre 2026, OneDoc avant) et le choix d'agenda allumé ; aucun soin d'avance ; la fiche du
           cabinet a l'interrupteur */
        memset(&sc, 0, sizeof sc);
        copier_dossier("projets/Praxis/Lorianne", "_essai_lorianne_projet");
        REQUETES(evenement("q=1&clic=Continuer"), get("/"), evenement("q=2&clic=Configuration"), get("/"),
                 evenement("q=3&clic=Le+cabinet"), get("/"), evenement("q=4&clic=Fermer"), evenement("q=5&clic=Soins"), get("/"));
        servir_projet("_essai_lorianne_projet/Praxis.grym", "_essai_lorianne.grymd", &sc);
        CONTIENT(sc.reponses[1], "Bonjour Lorianne");
        CONTIENT(sc.reponses[1], ">Relire les rendez-vous<");
        NE_CONTIENT_PAS(sc.reponses[1], ">Agenda OneDoc<");
        CONTIENT(sc.reponses[3], ">Rendez-vous<");
        CONTIENT(sc.reponses[5], "value=\"Grand-Rue\"");
        CONTIENT(sc.reponses[5], "value=\"Lorianne Clément\"");
        CONTIENT(sc.reponses[5], "> Choix d&#39;agenda</label>");
        NE_CONTIENT_PAS(sc.reponses[8], ">EPI</button>");
        liberer(&sc);
        remove("_essai_lorianne.grymd");
        remove("_essai_lorianne.grymd.clés");
    }

    {   /* Praxis 2 : l'agenda, Praxis ou OneDoc, choisi dans la Configuration (« Rendez-vous ») ; OneDoc sans adresse est
           refusé ; avec, l'accueil montre la tuile « Agenda OneDoc », qui ouvre l'adresse dans le navigateur du système,
           ce que le navigateur de grym ne sait pas faire (22 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), get("/"), evenement("q=2&clic=Configuration"),
                 evenement("q=3&clic=Rendez-vous"), get("/"),
                 evenement("q=4&z0=OneDoc&z1=&clic=Enregistrer"), get("/"),
                 evenement("q=5&z0=OneDoc&z1=https%3A%2F%2Fpro.onedoc.ch%2Fagenda&clic=Enregistrer"),
                 evenement("q=6&clic=Fermer"), get("/"), evenement("q=7&clic=Agenda+OneDoc"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet24.grymd", &sc);
        NE_CONTIENT_PAS(sc.reponses[1], ">Agenda OneDoc<");   /* « Praxis » au départ : pas de tuile */
        CONTIENT(sc.reponses[4], "<h1>Rendez-vous</h1>");
        CONTIENT(sc.reponses[4], ">Adresse de l&#39;agenda</label>");
        CONTIENT(sc.reponses[6], "Avec OneDoc, donne l&#39;adresse de l&#39;agenda OneDoc.");
        CONTIENT(sc.reponses[9], ">Agenda OneDoc<");
        CONTIENT(sc.reponses[11], "Une adresse web s&#39;ouvre depuis l&#39;atelier ou une application fabriquée.");
        liberer(&sc);
        remove("_essai_cabinet24.grymd");
    }

    {   /* Praxis : « Patient à ouvrir », une zone à recherche en tête de l'écran des patients ; choisir un patient ouvre sa
           page, et la zone se vide au retour ; un patient archivé est refusé (22 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Patients"), get("/"),
                 evenement("q=3&z0=Louis+Bapst&clic=-1"), get("/"), evenement("q=4&clic=Fermer"), get("/"),
                 evenement("q=5&choix=2.0"), evenement("q=6&clic=Archiver"),
                 evenement("q=7&z0=Anne+Rochat&clic=-1"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet23.grymd", &sc);
        CONTIENT(sc.reponses[2], ">Patient à ouvrir</label>");
        CONTIENT(sc.reponses[2], "Le nom, ou une partie : choisis, la fiche s&#39;ouvre");
        CONTIENT(sc.reponses[4], "<h1>Patient</h1>");
        CONTIENT(sc.reponses[4], "value=\"Louis Bapst\"");
        CONTIENT(sc.reponses[6], ">Louis Bapst</button>");          /* de retour dans la liste */
        NE_CONTIENT_PAS(sc.reponses[6], "value=\"Louis Bapst\" selected");
        CONTIENT(sc.reponses[10], "Ce patient est archivé : la Configuration le montre, sous Archives.");
        liberer(&sc);
        remove("_essai_cabinet23.grymd");
    }

    {   /* Praxis : archiver un patient le retire de la liste des patients ; « Archives », dans la Configuration, le
           montre et le désarchive ; sans pièce, il se supprime encore (21 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Patients"), evenement("q=3&choix=2.0"), get("/"),
                 evenement("q=4&clic=Archiver"), get("/"), evenement("q=5&clic=Fermer"), evenement("q=6&clic=Configuration"),
                 evenement("q=7&clic=Archives"), get("/"), evenement("q=8&s0=0&clic=D%C3%A9sarchiver"), get("/"),
                 evenement("q=9&clic=Fermer"), evenement("q=10&clic=Fermer"), evenement("q=11&clic=Patients"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet21.grymd", &sc);
        CONTIENT(sc.reponses[3], "<h1>Patient</h1>");
        CONTIENT(sc.reponses[3], ">Archiver</button>");
        CONTIENT(sc.reponses[3], "value=\"Anne Rochat\"");
        NE_CONTIENT_PAS(sc.reponses[5], ">Anne Rochat</button>");   /* archivée : hors de la liste des patients */
        CONTIENT(sc.reponses[5], ">Louis Bapst</button>");
        CONTIENT(sc.reponses[9], "<h1>Archives</h1>");
        CONTIENT(sc.reponses[9], ">Anne Rochat</button>");
        NE_CONTIENT_PAS(sc.reponses[11], ">Anne Rochat</button>");   /* désarchivée : plus dans les archives */
        CONTIENT(sc.reponses[15], ">Anne Rochat</button>");          /* et de retour dans la liste */
        liberer(&sc);
        remove("_essai_cabinet21.grymd");
    }

    {   /* Cabinet : l'IBAN des QR-factures, avec ou sans espaces ; vingt et un caractères (2.27) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Configuration"), evenement("q=3&clic=0"), get("/"),
                 evenement("q=4&z20=CH52+0483+5012&clic=36"), get("/"),
                 evenement("q=5&z20=CH44+3199+9123+0008+8901+2&clic=36"), get("/"),
                 evenement("q=6&z20=CH53+0483+5012+3456+7100+0&clic=36"), get("/"),
                 evenement("q=7&z20=CH52+0483+5012+3456+7100+0&clic=36"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet13.grymd", &sc);
        CONTIENT(sc.reponses[3], "value=\"CH52 0483 5012 3456 7100 0\"");   /* celui des données d'essai */
        CONTIENT(sc.reponses[5], "Un IBAN suisse compte 21 caractères : CH, puis 19 chiffres et lettres.");
        /* un QR-IBAN : la QR-facture de contrôle le refuse (2.29) ; une clé fausse aussi */
        CONTIENT(sc.reponses[7], "est un QR-IBAN ; il exige une référence QR (QRR)");
        CONTIENT(sc.reponses[7], "<h1>Le cabinet</h1>");
        CONTIENT(sc.reponses[9], "sa clé de contrôle ne correspond pas");
        CONTIENT(sc.reponses[11], "<h1>Configuration</h1>");   /* accepté, l'écran s'est fermé */
        liberer(&sc);
        remove("_essai_cabinet13.grymd");
    }

    {   /* Cabinet : « Facture » dans « À encaisser » ; un document, refusé dans le navigateur sans rien numéroter ; une
           séance offerte n'a ni facture ni quittance (20 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Facturation"), evenement("q=3&clic=%C3%80+encaisser"), get("/"), evenement("q=4&s0=0&clic=8"), get("/"),   /* « Facture » : 8 depuis la date du virement (31 octobre 2026) */
                 evenement("q=5&clic=Fermer"), evenement("q=6&clic=Fermer"), evenement("q=7&clic=Patients"), evenement("q=8&choix=2.0"),
                 evenement("q=9&choix=29.0"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet14.grymd", &sc);
        CONTIENT(sc.reponses[3], "<h1>À encaisser</h1>");
        CONTIENT(sc.reponses[3], ">Facture</button>");
        CONTIENT(sc.reponses[5], "Un document se fabrique dans l&#39;atelier ou dans une application fabriquée.");
        CONTIENT(sc.reponses[11], ">Facture ou quittance</button>");
        liberer(&sc);
        remove("_essai_cabinet14.grymd");
        memset(&sc, 0, sizeof sc);   /* la séance offerte de Marc Dupraz, il y a quinze jours (après celle, prévue, du jour) */
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=9"), evenement("q=3&choix=2.4"), evenement("q=4&choix=29.1"), get("/"),
                 evenement("q=5&clic=17"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet15.grymd", &sc);
        CONTIENT(sc.reponses[4], "value=\"Marc Dupraz\" selected");
        CONTIENT(sc.reponses[4], "name=\"z10\" value=\"oui\" checked");
        CONTIENT(sc.reponses[6], "Une séance offerte n&#39;a ni facture ni quittance.");
        liberer(&sc);
        remove("_essai_cabinet15.grymd");
    }

    {   /* Cabinet : une séance prévue n'a pas encore de facture ; « Supprimer » une séance sans pièce ; la sauvegarde,
           rappelée à l'accueil tant qu'aucune n'est faite ; l'écran des sauvegardes : une copie chiffrée tout de suite (sans
           dossier choisi : « Sauvegardes », à côté du programme), une restauration sans copie choisie, un changement de
           mot de passe sans le bon actuel, refusés (20 octobre 2026) */
        char jour[11], copie[300];
        const time_t maintenant = time(NULL);
        strftime(jour, sizeof jour, "%Y-%m-%d", localtime(&maintenant));
        (void)jour;   /* « Praxis-AAAA-MM-JJ-HHMM.coffre », une par jour passé (24 octobre 2026) : trouvée après coup */
        copie[0] = '\0';
        if (system("rm -rf _essai_praxis/Sauvegardes") != 0) { /* rien à effacer */ }
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), get("/"), evenement("q=2&clic=10"), evenement("q=3&s5=1&clic=Fiche"),
                 get("/"), evenement("q=4&clic=17"), get("/"), evenement("q=5&clic=19"),
                 evenement("q=5&confirme=19&clic=19"), get("/"), evenement("q=6&fermer=1"), evenement("q=7&clic=Configuration"),
                 evenement("q=8&clic=4"), get("/"), evenement("q=9&z2=&clic=4"), get("/"),
                 evenement("q=10&clic=10"), evenement("q=10&confirme=10&clic=10"), get("/"),   /* « Restaurer » demande d'abord (31 octobre 2026) */
                 evenement("q=11&z12=mauvais-mot&z13=nouveau-mot&z14=nouveau-mot&clic=15"), get("/"),
                 evenement("q=12&fermer=1"), evenement("q=13&fermer=1"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet17.grymd", &sc);
        CONTIENT(sc.reponses[1], "Aucune sauvegarde encore : Configuration, puis Sauvegardes.");
        CONTIENT(sc.reponses[4], "<h1>Séance</h1>");
        CONTIENT(sc.reponses[4], ">Twint</button>");   /* réglée depuis sa fiche (31 octobre 2026) */
        CONTIENT(sc.reponses[6], "Une séance prévue se facture une fois faite : change d&#39;abord son statut.");
        CONTIENT(sc.reponses[9], "<h1>Séances</h1>");   /* supprimée, la page s'est fermée */
        CONTIENT(sc.reponses[13], "<h1>Sauvegardes</h1>");
        CONTIENT(sc.reponses[15], "Copie chiffrée faite dans Sauvegardes.");
        CONTIENT(sc.reponses[18], "Choisis d&#39;abord la copie à restaurer.");
        CONTIENT(sc.reponses[20], "Le mot de passe actuel est faux.");
        CONTIENT(sc.reponses[23], "Dernière sauvegarde le ");
        {
            char prefixe[40];
            snprintf(prefixe, sizeof prefixe, "Praxis-%s-", jour);
            DIR *dd = opendir("_essai_praxis/Sauvegardes");
            for (struct dirent *x; dd && (x = readdir(dd)) != NULL;)
                if (!strncmp(x->d_name, prefixe, strlen(prefixe)) && strstr(x->d_name, ".coffre"))
                    snprintf(copie, sizeof copie, "_essai_praxis/Sauvegardes/%s", x->d_name);
            if (dd) closedir(dd);
        }
        FILE *c = fopen(copie, "rb");
        char tete[12] = "";
        if (c && fread(tete, 1, 12, c) != 12) tete[0] = 0;
        total++;
        if (!c || memcmp(tete, "GRYMCOFFRE2\n", 12) != 0) { echecs++; printf("ÉCHEC (test ligne %d) : la sauvegarde chiffrée %s\n", __LINE__, copie); }
        if (c) fclose(c);
        if (system("rm -rf _essai_praxis/Sauvegardes") != 0) { /* rien à effacer */ }
        liberer(&sc);
        remove("_essai_cabinet17.grymd");
    }

    {   /* Cabinet : tout se supprime et se rétablit : un patient supprimé va dans la corbeille avec ses séances ;
           rétabli depuis la Configuration, il revient avec elles (20 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=9"), evenement("q=3&choix=2.0"), get("/"),
                 evenement("q=4&clic=Supprimer"), evenement("q=4&confirme=Supprimer&clic=Supprimer"), get("/"), evenement("q=5&fermer=1"),
                 evenement("q=6&clic=Configuration"), evenement("q=7&clic=3"), get("/"), evenement("q=8&s1=0&clic=R%C3%A9tablir+le+patient"),
                 get("/"), evenement("q=9&clic=Fermer"), evenement("q=10&fermer=1"), evenement("q=11&clic=9"),
                 get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet18.grymd", &sc);
        CONTIENT(sc.reponses[3], "value=\"Anne Rochat\"");
        CONTIENT(sc.reponses[3], ">Supprimer</button>");
        NE_CONTIENT_PAS(sc.reponses[6], ">Anne Rochat</button>");   /* plus dans la liste des patients */
        CONTIENT(sc.reponses[10], "<h1>Corbeille</h1>");
        CONTIENT(sc.reponses[10], ">Anne Rochat</button>");
        CONTIENT(sc.reponses[10], "<td data-colonne=\"Nom du patient\">Anne Rochat</td>");           /* ses séances, parties avec elle */
        NE_CONTIENT_PAS(sc.reponses[12], "Anne Rochat");
        CONTIENT(sc.reponses[16], ">Anne Rochat</button>");        /* rétablie, de retour parmi les patients */
        liberer(&sc);
        remove("_essai_cabinet18.grymd");
    }

    {   /* Praxis : « Effacer le patient », depuis la corbeille, le supprime définitivement : il n'y est plus, et un homonyme
           peut s'inscrire (21 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Patients"), evenement("q=3&choix=2.0"), evenement("q=4&clic=Supprimer"),
                 evenement("q=4&confirme=Supprimer&clic=Supprimer"), evenement("q=5&clic=Fermer"), evenement("q=6&clic=Configuration"), evenement("q=7&clic=Corbeille"),
                 get("/"), evenement("q=8&s1=0&clic=Effacer+le+patient"), evenement("q=8&s1=0&confirme=Effacer+le+patient&mot_confirmation=effacer&clic=Effacer+le+patient"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet22.grymd", &sc);
        CONTIENT(sc.reponses[8], "<h1>Corbeille</h1>");
        CONTIENT(sc.reponses[8], ">Anne Rochat</button>");
        CONTIENT(sc.reponses[8], ">Effacer le patient</button>");
        NE_CONTIENT_PAS(sc.reponses[11], "Anne Rochat");   /* ni elle, ni ses séances */
        NE_CONTIENT_PAS(sc.reponses[11], "class=\"erreur\"");
        liberer(&sc);
        remove("_essai_cabinet22.grymd");
    }

    {   /* La base chiffrée (2.37) : grym servir demande le mot de passe par une page, deux champs masqués la première
           fois, jamais renvoyés ; trop court, ou deux saisies qui diffèrent, refusés ; choisi, le programme s'exécute */
#ifdef _WIN32
        _mkdir("_essai_chiffre");
#else
        mkdir("_essai_chiffre", 0755);
#endif
        FILE *f = fopen("_essai_chiffre/app.grym", "wb");
        if (f) {
            fputs("La base est chiffrée.\nUne note, conservée, a :\n    un texte (texte).\n"
                  "Afficher « notes : » puis le nombre de notes conservées.\n", f);
            fclose(f);
        }
        remove("_essai_chiffre.grymd.clés");
        mot_de_passe_essais(NULL);   /* la page, cette fois */
        question_suivante = 0;
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), post("q=1&c0=court&c1=court"), get("/"), post("q=1&c0=essai-essai&c1=essai-autre"), get("/"),
                 post("q=1&c1=essai-essai"), get("/"));
        servir_projet_base("_essai_chiffre/app.grym", "_essai_chiffre.grymd", &sc, 2);
        CONTIENT(sc.reponses[0], "choisis leur mot de passe");
        CONTIENT(sc.reponses[0], "type=\"password\" id=\"c0\"");
        CONTIENT(sc.reponses[0], "type=\"password\" id=\"c1\"");
        CONTIENT(sc.reponses[2], "Au moins huit caractères.");
        NE_CONTIENT_PAS(sc.reponses[2], "court");   /* jamais renvoyé dans la page */
        CONTIENT(sc.reponses[4], "Les deux saisies diffèrent.");
        CONTIENT(sc.reponses[6], "notes : 0");
        liberer(&sc);
        total++;
        if (!fichier_present("_essai_chiffre.grymd.clés")) { echecs++; printf("ÉCHEC (test ligne %d) : les clés\n", __LINE__); }
        remove("_essai_chiffre.grymd");
        remove("_essai_chiffre.grymd.clés");
        remove("_essai_chiffre/app.grym");
        remove("_essai_chiffre");
        mot_de_passe_essais("essai-essai");
    }

    {   /* 3.153 : la page du mot de passe d'une base chiffrée parle la langue de départ (la base s'ouvre avant LANGUES) */
#ifdef _WIN32
        _mkdir("_essai_chiffre_de");
#else
        mkdir("_essai_chiffre_de", 0755);
#endif
        FILE *f = fopen("_essai_chiffre_de/app.grym", "wb");
        if (f) {
            fputs("L'application parle allemand et français.\nLa base est chiffrée.\nUne note, conservée, a :\n    un texte (texte).\n"
                  "Afficher « notes : » puis le nombre de notes conservées.\n", f);
            fclose(f);
        }
        remove("_essai_chiffre_de.grymd");
        remove("_essai_chiffre_de.grymd.clés");
        mot_de_passe_essais(NULL);
        question_suivante = 0;
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), post("q=1&c0=court&c1=court"), get("/"), post("q=1&c0=essai-essai&c1=essai-autre"), get("/"),
                 post("q=1&c0=essai-essai&c1=essai-essai"), get("/"));
        servir_projet_base("_essai_chiffre_de/app.grym", "_essai_chiffre_de.grymd", &sc, 2);
        CONTIENT(sc.reponses[0], "<html lang=\"de\">");
        CONTIENT(sc.reponses[0], "Die Daten sind verschlüsselt: Wählen Sie ihr Passwort");
        CONTIENT(sc.reponses[0], "Noch einmal dasselbe");
        CONTIENT(sc.reponses[2], "Mindestens acht Zeichen.");
        CONTIENT(sc.reponses[4], "Die beiden Eingaben stimmen nicht überein.");
        CONTIENT(sc.reponses[6], "notes : 0");
        liberer(&sc);
        remove("_essai_chiffre_de.grymd");
        remove("_essai_chiffre_de.grymd.clés");
        remove("_essai_chiffre_de/app.grym");
        remove("_essai_chiffre_de");
        mot_de_passe_essais("essai-essai");
    }

    {   /* 3.153 (conception 7, étape 6) : la connexion et les pages « Accès refusé » parlent la langue de départ ; après
           le mot de passe vérifié, la langue de l'utilisateur. Sans déclaration, le français d'avant, octet pour octet. */
#ifdef _WIN32
        _mkdir("_essai_connexion");
#else
        mkdir("_essai_connexion", 0755);
#endif
        FILE *f = fopen("_essai_connexion/app.grym", "wb");
        if (f) {
            fputs("L'application parle allemand, français et italien.\nLes utilisateurs se connectent.\n"
                  "Un utilisateur, conservé, a :\n    un nom (texte), unique,\n    un mot de passe (mot de passe),\n"
                  "    une langue (texte), facultative.\n"
                  "La langue de l'utilisateur connecté devient « italien ».\nAfficher la langue de l'application.\n", f);
            fclose(f);
        }
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), grym_dupliquer("GET / HTTP/1.1\r\nHost: evil.example:4242\r\n" COOKIE "\r\n"),
                 grym_dupliquer("GET /?jeton=ffffffffffffffffffffffffffffffff HTTP/1.1\r\n" HOTE "\r\n"),
                 post("q=1&c0=ana&c1=secret123&c2=secret123"), get("/"));
        servir_projet_base("_essai_connexion/app.grym", "_essai_connexion.grymd", &sc, 2);
        CONTIENT(sc.reponses[0], "Erstes Konto: Ihr Benutzername?");
        CONTIENT(sc.reponses[0], "Ihr Passwort (mindestens acht Zeichen)?");
        CONTIENT(sc.reponses[1], "Zugriff verweigert.");
        CONTIENT(sc.reponses[2], "Zugriff verweigert: Öffnen Sie die im Terminal angezeigte Adresse.");
        CONTIENT(sc.reponses[4], "allemand");   /* le premier compte n'a pas de langue : le départ */
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), post("q=1&c0=ana&c1=faux"), get("/"), post("q=2&c0=ana&c1=secret123"), get("/"));
        servir_projet_base("_essai_connexion/app.grym", "_essai_connexion.grymd", &sc, 3);
        CONTIENT(sc.reponses[0], "Benutzername?");
        CONTIENT(sc.reponses[2], "Name oder Passwort falsch.");   /* point 4 : avant la vérification, la langue de départ */
        CONTIENT(sc.reponses[4], "italien");
        CONTIENT(sc.reponses[4], "<html lang=\"it\">");
        liberer(&sc);
        /* le choix de langue de l'écran écrit le champ de l'utilisateur ; la connexion suivante le retrouve */
        f = fopen("_essai_connexion/app.grym", "wb");
        if (f) {
            fputs("L'application parle allemand, français et italien.\nLes utilisateurs se connectent.\n"
                  "Un utilisateur, conservé, a :\n    un nom (texte), unique,\n    un mot de passe (mot de passe),\n"
                  "    une langue (texte), facultative.\nL'écran x montre :\n    un choix de langue.\n"
                  "Afficher la langue de l'application puis la langue de l'utilisateur connecté.\nOuvrir l'écran x.\n", f);
            fclose(f);
        }
        poser_env("GRYM_UTILISATEUR", "ana");
        poser_env("GRYM_MOT_DE_PASSE_UTILISATEUR", "secret123");
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&l0=fr&valider=1"), get("/"));
        servir_projet_base("_essai_connexion/app.grym", "_essai_connexion.grymd", &sc, 3);
        CONTIENT(sc.reponses[0], "italien italien");
        CONTIENT(sc.reponses[2], "<html lang=\"fr\">");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_projet_base("_essai_connexion/app.grym", "_essai_connexion.grymd", &sc, 3);
        CONTIENT(sc.reponses[0], "<html lang=\"fr\">");
        CONTIENT(sc.reponses[0], "français français");   /* le champ, écrit par le geste */
        liberer(&sc);
        poser_env("GRYM_UTILISATEUR", NULL);
        poser_env("GRYM_MOT_DE_PASSE_UTILISATEUR", NULL);
        memset(&sc, 0, sizeof sc);
        REQUETES(grym_dupliquer("GET / HTTP/1.1\r\nHost: evil.example:4242\r\n" COOKIE "\r\n"), get("/"));
        servir("Afficher « bonjour ».", &sc);
        CONTIENT(sc.reponses[0], "<p>Accès refusé.</p>");   /* sans déclaration : le texte d'avant */
        liberer(&sc);
        remove("_essai_connexion.grymd");
        remove("_essai_connexion/app.grym");
        remove("_essai_connexion");
    }

    {   /* Praxis, base chiffrée (21 octobre 2026) : au premier lancement, la bienvenue et le dossier des sauvegardes, puis
           l'accueil ; rouvert, l'accueil tout de suite (le mot de passe, l'exécution l'a demandé) ; la base, illisible */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=Continuer"), get("/"));
        servir_projet_base("_essai_praxis/Praxis.grym", "_essai_cabinet19.grymd", &sc, 2);
        CONTIENT(sc.reponses[0], "<h1>Bienvenue</h1>");
        CONTIENT(sc.reponses[0], "Les données des patients sont chiffrées");
        NE_CONTIENT_PAS(sc.reponses[0], "Anne Rochat");
        CONTIENT(sc.reponses[2], "Bonjour Nicolas");
        liberer(&sc);
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"));
        servir_projet_base("_essai_praxis/Praxis.grym", "_essai_cabinet19.grymd", &sc, 3);
        CONTIENT(sc.reponses[0], "Bonjour Nicolas");
        NE_CONTIENT_PAS(sc.reponses[0], "<h1>Bienvenue</h1>");
        liberer(&sc);
        total++;
        {
            FILE *b = fopen("_essai_cabinet19.grymd", "rb");
            char t[16] = "";
            if (b) { if (fread(t, 1, 16, b) != 16) t[0] = 0; fclose(b); }
            if (!b || memcmp(t, "SQLite format 3", 15) == 0) { echecs++; printf("ÉCHEC (test ligne %d) : la base de Praxis n'est pas chiffrée\n", __LINE__); }
        }
        remove("_essai_cabinet19.grymd");
        remove("_essai_cabinet19.grymd.clés");
    }

    {   /* Cabinet : la recherche des patients (nom, téléphone, localité) ; l'export CSV des comptes de l'année, dans Exports,
           à côté du programme (20 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=9"), get("/"),
                 evenement("q=3&z1=rochat&clic=-1"), get("/"), evenement("q=4&z1=Romont&clic=-1"), get("/"),
                 evenement("q=5&fermer=1"), evenement("q=6&clic=Comptabilit%C3%A9"), evenement("q=7&clic=Exporter+en+CSV"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet20.grymd", &sc);
        CONTIENT(sc.reponses[2], ">Louis Bapst</button>");
        CONTIENT(sc.reponses[4], ">Anne Rochat</button>");
        NE_CONTIENT_PAS(sc.reponses[4], ">Louis Bapst</button>");
        CONTIENT(sc.reponses[6], ">Claire Monney</button>");      /* par sa localité */
        NE_CONTIENT_PAS(sc.reponses[6], ">Anne Rochat</button>");
        CONTIENT(sc.reponses[10], "Exporté dans Exports : Recettes ");
        liberer(&sc);
        remove("_essai_cabinet20.grymd");
        int recettes = 0, frais = 0;
        DIR *d = opendir("_essai_praxis/Exports");
        if (d) {
            struct dirent *e;
            while ((e = readdir(d))) {
                char chemin[600];
                snprintf(chemin, sizeof chemin, "_essai_praxis/Exports/%s", e->d_name);
                if (!strncmp(e->d_name, "Recettes ", 9)) recettes++;
                if (!strncmp(e->d_name, "Frais ", 6)) frais++;
                if (e->d_name[0] != '.') remove(chemin);
            }
            closedir(d);
        }
        remove("_essai_praxis/Exports");
        total++;
        if (recettes != 1 || frais != 1) { echecs++; printf("ÉCHEC (test ligne %d) : l'export CSV (%d, %d)\n", __LINE__, recettes, frais); }
    }

    {   /* « Faire comme un clic sur « B ». » (2.36) : le corps d'un autre événement de clic, dans la même transaction ;
           un clic par libellé, « clic=Deux fois », comme par rang */
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&clic=1"), get("/"), evenement("q=2&clic=Deux+fois"), get("/"));
        servir("Le total vaut 0.\nL'écran x montre :\n    le texte \"Total : \" suivi du total,\n    un bouton « Ajouter »,\n"
               "    un bouton « Deux fois ».\nQuand on clique sur « Ajouter » dans l'écran x :\n    Le total devient le total + 1.\n"
               "Quand on clique sur « Deux fois » dans l'écran x :\n    Faire comme un clic sur « Ajouter ».\n"
               "    Faire comme un clic sur « Ajouter ».\nOuvrir l'écran x.\n", &sc);
        CONTIENT(sc.reponses[0], "Total : 0");
        CONTIENT(sc.reponses[2], "Total : 1");
        CONTIENT(sc.reponses[4], "Total : 3");
        liberer(&sc);
    }

    {   /* Cabinet : l'écran des factures (vide tant qu'aucune n'est faite dans l'atelier) (20 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Facturation"), evenement("q=3&clic=Factures"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet16.grymd", &sc);
        CONTIENT(sc.reponses[3], "<h1>Factures 20");   /* l'année des comptes, celle du jour */
        CONTIENT(sc.reponses[3], "<th>État</th>");
        liberer(&sc);
        remove("_essai_cabinet16.grymd");
    }

    {   /* Le texte calculé (2.24) : relu à chaque attente, après chaque événement */
        const char *src = "L'écran x montre :\n    une ville (texte), facultative,\n"
            "    le texte \"Ville : \" suivi de la ville de l'écran, en petites capitales,\n    un bouton « Fini ».\n"
            "Quand on ouvre l'écran x :\n    La ville de l'écran devient « Bulle ».\n"
            "Quand on clique sur « Fini » dans l'écran x :\n    Fermer l'écran.\nOuvrir l'écran x.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"), evenement("q=1&z0=Fribourg&clic=-1"), get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "<p class=\"texte capitales\">Ville : Bulle</p>");
        CONTIENT(sc.reponses[2], "<p class=\"texte capitales\">Ville : Fribourg</p>");
        liberer(&sc);
        /* Cabinet : le surtitre daté de l'accueil */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet7.grymd", &sc);
        CONTIENT(sc.reponses[1], "<p class=\"texte capitales\">Aujourd&#39;hui, ");
        liberer(&sc);
        remove("_essai_cabinet7.grymd");
    }

    {   /* Cabinet : la page d'une séance (commentaire tapé, enregistré) ; son patient s'ouvre sur sa page, jamais sur la
           fiche déduite ; la page d'un soin (19 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=9"), evenement("q=3&choix=2.0"), evenement("q=4&choix=29.0"), get("/"),
                 evenement("q=5&clic=2"), get("/"), evenement("q=6&clic=Fermer"),
                 evenement("q=7&z1=Anne+Rochat&z3=EPI&z5=09%3A00&z6=60&z7=70&z8=faite"
                           "&z12=Nuque+d%C3%A9tendue&clic=16"),
                 evenement("q=8&choix=29.0"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet5.grymd", &sc);
        CONTIENT(sc.reponses[4], "<h1>Séance</h1>");
        CONTIENT(sc.reponses[4], ">Commentaire dicté</label>");
        CONTIENT(sc.reponses[4], "<option value=\"Anne Rochat\" selected>Anne Rochat</option>");
        CONTIENT(sc.reponses[6], "<h1>Patient</h1>");        /* « Voir le patient » : la page, pas la fiche déduite */
        CONTIENT(sc.reponses[6], "value=\"Anne Rochat\"");
        CONTIENT(sc.reponses[10], "Nuque détendue</textarea>");
        CONTIENT(sc.reponses[10], "name=\"z6\" value=\"60\"");
        NE_CONTIENT_PAS(sc.reponses[10], "class=\"erreur\"");
        liberer(&sc);
        remove("_essai_cabinet5.grymd");
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=Configuration"), evenement("q=3&clic=1"), evenement("q=4&choix=0.0"), get("/"),
                 evenement("q=5&z0=EPI&z1=130&z2=70&z3=60&z4=1003&z6=patient&clic=12"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet6.grymd", &sc);
        CONTIENT(sc.reponses[4], "<h1>Soin</h1>");
        CONTIENT(sc.reponses[6], "<td data-colonne=\"Code tarifaire\">1003</td>");   /* le code tarifaire, dans la liste des soins */
        liberer(&sc);
        remove("_essai_cabinet6.grymd");
    }

    {   /* Cabinet : la page d'un patient ; l'anamnèse s'y corrige, une nouvelle séance le reçoit d'office */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=9"), evenement("q=3&choix=2.0"), get("/"),
                 evenement("q=4&z1=Anne+Rochat&z9=079+000+00+01&z10=&z11=&z3=Route+de+Riaz&z4=12a&z5=&z7=1630&z8=Bulle"
                           "&z6=Suisse&z20=Migraines+depuis+2019&clic=31"),
                 evenement("q=5&choix=2.0"), get("/"), evenement("q=6&clic=32"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet4.grymd", &sc);
        CONTIENT(sc.reponses[3], "<h1>Patient</h1>");
        CONTIENT(sc.reponses[3], "value=\"Anne Rochat\"");
        /* l'ajout, dicté ou tapé, rejoint l'anamnèse (vide jusque-là) à l'enregistrement ; relue à la réouverture */
        CONTIENT(sc.reponses[6], "Migraines depuis 2019</textarea>");
        CONTIENT(sc.reponses[8], ">Nouvelle séance</h1>");
        CONTIENT(sc.reponses[8], "<option value=\"Anne Rochat\" selected>Anne Rochat</option>");
        NE_CONTIENT_PAS(sc.reponses[8], "class=\"erreur\"");
        liberer(&sc);
        remove("_essai_cabinet4.grymd");
    }

    {   /* Cabinet : un nouveau patient depuis l'écran de séance, par l'écran d'inscription, aussitôt choisi ;
           l'anamnèse à côté des champs (19 octobre 2026) */
        memset(&sc, 0, sizeof sc);
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=0"), evenement("q=3&clic=4"), get("/"),
                 evenement("q=4&z1=Zo%C3%A9+Neuve&z9=079+000+00+09&z10=&z11=&z3=Rue+du+Pont&z4=1&z5=&z7=1630&z8=Bulle"
                           "&z6=Suisse&z20=Douleurs+lombaires&clic=28"), get("/"));
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet2.grymd", &sc);
        CONTIENT(sc.reponses[3], "<h1>Nouveau patient</h1>");
        CONTIENT(sc.reponses[3], ">Anamnèse</label>");
        CONTIENT(sc.reponses[5], "<option value=\"Zoé Neuve\" selected>Zoé Neuve</option>");
        CONTIENT(sc.reponses[5], ">Nouvelle séance</h1>");   /* on est revenu à la séance */
        liberer(&sc);
        remove("_essai_cabinet2.grymd");
    }

    {   /* L'application « Cabinet » (projets/) : un client saisi, deux séances, le tarif réduit dès la deuxième,
           la fiche du client et son historique */
        memset(&sc, 0, sizeof sc);
        /* l'écran d'inscription : le pays garde sa valeur de départ, « Suisse » */
        char *formulaire = evenement("q=4&z1=Zo%C3%A9+Essai&z9=079+000+00+00&z10=&z11=&z3=Route+de+Riaz&z4=12a&z5=&z7=1630"
                                     "&z8=Bulle&z6=Suisse&z20=&clic=28");
        REQUETES(evenement("q=1&clic=Continuer"), evenement("q=2&clic=9"),                                       /* 0 : Clients */
                 evenement("q=3&clic=4"),                                       /* 1 : Nouveau client */
                 get("/"),                                                      /* 2 : l'écran d'inscription */
                 formulaire,                                                    /* 3 */
                 get("/"),                                                      /* 4 : la page du patient inscrit (31 octobre 2026) */
                 evenement("q=5&fermer=1"),                                     /* 5 : retour à la liste des patients */
                 evenement("q=6&fermer=1"),                                     /* 6 : retour à l'accueil */
                 evenement("q=7&clic=0"),                                       /* 6 : Nouvelle séance */
                 /* 7 : client et soin choisis, prix laissé vide : il se calcule avant « Enregistrer » */
                 evenement("q=8&z3=Zo%C3%A9+Essai&z6=EPI&z7=01.10.2026&z8=&z9=&z13=&clic=20"),
                 evenement("q=9&clic=0"),                                       /* 8 : Nouvelle séance */
                 evenement("q=10&z3=Zo%C3%A9+Essai&z6=EPI&z7=2026-10-08&z8=14%3A30&z9=50&z13=&clic=20"),   /* 9 */
                 evenement("q=11&clic=0"),                                       /* 10 : Nouvelle séance */
                 evenement("q=12&z3=&z6=EPI&z7=08.10.2026&z8=&z9=&z13=50&clic=20"),   /* 11 : sans client */
                 get("/"),                                                      /* 12 */
                 evenement("q=13&fermer=1"),                                    /* 13 */
                 evenement("q=14&clic=9"),                                      /* 14 : Clients */
                 evenement("q=15&choix=2.6"),                                   /* 15 : la fiche d'Anne */
                 get("/"));                                                     /* 16 */
        servir_projet("_essai_praxis/Praxis.grym", "_essai_cabinet.grymd", &sc);
        /* l'inscription demande le téléphone et le courriel, des textes vérifiés (§ 22.13) */
        CONTIENT(sc.reponses[3], ">Téléphone</label>");
        CONTIENT(sc.reponses[3], ">Courriel</label>");
        /* l'adresse postale structurée, comme la QR-facture l'exige (rue, numéro, numéro postal, localité, pays) */
        CONTIENT(sc.reponses[3], ">Numéro postal</label>");
        CONTIENT(sc.reponses[14], "<fieldset class=\"groupe inverse\"><legend>Prix proposé</legend>");   /* 2.18 */
        CONTIENT(sc.reponses[18], "Route de Riaz");
        CONTIENT(sc.reponses[18], "1630");
        CONTIENT(sc.reponses[18], "Suisse");
        CONTIENT(sc.reponses[5], "<h1>Patient</h1>");   /* inscrite depuis « Patients » : sa page s'ouvre (31 octobre 2026) */
        CONTIENT(sc.reponses[5], "value=\"079 000 00 00\"");   /* après les six clients d'essai (essais.grym) */
        CONTIENT(sc.reponses[14], "Remplis « Patient » : cette zone est obligatoire.");
        /* la date : le calendrier du navigateur, en « 2026-10-08 » ; la séance enregistrée avec ce format est au
           08.10.2026 dans la page du patient (plus bas) */
        CONTIENT(sc.reponses[14], "<input type=\"date\" id=\"z7\" name=\"z7\" value=\"2026-10-08\"");
        /* la page du patient : ses données dans les zones, l'anamnèse à droite ; ses séances, la plus récente en tête,
           la première au tarif, la suivante au tarif réduit, avec leur durée */
        CONTIENT(sc.reponses[18], "value=\"Route de Riaz\"");
        CONTIENT(sc.reponses[18], ">Anamnèse</label>");
        CONTIENT(sc.reponses[18], "value=\"29.0\">08.10.2026</button></td><td data-colonne=\"Heure\">14:30</td><td data-colonne=\"Nom du soin\">EPI</td><td data-colonne=\"Durée\">50</td><td data-colonne=\"Prix\">70</td>");
        CONTIENT(sc.reponses[18], "value=\"29.1\">01.10.2026</button></td><td data-colonne=\"Heure\"></td><td data-colonne=\"Nom du soin\">EPI</td><td data-colonne=\"Durée\"></td><td data-colonne=\"Prix\">130</td>");
        CONTIENT(sc.reponses[18], "<span class=\"etiquette etiquette-o\">à payer</span>");
        NE_CONTIENT_PAS(sc.reponses[18], "value=\"24.2\"");
        CONTIENT(sc.reponses[18], ">Nouvelle séance</button>");
        NE_CONTIENT_PAS(sc.reponses[18], "class=\"erreur\"");
        liberer(&sc);
        remove("_essai_cabinet.grymd");
    }

    /* --- v2.0 : chaque exemple du dépôt tourne dans le navigateur --- */
    {
        static const char *const SANS_QUESTION[] = { "aptitudes.grym", "boucles.grym", "conserver.grym", "dates.grym",
            "entites.grym", "facture.grym", "fichiers.grym", "formules.grym", "methodes.grym", "objets.grym",
            "partitions.grym", "rabais.grym", "registre.grym",
            "partotheque-site.grym" };   /* 3.57 : le site de la partothèque ; servi, il ne fait que déclarer */
        for (size_t k = 0; k < sizeof SANS_QUESTION / sizeof *SANS_QUESTION; k++) {
            memset(&sc, 0, sizeof sc);
            REQUETES(get("/"));
            exemple(__LINE__, SANS_QUESTION[k], &sc, NULL);
            liberer(&sc);
        }
        remove("exemples/copie.png");   /* fichiers.grym l'écrit, et n'écrase jamais */

        question_suivante = 0;
        memset(&sc, 0, sizeof sc);
        REQUETES(reponse("1"), reponse("Ana|079|"), reponse("2"), reponse("3"), reponse("Ana"), reponse("0"), get("/"));
        static const char *const SAISIE[] = { "Ajouté : Ana", "1 trouvé(s).", "Au revoir.", NULL };
        exemple(__LINE__, "saisie.grym", &sc, SAISIE);
        liberer(&sc);

        question_suivante = 0;
        memset(&sc, 0, sizeof sc);
        REQUETES(reponse("1"), reponse("Johann Sebastian Bach|"),
                 reponse("2"), reponse("BWV 1079|L'Offrande musicale|Johann Sebastian Bach|1747"), reponse("baroque"), reponse(""),
                 reponse("3"), reponse("P-1|BWV 1079|Bärenreiter|"), reponse("violon"), reponse("2"), reponse(""),
                 reponse("4"), reponse("5"), reponse("Johann Sebastian Bach"), reponse("6"), reponse("P-1"),
                 reponse("9"), reponse("P-1"), reponse("P-1|BWV 1079|Henle|"),
                 reponse("7"), reponse("P-1"), reponse("8"), reponse("P-1"), reponse("0"), get("/"));
        static const char *const PARTOTHEQUE[] = { "Compositeur ajouté : Johann Sebastian Bach", "Œuvre ajoutée : L&#39;Offrande musicale",
            "Partition ajoutée : P-1", "BWV 1079     L&#39;Offrande musicale            Johann Sebastian Bach (1747)",
            "1 œuvre(s) de Johann Sebastian Bach", "L&#39;Offrande musicale chez Bärenreiter", "- violon × 2",
            "Modifiée : P-1", "Dans la corbeille : P-1", "Rétablie : P-1", "Au revoir.", NULL };
        exemple(__LINE__, "partotheque.grym", &sc, PARTOTHEQUE);
        liberer(&sc);
    }
#ifndef _WIN32
    {   /* tout exemple du dépôt figure ci-dessus : un exemple nouveau doit y entrer */
        int n = 0;
        DIR *d = opendir("exemples");
        for (struct dirent *e; d && (e = readdir(d)); ) {
            size_t l = strlen(e->d_name);
            if (l > 5 && strcmp(e->d_name + l - 5, ".grym") == 0) n++;
        }
        if (d) closedir(d);
        total++;
        if (n != 16) { echecs++; printf("ÉCHEC : %d exemples .grym dans exemples/, 16 attendus ici\n", n); }
    }
#endif

    {   /* L'écran d'un objet (3.25) : servi au navigateur, ses zones liées remplies, « Enregistrer » écrit l'objet */
        const char *src =
            "Un salarié, conservé, a :\n    un nom (texte),\n    un taux (nombre).\n"
            "L'écran du salarié, « Salarié », pour un salarié, montre :\n    un nom (texte),\n    un taux (nombre),\n"
            "    un bouton « Enregistrer », qui enregistre et ferme l'écran.\n"
            "Le a vaut un nouveau salarié :\n    Le nom vaut « Bea ».\n    Le taux vaut 50.\nConserver le a.\n"
            "Ouvrir l'écran du salarié pour le a.\n"
            "Afficher le nom du a puis « / » puis le taux du a puis « / » puis le nombre de salariés conservés.\n";
        memset(&sc, 0, sizeof sc);
        REQUETES(get("/"),
                 evenement("q=1&z0=B%C3%A9a&z1=60&clic=2"),
                 get("/"));
        servir(src, &sc);
        CONTIENT(sc.reponses[0], "value=\"Bea\"");
        CONTIENT(sc.reponses[0], "value=\"50\"");
        CONTIENT(sc.reponses[2], "Béa / 60 / 1");
        liberer(&sc);
    }
    essais_publication();
    essais_choix_de_langue();   /* 3.143 */
    essais_chrome();            /* 3.143 */
    essais_chrome_suite();
    printf("%d pages servies, %d avec un style écrit\n", pages_vues, pages_avec_style);
    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? 1 : 0;
}
