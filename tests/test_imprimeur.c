/* Tests des imprimeurs : forme littéraire canonique et forme compacte (grammaire, § 11 et § 12). */
#include "analyseur.h"
#include "imprimeur.h"
#include "texte.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static int total = 0, echecs = 0;

static char *imprimer_source(const char *src, int compact) {
    Portee *p = portee_creer();
    Programme prog;
    Diagnostic d;
    char *r;
    if (!analyser(src, strlen(src), p, 0, &prog, &d)) {
        r = grym_formater("ERREUR %s", d.message);
        diagnostic_liberer(&d);
    } else {
        r = compact ? imprimer_compact(&prog) : imprimer_litteraire(&prog);
        programme_liberer(&prog);
    }
    portee_detruire(p);
    return r;
}

static void verifier(int l, const char *src, const char *attendu, int compact) {
    total++;
    char *r = imprimer_source(src, compact);
    if (strcmp(r, attendu) != 0) {
        echecs++;
        printf("ÉCHEC (test ligne %d)\n  source  :\n%s\n  attendu :\n%s\n  obtenu  :\n%s\n", l, src, attendu, r);
    }
    free(r);
}

/* La forme canonique est un point fixe : la formater ne change plus rien. */
static void verifier_point_fixe(int l, const char *src) {
    total++;
    char *a = imprimer_source(src, 0);
    char *b = imprimer_source(a, 0);
    if (strcmp(a, b) != 0) {
        echecs++;
        printf("ÉCHEC (test ligne %d) : forme canonique instable\n  première :\n%s\n  seconde :\n%s\n", l, a, b);
    }
    free(a);
    free(b);
}

#define LITT(src, att)  verifier(__LINE__, src, att, 0)
#define COMP(src, att)  verifier(__LINE__, src, att, 1)
#define FIXE(src)       verifier_point_fixe(__LINE__, src)

/* Les marques de l'atelier (« \x01actif\x01 », 2.33) traversent l'imprimeur intactes, texte suivant ou non : la 2.93 les
 * effaçait (sa marque de fin de bloc était aussi \x01), et quatorze essais de l'atelier sont tombés (6 novembre 2026). */
static void essai_marques_atelier(void) {
    const char *src = "Le x vaut « a ».\nLe y vaut le texte suivant :\n    b {x}\n";
    Portee *p = portee_creer();
    Programme prog;
    Diagnostic d;
    total++;
    if (!analyser(src, strlen(src), p, 0, &prog, &d)) { echecs++; printf("ÉCHEC marques : %s\n", d.message); diagnostic_liberer(&d); portee_detruire(p); return; }
    Noeud *t = prog.phrases[0]->enfants[0];
    free(t->texte);
    t->texte = grym_dupliquer("\x01" "actif" "\x01");
    char *r = imprimer_litteraire(&prog);
    if (!strstr(r, "« \x01" "actif" "\x01 »") || !strstr(r, "    b {x}\n") || strstr(r, "{x}\n.")) {
        echecs++;
        printf("ÉCHEC (essai_marques_atelier) : marque perdue ou point resté\n  obtenu : %s\n", r);
    }
    free(r);
    programme_liberer(&prog);
    portee_detruire(p);
}

/* Les échéances (3.50, § 23) : la forme canonique, son point fixe et la forme compacte. */
static void essais_echeances(void) {
    const char *toutes =
        "Chaque jour à 7:00 :\n    Afficher 1.\n\nChaque jour ouvrable à 18:30 :\n    Afficher 2.\n\n"
        "Chaque lundi à 8:00 :\n    Afficher 3.\n\nChaque heure :\n    Afficher 4.\n\nToutes les 2 heures :\n    Afficher 5.\n\n"
        "Toutes les 15 minutes :\n    Afficher 6.\n\nToutes les minutes :\n    Afficher 7.\n\n"
        "Le 1er de chaque mois à 6:00 :\n    Afficher la date prévue puis l'heure prévue.\n\n"
        "Le 15 de chaque mois à 0:30 :\n    Afficher 9.\n";
    LITT(toutes, toutes);
    FIXE(toutes);
    COMP(toutes, "_chaque_jour 7:00\n    _afficher 1\n_fin\n\n_chaque_jour_ouvrable 18:30\n    _afficher 2\n_fin\n\n"
                 "_chaque_semaine lundi 8:00\n    _afficher 3\n_fin\n\n_chaque_heure\n    _afficher 4\n_fin\n\n"
                 "_toutes_les 2 _heures\n    _afficher 5\n_fin\n\n_toutes_les 15 _minutes\n    _afficher 6\n_fin\n\n"
                 "_toutes_les _minutes\n    _afficher 7\n_fin\n\n_chaque_mois 1 6:00\n    _afficher _date_prévue ; _heure_prévue\n_fin\n\n"
                 "_chaque_mois 15 0:30\n    _afficher 9\n_fin\n");
    /* la forme canonique : « Le 1er », l'heure sans zéro devant, une heure d'intervalle dite « Chaque heure » */
    LITT("Le 1 de chaque mois à 06:00 :\n    Afficher 1.\nToutes les 1 heure :\n    Afficher 2.\nChaque jour à 07:05 :\n    Afficher 3.\n",
         "Le 1er de chaque mois à 6:00 :\n    Afficher 1.\nChaque heure :\n    Afficher 2.\nChaque jour à 7:05 :\n    Afficher 3.\n");
    /* les gestes du temps (3.52, § 23.6) : la forme canonique, son point fixe et la forme compacte */
    const char *temps =
        "Scénario « a » :\n    On est le 15.03.2027 à 6:00.\n    On attend jusqu'au 15.03.2027 à 7:05.\n"
        "    On rallume l'ordinateur le 19.03.2027 à 9:00.\n    On voit l'échec « Calendly ».\n";
    LITT(temps, temps);
    FIXE(temps);
    COMP(temps, "_scénario « a »\n    _on_est 15.03.2027 ; 6:00\n    _on_attend 15.03.2027 ; 7:05\n"
                "    _on_rallume 19.03.2027 ; 9:00\n    _on_voit_échec « Calendly »\n_fin\n");
    const char *calcule =
        "Scénario « a » :\n    On est le (aujourd'hui + 1 jour) à (maintenant + 5 minutes).\n"
        "    On attend jusqu'au (aujourd'hui + 2 jours) à 7:00.\n    On rallume l'ordinateur le (aujourd'hui + 3 jours) à 9:00.\n";
    LITT(calcule, calcule);
    FIXE(calcule);
    LITT("Scénario « a » :\n    on attend jusqu'au 15.03.2027 à 07:05.\n", "Scénario « a » :\n    On attend jusqu'au 15.03.2027 à 7:05.\n");
    /* le dossier surveillé (3.54, § 23.8) : la forme canonique, son point fixe et la forme compacte */
    const char *dossier =
        "Quand un fichier arrive dans « à traiter » :\n    Le x vaut le fichier arrivé.\n"
        "    Afficher le nom de fichier du fichier arrivé puis la taille du fichier arrivé.\n\n"
        "Scénario « s » :\n    On dépose le fichier « essais/court.wav » dans « à traiter ».\n";
    LITT(dossier, dossier);
    FIXE(dossier);
    COMP(dossier, "_quand_arrive « à traiter »\n    _le x << _fichier_arrivé\n"
                  "    _afficher (_fichier_arrivé).nom_de_fichier ; (_fichier_arrivé).taille\n_fin\n\n"
                  "_scénario « s »\n    _on_dépose « essais/court.wav » _dans « à traiter »\n_fin\n");
    LITT("quand un fichier arrive dans « ./à traiter/ » :\n    afficher 1.\n",
         "Quand un fichier arrive dans « à traiter » :\n    Afficher 1.\n");
    /* la relève (3.65, § 25.3) : la messagerie telle qu'écrite, le courriel reçu par ses parties */
    const char *releve =
        "La base est chiffrée.\n\nUn cabinet, conservé, a :\n    un nom (texte),\n    un serveur de courriel (texte),\n"
        "    un compte de courriel (texte),\n    une clé de courriel (secret).\n\n"
        "Quand un courriel arrive dans la messagerie du cabinet conservé :\n    Afficher l'objet du courriel reçu.\n"
        "    Afficher l'expéditeur annoncé du courriel reçu puis les pièces jointes du courriel reçu.\n"
        "    Afficher le nombre de pièces jointes du courriel reçu.\n";
    LITT(releve, releve);
    FIXE(releve);
    const char *releve_c = "_base_chiffrée\n\n_classe _un cabinet _conservé\n    _un nom (texte)\n    _un serveur_de_courriel (texte)\n"
        "    _un compte_de_courriel (texte)\n    _une clé_de_courriel (secret)\n_fin\n\n"
        "_quand_courriel (_le cabinet _conservé)\n    _afficher (_courriel_reçu).objet\n"
        "    _afficher (_courriel_reçu).expéditeur_annoncé ; (_courriel_reçu).pièces_jointes\n"
        "    _afficher _nombre_de (_courriel_reçu).pièces_jointes\n_fin\n";
    COMP(releve, releve_c);
    LITT("La base est chiffrée.\nUne clinique, conservée, a : un nom (texte), un serveur de courriel (texte), un compte de courriel (texte), "
         "une clé de courriel (secret).\nquand un courriel arrive dans la messagerie de la clinique conservée dont le nom = «B» :\n"
         "    afficher le texte du courriel reçu.\n",
         "La base est chiffrée.\nUne clinique, conservée, a :\n    un nom (texte),\n    un serveur de courriel (texte),\n"
         "    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
         "Quand un courriel arrive dans la messagerie de la clinique conservée dont le nom = « B » :\n"
         "    Afficher le texte du courriel reçu.\n");
    /* un nom déclaré « date prévue » reste un nom */
    COMP("La date prévue vaut 01.01.2027.\nAfficher la date prévue.\n", "_la date_prévue << 01.01.2027\n_afficher date_prévue\n");
}

/* « L'écran du montage permet d'annuler. » (3.67, § 22.30) : la forme canonique, son point fixe et la forme compacte. */
static void essais_annulation(void) {
    const char *a = "L'écran du montage montre :\n    le texte « a ».\n\nL'écran du montage permet d'annuler.\n";
    LITT(a, a);
    FIXE(a);
    COMP(a, "_écran du_montage\n    _texte « a »\n_fin\n\n_annulable du_montage\n");
    LITT("L'écran du montage montre :\n    le texte « a ».\nl'  ÉCRAN du montage PERMET d'annuler.\n",
         "L'écran du montage montre :\n    le texte « a ».\nL'écran du montage permet d'annuler.\n");
}

/* « Le site montre l'écran des œuvres. » (3.55, § 24) : la forme canonique, son point fixe et la forme compacte. */
static void essais_site(void) {
    const char *site = "Le site montre l'écran des œuvres.\n\nL'écran des œuvres montre :\n    le texte « a ».\n";
    LITT(site, site);
    FIXE(site);
    COMP(site, "_site_montre des_œuvres\n\n_écran des_œuvres\n    _texte « a »\n_fin\n");
    const char *apres = "Les écrans ont la couleur verte.\n\nL'écran d'accueil montre :\n    le texte « a ».\n\nLe site montre l'écran d'accueil.\n";
    LITT(apres, apres);
    FIXE(apres);
    COMP(apres, "_écrans _couleur _verte\n\n_écran d'accueil\n    _texte « a »\n_fin\n\n_site_montre d'accueil\n");
    LITT("le  SITE montre l'écran des œuvres.\nL'écran des œuvres montre :\n    le texte « a ».\n",
         "Le site montre l'écran des œuvres.\nL'écran des œuvres montre :\n    le texte « a ».\n");
    /* un nom « site » reste un nom */
    COMP("Le site vaut « a ».\nAfficher le site.\n", "_le site << « a »\n_afficher site\n");
    /* 3.57 : ce que le site fait d'un champ ; l'article et la préposition s'accordent dans la forme canonique */
    const char *champs = "Une personne, conservée, a :\n    un nom (texte), unique,\n    un courriel (courriel),\n    une adresse (texte).\n\n"
                         "Une ligne de commande, conservée, a :\n    un numéro de suivi (texte).\n\n"
                         "L'écran des personnes montre :\n    la liste des personnes conservées.\n\n"
                         "Le site montre l'écran des personnes.\nLe site ne montre pas le courriel de la personne.\n"
                         "Le site montre l'adresse de la personne.\nLe site ne montre pas le numéro de suivi de la ligne de commande.\n";
    LITT(champs, champs);
    FIXE(champs);
    COMP(champs, "_classe _une personne _conservé\n    _un nom (texte) _unique\n    _un courriel (courriel)\n    _une adresse (texte)\n_fin\n\n"
                 "_classe _une ligne_de_commande _conservé\n    _un numéro_de_suivi (texte)\n_fin\n\n"
                 "_écran des_personnes\n    _liste personne _conservé\n_fin\n\n"
                 "_site_montre des_personnes\n_site_cache personne.courriel\n_site_publie personne.adresse\n"
                 "_site_cache ligne_de_commande.numéro_de_suivi\n");
    /* l'article écrit sans accord, ou absent : la forme canonique l'accorde */
    LITT("Une œuvre, conservée, a :\n    un titre (texte).\nL'écran des œuvres montre :\n    le texte « a ».\n"
         "Le site montre l'écran des œuvres.\nle  SITE ne montre pas le titre de œuvre.\n",
         "Une œuvre, conservée, a :\n    un titre (texte).\nL'écran des œuvres montre :\n    le texte « a ».\n"
         "Le site montre l'écran des œuvres.\nLe site ne montre pas le titre de l'œuvre.\n");
}

/* Les plans dessinés d'une ligne de temps (3.136, § 22.31) : la clause, seule puis entre les fondus et la coupe, dans les
 * deux formes. */
static void essais_plans_dessines(void) {
    FIXE("Un média, conservé, a :\n    un chemin (texte).\nUn plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n    un média (média), facultatif,\n    une entrée (nombre entier),\n    une vitesse (nombre),\n    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative.\nL'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse.\n");
    COMP("Un média, conservé, a :\n    un chemin (texte).\nUn plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n    un média (média), facultatif,\n    une entrée (nombre entier),\n    une vitesse (nombre),\n    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative.\nL'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse.\n",
         "_classe _un média _conservé\n    _un chemin (texte)\n_fin\n_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n    _un média (média) _facultatif\n    _une entrée (nombre_entier)\n    _une vitesse (nombre)\n    _une ouverture_au_noir (nombre_entier) _facultatif\n    _une fermeture_au_noir (nombre_entier) _facultatif\n_fin\n_écran du_montage\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _dessin média.chemin ; entrée ; vitesse\n_fin\n");
    FIXE("Un média, conservé, a :\n    un chemin (texte).\nUn plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n    un média (média), facultatif,\n    une entrée (nombre entier),\n    une vitesse (nombre),\n    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative.\nL'écran du montage montre :\n    un bouton « Couper »,\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, la coupe par « Couper ».\n"
         "Quand on clique sur « Couper » dans l'écran du montage :\n    Fermer l'écran.\n");
    COMP("Un média, conservé, a :\n    un chemin (texte).\nUn plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n    un média (média), facultatif,\n    une entrée (nombre entier),\n    une vitesse (nombre),\n    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative.\nL'écran du montage montre :\n    un bouton « Couper »,\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, la coupe par « Couper ».\n"
         "Quand on clique sur « Couper » dans l'écran du montage :\n    Fermer l'écran.\n",
         "_classe _un média _conservé\n    _un chemin (texte)\n_fin\n_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n    _un média (média) _facultatif\n    _une entrée (nombre_entier)\n    _une vitesse (nombre)\n    _une ouverture_au_noir (nombre_entier) _facultatif\n    _une fermeture_au_noir (nombre_entier) _facultatif\n_fin\n_écran du_montage\n    _bouton « Couper »\n    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _fondus ouverture_au_noir ; fermeture_au_noir "
         "_dessin média.chemin ; entrée ; vitesse _coupe « Couper »\n_fin\n_quand _clique « Couper » _dans du_montage\n    _fermer\n_fin\n");
}

/* Les poignées de fondu d'une ligne de temps (3.124, § 22.31) : la clause, l'événement, le geste, dans les deux formes. */
static void essais_fondus(void) {
    FIXE("Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
         "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n"
         "    un nom (texte).\nL'écran du montage montre :\n"
         "    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n");
    COMP("Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
         "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n"
         "    un nom (texte).\nL'écran du montage montre :\n"
         "    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n",
         "_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n"
         "    _une ouverture_au_noir (nombre_entier) _facultatif\n    _une fermeture_au_noir (nombre_entier) _facultatif\n"
         "    _un nom (texte)\n_fin\n_écran du_montage\n"
         "    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _fondus ouverture_au_noir ; fermeture_au_noir\n_fin\n");
    /* les deux paires, entre les couleurs et la coupe ; l'événement et ses valeurs d'arrivée ; le geste d'un scénario */
    FIXE("Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
         "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n"
         "    un fondu entrant (nombre entier), facultatif,\n    un fondu sortant (nombre entier), facultatif,\n"
         "    une nature (« vidéo » en bleu ou « image » en turquoise),\n    un nom (texte).\nL'écran du montage montre :\n"
         "    un bouton « Couper »,\n"
         "    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les couleurs selon la nature, les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant et le fondu sortant, la coupe par « Couper ».\n"
         "Quand on clique sur « Couper » dans l'écran du montage :\n    Fermer l'écran.\n"
         "Quand on fond un plan dans l'écran du montage :\n    L'ouverture au noir du plan devient le fondu d'entrée d'arrivée de l'écran.\n"
         "    La fermeture au noir du plan devient le fondu de sortie d'arrivée de l'écran.\n"
         "Scénario « a » :\n    On fond le plan conservé dont le nom est « a » de 30 images en entrée et de 0 en sortie dans l'écran du montage.\n");
    COMP("Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
         "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n"
         "    un fondu entrant (nombre entier), facultatif,\n    un fondu sortant (nombre entier), facultatif,\n"
         "    une nature (« vidéo » en bleu ou « image » en turquoise),\n    un nom (texte).\nL'écran du montage montre :\n"
         "    un bouton « Couper »,\n"
         "    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les couleurs selon la nature, les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant et le fondu sortant, la coupe par « Couper ».\n"
         "Quand on clique sur « Couper » dans l'écran du montage :\n    Fermer l'écran.\n"
         "Quand on fond un plan dans l'écran du montage :\n    L'ouverture au noir du plan devient le fondu d'entrée d'arrivée de l'écran.\n"
         "    La fermeture au noir du plan devient le fondu de sortie d'arrivée de l'écran.\n"
         "Scénario « a » :\n    On fond le plan conservé dont le nom est « a » de 30 images en entrée et de 0 en sortie dans l'écran du montage.\n",
         "_classe _un plan _conservé\n    _une piste (nombre_entier)\n    _un début (nombre_entier)\n    _une durée (nombre_entier)\n"
         "    _une ouverture_au_noir (nombre_entier) _facultatif\n    _une fermeture_au_noir (nombre_entier) _facultatif\n"
         "    _un fondu_entrant (nombre_entier) _facultatif\n    _un fondu_sortant (nombre_entier) _facultatif\n"
         "    _une nature (« vidéo » _bleu ; « image » _turquoise)\n    _un nom (texte)\n_fin\n_écran du_montage\n    _bouton « Couper »\n"
         "    _liste plan _conservé _avec piste ; début ; durée _ligne_de_temps _couleurs nature _fondus ouverture_au_noir ; fermeture_au_noir _ou fondu_entrant ; fondu_sortant _coupe « Couper »\n_fin\n"
         "_quand _clique « Couper » _dans du_montage\n    _fermer\n_fin\n"
         "_quand _fond _un plan _dans du_montage\n    plan.ouverture_au_noir << _écran.fondu_d'entrée_d'arrivée\n"
         "    plan.fermeture_au_noir << _écran.fondu_de_sortie_d'arrivée\n_fin\n"
         "_scénario « a »\n    _on_fond _le plan _conservé _dont nom _est « a » ; 30 ; 0 _écran du_montage\n_fin\n");
    /* le geste : « images » ne s'écrit qu'après le premier nombre ; « 1 image » se relit et revient à la forme canonique ;
       les parenthèses écrites restent */
    LITT("Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
         "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n"
         "    un nom (texte).\nL'écran du montage montre :\n"
         "    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n"
         "Scénario « a » :\n    Le p vaut le plan conservé dont le nom est « a ».\n"
         "    On fond le p de 1 image en entrée et de (2 + 3) images en sortie dans l'écran du montage.\n",
         "Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n"
         "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n"
         "    un nom (texte).\nL'écran du montage montre :\n"
         "    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n"
         "Scénario « a » :\n    Le p vaut le plan conservé dont le nom est « a ».\n"
         "    On fond le p de 1 images en entrée et de (2 + 3) en sortie dans l'écran du montage.\n");
}

int main(void) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
    essai_marques_atelier();
    essais_echeances();
    essais_site();   /* 3.55 */
    essais_annulation();   /* 3.67 */
    essais_fondus();       /* 3.124 */
    /* conception 7 : « L'application parle … », les langues en minuscules, la liste à la française */
    LITT("L'application parle Anglais, français et allemand.", "L'application parle anglais, français et allemand.\n");
    LITT("L'application parle français.", "L'application parle français.\n");
    COMP("L'application parle Anglais, français et allemand.", "_langues anglais français allemand\n");
    COMP("L'application parle français.", "_langues français\n");
    FIXE("L'application parle italien, anglais et français.\n");
    /* 3.128 : « Passer l'application en … », « la langue de l'application » */
    LITT("L'application parle français et allemand.\nPasser l'application en Allemand.\nAfficher la langue de l'application.",
         "L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher la langue de l'application.\n");
    COMP("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher la langue de l'application.",
         "_langues français allemand\n_passer_langue allemand\n_afficher _langue_de_application\n");
    FIXE("L'application parle français et allemand.\nPasser l'application en allemand.\n");
    /* 3.158 : la langue d'un document, d'un courriel, d'un export ; « en » et « dans la langue de », toujours ainsi */
#define PORTEE_LITT "L'application parle français et allemand.\nUn patient, conservé, a :\n    un nom (texte),\n    une langue (texte).\n" \
    "Le document de reçu montre :\n    le texte « Merci ».\nLe m vaut 1.\nLe p vaut un nouveau patient.\nLe x vaut « de ».\n"
#define PORTEE_COMP "_langues français allemand\n_classe _un patient _conservé\n    _un nom (texte)\n    _une langue (texte)\n_fin\n" \
    "_document de_reçu\n    _texte « Merci »\n_fin\n_le m << 1\n_le p << _nouveau patient\n_le x << « de »\n"
    LITT(PORTEE_LITT "Ouvrir le document de reçu, en Allemand.\nOuvrir le document de reçu, dans la langue du p.\n"
         "Le d vaut le document de reçu, dans la langue de x.\nEnregistrer le document de reçu dans « r.pdf », en allemand.\n"
         "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « t », en allemand.\n"
         "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, dans la langue du p, et le texte suivant :\n    Bonjour.\n"
         "Exporter les patients conservés dans « p.csv », dans la langue de x.",
         PORTEE_LITT "Ouvrir le document de reçu, en allemand.\nOuvrir le document de reçu, dans la langue du p.\n"
         "Le d vaut le document de reçu, dans la langue de x.\nEnregistrer le document de reçu dans « r.pdf », en allemand.\n"
         "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « t », en allemand.\n"
         "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, dans la langue du p, et le texte suivant :\n    Bonjour.\n"
         "Exporter les patients conservés dans « p.csv », dans la langue de x.\n");
    COMP(PORTEE_LITT "Ouvrir le document de reçu, en allemand.\nOuvrir le document de reçu, dans la langue du p.\n"
         "Le d vaut le document de reçu, dans la langue de x.\nEnregistrer le document de reçu dans « r.pdf », en allemand.\n"
         "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « t », en allemand.\n"
         "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, dans la langue du p, et le texte suivant :\n    Bonjour.\n"
         "Exporter les patients conservés dans « p.csv », dans la langue de x.",
         PORTEE_COMP "_ouvrir _document de_reçu _en allemand\n_ouvrir _document de_reçu _dans_langue p\n"
         "_le d << _document de_reçu _dans_langue _nu x\n_enregistrer _document de_reçu _dans « r.pdf » _en allemand\n"
         "_envoyer_courriel _à « a@b.ch » _objet « o » _depuis _nu m _texte « t » _en allemand\n"
         "_envoyer_courriel _à « a@b.ch » _objet « o » _depuis _nu m _dans_langue p _texte_suivant\n    Bonjour.\n"
         "_exporter patient _conservé _dans « p.csv » _dans_langue _nu x\n");
    FIXE(PORTEE_LITT "Ouvrir le document de reçu, en italien.\nLe d vaut le document de reçu, en allemand.\n");
#undef PORTEE_LITT
#undef PORTEE_COMP
    /* 3.163 : le bloc « Dans la langue de x : » ; « _langue_de x … _fin » ; « dans la langue de », toujours ainsi */
    LITT("L'application parle français et allemand.\nUn patient a : une langue.\nLe p vaut un nouveau patient.\n"
         "Dans  la langue du p :\n    Afficher 1.\n    Dans la langue d'« allemand » :\n        Afficher 2.\nAfficher 3.",
         "L'application parle français et allemand.\nUn patient a :\n    une langue.\nLe p vaut un nouveau patient.\n"
         "Dans la langue du p :\n    Afficher 1.\n    Dans la langue de « allemand » :\n        Afficher 2.\nAfficher 3.\n");
    COMP("L'application parle français et allemand.\nUn patient a : une langue.\nLe p vaut un nouveau patient.\n"
         "Dans la langue du p :\n    Afficher 1.\n    Dans la langue de « allemand » :\n        Afficher 2.\nAfficher 3.",
         "_langues français allemand\n_classe _un patient\n    _une langue\n_fin\n_le p << _nouveau patient\n"
         "_langue_de p\n    _afficher 1\n    _langue_de « allemand »\n        _afficher 2\n    _fin\n_fin\n_afficher 3\n");
    FIXE("L'application parle français et allemand.\nLe x vaut « de ».\nDans la langue de x :\n    Afficher 1.\n"
         "    Si x = « de », afficher 2.\n");
    /* 3.163 : la traduction de « … » avec a, b et c ; « _traduction « … » _avec a ; b ; c » */
    LITT("L'application parle français et allemand.\nLe m vaut « x ».\nAfficher la traduction de « {1}, {2}, {3} » avec 1,m et (m suivi de « ! »).",
         "L'application parle français et allemand.\nLe m vaut « x ».\nAfficher la traduction de « {1}, {2}, {3} » avec 1, m et (m suivi de « ! »).\n");
    COMP("L'application parle français et allemand.\nLe m vaut « x ».\nAfficher la traduction de « {1}, {2}, {3} » avec 1, m et (m suivi de « ! »).",
         "_langues français allemand\n_le m << « x »\n_afficher (_traduction « {1}, {2}, {3} » _avec 1 ; _nu m ; (_nu m _suivi « ! »))\n");
    FIXE("L'application parle français et allemand.\nAfficher la traduction de « Bonjour ».\nAfficher la traduction de « {1} » avec 2.\n"
         "Afficher la traduction de « {1}{2} » avec 2 et 3 puis 4.\nAfficher (la traduction de « {1} » avec 2) suivi de « ! ».\n");
    /* 3.133 : le catalogue des traductions */
    LITT("L'application parle français et allemand.\nEn ALLEMAND, « Facture » se dit « Rechnung ».\n"
         "Les traductions se lisent dans « traductions.csv ».",
         "L'application parle français et allemand.\nEn allemand, « Facture » se dit « Rechnung ».\n"
         "Les traductions se lisent dans « traductions.csv ».\n");
    COMP("L'application parle français et allemand.\nEn allemand, « Facture » se dit « Rechnung ».\n"
         "Les traductions se lisent dans « traductions.csv ».",
         "_langues français allemand\n_en_allemand « Facture » « Rechnung »\n_traductions « traductions.csv »\n");
    FIXE("L'application parle français et allemand.\nEn allemand, « Facture » se dit « Rechnung ».\n");
    /* 3.143 : « un choix de langue », dans un écran et dans un menu ; le geste d'un scénario */
    FIXE("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue, visible si vrai,\n"
         "    le menu « Réglages » :\n        un choix de langue.\n");
    COMP("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue,\n    le texte « t ».",
         "_langues français allemand\n_écran x\n    _choix_langue\n    _texte « t »\n_fin\n");
    FIXE("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue.\n"
         "Scénario « s » :\n    On choisit l'allemand dans le choix de langue de l'écran x.\n"
         "    On choisit le français dans le choix de langue de l'écran x.\n");
    COMP("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue.\n"
         "Scénario « s » :\n    On choisit l'allemand dans le choix de langue de l'écran x.",
         "_langues français allemand\n_écran x\n    _choix_langue\n_fin\n_scénario « s »\n    _on_choisit_langue allemand _écran x\n_fin\n");
    essais_plans_dessines();   /* 3.136 */
    /* --- Forme littéraire canonique (§ 12) : présentation normalisée, programme conservé --- */
    LITT("le  TOTAL   vaut 1\u00a0000.   Afficher \"x\" puis TOTAL.\n\n\n\nsi total > 3 :\n      afficher \" a \".\n"
         "SINON, afficher “b”.",
         "Le total vaut 1'000.\nAfficher « x » puis total.\n\nSi total > 3 :\n    Afficher \" a \".\n"
         "Sinon, afficher « b ».\n");
    LITT("Le prix vaut 2.\nLe x vaut 1.\nAfficher x est inférieur au prix puis x est différent du prix "
         "puis le x n'est pas nul.",
         "Le prix vaut 2.\nLe x vaut 1.\nAfficher x est inférieur au prix puis x est différent du prix "
         "puis le x n'est pas nul.\n");
    LITT("La quantité vaut 3.\nSi la quantité est supérieure ou égale à 2, afficher 1.",
         "La quantité vaut 3.\nSi la quantité est supérieure ou égale à 2, afficher 1.\n");
    LITT("Le [frais et port] vaut 3.\nAfficher [frais et port] × 2.",
         "Le [frais et port] vaut 3.\nAfficher [frais et port] × 2.\n");
    LITT("Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré de 3 + 1 puis carré de (3 + 1).",
         "Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré de 3 + 1 puis carré de (3 + 1).\n");
    LITT("Pour chaque i de 1 à 3, afficher i.\nPour chaque t de 0 à 1 par pas de 0,5 :\n  Afficher t.",
         "Pour chaque i de 1 à 3, afficher i.\nPour chaque t de 0 à 1 par pas de 0,5 :\n    Afficher t.\n");
    LITT("Le x vaut 1.\nSelon x :\n  Cas 1 ou de 2 à 3, afficher 1.\n  Cas positif :\n    Afficher 2.\n  Autrement, afficher 3.",
         "Le x vaut 1.\nSelon x :\n    Cas 1 ou de 2 à 3, afficher 1.\n    Cas positif :\n        Afficher 2.\n"
         "    Autrement, afficher 3.\n");
    LITT("Remarque :   note  \nLe x vaut 1.", "Remarque : note\nLe x vaut 1.\n");

    FIXE("Le total vaut 120.\nLe rabais vaut 0.\nSi le total est supérieur à 100 :\n    Le rabais devient 10.\n"
         "Sinon si le total est supérieur ou égal à 50 :\n    Le rabais devient 5.\nSinon :\n    Le rabais devient 0.");
    FIXE("La valeur absolue d'un nombre :\n    Si nombre est négatif, rendre −nombre.\n    Rendre nombre.\n"
         "Pour saluer une personne :\n    Afficher « Bonjour » puis personne.\nSaluer 3.");
    FIXE("Le prix vaut 3.\nAfficher l'arrondi du prix × 2 à 0,05 vers le bas puis l'arrondi de 2 à (1 + 1) au pair.\n");
    FIXE("Le prix vaut 3.\nAfficher le reste du prix × 2 par (1 + 3) puis la valeur absolue de −2 puis la partie entière du prix.\n");
    FIXE("Une réunion, conservée, a :\n    un début (heure).\nLe h vaut 8:05 + 2 heures.\nAfficher le nombre d'heures entre h et 19:30 puis maintenant.\n");
    FIXE("Afficher le nombre d'années entre 21.09.1990 et aujourd'hui puis le nombre de jours entre 01.01.2026 et (01.01.2026 + 3).\n"
         "Le n vaut un nombre au hasard de 1 à 6.\n");
    FIXE("Le carré d'un nombre vaut nombre × nombre.\nExemple : le carré de 7 vaut 49.\nExemple : « a » en majuscules vaut « A ».\n");
    FIXE("Les couleurs valent « a », « b » et « c ».\nLes couleurs perdent « b ».\nLes autres valent un ensemble vide.\n"
         "Les autres deviennent les couleurs.\nAfficher le nombre d'autres puis les couleurs jointes par « ; ».\n"
         "Pour chaque c parmi les couleurs, afficher c.\n");
    FIXE("Les étapes valent la liste « a », « b » et « a ».\nLes v valent une liste vide.\nLes m valent les mots de « a b ».\n"
         "Afficher le 3e élément des étapes puis le 1er élément des étapes.\n"
         "Afficher le premier élément des étapes puis le dernier élément des m.\nAfficher l'élément de rang 1 + 1 des étapes.\n"
         "Les étapes deviennent la liste « x » et « x ».\n");
    FIXE("Le carré d'un nombre vaut nombre × nombre.\nLa r vaut « FA; ».\nAfficher la r après « F » avant « ; ».\n"
         "Afficher le 2e caractère de (la r après « F ») puis les caractères (le carré de 1) à 2 de la r.\n"
         "Afficher les 2 premiers caractères de la r puis le dernier caractère de la r puis le caractère de rang 1 + 1 de la r.\n"
         "Afficher la position de « A » dans la r.\nLes c valent les morceaux de la r séparés par « A ».\n");
    COMP("La r vaut « FA; ».\nAfficher le 2e caractère de la r puis les caractères 1 à 2 de la r puis la r après « F ».\n"
         "Les c valent les morceaux de la r séparés par « A ».\n",
         "_la r << « FA; »\n_afficher _caractère(r ; 2) ; _caractères(r ; 1 ; 2) ; r _après « F »\n"
         "_les c << _morceaux(r ; « A »)\n");
    FIXE("Les t valent la table où « a » vaut 1, « b » vaut 2 et « c » vaut 3.\nLes v valent une table vide.\n"
         "Dans les v, « x » vaut 0.\nDans les v, « x » devient la valeur de « x » dans les v + 1.\nLes t perdent « a ».\n"
         "Afficher les clés des t puis les valeurs des t puis le nombre de t.\nLes w valent les t.\nLes w deviennent une table vide.\n");
    COMP("Les t valent la table où « a » vaut 1 et « b » vaut 2.\nDans les t, « c » vaut 3.\nAfficher la valeur de « a » dans les t.\n"
         "Si « a » n'est pas parmi les clés des t, afficher 1.\nLes t perdent « a ».\n",
         "_les t << _table « a » _vaut 1 ; « b » _vaut 2\n_dans t « c » _vaut 3\n_afficher _valeur(« a » ; t)\n"
         "_si _non (_clés(t) _contient « a ») _alors\n    _afficher 1\n_fin\n_les t _perdent « a »\n");
    FIXE("Essayer :\n    Afficher 1.\nEn cas d'échec d'unicité ou de réseau :\n    Afficher la sorte de l'échec.\n"
         "En cas d'échec de division, afficher 2.\nEn cas d'échec, afficher le motif de l'échec.\n");
    COMP("Essayer :\n    Afficher 1.\nEn cas d'échec d'unicité ou de réseau :\n    Afficher la sorte de l'échec.\nEn cas d'échec :\n    Afficher 2.\n",
         "_essayer\n    _afficher 1\n_échec_de unicité _ou réseau\n    _afficher _sorte\n_échec\n    _afficher 2\n_fin\n");
    FIXE("Le n vaut 2.\nLe x vaut le texte suivant :\n    a : {n + 1}, {{b}}\n\n      c\nSi n > 1 :\n    Afficher le texte suivant :\n"
         "        {x} fin\nAfficher n.\n");
    COMP("Le n vaut 2.\nLe x vaut le texte suivant :\n    a {n}\n    b\nAfficher x.\n",
         "_le n << 2\n_le x << _texte_suivant\n    a {_nu n}\n    b\n_afficher _nu x\n");
    FIXE("Le m vaut 1.\nEnvoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « t ».\n"
         "Envoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte suivant :\n    Bonjour {m}.\nAfficher m.\n");
    COMP("Le m vaut 1.\nEnvoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « t ».\n",
         "_le m << 1\n_envoyer_courriel _à « a@b.ch » _objet « o » _depuis _nu m _texte « t »\n");
    FIXE("Le x vaut 9.\nLes n valent la liste 1 et 2.\nAfficher la racine carrée du x puis le plus grand de (x + 1), de 2 et de 3.\n"
         "Afficher le plus petit de (la racine carrée de 2) et de x.\nAfficher la somme des n puis la moyenne des n.\n"
         "Afficher le plus grand élément des n puis le plus petit élément des n.\n");
    /* 3.48 : les tranches d'une liste */
    FIXE("Les n valent la liste 5, 6 et 7.\nLe k vaut 1.\nAfficher les 2 premiers éléments des n puis les k + 1 derniers éléments des n.\n"
         "Les d valent les éléments k à k + 1 des n.\n");
    COMP("Les n valent la liste 5, 6 et 7.\nAfficher les 2 premiers éléments des n puis les 1 derniers éléments des n.\nLes d valent les éléments 2 à 3 des n.\n",
         "_les n << _liste 5 ; 6 ; 7\n_afficher _premiers(n ; 2) ; _derniers(n ; 1)\n_les d << _éléments(n ; 2 ; 3)\n");
    /* 3.44 : un argument négatif, et un texte comparé dans Afficher */
    FIXE("Afficher le plus grand de −1 et de 2 puis le plus petit de 3, de −7 et de 2.\nAfficher « a » = « a » puis « a » est égal à « b ».\n");
    COMP("Afficher le plus grand de −1 et de 2.\nAfficher « a » = « a ».\n", "_afficher _plus_grand(−1 ; 2)\n_afficher « a » = « a »\n");
    COMP("Les n valent la liste 1 et 2.\nAfficher la racine carrée de 2 puis le plus petit de 1 et de 2 puis la somme des n.\n",
         "_les n << _liste 1 ; 2\n_afficher _racine(2) ; _plus_petit(1 ; 2) ; _somme(n)\n");
    FIXE("Les notes valent la liste 2 et 1.\nAfficher les notes triées puis les notes triés par ordre décroissant.\n"
         "Afficher les notes triées par ordre croissant puis les notes triées par nom puis les notes triés par date décroissant.\n"
         "Les c valent les notes triées.\n");
    COMP("Les notes valent la liste 2 et 1.\nAfficher les notes triées puis les notes triées par nom décroissant.\n",
         "_les notes << _liste 2 ; 1\n_afficher _trier(notes) ; _trier(notes ; nom ; _décroissant)\n");
    FIXE("Le poids d'un m vaut m.\nLes n valent la liste 2 et 1.\nAfficher les n triées par le calcul poids puis les n triés par le calcul poids décroissant.\n");
    FIXE("Pour relancer un c, avec un délai de 30 et une remise de 0 :\n    Afficher délai.\n\nPour saluer, avec une formule de « Bonjour » :\n"
         "    Afficher formule.\n\nRelancer 1.\nRelancer 1, avec la remise de 5.\nRelancer 1, avec le délai de 2 et la remise de 3.\nSaluer.\n");
    LITT("Pour relancer un c, avec un délai de 30 et une remise de 0 :\n    Afficher délai.\n\nRelancer 1, avec la remise de 5 et le délai de 2.\n",
         "Pour relancer un c, avec un délai de 30 et une remise de 0 :\n    Afficher délai.\n\nRelancer 1, avec le délai de 2 et la remise de 5.\n");
    COMP("Pour relancer un c, avec un délai de 30 :\n    Afficher délai.\n\nRelancer 1, avec le délai de 2.\nRelancer 1.\n",
         "_action relancer(_un c ; _un délai << 30)\n    _afficher délai\n_fin\n\nrelancer(1 ; délai << 2)\nrelancer(1)\n");
    FIXE("Une couleur est « rouge », « vert » ou « bleu ».\n\nUne pièce, conservée, a :\n    une teinte (couleur),\n    un état (« neuf » ou « usé »).\n\n"
         "La c (couleur) vaut « vert ».\nLa c devient « bleu ».\n");
    LITT("Un état est « a » ou « b ».\n\nUne tâche, conservée, a :\n    un statut (« a » ou « b »).\n",
         "Un état est « a » ou « b ».\n\nUne tâche, conservée, a :\n    un statut (état).\n");   /* la liste d'un type : son nom */
    COMP("Un état est « a » ou « b ».\n\nLe p (état) vaut « a ».\n", "_type _un état « a » ; « b »\n\n_le p (état) << « a »\n");
    FIXE("Le total (nombre) vaut 0.\nLe nom (texte) vaut « a ».\nLe ok (vrai ou faux) vaut vrai.\nLe carré d'un x (nombre) vaut x × x.\n\n"
         "Pour relancer un client et un délai (nombre) :\n    Afficher délai.\n");
    COMP("Le total (nombre) vaut 0.\nLe carré d'un x (nombre) vaut x × x.\n",
         "_le total (nombre) << 0\n_calcul _le carré(_un x (nombre)) << x × x\n");
    FIXE("Une chose payable a :\n    un montant.\n\nUne chose payable doit savoir : le montant dû d'une chose payable.\n"
         "Une chose payable doit savoir : la remise d'une chose payable et d'un taux.\nUne chose payable doit savoir : encaisser une chose payable et un mode.\n");
    COMP("Une chose payable a :\n    un montant.\n\nUne chose payable doit savoir : le montant dû d'une chose payable.\n",
         "_aptitude payable\n    _un montant\n_fin\n\n_contrat payable _calcul _le montant_dû(_une chose_payable)\n");
    FIXE("Les t valent la table où « a » vaut 1.\nLe x vaut « a ».\nAfficher le JSON des t puis le JSON du x puis le JSON de (x suivi de « b »).\n"
         "Les l valent les lignes du x.\nPour chaque ligne parmi les lignes de x, afficher ligne.\n");
    COMP("Les t valent la table où « a » vaut 1.\nAfficher le JSON des t.\nLes l valent les lignes de « a ».\n",
         "_les t << _table « a » _vaut 1\n_afficher _json(t)\n_les l << _lignes « a »\n");
    /* les segments d'un son (3.39) */
    FIXE("Le x vaut le fichier « a.wav ».\nLes l valent les segments du x.\n"
         "Pour chaque s parmi les segments de x, afficher le champ « texte » de s.\n");
    COMP("Le x vaut le fichier « a.wav ».\nLes l valent les segments du x.\n",
         "_le x << _fichier « a.wav »\n_les l << _segments x\n");
    /* les voix d'un son (3.40) */
    FIXE("Le x vaut le fichier « a.wav ».\nLe n vaut 2.\nLes a valent les voix du x.\nLes b valent les 3 voix du x.\n"
         "Les c valent les (n + 1) voix du x.\nPour chaque p parmi les voix de x, afficher le champ « voix » de p.\n");
    COMP("Le x vaut le fichier « a.wav ».\nLes a valent les voix du x.\nLes b valent les 3 voix du x.\n",
         "_le x << _fichier « a.wav »\n_les a << _voix x\n_les b << _n_voix(3) x\n");
    /* écouter (3.41) */
    FIXE("Le x vaut le fichier « a.wav ».\nLe y vaut le x en MP3.\n");   /* 3.43 */
    COMP("Le x vaut le fichier « a.wav ».\nLe y vaut le x en MP3.\n", "_le x << _fichier « a.wav »\n_le y << x _en_MP3\n");
    FIXE("Amorcer la transcription avec « Bulle », en toute langue parmi « fr, tr ».\n");   /* 3.42 */
    FIXE("Le t vaut « a ».\nCopier le t suivi de « b » dans le presse-papiers.\n");   /* 3.73 */
    COMP("Le t vaut « a ».\nCopier le t dans le presse-papiers.\n", "_le t << « a »\n_copier t\n");
    COMP("Scénario « a » :\n    Vérifier que le presse-papiers = « a ».\n", "_scénario « a »\n    _vérifier _presse_papiers = « a »\n_fin\n");   /* 3.75 */
    COMP("Amorcer la transcription avec « Bulle », en toute langue parmi « fr, tr ».\n",
         "_amorcer « Bulle » _toute_langue _parmi_langues « fr, tr »\n");
    FIXE("Le x vaut le fichier « a.wav ».\nÉcouter x.\nÉcouter x, de 1,5 à 3.\nArrêter l'écoute.\n");
    COMP("Le x vaut le fichier « a.wav ».\nÉcouter x, de 1,5 à 3.\nArrêter l'écoute.\n",
         "_le x << _fichier « a.wav »\n_écouter _nu x _dès 1,5 _jusqu 3\n_arrêter_écoute\n");
    FIXE("Les arguments valent la liste « -n » et « a ».\nAfficher la sortie de la commande « echo » avec les arguments.\n"
         "Le x vaut la sortie de la commande « date ».\nLe p vaut « ls ».\nLe y vaut la sortie de la commande p.\n");
    COMP("Le x vaut la sortie de la commande « date ».\n", "_le x << _commande(« date »)\n");
    FIXE("Un client, conservé, a :\n    un nom (texte).\n\nScénario « un client se crée » :\n    Le c vaut un nouveau client :\n"
         "        Le nom vaut « Ana ».\n    Conserver le c.\n    Vérifier que le nombre de clients conservés = 1.\n");
    COMP("Scénario « a » :\n    Le x vaut 1.\n    Vérifier que x = 1.\n", "_scénario « a »\n    _le x << 1\n    _vérifier _nu x = 1\n_fin\n");
    FIXE("L'écran de saisie montre :\n    un nom (texte),\n    un bouton « OK ».\n\nQuand on clique sur « OK » dans l'écran de saisie :\n"
         "    Fermer l'écran.\n\nScénario « a » :\n    On écrit « Ana » dans le nom de l'écran de saisie.\n"
         "    On choisit « Ana » dans la nom de l'écran de saisie.\n    On clique sur « OK » dans l'écran de saisie.\n"
         "    On ferme l'écran de saisie.\n    Ouvrir l'écran de saisie.\n");
    LITT("Les étapes valent la liste 1.\nLes étapes deviennent 2 et 2.\n",
         "Les étapes valent la liste 1.\nLes étapes deviennent la liste 2 et 2.\n");   /* une liste reste une liste (§ 13.10) */
    COMP("Les étapes valent la liste 1 et 2.\nLes v valent une liste vide.\nAfficher le 2e élément des étapes.\n"
         "Afficher le premier élément des étapes puis le dernier élément des v puis l'élément de rang 1 + 1 des étapes.\n",
         "_les étapes << _liste 1 ; 2\n_les v << _liste_vide\n_afficher _élément(étapes ; 2)\n"
         "_afficher _premier(étapes) ; _dernier(v) ; _élément(étapes ; 1 + 1)\n");
    FIXE("Une personne a :\n    un nom.\nPour saluer une personne :\n    Afficher 1.\nLe p vaut une nouvelle personne :\n"
         "    Le nom vaut « a ».\nSaluer p comme une personne.\n");
    FIXE("Un membre, conservé, a :\n    un nom (texte).\nExporter les membres conservés, par nom décroissant, avec le nom, dans « m.csv ».\n"
         "Exporter les membres conservés dont le nom est « a » dans « n.csv ».\n");
    LITT("Le pas vaut 1.\nAfficher arrondi de 2,5 au pas.", "Le pas vaut 1.\nAfficher arrondi de 2,5 au pas.\n");
    /* La section paiement d'une QR-facture (2.28) ; « _section_paiement » */
    LITT("La charge vaut « SPC ».\nLe document de rappel montre :\n    le texte « Rappel »,\n    la section paiement de la charge.",
         "La charge vaut « SPC ».\nLe document de rappel montre :\n    le texte « Rappel »,\n    la section paiement de la charge.\n");
    COMP("La charge vaut « SPC ».\nLe document de rappel montre :\n    la section paiement de la charge.",
         "_la charge << « SPC »\n_document de_rappel\n    _section_paiement charge\n_fin\n");
    /* Le code QR, le saut de ligne, le format technique (2.27) */
    LITT("Un r, conservé, a :\n    un nom (texte),\n    un logo (image), facultatif.\n"
         "Les écrans ont la couleur verte, le logo (le logo du r conservé) et la signature (le logo du r conservé).\n"
         "L'écran d'accueil, (\"Bonjour \" suivi du nom du r conservé) en grand, montre :\n    le texte « OK ».",
         "Un r, conservé, a :\n    un nom (texte),\n    un logo (image), facultatif.\n"
         "Les écrans ont la couleur verte, le logo (le logo du r conservé) et la signature (le logo du r conservé).\n"
         "L'écran d'accueil, (\"Bonjour \" suivi du nom du r conservé) en grand, montre :\n    le texte « OK ».\n");   /* 2.33 */
    LITT("Une note, conservée, a :\n    un prix (nombre).\nAfficher l'arrondi de (la somme des prix des notes conservées dont le prix > 1) − (la somme des prix des notes conservées) à 0,01.",
         "Une note, conservée, a :\n    un prix (nombre).\nAfficher l'arrondi de (la somme des prix des notes conservées dont le prix > 1) − (la somme des prix des notes conservées) à 0,01.\n");   /* 2.34 : le « dont » garde ses parenthèses */
    LITT("Le t vaut « a ».\nAfficher le t en remplaçant « a » par « b » en remplaçant « c » par « ».",
         "Le t vaut « a ».\nAfficher le t en remplaçant « a » par « b » en remplaçant « c » par « ».\n");   /* 2.81 */
    LITT("Le port vaut « COM3 ».\nAfficher la réponse du port à « FA; », à 38400 bauds.\nPour chaque p parmi les ports série :\n    Afficher p.",
         "Le port vaut « COM3 ».\nAfficher la réponse du port à « FA; », à 38400 bauds.\nPour chaque p parmi les ports série :\n    Afficher p.\n");   /* 2.82 */
    LITT("Le t vaut « a b ».\nAfficher le nombre de mots du t.\nPour chaque m parmi les mots du t :\n    Afficher m.",
         "Le t vaut « a b ».\nAfficher le nombre de mots du t.\nPour chaque m parmi les mots du t :\n    Afficher m.\n");
    LITT("Amorcer la transcription avec « QSO, QTH ».", "Amorcer la transcription avec « QSO, QTH ».\n");   /* 2.80 */
    LITT("Une note, conservée, a :\n    un prix (nombre).\nAfficher \"Notes : \" suivi de (le nombre de notes conservées dont le prix > 1) suivi de « . ».",
         "Une note, conservée, a :\n    un prix (nombre).\nAfficher \"Notes : \" suivi de (le nombre de notes conservées dont le prix > 1) suivi de « . ».\n");   /* 2 novembre 2026 : « suivi de (… dont …) suivi de » garde ses parenthèses */
    LITT("L'écran x montre :\n    un code (texte), masqué, large de 12 caractères.",
         "L'écran x montre :\n    un code (texte), masqué, large de 12 caractères.\n");   /* 2.34 */
    LITT("L'écran x montre :\n    un dossier (texte), facultatif, avec le choix d'un dossier.",
         "L'écran x montre :\n    un dossier (texte), facultatif, avec le choix d'un dossier.\n");   /* 2.32 */
    LITT("Pour acquitter le solde d'un relevé :\n    Afficher relevé.\nLe relevé vaut 3.\nAcquitter le solde du relevé.\nAcquitter le solde de 4.",
         "Pour acquitter le solde d'un relevé :\n    Afficher relevé.\nLe relevé vaut 3.\nAcquitter le solde du relevé.\nAcquitter le solde de 4.\n");   /* 2.31 */
    LITT("Le m vaut « x ».\nLe f vaut « c.coffre ».\nSauvegarder la base dans « c.coffre » avec le mot de passe m.\nRestaurer la base depuis f avec le mot de passe m.\nRestaurer la base depuis « c.grymd ».",
         "Le m vaut « x ».\nLe f vaut « c.coffre ».\nSauvegarder la base dans « c.coffre » avec le mot de passe m.\nRestaurer la base depuis f avec le mot de passe m.\nRestaurer la base depuis « c.grymd ».\n");   /* 2.30 */
    LITT("Sauvegarder la base dans « copie.grymd ».\nAfficher « ch52 0483 5012 3456 7100 0 » en IBAN.",
         "Sauvegarder la base dans « copie.grymd ».\nAfficher « ch52 0483 5012 3456 7100 0 » en IBAN.\n");   /* 2.29 */
    LITT("La base est chiffrée.\nLe m vaut « x ».\nChanger le mot de passe de la base pour « nouveau-mot », l'ancien étant m.",
         "La base est chiffrée.\nLe m vaut « x ».\nChanger le mot de passe de la base pour « nouveau-mot », l'ancien étant m.\n");   /* 2.37 */
    LITT("Le c vaut « SPC » suivi d'un saut de ligne suivi de 1590 en format technique.\nLe q vaut le code QR suisse du c.",
         "Le c vaut « SPC » suivi d'un saut de ligne suivi de 1590 en format technique.\nLe q vaut le code QR suisse du c.\n");
    COMP("Le c vaut « SPC » suivi d'un saut de ligne.\nLe q vaut le code QR du c.",
         "_le c << « SPC » _suivi _saut_de_ligne\n_le q << _code_qr c\n");
    /* « Ouvrir » un fichier (2.26) ; « _ouvrir_fichier » */
    LITT("Un dossier, conservé, a :\n    un scan (fichier).\nLe d vaut un nouveau dossier.\nOuvrir le scan du d.",
         "Un dossier, conservé, a :\n    un scan (fichier).\nLe d vaut un nouveau dossier.\nOuvrir le scan du d.\n");
    /* Documents (2.25) : la déclaration, l'aperçu, la valeur */
    LITT("Un patient, conservé, a :\n    un nom (texte), unique.\nLa personne vaut absent.\n"
         "Le document de reçu, « Reçu », montre :\n    côte à côte :\n        l'image « exemples/pixel.png », large de 40,\n"
         "        le texte \"Pour \" suivi du nom de la personne,\n    la liste des patients conservés, avec le nom.\n"
         "Ouvrir le document de reçu.\nLe d vaut le document de reçu.\nEnregistrer d dans « r.pdf ».",
         "Un patient, conservé, a :\n    un nom (texte), unique.\nLa personne vaut absent.\n"
         "Le document de reçu, « Reçu », montre :\n    côte à côte :\n        l'image « exemples/pixel.png », large de 40,\n"
         "        le texte \"Pour \" suivi du nom de la personne,\n    la liste des patients conservés, avec le nom.\n"
         "Ouvrir le document de reçu.\nLe d vaut le document de reçu.\nEnregistrer d dans « r.pdf ».\n");
    /* Texte calculé (2.24) : « le texte » suivi d'une valeur ; « _texte_calculé » */
    LITT("L'écran x montre :\n    une ville (texte), facultative,\n    le texte \"Ville : \" suivi de la ville de l'écran, en petites capitales.\n"
         "Ouvrir l'écran x.",
         "L'écran x montre :\n    une ville (texte), facultative,\n    le texte \"Ville : \" suivi de la ville de l'écran, en petites capitales.\n"
         "Ouvrir l'écran x.\n");
    COMP("L'écran x montre :\n    une ville (texte), facultative,\n    le texte la ville de l'écran.\nOuvrir l'écran x.",
         "_écran x\n    _une ville (texte) _facultatif\n    _texte_calculé _écran.ville\n_fin\n_ouvrir x\n");
    /* Renommages (2.23, § 16.7) : « anciennement » en dernier ; le nom d'avant ramené à la forme d'un nom */
    LITT("Un patient, conservé, anciennement «  Client  », a : un patient (texte), anciennement « Nom », facultatif, "
         "des humeurs (patient), anciennement « genres ».",
         "Un patient, conservé, anciennement « client », a :\n    un patient (texte), facultatif, anciennement « nom »,\n"
         "    des humeurs (patient), anciennement « genres ».\n");
    COMP("Un patient, conservé, anciennement « client », a : un nom (texte), unique, anciennement « titre ».",
         "_classe _un patient _conservé _anciennement « client »\n    _un nom (texte) _unique _anciennement « titre »\n_fin\n");
    /* Sigles (2.21, § 2.4) : un mot toujours écrit en capitales les garde ; écrit une fois autrement, il les perd. */
    LITT("Un cabinet, conservé, a : un numéro RCC (texte).\nLe c vaut un nouveau cabinet :\n    Le numéro RCC vaut « A ».\n"
         "Afficher le numéro RCC du c.",
         "Un cabinet, conservé, a :\n    un numéro RCC (texte).\nLe c vaut un nouveau cabinet :\n    Le numéro RCC vaut « A ».\n"
         "Afficher le numéro RCC du c.\n");
    LITT("La TVA vaut 8,1.\nAfficher tva.", "La tva vaut 8,1.\nAfficher tva.\n");
    LITT("Le Ab vaut 1.\nAfficher AB.", "Le ab vaut 1.\nAfficher ab.\n");
    COMP("Le numéro RCC vaut 1.\nAfficher numéro RCC.", "_le numéro_RCC << 1\n_afficher _nu numéro_RCC\n");
    FIXE("Le [GLN du cabinet] vaut 1.\nAfficher [GLN du cabinet].");
    COMP("Le pas vaut 1.\nAfficher l'arrondi de 2,5 au pas vers le haut.", "_le pas << 1\n_afficher _arrondi_haut(2,5 ; pas)\n");
    FIXE("Le nom vaut « a ».\nSi le nom ne contient pas « b » et nom finit par « a », afficher nom en majuscules.\n");
    FIXE("Afficher (« a » suivi de « b ») en minuscules puis « 3 » en nombre + 1.\n");
    FIXE("Une tâche, conservée, a :\n    un état (« à faire », « en cours » ou « fini »), « à faire » au départ.\n");
    FIXE("Une note, conservée, hors des fiches, a :\n    un texte (texte).\n");   /* § 22.3 */
    FIXE("L'écran x montre :\n    un bouton « Nouvelle séance », principal, actif si 1 = 1.\n"
         "Quand on clique sur « Nouvelle séance » dans l'écran x :\n    Fermer l'écran.\n");   /* 2.14 */
    FIXE("L'écran x montre :\n    un bouton « Clients », en tuile, avec la description « Fiches », avec l'image « vendor/lucide/check.svg ».\n"
         "Quand on clique sur « Clients » dans l'écran x :\n    Fermer l'écran.\n");   /* 2.15 */
    FIXE("L'écran x montre :\n    un bouton « Nouvelle », principal, à côté du titre.\n"
         "Quand on clique sur « Nouvelle » dans l'écran x :\n    Fermer l'écran.\n");   /* 2.17 */
    FIXE("L'écran x montre :\n    le groupe « Prix proposé », en couleur inversée :\n        le texte « 70 ».\n");   /* 2.18 */
    FIXE("L'écran x montre :\n    le texte « Aujourd'hui », en petites capitales.\n");   /* 2.20 */
    /* le h muet (1er novembre 2026) : l'imprimeur écrit « un nouvel horaire », l'analyse l'accepte ; le h aspiré garde « nouveau » */
    FIXE("Un horaire, conservé, a :\n    un début (heure).\nLe h vaut un nouvel horaire :\n    Le début vaut 08:00.\n");
    FIXE("Un hangar, conservé, a :\n    un nom (texte).\nLe h vaut un nouveau hangar :\n    Le nom vaut « A ».\n");
    FIXE("Une séance, conservée, a :\n    une date (date),\n    une heure (heure),\n    une durée (nombre entier).\n"
         "La grille vaut « ».\nL'écran x montre :\n"
         "    la liste des séances conservées, avec la date, l'heure et la durée, en agenda selon la grille.\n"
         "Quand on déplace une séance dans l'écran x :\n    La date de la séance devient la date d'arrivée de l'écran.\n"
         "Quand on choisit un créneau dans l'écran x :\n    Afficher l'heure d'arrivée de l'écran.\n");   /* 2.74, 2.75 */
    COMP("Une séance, conservée, a :\n    une date (date),\n    une heure (heure),\n    une durée (nombre entier).\n"
         "La grille vaut « ».\nL'écran x montre :\n"
         "    la liste des séances conservées, avec la date, l'heure et la durée, en agenda selon la grille.\n"
         "Quand on déplace une séance dans l'écran x :\n    La date de la séance devient la date d'arrivée de l'écran.\n",
         "_classe _une séance _conservé\n    _une date (date)\n    _une heure (heure)\n    _une durée (nombre_entier)\n_fin\n"
         "_la grille << « »\n_écran x\n    _liste séance _conservé _avec date ; heure ; durée _agenda grille\n_fin\n"
         "_quand _déplace _une séance _dans x\n    séance.date << _écran.date_d'arrivée\n_fin\n");
    FIXE("Un passage, conservé, a :\n    un jour (date),\n    une heure (heure).\nL'écran x montre :\n"
         "    la liste des passages conservés, par jour décroissant puis heure décroissant.\n");   /* 2.73 */
    FIXE("L'écran x montre :\n    un bouton « Supprimer », destructif, à confirmer par « Supprimer ? ».\n"
         "Quand on clique sur « Supprimer » dans l'écran x :\n    Fermer l'écran.\n");   /* 2.72 */
    COMP("L'écran x montre :\n    un bouton « Supprimer », destructif.\nQuand on clique sur « Supprimer » dans l'écran x :\n    Fermer l'écran.\n",
         "_écran x\n    _bouton « Supprimer » _destructif\n_fin\n_quand _clique « Supprimer » _dans x\n    _fermer\n_fin\n");
    FIXE("Une séance, conservée, a :\n    une heure (heure),\n    un prix (nombre).\nL'écran x montre :\n"
         "    la liste des séances conservées, par heure décroissant, avec l'heure et le prix, en cartes.\n");   /* 2.19 */
    FIXE("Une séance, conservée, a :\n    une date (date),\n    une heure (heure).\nL'écran x montre :\n"
         "    la liste des séances conservées, par date puis heure, avec la date et l'heure.\n");   /* 2.66 */
    FIXE("Une séance, conservée, a :\n    une date (date),\n    une heure (heure).\nL'écran x montre :\n"
         "    la liste des séances conservées, par date décroissant puis heure.\n");   /* 2.66 */
    COMP("Une séance, conservée, a : une date (date), une heure (heure).\nL'écran x montre : la liste des séances conservées, par date puis heure.",
         "_classe _une séance _conservé\n    _une date (date)\n    _une heure (heure)\n_fin\n"
         "_écran x\n    _liste séance _conservé _par date _puis heure\n_fin\n");   /* 2.66 */
    /* « suivi » après « de » est un mot de nom ; l'opérateur « suivi de » reste (§ 4.4) */
    FIXE("Un soin, conservé, a :\n    un tarif de suivi (nombre).\nLe s vaut un nouveau soin :\n    Le tarif de suivi vaut 70.\n"
         "Afficher le tarif de suivi du s suivi de « CHF ».\n");
    COMP("Une tâche, conservée, a : un état (« a » ou « b »).",
         "_classe _une tâche _conservé\n    _un état (« a » ; « b »)\n_fin\n");
    COMP("Le nom vaut « a ».\nAfficher nom ne commence pas par « b ».", "_le nom << « a »\n_afficher _non (_nu nom _commence « b »)\n");
    FIXE("Un membre, conservé, a : un nom (texte), une cotisation (nombre).\nAfficher la moyenne des cotisations des membres conservés puis la plus grande cotisation des membres conservés.\n"
         "Afficher nom du membre conservé à la plus petite cotisation dont le nom est « a ».\n");
    FIXE("Le x vaut 0.\nTant que vrai :\n    Le x devient x + 1.\n    Si x = 3, sortir de la boucle.\n"
         "Répéter 2 fois, passer au tour suivant.");

    /* --- Forme compacte (§ 11) --- */
    COMP("Remarque : exemple\nLe prix unitaire vaut 12,50.\nLa quantité vaut 3.\nL'addition vaut 0.\n"
         "L'addition devient prix unitaire × quantité.\nAfficher « Total : » puis l'addition.",
         "# exemple\n_le prix_unitaire << 12,50\n_la quantité << 3\n_l'addition << 0\n"
         "addition << _nu prix_unitaire × _nu quantité\n_afficher « Total : » ; addition\n");
    COMP("Le total vaut 120.\nSi le total est supérieur à 100 :\n    Le total devient 1.\n"
         "Sinon si total ≥ 50, le total devient 2.\nSinon :\n    Le total devient 3.",
         "_le total << 120\n_si total > 100 _alors\n    total << 1\n_sinon_si _nu total ≥ 50 _alors _court\n"
         "    total << 2\n_sinon\n    total << 3\n_fin\n");
    COMP("Le x vaut 1.\nAfficher x n'est pas nul et (x est positif ou faux) puis x est différent de 2.",
         "_le x << 1\n_afficher _non (_nu x _nul) _et (_nu x _positif _ou _faux) ; _nu x ≠ 2\n");
    COMP("Le [frais de port et d'emballage] vaut 12.", "_le frais_de_port_et_d'emballage << 12\n");
    COMP("La moyenne d'un premier nombre et d'une seconde valeur vaut (premier nombre + seconde valeur) ÷ 2.\n"
         "Afficher la moyenne de 4 et de (1 + 1).",
         "_calcul _la moyenne(_un premier_nombre ; _une seconde_valeur) << (premier_nombre + seconde_valeur) ÷ 2\n"
         "_afficher moyenne(4 ; 1 + 1)\n");
    COMP("Le total vaut 0.\nPour ajouter un montant :\n    Le total devient total + montant.\nAjouter 5.\n"
         "Pour saluer :\n    Afficher 1.\nSaluer.",
         "_le total << 0\n_action ajouter(_un montant)\n    total << _nu total + montant\n_fin\najouter(5)\n"
         "_action saluer()\n    _afficher 1\n_fin\nsaluer()\n");
    /* initiale accentuée d'une action : capitale en tête de phrase, minuscule après la virgule */
    LITT("Pour étiqueter :\n    Afficher 1.\nétiqueter.\nSi vrai, Étiqueter.\nPour œuvrer :\n    Afficher 2.\nŒuvrer.",
         "Pour étiqueter :\n    Afficher 1.\nÉtiqueter.\nSi vrai, étiqueter.\nPour œuvrer :\n    Afficher 2.\nŒuvrer.\n");
    /* écrans (§ 22) : forme canonique et forme compacte */
    {
        const char *ecr = "Un compositeur, conservé, a :\n    un nom (texte), unique.\n"
                          "L'écran des compositeurs, « Nos compositeurs », montre :\n    le texte « Bonjour »,\n"
                          "    la liste des compositeurs conservés dont le nom ≠ « X », par nom décroissant,\n"
                          "    un bouton « Fermer ».\n"
                          "Quand on choisit un compositeur dans l'écran des compositeurs :\n    Afficher nom du compositeur.\n"
                          "Quand on clique sur « Fermer » dans l'écran des compositeurs :\n    Fermer l'écran.\n"
                          "Ouvrir l'écran des compositeurs.\n";
        FIXE(ecr);
        COMP(ecr, "_classe _un compositeur _conservé\n    _un nom (texte) _unique\n_fin\n"
                  "_écran des_compositeurs « Nos compositeurs »\n    _texte « Bonjour »\n"
                  "    _liste compositeur _conservé _dont nom ≠ « X » _par nom _décroissant\n    _bouton « Fermer »\n_fin\n"
                  "_quand _choisit _un compositeur _dans des_compositeurs\n    _afficher compositeur.nom\n_fin\n"
                  "_quand _clique « Fermer » _dans des_compositeurs\n    _fermer\n_fin\n"
                  "_ouvrir des_compositeurs\n");
        /* A3-b : zones, « de l'écran », changement, ouverture, fermeture */
        const char *zones = "Un compositeur, conservé, a :\n    un nom (texte), unique,\n    un pays (texte).\n"
                            "L'écran de recherche montre :\n    un pays (texte), « Suisse » au départ,\n"
                            "    une ville (texte), facultative,\n    un âge (nombre), -3 au départ,\n"
                            "    la liste des compositeurs conservés dont le pays est le pays de l'écran, par nom,\n"
                            "    un bouton « Supprimer ».\n"
                            "Quand on ouvre l'écran de recherche :\n    Le pays de l'écran devient « France ».\n"
                            "Quand on change la ville dans l'écran de recherche :\n    Afficher la ville de l'écran.\n"
                            "Quand on clique sur « Supprimer » dans l'écran de recherche :\n"
                            "    Si le compositeur choisi de l'écran est présent, supprimer le compositeur choisi de l'écran.\n"
                            "Quand on ferme l'écran de recherche :\n    Afficher « fermé ».\n"
                            "Ouvrir l'écran de recherche.\n";
        FIXE(zones);
        /* A3-c : la fiche, et un écran ouvert depuis un événement */
        const char *fiche = "Un compositeur, conservé, a :\n    un nom (texte), unique.\n"
                            "L'écran d'aide montre :\n    un bouton « OK ».\n"
                            "Quand on clique sur « OK » dans l'écran d'aide :\n    Fermer l'écran.\n"
                            "L'écran des compositeurs montre :\n    la liste des compositeurs conservés,\n"
                            "    un bouton « Aide ».\n"
                            "Quand on choisit un compositeur dans l'écran des compositeurs :\n    Ouvrir la fiche du compositeur.\n"
                            "Quand on clique sur « Aide » dans l'écran des compositeurs :\n    Ouvrir l'écran d'aide.\n"
                            "Ouvrir l'écran des compositeurs.\n";
        FIXE(fiche);
        /* A3-d : blocs et colonnes choisies */
        const char *blocs = "Un compositeur, conservé, a :\n    un nom (texte), unique,\n    une date de naissance (date), facultative.\n"
                            "Une œuvre, conservée, a :\n    un titre (texte), unique,\n    un compositeur (compositeur).\n"
                            "L'écran des œuvres, « Catalogue », montre :\n    côte à côte :\n"
                            "        la liste des compositeurs conservés, par nom,\n        l'un sous l'autre :\n"
                            "            la liste des œuvres conservées, par titre, avec le titre et la date de naissance du compositeur,\n"
                            "            le texte « Double-clic : la fiche »,\n    un bouton « Fermer ».\n"
                            "Quand on clique sur « Fermer » dans l'écran des œuvres :\n    Fermer l'écran.\n"
                            "Ouvrir l'écran des œuvres.\n";
        FIXE(blocs);

        COMP("Un point a : un x.\nLe p vaut un nouveau point.\nOuvrir la fiche de p.\n",
             "_classe _un point\n    _un x\n_fin\n_le p << _nouveau point\n_ouvrir _fiche _nu p\n");

        COMP(zones, "_classe _un compositeur _conservé\n    _un nom (texte) _unique\n    _un pays (texte)\n_fin\n"
                    "_écran de_recherche\n    _un pays (texte) _départ « Suisse »\n    _une ville (texte) _facultatif\n"
                    "    _un âge (nombre) _départ −3\n"
                    "    _liste compositeur _conservé _dont pays _est _écran.pays _par nom\n    _bouton « Supprimer »\n_fin\n"
                    "_quand _ouvre de_recherche\n    _écran.pays << « France »\n_fin\n"
                    "_quand _change ville _dans de_recherche\n    _afficher _écran.ville\n_fin\n"
                    "_quand _clique « Supprimer » _dans de_recherche\n    _si _écran.compositeur_choisi _présent _alors _court\n"
                    "        _supprimer _écran.compositeur_choisi\n    _fin\n_fin\n"
                    "_quand _ferme de_recherche\n    _afficher « fermé »\n_fin\n_ouvrir de_recherche\n");
        FIXE("L'écran d'accueil montre :\n    un bouton « OK ».\nQuand on clique sur « OK » dans l'écran d'accueil :\n"
             "    Fermer l'écran.\nOuvrir l'écran d'accueil.\n");
    }
    COMP("La valeur absolue d'un nombre :\n    Si nombre est négatif, rendre −nombre.\n    Rendre nombre.",
         "_calcul _la valeur_absolue(_un nombre)\n    _si nombre _négatif _alors\n        _rendre −nombre\n"
         "    _fin\n    _rendre nombre\n_fin\n");
    COMP("Le x vaut 3.\nTant que x > 0, le x devient x − 1.\nRépéter 2 fois :\n    Sortir de la boucle.\n"
         "Pour chaque i de 1 à 9 par pas de 2, passer au tour suivant.",
         "_le x << 3\n_tant_que _nu x > 0\n    x << _nu x − 1\n_fin\n_répéter 2 _fois\n    _sortir\n_fin\n"
         "_pour_chaque i _de 1 _à 9 _pas 2\n    _passer\n_fin\n");
    COMP("Le x vaut 1.\nSelon x :\n    Cas 1 ou de 2 à 3, afficher 1.\n    Cas supérieur ou égal à 10 ou négatif :\n"
         "        Afficher 2.\n    Autrement, afficher 3.",
         "_le x << 1\n_selon _nu x\n    _cas 1 _ou _de 2 _à 3\n        _afficher 1\n    _cas ≥ 10 _ou _négatif\n"
         "        _afficher 2\n    _autrement\n        _afficher 3\n_fin\n");

    /* --- Objets (§ 13) --- */
    LITT("Un client a : un nom, un solde.\nLe c vaut un nouveau client :\n  Le nom vaut « Dupont ».\n"
         "Le solde du c devient 3.\nAfficher le nom du c.",
         "Un client a :\n    un nom,\n    un solde.\nLe c vaut un nouveau client :\n    Le nom vaut « Dupont ».\n"
         "Le solde du c devient 3.\nAfficher le nom du c.\n");
    COMP("Une facture a : un montant, une date.\nLa f vaut une nouvelle facture :\n    Le montant vaut 3.\n"
         "Le montant de la f devient montant de la f × 2.\nAfficher la f.",
         "_classe _une facture\n    _un montant\n    _une date\n_fin\n_la f << _nouveau facture _avec\n"
         "    montant << 3\n_fin\nf.montant << f.montant × 2\n_afficher f\n");

    LITT("Une personne a : un nom.\nUn membre est une personne. Un membre a : une licence.",
         "Une personne a :\n    un nom.\nUn membre est une personne.\nUn membre a :\n    une licence.\n");
    COMP("Une personne a : un nom.\nUn membre est une personne.\nUn invité est une personne.\nUn invité a : un hôte.",
         "_classe _une personne\n    _un nom\n_fin\n_classe _un membre _est _une personne\n_fin\n"
         "_classe _un invité _est _une personne\n    _un hôte\n_fin\n");

    /* --- Dates (§ 14) --- */
    LITT("Le jour vaut 1.3.2026 + 30.\nSi aujourd'hui > jour, afficher 21.9.2026.",
         "Le jour vaut 01.03.2026 + 30.\nSi aujourd'hui > jour, afficher 21.09.2026.\n");
    COMP("Le jour vaut 1.3.2026.\nSi aujourd'hui > jour, afficher jour + 1.",
         "_le jour << 01.03.2026\n_si _aujourd'hui > _nu jour _alors\n    _afficher _nu jour + 1\n_fin\n");

    /* --- Fichiers (§ 15) --- */
    LITT("La photo vaut le fichier « a.jpg ».\nAfficher la taille du fichier « b.png ».\nEnregistrer la photo dans « c.jpg ».",
         "La photo vaut le fichier « a.jpg ».\nAfficher la taille du fichier « b.png ».\nEnregistrer la photo dans « c.jpg ».\n");
    COMP("La photo vaut le fichier « a.jpg ».\nAfficher la taille du fichier « b.png » puis nom de fichier de photo.\n"
         "Enregistrer la photo dans « c.jpg ».",
         "_la photo << _fichier « a.jpg »\n_afficher (_fichier « b.png »).taille ; _nu photo.nom_de_fichier\n"
         "_enregistrer photo _dans « c.jpg »\n");

    /* --- Entités (§ 16.1) --- */
    LITT("Un cheval (chevaux), conservé, a : un nom (texte), un actif (vrai ou faux), une licence (texte), unique.\n"
         "Une facture, conservée, a : un cheval (cheval).\nUn poney, conservé, est un cheval. Un poney a : une taille (nombre).",
         "Un cheval (chevaux), conservé, a :\n    un nom (texte),\n    un actif (vrai ou faux),\n"
         "    une licence (texte), unique.\nUne facture, conservée, a :\n    un cheval (cheval).\n"
         "Un poney, conservé, est un cheval.\nUn poney a :\n    une taille (nombre).\n");
    COMP("Un cheval (chevaux), conservé, a : un nom (texte), un âge (nombre entier), une licence (texte), unique.\n"
         "Un poney, conservé, est un cheval.",
         "_classe _un cheval (chevaux) _conservé\n    _un nom (texte)\n    _un âge (nombre_entier)\n"
         "    _une licence (texte) _unique\n_fin\n_classe _un poney _conservé _est _un cheval\n_fin\n");

    LITT("Un client, conservé, a : un nom (texte).\nLe c vaut un nouveau client.\nConserver le c.\nSupprimer c.",
         "Un client, conservé, a :\n    un nom (texte).\nLe c vaut un nouveau client.\nConserver le c.\nSupprimer c.\n");
    COMP("Un client, conservé, a : un nom (texte).\nLe c vaut un nouveau client.\nConserver le c.\nSupprimer c.",
         "_classe _un client _conservé\n    _un nom (texte)\n_fin\n_le c << _nouveau client\n_conserver c\n_supprimer _nu c\n");

    /* --- Retrouver (§ 16.4) --- */
    LITT("Une facture, conservée, a : un montant (nombre), un payé (vrai ou faux).\n"
         "Pour chaque facture conservée dont le montant > 100 et le payé est faux, par montant décroissant :\n"
         "  Afficher facture.\nLa f vaut la facture conservée dont le montant est 3.\n"
         "Afficher le nombre de factures conservées dont montant n'est pas nul.",
         "Une facture, conservée, a :\n    un montant (nombre),\n    un payé (vrai ou faux).\n"
         "Pour chaque facture conservée dont le montant > 100 et le payé est faux, par montant décroissant :\n"
         "    Afficher facture.\nLa f vaut la facture conservée dont le montant est 3.\n"
         "Afficher le nombre de factures conservées dont le montant n'est pas nul.\n");
    COMP("Une facture, conservée, a : un montant (nombre).\nUn avoir (avoirs), conservé, a : un motif (texte).\n"
         "Pour chaque facture conservée dont le montant est positif, par montant, afficher facture.\n"
         "L'a vaut l'avoir conservé dont le motif est « x ».\nAfficher le nombre d'avoirs conservés.",
         "_classe _une facture _conservé\n    _un montant (nombre)\n_fin\n_classe _un avoir (avoirs) _conservé\n"
         "    _un motif (texte)\n_fin\n_pour_chaque facture _conservé _dont montant _positif _par montant\n"
         "    _afficher facture\n_fin\n_l'a << _l'avoir _conservé _dont motif _est « x »\n"
         "_afficher _nombre_de avoir _conservé\n");

    COMP("Un client, conservé, a : un pays (texte), « Suisse » au départ, un code (nombre), unique, −1 au départ, "
         "un actif (vrai ou faux), vrai au départ.",
         "_classe _un client _conservé\n    _un pays (texte) _départ « Suisse »\n    _un code (nombre) _unique _départ −1\n"
         "    _un actif (vrai_ou_faux) _départ _vrai\n_fin\n");

    /* --- Champs facultatifs (§ 16.9) --- */
    LITT("Une p, conservée, a : une date (date), facultative, un nom (texte), unique, facultatif.\nLa x vaut une nouvelle p :\n"
         "    La date vaut absente.\nSi la date de x est présente, afficher 1.",
         "Une p, conservée, a :\n    une date (date), facultative,\n    un nom (texte), unique, facultatif.\n"
         "La x vaut une nouvelle p :\n    La date vaut absente.\nSi la date de x est présente, afficher 1.\n");
    /* états des éléments d'écran (§ 22.6) : ordre canonique, accord de « active », forme compacte */
    LITT("L'écran x montre :\n    une note (texte), active si vrai, sur plusieurs lignes, facultative,\n"
         "    un bouton « B », visible si faux, actif si vrai.\nQuand on clique sur « B » dans l'écran x :\n    Fermer l'écran.",
         "L'écran x montre :\n    une note (texte), facultative, sur plusieurs lignes, active si vrai,\n"
         "    un bouton « B », actif si vrai, visible si faux.\nQuand on clique sur « B » dans l'écran x :\n    Fermer l'écran.\n");
    COMP("L'écran x montre :\n    un total (nombre), 0 au départ, en lecture seule,\n    le texte « T », visible si vrai.",
         "_écran x\n    _un total (nombre) _départ 0 _lecture_seule\n    _texte « T » _visible_si _vrai\n_fin\n");
    FIXE("L'écran x montre :\n    une note (texte), sur plusieurs lignes, active si vrai,\n    le texte « T », visible si faux.");
    /* groupe titré et valeurs permises d'une zone (§ 22.7), dans les deux formes */
    COMP("L'écran x montre :\n    le groupe « Statut » :\n        un état (« a », « b » ou « c »), « a » au départ,\n    le texte « t ».",
         "_écran x\n    _groupe « Statut »\n        _un état (« a » ; « b » ; « c ») _départ « a »\n    _fin\n    _texte « t »\n_fin\n");
    FIXE("L'écran x montre :\n    le groupe « Statut » :\n        un état (« a », « b » ou « c »), « a » au départ,\n    le texte « t ».");
    /* courriel, téléphone, adresse web (§ 16.1) : dans une entité et un écran, les deux formes */
    FIXE("Un contact, conservé, a :\n    un courriel (courriel), unique,\n    un portable (téléphone),\n    un site (adresse web).\n"
         "L'écran x montre :\n    un courriel (courriel),\n    un site (adresse web).");
    COMP("L'écran x montre :\n    un site (adresse web),\n    le texte « t ».", "_écran x\n    _un site (adresse_web)\n    _texte « t »\n_fin\n");
    /* la transcription d'une zone (§ 15.8) : les deux formes */
    FIXE("L'écran x montre :\n    un mémo (son),\n    une transcription (texte), sur plusieurs lignes, facultative, transcrite du mémo.");
    COMP("L'écran x montre :\n    un mémo (son),\n    une note (texte), transcrite du mémo.",
         "_écran x\n    _un mémo (son)\n    _une note (texte) _transcrit mémo\n_fin\n");
    /* la transcription (§ 15.8) : accordée, contractée ; les deux formes */
    FIXE("Une visite, conservée, a :\n    un mémo (son),\n    une note (texte), transcrite du mémo,\n"
         "    un enregistrement (son),\n    un résumé (texte), facultatif, transcrit de l'enregistrement.");
    COMP("Une visite, conservée, a :\n    un mémo (son),\n    une note (texte), transcrite du mémo.",
         "_classe _une visite _conservé\n    _un mémo (son)\n    _une note (texte) _transcrit mémo\n_fin\n");
    /* les rapports (§ 15.6) : titre, totaux ; les deux formes */
    FIXE("Un membre, conservé, a :\n    un nom (texte),\n    une cotisation (nombre),\n    un don (nombre).\n"
         "Exporter les membres conservés, par nom, avec le nom, la cotisation et le don, avec le titre « Cotisations », "
         "avec le total de la cotisation et du don, dans « m.pdf ».");
    COMP("Un membre, conservé, a :\n    un nom (texte),\n    une cotisation (nombre).\n"
         "Exporter les membres conservés, avec le nom et la cotisation, avec le titre « C », avec le total de la cotisation, dans « m.pdf ».",
         "_classe _un membre _conservé\n    _un nom (texte)\n    _une cotisation (nombre)\n_fin\n"
         "_exporter membre _conservé _avec nom ; cotisation _titre « C » _total cotisation _dans « m.pdf »\n");
    FIXE("Un membre, conservé, a :\n    une cotisation (nombre).\nExporter les membres conservés, avec le titre « Tous », dans « m.html ».");
    /* les dates (§ 14.8, § 14.6) : parties, toutes lettres, jours ouvrables ; les deux formes */
    FIXE("Le d vaut 16.10.2026.\nAfficher le jour de la semaine de d puis le mois de d.\nAfficher d en toutes lettres.\n"
         "Afficher le nombre de jours ouvrables entre d et (d + 10).");
    COMP("Le d vaut 16.10.2026.\nAfficher le nombre de jours ouvrables entre d et d.\nAfficher d en toutes lettres.",
         "_le d << 16.10.2026\n_afficher _écart_ouvrables(_nu d ; _nu d)\n_afficher _nu d _en_toutes_lettres\n");
    FIXE("Une tâche, conservée, a :\n    une échéance (date), facultative.\n"
         "L'écran x montre :\n    le graphique des tâches conservées, par mois de l'échéance.");
    /* la période se garde au formatage : un point fixe ne le voyait pas, elle disparaissait dès la première fois */
    LITT("Une tâche, conservée, a :\n    une échéance (date),\n    un départ (date),\n    une date de fin (date).\n"
         "L'écran x montre :\n    le graphique des tâches conservées, par mois de l'échéance,\n"
         "    le graphique des tâches conservées, par semaine du départ, en secteurs,\n"
         "    le graphique des tâches conservées, par année de la date de fin.",
         "Une tâche, conservée, a :\n    une échéance (date),\n    un départ (date),\n    une date de fin (date).\n"
         "L'écran x montre :\n    le graphique des tâches conservées, par mois de l'échéance,\n"
         "    le graphique des tâches conservées, par semaine du départ, en secteurs,\n"
         "    le graphique des tâches conservées, par année de la date de fin.\n");
    COMP("Une tâche, conservée, a :\n    une échéance (date).\nL'écran x montre :\n    le graphique des tâches conservées, par semaine de l'échéance.",
         "_classe _une tâche _conservé\n    _une échéance (date)\n_fin\n_écran x\n    _graphique tâche _conservé _par _semaine échéance\n_fin\n");
    /* les mots de passe (§ 16.1) : le type, « correspond au », les deux formes */
    FIXE("Un membre, conservé, a :\n    un nom (texte), unique,\n    un code (mot de passe).\n"
         "Pour chaque membre conservé :\n    Si « x » correspond au code du membre, afficher « ok ».");
    COMP("Le c vaut « x ».\nSi « x » correspond à c, afficher 1.", "_le c << « x »\n_si « x » _correspond _nu c _alors\n    _afficher 1\n_fin\n");
    /* les étiquettes (§ 16.15) : une couleur par valeur permise, certaines sans ; les deux formes */
    FIXE("Une cotisation, conservée, a :\n    un état (« payée » en vert, « en retard » en rouge, « en attente » ou « annulée » en gris).");
    COMP("Une cotisation, conservée, a :\n    un état (« payée » en vert ou « annulée »).",
         "_classe _une cotisation _conservé\n    _un état (« payée » _vert ; « annulée »)\n_fin\n");
    /* l'unité (§ 22.6) : derrière par défaut, devant sur demande ; les deux formes */
    FIXE("L'écran x montre :\n    une remise (nombre), de 0 à 100, avec l'unité « % »,\n    un montant (nombre), avec l'unité « CHF » devant.");
    COMP("L'écran x montre :\n    un montant (nombre), avec l'unité « CHF » devant,\n    le texte « t ».",
         "_écran x\n    _un montant (nombre) _unité « CHF » _devant\n    _texte « t »\n_fin\n");
    /* le masque (§ 22.6) : accordé au genre, les deux formes */
    FIXE("L'écran x montre :\n    un code (texte), masqué,\n    une clé (texte), au moins 8 caractères, masquée.");
    COMP("L'écran x montre :\n    une clé (texte), masquée,\n    le texte « t ».",
         "_écran x\n    _une clé (texte) _masqué\n    _texte « t »\n_fin\n");
    /* les bornes (§ 22.6) : les deux formes ; « de 4 caractères » pour deux bornes égales d'un texte */
    FIXE("L'écran x montre :\n    une quantité (nombre), de 1 à 99,\n    une remise (nombre), au moins −3,5, au plus 50,\n"
         "    un code (texte), de 4 caractères,\n    un nom (texte), de 2 à 30 caractères,\n    un mot (texte), au plus 200 caractères.");
    COMP("L'écran x montre :\n    une quantité (nombre), de 1 à 99,\n    un code (texte), de 4 caractères.",
         "_écran x\n    _une quantité (nombre) _min 1 _max 99\n    _un code (texte) _min 4 _max 4\n_fin\n");
    /* la recherche (§ 22.6) : les deux formes */
    FIXE("Un membre, conservé, a :\n    un nom (texte), unique.\n" "L'écran x montre :\n    un membre (membre), avec recherche,\n    le texte « t ».");
    COMP("Un membre, conservé, a :\n    un nom (texte), unique.\n" "L'écran x montre :\n    un membre (membre), avec recherche,\n    le texte « t ».",
         "_classe _un membre _conservé\n    _un nom (texte) _unique\n_fin\n_écran x\n    _un membre (membre) _recherche\n    _texte « t »\n_fin\n");
    /* l'indication (§ 22.6) : les deux formes ; ses lettres ne se prennent pas pour des options */
    FIXE("L'écran x montre :\n    un code (texte), facultatif, avec l'indication « 4 chiffres, sans espace »,\n    le texte « t ».");
    COMP("L'écran x montre :\n    un code (texte), avec l'indication « mois »,\n    le texte « t ».",
         "_écran x\n    _un code (texte) _indication « mois »\n    _texte « t »\n_fin\n");
    /* la taille du titre (§ 22.5) : avec et sans titre donné, les deux formes */
    FIXE("L'écran de recherche, « Recherche » en grand, montre :\n    le texte « t ».");
    FIXE("L'écran de recherche, en petit, montre :\n    le texte « t ».");
    COMP("L'écran x, « Bonjour » en grand, montre :\n    le texte « t ».", "_écran x « Bonjour » _en_grand\n    _texte « t »\n_fin\n");
    /* choix multiples (§ 22.1) : les deux formes */
    FIXE("Un genre, conservé, a :\n    un nom (texte), unique.\n" "L'écran x montre :\n    des genres (genre), visible si vrai,\n    le texte « t ».");
    COMP("Un genre, conservé, a :\n    un nom (texte), unique.\n" "L'écran x montre :\n    des genres (genre),\n    le texte « t ».",
         "_classe _un genre _conservé\n    _un nom (texte) _unique\n_fin\n_écran x\n    _des genres (genre)\n    _texte « t »\n_fin\n");
    /* interrupteur (§ 22.6) : les deux formes */
    COMP("L'écran x montre :\n    un actif (vrai ou faux), en interrupteur,\n    le texte « t ».",
         "_écran x\n    _un actif (vrai_ou_faux) _interrupteur\n    _texte « t »\n_fin\n");
    FIXE("L'écran x montre :\n    un actif (vrai ou faux), faux au départ, en interrupteur, visible si vrai,\n    le texte « t ».");
    /* le curseur (3.141) : après les bornes ; le pas, s'il est dit */
    FIXE("L'écran x montre :\n    une valeur (nombre), 0 au départ, de −0,6 à 0,6, en curseur, par 0,05, avec l'indication « i »,\n"
         "    une note (nombre entier), de 1 à 6, en curseur.");
    COMP("L'écran x montre :\n    une valeur (nombre), de −1 à 1, en curseur, par 0,05.",
         "_écran x\n    _une valeur (nombre) _min −1 _max 1 _curseur _pas 0,05\n_fin\n");
    LITT("L'écran x montre :\n    une valeur (nombre), de −1 à 1, en curseur, par 0,050.",
         "L'écran x montre :\n    une valeur (nombre), de −1 à 1, en curseur, par 0,05.\n");
    /* menu (§ 22.12) : les deux formes */
    FIXE("L'écran x montre :\n    le menu « Membres » :\n        un bouton « Nouveau membre »,\n        un bouton « Liste »,\n"
         "    le texte « t ».\nQuand on clique sur « Nouveau membre » dans l'écran x :\n    Fermer l'écran.\n"
         "Quand on clique sur « Liste » dans l'écran x :\n    Fermer l'écran.");
    COMP("L'écran x montre :\n    le menu « M » :\n        un bouton « B »,\n    le texte « t ».\n"
         "Quand on clique sur « B » dans l'écran x :\n    Fermer l'écran.",
         "_écran x\n    _menu « M »\n        _bouton « B »\n    _fin\n    _texte « t »\n_fin\n_quand _clique « B » _dans x\n    _fermer\n_fin\n");
    /* graphique (§ 22.11) : les deux formes, la clé sans article, « du montant » recontracté */
    FIXE("Un état, conservé, a :\n    un nom (texte), unique.\nUne catégorie, conservée, a :\n    un nom (texte), unique.\n"
      "Un membre, conservé, a :\n    un nom (texte),\n    une catégorie (catégorie).\n"
      "Une cotisation, conservée, a :\n    un membre (membre),\n    un montant (nombre).\n"
      "Une tâche, conservée, a :\n    un titre (texte),\n    un état (état), facultatif.\n"
         "L'écran x montre :\n    le graphique des tâches conservées, par état,\n"
         "    le graphique des cotisations conservées, par catégorie du membre, avec la somme du montant, en secteurs.");
    COMP("Une tâche, conservée, a :\n    un titre (texte),\n    un état (texte).\nL'écran x montre :\n    le graphique des tâches conservées, par état.",
         "_classe _une tâche _conservé\n    _un titre (texte)\n    _un état (texte)\n_fin\n_écran x\n    _graphique tâche _conservé _par état\n_fin\n");
    /* image calculée (§ 22.8) : la contraction « du », la forme compacte */
    FIXE("Un compositeur, conservé, a :\n    un nom (texte),\n    un portrait (image), facultatif.\n"
         "L'écran x montre :\n    la liste des compositeurs conservés,\n"
         "    l'image du portrait du compositeur choisi de l'écran, visible si le compositeur choisi de l'écran est présent.");
    COMP("L'écran x montre :\n    l'image du fichier « exemples/pixel.png »,\n    le texte « t ».",
         "_écran x\n    _image_de _fichier « exemples/pixel.png »\n    _texte « t »\n_fin\n");
    /* position libre (§ 22.9) : la place après les options, avant les conditions ; la liste après ses colonnes */
    LITT("L'écran x montre :\n    en position libre :\n        une note (texte), visible si vrai, haute de 40, à 8 de la gauche et 4 du haut,"
         " en lecture seule, large de 120,\n    le texte « t ».",
         "L'écran x montre :\n    en position libre :\n        une note (texte), en lecture seule, à 8 de la gauche et 4 du haut,"
         " large de 120, haute de 40, visible si vrai,\n    le texte « t ».\n");
    COMP("Une p, conservée, a :\n    un nom (texte).\nL'écran x montre :\n    en position libre :\n"
         "        la liste des ps conservées, par nom, à 0 de la gauche et 0 du haut, large de 300,\n"
         "        un bouton « B », à 310 de la gauche et 0 du haut,\n    le texte « t ».\n"
         "Quand on clique sur « B » dans l'écran x :\n    Fermer l'écran.",
         "_classe _une p _conservé\n    _un nom (texte)\n_fin\n_écran x\n    _position_libre\n"
         "        _liste p _conservé _par nom _place 0 0 _largeur 300\n        _bouton « B » _place 310 0\n    _fin\n"
         "    _texte « t »\n_fin\n_quand _clique « B » _dans x\n    _fermer\n_fin\n");
    FIXE("L'écran x montre :\n    en position libre :\n        l'image « exemples/pixel.png », à 0 de la gauche et 0 du haut, haute de 80,\n"
         "        un bouton « B », à 0 de la gauche et 90 du haut, haut de 30,\n    le texte « t ».\n"
         "Quand on clique sur « B » dans l'écran x :\n    Fermer l'écran.");
    COMP("L'écran x montre :\n    en position libre :\n        le groupe « G », à 8 de la gauche et 0 du haut, large de 200 :\n"
         "            le texte « a »,\n    le texte « t ».",
         "_écran x\n    _position_libre\n        _groupe « G » _place 8 0 _largeur 200\n            _texte « a »\n        _fin\n"
         "    _fin\n    _texte « t »\n_fin\n");
    COMP("L'écran x montre :\n    les onglets :\n        l'onglet « A » :\n            le texte « a »,\n"
         "        l'onglet « B » :\n            le texte « b »,\n    le texte « t ».",
         "_écran x\n    _onglets\n        _onglet « A »\n            _texte « a »\n        _fin\n        _onglet « B »\n"
         "            _texte « b »\n        _fin\n    _fin\n    _texte « t »\n_fin\n");
    FIXE("L'écran x montre :\n    en position libre :\n        les onglets, à 8 de la gauche et 0 du haut, large de 400 :\n"
         "            l'onglet « A » :\n                le texte « a »,\n    le texte « t ».");
    FIXE("L'écran x montre :\n    en position libre :\n        côte à côte, à 0 de la gauche et 90 du haut, haut de 40 :\n"
         "            le texte « c »,\n            le texte « d »,\n    le texte « t ».");
    COMP("L'écran x montre :\n    l'image « exemples/pixel.png », visible si vrai,\n    le texte « t ».",
         "_écran x\n    _image « exemples/pixel.png » _visible_si _vrai\n    _texte « t »\n_fin\n");
    FIXE("L'écran x montre :\n    l'image « exemples/pixel.png », visible si vrai,\n    le texte « t ».");
    /* une condition cite une zone écrite plus bas : l'accord suit son genre */
    LITT("L'écran x montre :\n    le texte « T », visible si la remarque de l'écran est présente,\n    une remarque (texte), facultative.",
         "L'écran x montre :\n    le texte « T », visible si la remarque de l'écran est présente,\n    une remarque (texte), facultative.\n");
    /* une colonne de tableau est féminine : « est présente » (§ 15.5) */
    LITT("Pour chaque rangée du tableau « o.csv » :\n    Si la colonne « Année » de la rangée est présente, afficher 1.",
         "Pour chaque rangée du tableau « o.csv » :\n    Si la colonne « Année » de la rangée est présente, afficher 1.\n");
    COMP("Une p, conservée, a : une date (date), facultative.\nLa x vaut une nouvelle p :\n    La date vaut absente.\n"
         "Si la date de x est présente, afficher 1.",
         "_classe _une p _conservé\n    _une date (date) _facultatif\n_fin\n_la x << _nouveau p _avec\n    date << _absente\n"
         "_fin\n_si _nu x.date _présent _alors\n    _afficher 1\n_fin\n");

    /* --- Relations inverses (§ 16.10) --- */
    LITT("Une personne, conservée, a : un nom (texte).\nUne chanson, conservée, a : un titre (texte), "
         "un auteur (personne).\nLa p vaut la personne conservée dont le nom est « a ».\n"
         "Pour chaque chanson de p, afficher chanson.\nAfficher le nombre de chansons conservées dont p n'est pas l'auteur.",
         "Une personne, conservée, a :\n    un nom (texte).\nUne chanson, conservée, a :\n    un titre (texte),\n"
         "    un auteur (personne).\nLa p vaut la personne conservée dont le nom est « a ».\n"
         "Pour chaque chanson de p, afficher chanson.\nAfficher le nombre de chansons conservées dont p n'est pas l'auteur.\n");
    COMP("Une personne, conservée, a : un nom (texte).\nUne chanson, conservée, a : un titre (texte), "
         "un auteur (personne).\nLa p vaut la personne conservée dont le nom est « a ».\n"
         "Pour chaque chanson de p dont le titre > « a », par titre, afficher chanson.\n"
         "Afficher le nombre de chansons de p puis le nombre de chansons conservées dont p est l'auteur.",
         "_classe _une personne _conservé\n    _un nom (texte)\n_fin\n_classe _une chanson _conservé\n    _un titre (texte)\n"
         "    _un auteur (personne)\n_fin\n_la p << _la personne _conservé _dont nom _est « a »\n"
         "_pour_chaque chanson _de _nu p _dont titre > « a » _par titre\n    _afficher chanson\n_fin\n"
         "_afficher _nombre_de chanson _de _nu p ; _nombre_de chanson _conservé _dont auteur = _nu p\n");

    /* --- Corbeille et cascade (§ 16.12) --- */
    COMP("Une partition, conservée, a : un titre (texte).\nUn pupitre, conservé, a : une partition (partition), "
         "et disparaît avec elle.\nLa p vaut la partition supprimée dont le titre est « a ».\nRétablir p.\n"
         "Supprimer p définitivement.\nAfficher le nombre de pupitres supprimés.",
         "_classe _une partition _conservé\n    _un titre (texte)\n_fin\n_classe _un pupitre _conservé\n"
         "    _une partition (partition) _disparaît_avec\n_fin\n_la p << _la partition _supprimé _dont titre _est « a »\n"
         "_rétablir _nu p\n_supprimer _nu p _définitivement\n_afficher _nombre_de pupitre _supprimé\n");
    LITT("Une partition, conservée, a : un titre (texte).\nUn pupitre, conservé, a : une partition (partition), "
         "et disparaît avec elle.\nPour chaque partition supprimée, afficher partition.",
         "Une partition, conservée, a :\n    un titre (texte).\nUn pupitre, conservé, a :\n"
         "    une partition (partition), et disparaît avec elle.\nPour chaque partition supprimée, afficher partition.\n");

    /* --- Plusieurs vers plusieurs (§ 16.13) --- */
#define MUI "Une personne, conservée, a : un nom (texte).\nUne œuvre, conservée, a : un titre (texte), " \
            "des interprètes (personne), des travaux (travail) (personne).\nLa o vaut l'œuvre conservée dont le titre est « a ».\n"
    LITT(MUI "Les interprètes de la o gagnent o.\nLes travaux de o perdent o.\n"
         "Pour chaque interprète de o dont le nom > « a », par nom décroissant, afficher interprète.\n"
         "Afficher le nombre de travaux de o puis le nombre d'œuvres conservées dont o n'est pas parmi les interprètes.",
         "Une personne, conservée, a :\n    un nom (texte).\nUne œuvre, conservée, a :\n    un titre (texte),\n"
         "    des interprètes (personne),\n    des travaux (travail) (personne).\n"
         "La o vaut l'œuvre conservée dont le titre est « a ».\nLes interprètes de la o gagnent o.\nLes travaux d'o perdent o.\n"
         "Pour chaque interprète d'o dont le nom > « a », par nom décroissant, afficher interprète.\n"
         "Afficher le nombre de travaux d'o puis le nombre d'œuvres conservées dont o n'est pas parmi les interprètes.\n");
    COMP(MUI "Les interprètes de o gagnent o.\nLes travaux de o perdent o.\nPour chaque travail de o, afficher travail.\n"
         "Afficher le nombre de travaux de o puis le nombre d'œuvres conservées dont o est parmi les interprètes "
         "puis le nombre d'œuvres conservées dont o n'est pas parmi les travaux.",
         "_classe _une personne _conservé\n    _un nom (texte)\n_fin\n_classe _une œuvre _conservé\n    _un titre (texte)\n"
         "    _des interprètes (personne)\n    _des travaux (travail) (personne)\n_fin\n"
         "_la o << _l'œuvre _conservé _dont titre _est « a »\no.interprètes _gagne _nu o\no.travaux _perd _nu o\n"
         "_pour_chaque travail _de _nu o\n    _afficher travail\n_fin\n"
         "_afficher _nombre_de travail _de _nu o ; _nombre_de œuvre _conservé _dont interprètes _contient _nu o ; "
         "_nombre_de œuvre _conservé _dont _non (travaux _contient _nu o)\n");

    /* --- Années (§ 14.5) --- */
    COMP("Une œuvre, conservée, a : une composition (année), facultative, une reprise (année), 1900 au départ.\n"
         "Le d vaut 01.01.2000.\nAfficher l'année de d puis l'année d'aujourd'hui.",
         "_classe _une œuvre _conservé\n    _une composition (année) _facultatif\n    _une reprise (année) _départ 1900\n_fin\n"
         "_le d << 01.01.2000\n_afficher _nu d.année ; (_aujourd'hui).année\n");

    /* --- Séparateur de milliers : l'auteur décide de grouper, le style est normalisé (§ 12) --- */
    LITT("Le x vaut 1747.\nLe y vaut 1'000.\nLe z vaut 1\u00a0234\u00a0567,50 + 12345,5 − 0,001.",
         "Le x vaut 1747.\nLe y vaut 1'000.\nLe z vaut 1'234'567,50 + 12345,5 − 0,001.\n");
    COMP("Le x vaut 1747 + 1'000.", "_le x << 1747 + 1'000\n");
    FIXE("Le x vaut 1747.\nLe y vaut 1'000.\n");

    /* --- Contraction « du … au … » dans Pour chaque (§ 12) --- */
    FIXE("Pour chaque jour du 05.10.2026 au 02.11.2026 par pas de 7, afficher jour.\n");
    FIXE("Le début vaut 1.\nLa fin vaut 9.\nPour chaque i du début à la fin, afficher i.\n");
    LITT("Pour chaque mois de 1 à 12, afficher mois.", "Pour chaque mois de 1 à 12, afficher mois.\n");
    COMP("Pour chaque jour du 05.10.2026 au 02.11.2026, afficher jour.",
         "_pour_chaque jour _de 05.10.2026 _à 02.11.2026\n    _afficher jour\n_fin\n");

    /* --- Questions à l'utilisateur (§ 17) --- */
    FIXE("Le nom vaut la réponse à « Nom ? ».\nL'âge vaut la réponse en nombre entier à « Âge ? ».\n"
         "La q vaut « ? ».\nLe x vaut la réponse en vrai ou faux à (q).\n");
    COMP("Le nom vaut la réponse à « Nom ? ».\nL'âge vaut la réponse en nombre entier à « Âge ? ».",
         "_le nom << _réponse « Nom ? »\n_l'âge << _réponse (nombre_entier) « Âge ? »\n");

    /* --- Mise en forme (§ 4.1, § 4.2) --- */
    FIXE("Les nombres s'affichent à la française.\nLe x vaut « ab » sur 4 à droite.\n"
         "Afficher x sur 10 puis 3 sur 4 à gauche, sans passer à la ligne.\n");
    COMP("Les nombres s'affichent sans séparateur.\nAfficher « ab » sur 4 à droite, sans passer à la ligne.",
         "_style _sans_séparateur\n_afficher « ab » _sur 4 _droite _sans_ligne\n");

    /* --- Une remarque au premier niveau après un Selon reste au premier niveau, avec sa ligne vide --- */
    FIXE("Pour f un x :\n    Selon x :\n        Cas 1 :\n            Afficher 1.\n        Autrement :\n            Afficher 2.\n"
         "\nRemarque : au premier niveau.\nF 1.\n");
    FIXE("Selon 1 :\n    Cas 1, afficher 1.\n    Remarque : entre deux cas.\n    Autrement, afficher 2.\n");

    /* --- La somme (§ 16.4) ; un suffixe après « conservés » se relit en forme compacte --- */
    FIXE("Un pupitre, conservé, a :\n    un prix (nombre),\n    un nombre de parties (nombre entier).\n"
         "Afficher la somme des prix des pupitres conservés dont le prix > 0.\n"
         "Afficher la somme des nombres de parties des pupitres conservés.\n");
    COMP("Un pupitre, conservé, a :\n    un prix (nombre).\nAfficher la somme des prix des pupitres conservés.",
         "_classe _un pupitre _conservé\n    _un prix (nombre)\n_fin\n_afficher _somme_de prix _de pupitre _conservé\n");
    COMP("Un pupitre, conservé, a :\n    un prix (nombre).\nSi le nombre de pupitres conservés est nul, afficher 1.",
         "_classe _un pupitre _conservé\n    _un prix (nombre)\n_fin\n_si _nombre_de pupitre _conservé _nul _alors\n    _afficher 1\n_fin\n");

    /* --- Un chemin à travers les liens, dans dont (§ 16.4) : littéraire et compacte --- */
    FIXE("Une écriture, conservée, a :\n    une comptabilisation (date), facultative.\nUne ligne, conservée, a :\n"
         "    une écriture (écriture),\n    un débit (nombre).\n"
         "Afficher la somme des débits des lignes conservées dont la comptabilisation de l'écriture est présente.\n");
    COMP("Une écriture, conservée, a :\n    une comptabilisation (date), facultative.\nUne ligne, conservée, a :\n"
         "    une écriture (écriture).\nAfficher le nombre de lignes conservées dont la comptabilisation de l'écriture est absente.",
         "_classe _une écriture _conservé\n    _une comptabilisation (date) _facultatif\n_fin\n"
         "_classe _une ligne _conservé\n    _une écriture (écriture)\n_fin\n"
         "_afficher _nombre_de ligne _conservé _dont écriture.comptabilisation _absent\n");

    /* --- Contrainte d'entité (§ 16.14) : trois lignes en littéraire, une en compacte --- */
    FIXE("Un stock, conservé, a :\n    une quantité (nombre),\n    un nom (texte).\n"
         "Chaque stock conservé dont le nom ≠ « x » vérifie :\n    la quantité du stock ≥ 0,\n    sinon « Stock » puis le nom du stock puis « négatif. ».\n");
    COMP("Un stock, conservé, a :\n    une quantité (nombre).\nChaque stock conservé vérifie :\n    la quantité du stock ≥ 0,\n    sinon « Négatif. ».",
         "_classe _un stock _conservé\n    _une quantité (nombre)\n_fin\n_chaque stock _conservé _vérifie stock.quantité ≥ 0 _sinon « Négatif. »\n");

    /* --- Refuser (§ 18.1) : un élément, plusieurs reliés par « puis », en forme courte --- */
    FIXE("Refuser « Non. ».\n");
    FIXE("Le d vaut 3.\nSi d > 2, refuser « Trop : » puis d puis « sur 2 ».\n");
    COMP("Refuser « Débits : » puis 120 puis « crédits : » puis 100.", "_refuser « Débits : » ; 120 ; « crédits : » ; 100\n");
    FIXE("Signaler « Payé : » puis 20.\n");   /* 2.71 */
    COMP("Signaler « Payé : » puis 20.", "_signaler « Payé : » ; 20\n");

    /* --- Texte vide : « », une seule espace, quelle que soit l'écriture d'origine --- */
    FIXE("Afficher « ».\nLe t vaut « ».\n");
    COMP("Afficher \"\".", "_afficher « »\n");
    COMP("Le t vaut «  ».", "_le t << « »\n");

    /* --- Apparence des écrans (§ 22.5) : couleur seule, logo seul, les deux --- */
    FIXE("Les écrans ont la couleur verte et le logo « exemples/pixel.png ».\n");
    FIXE("Les écrans ont le logo « exemples/pixel.png ».\n");
    /* 2.13 : des virgules entre les réglages, « et » devant le dernier ; la forme compacte, une clé par réglage */
    FIXE("Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police "
         "« vendor/atkinson/AtkinsonHyperlegibleNext-Regular.ttf » et le logo « vendor/lucide/check.svg ».\n");
    FIXE("Les écrans ont la couleur verte et le fond « #E8E2D6 ».\n");
    FIXE("Les écrans ont le logo « exemples/pixel.png » et la signature « vendor/lucide/check.svg ».\n");   /* 2.16 */
    COMP("Les écrans ont la couleur « #46433B », le fond « #E8E2D6 » et le logo « vendor/lucide/check.svg ».",
         "_écrans _couleur « #46433B » _fond « #E8E2D6 » _logo « vendor/lucide/check.svg »\n");
    COMP("Les écrans ont la couleur turquoise.", "_écrans _couleur _turquoise\n");
    COMP("Les écrans ont la couleur grise et le logo « exemples/pixel.png ».",
         "_écrans _couleur _grise _logo « exemples/pixel.png »\n");

    FIXE("Effacer l'écran.\nAfficher « a ».\n");
    COMP("Effacer l'écran.", "_effacer\n");
    FIXE("L'année vaut 1.\nLe nom vaut « a ».\nAfficher « ( » suivi de année suivi de « ) » puis de nom puis que nom.\n");
    FIXE("Le nom vaut « a ».\nL'âge vaut 3.\nLa date vaut 01.01.2000.\n"
         "Le t vaut « n° » suivi du nom suivi de l'âge suivi de la date.\n");
    COMP("Le nom vaut « a ».\nAfficher « ( » suivi de 1 puis de nom.",
         "_le nom << « a »\n_afficher « ( » _suivi 1 ; _de _nu nom\n");
    FIXE("Un client, conservé, a :\n    un nom (texte).\nPour f un client :\n    Saisir à nouveau le client.\n");
    COMP("Un client, conservé, a :\n    un nom (texte).\nPour f un client :\n    Saisir à nouveau client.\n",
         "_classe _un client _conservé\n    _un nom (texte)\n_fin\n_action f(_un client)\n    _saisir client\n_fin\n");
    FIXE("Un point a :\n    un x.\nLe p vaut un nouveau point.\nAfficher la fiche de p.\nAfficher la fiche du p.\n");
    FIXE("Essayer :\n    Afficher 1.\nEn cas d'échec, afficher le motif de l'échec.\n");
    FIXE("Essayer :\n    Afficher 1.\nEn cas d'échec :\n    Afficher « a ».\n    Afficher le motif de l'échec.\n");
    COMP("Essayer :\n    Afficher 1.\nEn cas d'échec, afficher le motif de l'échec.",
         "_essayer\n    _afficher 1\n_échec\n    _afficher _motif\n_fin\n");
    FIXE("Un client, conservé, a :\n    un nom (texte).\nLe c vaut un nouveau client saisi.\n"
         "Le d vaut un nouveau client saisi :\n    Le nom vaut « x ».\n");

    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
