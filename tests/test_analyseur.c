/* Tests de l'analyseur GrymoiR v0.1.
 * Chaque test compare la forme parenthésée de l'arbre, ou le message
 * et la position de la première erreur.
 */
#include "analyseur.h"
#include "texte.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static int total = 0, echecs = 0;

/* Arbre sous forme de texte, une phrase par ligne,
 * ou « ERREUR l:c message » si l'analyse échoue. */
static char *arbre(Portee *portee, const char *src, int interactif) {
    Programme p;
    Diagnostic d;
    Chaine c = {0};
    if (!analyser(src, strlen(src), portee, interactif, &p, &d)) {
        char *m = grym_formater("ERREUR %d:%d %s", d.ligne, d.colonne, d.message);
        diagnostic_liberer(&d);
        return m;
    }
    for (size_t i = 0; i < p.nb; i++) {
        char *s = noeud_decrire(p.phrases[i]);
        if (i) chaine_ajouter(&c, "\n");
        chaine_ajouter(&c, s);
        free(s);
    }
    programme_liberer(&p);
    return chaine_rendre(&c);
}

static void signaler(int l, const char *src, const char *attendu, const char *obtenu) {
    echecs++;
    printf("ÉCHEC (test ligne %d)\n  source  : %s\n  attendu : %s\n  obtenu  : %s\n",
           l, src, attendu, obtenu);
}

/* Programme complet, portée neuve, mode fichier. */
static void verifier(int l, const char *src, const char *attendu) {
    total++;
    Portee *p = portee_creer();
    char *r = arbre(p, src, 0);
    if (strcmp(r, attendu) != 0) signaler(l, src, attendu, r);
    free(r);
    portee_detruire(p);
}

/* L'analyse échoue, à la position donnée, avec un message contenant le fragment. */
static void verifier_erreur(int l, const char *src, int ligne, int colonne, const char *fragment) {
    total++;
    Portee *p = portee_creer();
    char *r = arbre(p, src, 0);
    char prefixe[64];
    snprintf(prefixe, sizeof prefixe, "ERREUR %d:%d ", ligne, colonne);
    if (strncmp(r, prefixe, strlen(prefixe)) != 0 || !strstr(r, fragment)) {
        char *att = grym_formater("%s… %s …", prefixe, fragment);
        signaler(l, src, att, r);
        free(att);
    }
    free(r);
    portee_detruire(p);
}


/* Les erreurs suivantes (1er novembre 2026) : « l:c » de chaque erreur, la première comprise, séparées par « | ». */
static void verifier_plusieurs(int l, const char *src, const char *attendu) {
    total++;
    Portee *p = portee_creer();
    Programme prog;
    Diagnostic d;
    Chaine c = {0};
    if (!analyser(src, strlen(src), p, 0, &prog, &d)) {
        char t[32];
        snprintf(t, sizeof t, "%d:%d", d.ligne, d.colonne);
        chaine_ajouter(&c, t);
        Diagnostic suite[10];
        const size_t n = erreurs_suivantes(src, strlen(src), NULL, 0, &d, suite, 10);
        for (size_t k = 0; k < n; k++) {
            snprintf(t, sizeof t, "|%d:%d", suite[k].ligne, suite[k].colonne);
            chaine_ajouter(&c, t);
            diagnostic_liberer(&suite[k]);
        }
        diagnostic_liberer(&d);
    } else {
        programme_liberer(&prog);
        chaine_ajouter(&c, "aucune");
    }
    char *r = chaine_rendre(&c);
    if (strcmp(r, attendu) != 0) signaler(l, src, attendu, r);
    free(r);
    portee_detruire(p);
}

/* Boucle interactive : plusieurs saisies qui partagent la même portée. */
static void verifier_session(int l, const char **saisies, const char **attendus, int nb) {
    total++;
    Portee *p = portee_creer();
    for (int i = 0; i < nb; i++) {
        char *r = arbre(p, saisies[i], 1);
        int ok = attendus[i][0] == '~' ? strstr(r, attendus[i] + 1) != NULL
                                       : strcmp(r, attendus[i]) == 0;
        if (!ok) {
            signaler(l, saisies[i], attendus[i], r);
            free(r);
            break;
        }
        free(r);
    }
    portee_detruire(p);
}

/* Aide à la saisie : suggestions séparées par « | ». */
static void verifier_suites(int l, const char *src, const char *attendu) {
    total++;
    Suggestions s = suites_valides(src, strlen(src));
    Chaine c = {0};
    for (size_t k = 0; k < s.nb; k++) {
        if (k) chaine_ajouter(&c, " | ");
        chaine_ajouter(&c, s.items[k]);
    }
    char *r = chaine_rendre(&c);
    if (strcmp(r, attendu) != 0) signaler(l, src, attendu, r);
    free(r);
    suggestions_liberer(&s);
}

#define VP(src, att)           verifier_plusieurs(__LINE__, src, att)
#define VS(src, att)           verifier_suites(__LINE__, src, att)
#define V(src, att)            verifier(__LINE__, src, att)
#define VE(src, li, co, frag)  verifier_erreur(__LINE__, src, li, co, frag)
#define SESSION(s, a)          verifier_session(__LINE__, s, a, (int)(sizeof s / sizeof *s))

#define APT "Une chose horodatée a : une date.\nUne chose numérotée a : un numéro.\nUne personne a : un nom.\n"

/* Limites d'une expression (3.13) : « avant », puis n fois « motif », puis « apres ». */
static char *chaine_longue(const char *avant, const char *motif, int n, const char *apres) {
    Chaine c = {0};
    chaine_ajouter(&c, avant);
    for (int k = 0; k < n; k++) chaine_ajouter(&c, motif);
    chaine_ajouter(&c, apres);
    return chaine_rendre(&c);
}

static void verifier_sans_erreur(int l, const char *src) {
    total++;
    Portee *p = portee_creer();
    char *r = arbre(p, src, 0);
    if (strncmp(r, "ERREUR", 6) == 0) signaler(l, "(chaîne longue)", "aucune erreur", r);
    free(r);
    portee_detruire(p);
}

/* Les échéances (3.50, § 23) : les phrases, leur arbre et leurs refus ; rien ne se joue encore. */
static void essais_echeances(void) {
    V("Chaque jour à 7:00 :\n    Afficher 1.\n", "(échéance «chaque jour à 07:00» (bloc (afficher 1)))");
    V("Chaque jour ouvrable à 18:30 :\n    Afficher 1.\n", "(échéance «chaque jour ouvrable à 18:30» (bloc (afficher 1)))");
    V("Chaque lundi à 8:00 :\n    Afficher 1.\n", "(échéance «chaque lundi à 08:00» (bloc (afficher 1)))");
    V("Chaque dimanche à 0:05 :\n    Afficher 1.\n", "(échéance «chaque dimanche à 00:05» (bloc (afficher 1)))");
    V("Chaque heure :\n    Afficher 1.\n", "(échéance «chaque heure» (bloc (afficher 1)))");
    V("Toutes les 2 heures :\n    Afficher 1.\n", "(échéance «toutes les 2 heures» (bloc (afficher 1)))");
    V("Toutes les 1 heure :\n    Afficher 1.\n", "(échéance «chaque heure» (bloc (afficher 1)))");   /* une heure : chaque heure */
    V("Toutes les 15 minutes :\n    Afficher 1.\n", "(échéance «toutes les 15 minutes» (bloc (afficher 1)))");
    V("Toutes les minutes :\n    Afficher 1.\n", "(échéance «toutes les minutes» (bloc (afficher 1)))");
    V("Le 1er de chaque mois à 6:00 :\n    Afficher 1.\n", "(échéance «le 1er de chaque mois à 06:00» (bloc (afficher 1)))");
    V("Le 1 de chaque mois à 6:00 :\n    Afficher 1.\n", "(échéance «le 1er de chaque mois à 06:00» (bloc (afficher 1)))");
    V("Le 31 de chaque mois à 23:59 :\n    Afficher 1.\n", "(échéance «le 31 de chaque mois à 23:59» (bloc (afficher 1)))");
    /* les refus du § 3.4 de la conception */
    VE("Chaque jour :\n    Afficher 1.\n", 1, 13, "Chaque jour à quelle heure ? « Chaque jour à 7:00 : ».");
    VE("Chaque jour ouvrable :\n    Afficher 1.\n", 1, 22, "Chaque jour ouvrable à quelle heure ? « Chaque jour ouvrable à 7:00 : ».");
    VE("Chaque mardi :\n    Afficher 1.\n", 1, 14, "Chaque mardi à quelle heure ? « Chaque mardi à 8:00 : ».");
    VE("Chaque heure à 7:00 :\n    Afficher 1.\n", 1, 14,
       "« Chaque heure » bat à l'heure pile, sans « à » ; pour une heure fixe : « Chaque jour à 7:00 : ».");
    VE("Toutes les 7 minutes :\n    Afficher 1.\n", 1, 12,
       "7 minutes ne tombent pas juste dans une heure : 1, 2, 3, 4, 5, 6, 10, 12, 15, 20 ou 30 minutes.");
    VE("Toutes les 5 heures :\n    Afficher 1.\n", 1, 12, "5 heures ne tombent pas juste dans un jour : 1, 2, 3, 4, 6, 8 ou 12 heures.");
    VE("Toutes les 10 secondes :\n    Afficher 1.\n", 1, 15,
       "Une échéance se compte en minutes : « Toutes les 10 secondes » ne vaut que dans un écran ouvert "
       "(« Toutes les 10 secondes dans l'écran de veille : »).");
    VE("Le 32 de chaque mois à 6:00 :\n    Afficher 1.\n", 1, 4,
       "Un jour du mois va de 1 à 31 ; le 29, le 30 et le 31 tombent le dernier jour des mois plus courts.");
    VE("Le 1er de chaque mois :\n    Afficher 1.\n", 1, 23, "Le 1er de chaque mois à quelle heure ? « Le 1er de chaque mois à 6:00 : ».");
    VE("Chaque jour à 7:00 :\n    Afficher 1.\nChaque jour à 07:00 :\n    Afficher 2.\n", 3, 1,
       "« Chaque jour à 7:00 » existe déjà (ligne 1) : réunis les deux blocs.");
    VE("Chaque heure :\n    Afficher 1.\nToutes les heures :\n    Afficher 2.\n", 3, 1, "« Chaque heure » existe déjà (ligne 1)");
    VE("Chaque jour à 7:00 :\nAfficher 1.\n", 2, 1, "Bloc vide");
    VE("Chaque jour à 7:00.\n", 1, 19, "« : » attendu : une échéance s'écrit en bloc.");
    VE("Si vrai :\n    Chaque jour à 7:00 :\n        Afficher 1.\n", 2, 5, "Une formule se définit au premier niveau");
    VE("Pour noter :\n    Toutes les 15 minutes :\n        Afficher 1.\n", 2, 5, "Une formule se définit au premier niveau");
    /* ce que le bloc voit (§ 3.3) : ni les variables du programme, ni une question, ni un écran */
    VE("Le total vaut 3.\nChaque jour à 7:00 :\n    Afficher total.\n", 3, 14,
       "« total » est une variable du programme : une échéance ne la voit pas. Crée-la dans le bloc, ou lis la base.");
    V("Le total vaut 3.\nChaque jour à 7:00 :\n    Le total vaut 4.\n    Afficher total.\nAfficher total.\n",
      "(créer [total] 3)\n(échéance «chaque jour à 07:00» (bloc (créer [total] 4) (afficher [total])))\n(afficher [total])");
    VE("Chaque jour à 7:00 :\n    Le n vaut la réponse à « Nom ? ».\n", 2, 15,
       "Une échéance ne pose pas de question : personne n'est devant l'écran.");
    VE("Un client, conservé, a : un nom (texte).\nChaque jour à 7:00 :\n    Le c vaut un nouveau client saisi.\n", 3, 33,
       "Une échéance ne pose pas de question : personne n'est devant l'écran.");
    VE("Un client, conservé, a : un nom (texte).\nChaque jour à 7:00 :\n    Le c vaut le client conservé.\n    Saisir à nouveau le c.\n",
       4, 5, "Une échéance ne pose pas de question : personne n'est devant l'écran.");
    VE("L'écran x montre :\n    un bouton « OK », qui ferme l'écran.\nChaque jour à 7:00 :\n    Ouvrir l'écran x.\n", 4, 5,
       "Une échéance n'ouvre rien : personne ne le verrait. Fabrique le document et range-le : « L'exemplaire du r devient "
       "le document de rappel. »");
    VE("Chaque jour à 7:00 :\n    Afficher l'écran.\n", 2, 14, "l'écran");
    /* « la date prévue », « l'heure prévue » : dans une échéance au temps, nulle part ailleurs ; un nom déclaré l'emporte */
    V("Toutes les 15 minutes :\n    Afficher la date prévue puis l'heure prévue.\n",
      "(échéance «toutes les 15 minutes» (bloc (afficher (date-prévue) (heure-prévue))))");
    V("Chaque jour à 7:00 :\n    La limite vaut la date prévue − 30.\n",
      "(échéance «chaque jour à 07:00» (bloc (créer [limite] (− (date-prévue) 30))))");
    VE("Afficher la date prévue.\n", 1, 10, "« la date prévue » ne vaut que dans une échéance (« Chaque jour à 7:00 : »).");
    VE("Pour noter :\n    Afficher l'heure prévue.\n", 2, 14, "« l'heure prévue » ne vaut que dans une échéance (« Chaque jour à 7:00 : »).");
    VE("Scénario « a » :\n    Afficher la date prévue.\n", 2, 14, "« la date prévue » ne vaut que dans une échéance");
    V("La date prévue vaut 01.01.2027.\nAfficher la date prévue.\n", "(créer [date prévue] (date 2027-01-01))\n(afficher [date prévue])");
    V("Une visite, conservée, a : une date prévue (date).\nChaque jour à 7:00 :\n"
      "    Afficher le nombre de visites conservées dont la date prévue = aujourd'hui.\n"
      "    Pour chaque visite conservée :\n        Afficher la date prévue de la visite.\n",
      "(entité [visite] [date prévue : date])\n(échéance «chaque jour à 07:00» (bloc (afficher (nombre-conservés [visite] (dont (= (champ-dont [date prévue]) aujourd'hui)))) "
      "(pour-chaque-conservé [visite] (conservés [visite]) (bloc (afficher (champ [date prévue] [visite]))))))");
    /* aucun mot réservé : « jour », « heure », « chaque », « toutes » gardent leur sens ailleurs */
    V("Le jour vaut 3.\nChaque jour à 7:00 :\n    Afficher 1.\nAfficher jour.\n",
      "(créer [jour] 3)\n(échéance «chaque jour à 07:00» (bloc (afficher 1)))\n(afficher [jour])");
    V("Un jour, conservé, a : un rang (nombre entier).\nChaque jour conservé vérifie : le rang du jour > 0, sinon « non ».\n"
      "Chaque jour à 7:00 :\n    Afficher le nombre de jours conservés.\n",
      "(entité [jour] [rang : nombre entier])\n(règle [jour] (calcul [\x01règle] () (bloc (pour-chaque-conservé [jour] (conservés [jour]) (bloc (si (> (champ [rang] [jour]) 0) (bloc) (sinon (bloc (refuser «non»)))))) (rendre vrai))))\n"
      "(échéance «chaque jour à 07:00» (bloc (afficher (nombre-conservés [jour]))))");
    V("Un lundi, conservé, a : un rang (nombre entier).\nChaque lundi conservé vérifie : le rang du lundi > 0, sinon « non ».\n",
      "(entité [lundi] [rang : nombre entier])\n(règle [lundi] (calcul [\x01règle] () (bloc (pour-chaque-conservé [lundi] (conservés [lundi]) (bloc (si (> (champ [rang] [lundi]) 0) (bloc) (sinon (bloc (refuser «non»)))))) (rendre vrai))))");
    VE("Une heure, conservée, a : un rang (nombre entier).\n", 1, 5, "« heure » est un type");   /* pas d'entité « heure » */
    V("Pour heure de pointe signaler :\n    Afficher 1.\nHeure de pointe signaler.\n",
      "(action [heure de pointe signaler] () (bloc (afficher 1)))\n(action-appel [heure de pointe signaler])");
    /* l'aide à la saisie, après « Chaque » */
    VS("Chaque ", "jour à | jour ouvrable à | heure : | lundi à");
}

/* Le dossier surveillé (3.54, § 23.8) : la tournure, « le fichier arrivé », leurs refus, et ce qui garde son sens. */
/* Le type (vidéo) (3.68, § 15.11) : un texte, le chemin ; ses parties sont typées, il n'a pas de longueur ; « durée »,
 * « largeur », « hauteur », « cadence » ne réservent rien. */
static void accepte(int l, const char *src) {
    total++;
    Portee *p = portee_creer();
    char *r = arbre(p, src, 0);
    if (strncmp(r, "ERREUR", 6) == 0) signaler(l, src, "(accepté)", r);
    free(r);
    portee_detruire(p);
}

static void essais_video(void) {
    const char *media = "Un média, conservé, a : un nom (texte), un fichier (vidéo), une durée (nombre entier).\nLe m vaut un nouveau média.\n";
    char *src;
    src = grym_formater("%sLe fichier du m devient « a.mp4 ».\nLe fichier du m devient le nom du m.\nLe nom du m devient le fichier du m.\n", media);
    accepte(__LINE__, src);
    free(src);
    src = grym_formater("%sLa durée du m devient la durée du fichier du m + la largeur du fichier du m.\n", media);   /* des nombres entiers */
    accepte(__LINE__, src);
    free(src);
    src = grym_formater("%sLe nom du m devient la cadence du fichier du m.\nLe nom du m devient le format du fichier du m.\n", media);   /* des textes */
    accepte(__LINE__, src);
    free(src);
    src = grym_formater("%sLe fichier du m devient 3.\n", media);
    VE(src, 3, 25, "Le champ « fichier » attend une vidéo, pas un nombre.");
    free(src);
    /* le champ déclaré « durée » l'emporte sur la partie : c'est celui du média */
    V("Un plan, conservé, a : une durée (nombre entier), une largeur (nombre).\nLe p vaut un nouveau plan.\nAfficher la durée du p + la largeur du p.\n",
      "(entité [plan] [durée : nombre entier] [largeur : nombre])\n(créer [p] (nouveau [plan]))\n(afficher (+ (champ [durée] [p]) (champ [largeur] [p])))");
    /* des variables de ces noms gardent leur sens */
    V("La durée vaut 3.\nLa cadence vaut « 25 ».\nAfficher la durée.\n", "(créer [durée] 3)\n(créer [cadence] «25»)\n(afficher [durée])");
}

/* « L'écran du montage permet d'annuler. » (3.67, § 22.30) : une déclaration de premier niveau, après l'écran, une fois ;
 * les gestes « On annule », « On refait » d'un scénario ; aucun mot réservé. */
static void essais_annulation(void) {
    const char *ecran = "L'écran du montage montre :\n    le texte « a ».\n";
    char *src;
    V("L'écran du montage montre :\n    le texte « a ».\nL'écran du montage permet d'annuler.\n",
      "(écran [du montage] (texte « a »))\n(annulable [du montage])");
    V("L'écran d'accueil montre :\n    le texte « a ».\nL'écran d'accueil permet d'annuler.\nAfficher 1.\n",
      "(écran [d'accueil] (texte « a »))\n(annulable [d'accueil])\n(afficher 1)");
    VE("L'écran du néant permet d'annuler.\n", 1, 9, "« du néant » n'est pas un écran : déclare-le avant, avec « L'écran du néant montre : ».");
    src = grym_formater("L'écran du montage permet d'annuler.\n%s", ecran);   /* avant l'écran : il n'est pas encore connu */
    VE(src, 1, 9, "« du montage » n'est pas un écran");
    free(src);
    src = grym_formater("%sL'écran du montage permet d'annuler.\nL'écran du montage permet d'annuler.\n", ecran);
    VE(src, 4, 1, "se déclare une seule fois : c'est déjà dit, ligne 3.");
    free(src);
    src = grym_formater("%sPour ranger :\n    L'écran du montage permet d'annuler.\n", ecran);
    VE(src, 4, 5, "se déclare au premier niveau, après l'écran.");
    free(src);
    /* les mots ne comptent qu'ainsi placés : une variable « permet », une action « annuler » gardent leur sens */
    V("Le permet vaut 3.\nAfficher le permet.\n", "(créer [permet] 3)\n(afficher [permet])");
    V("Pour annuler :\n    Afficher 1.\nannuler.\n", "(action [annuler] () (bloc (afficher 1)))\n(action-appel [annuler])");
    /* trouvé par les essais par mutation du 1er décembre 2026 : une action de deux écrans sans « : » laissait une fuite */
    VE("L'écran a montre :\n    un bouton « x ».\nL'écran b montre :\n    un bouton « y ».\nPour e, dans l'écran a ou l'écran b\n",
       6, 1, "« : » attendu : une action s'écrit en bloc");
    /* un geste hors d'un scénario : refusé comme tout geste */
    src = grym_formater("%sOn annule dans l'écran du montage.\n", ecran);
    VE(src, 3, 1, "s'écrit dans un scénario");
    free(src);
    src = grym_formater("%sOn refait dans l'écran du montage.\n", ecran);
    VE(src, 3, 1, "s'écrit dans un scénario");
    free(src);
}

/* « Le site montre l'écran des œuvres. » (3.55, § 24) : une déclaration de premier niveau, que rien n'exécute ; ses refus ;
 * le mot « site » ne compte qu'ainsi placé. */
static void essais_site(void) {
    const char *ecran = "L'écran des œuvres montre :\n    le texte « a ».\n";
    char *src;
    /* la phrase, après l'écran ou avant lui (l'écran se cherche une fois tout lu) */
    V("L'écran des œuvres montre :\n    le texte « a ».\nLe site montre l'écran des œuvres.\n",
      "(écran [des œuvres] (texte « a »))\n(site [des œuvres])");
    V("Le site montre l'écran des œuvres.\nL'écran des œuvres montre :\n    le texte « a ».\n",
      "(site [des œuvres])\n(écran [des œuvres] (texte « a »))");
    V("L'écran d'accueil montre :\n    le texte « a ».\nLe site montre l'écran d'accueil.\n",
      "(écran [d'accueil] (texte « a »))\n(site [d'accueil])");
    V("Les écrans ont la couleur verte.\nL'écran des œuvres montre :\n    le texte « a ».\nLe site montre l'écran des œuvres.\nAfficher 1.\n",
      "(apparence verte)\n(écran [des œuvres] (texte « a »))\n(site [des œuvres])\n(afficher 1)");
    /* « site » ne compte qu'ainsi placé : une variable, une entité, un écran ou une action qui s'appellent « site » gardent leur sens */
    V("Le site vaut 3.\nAfficher le site.\n", "(créer [site] 3)\n(afficher [site])");
    V("Le site vaut « toucheatout.ch ».\nLe site devient « autre.ch ».\n", "(créer [site] «toucheatout.ch»)\n(modifier [site] «autre.ch»)");
    V("Un site, conservé, a : un nom (texte).\nAfficher le nombre de sites conservés.\n",
      "(entité [site] [nom : texte])\n(afficher (nombre-conservés [site]))");
    V("L'écran site montre :\n    le texte « a ».\nLe site montre l'écran site.\n", "(écran [site] (texte « a »))\n(site [site])");
    V("Pour site :\n    Afficher 1.\nsite.\n", "(action [site] () (bloc (afficher 1)))\n(action-appel [site])");
    /* une variable « site » et la phrase vivent ensemble : « Le site montre l'écran … » n'a jamais été une phrase juste, la variable
     * ne la prend pas ; « Le site vaut … » reste la création */
    src = grym_formater("Le site vaut 3.\n%sLe site montre l'écran des œuvres.\nAfficher le site.\n", ecran);
    V(src, "(créer [site] 3)\n(écran [des œuvres] (texte « a »))\n(site [des œuvres])\n(afficher [site])");
    free(src);
    src = grym_formater("Un site, conservé, a : un nom (texte).\n%sLe site montre l'écran des œuvres.\n", ecran);
    V(src, "(entité [site] [nom : texte])\n(écran [des œuvres] (texte « a »))\n(site [des œuvres])");
    free(src);
    /* les refus */
    VE("Le site montre l'écran des œuvres.\n", 1, 24, "L'écran « des œuvres » n'existe pas : le site ne peut pas le montrer.");
    VE("L'écran des membres montre :\n    le texte « a ».\nL'écran des tâches montre :\n    le texte « b ».\nLe site montre l'écran des œuvres.\n", 5, 24,
       "Écrans déclarés : « des membres », « des tâches ».");
    VE("Le document de reçu montre :\n    le texte « a ».\nLe site montre l'écran de reçu.\n", 3, 24,
       "« le document de reçu » est un document : il ne se publie pas (il s'imprime).");
    VE("Le document de reçu montre :\n    le texte « a ».\nLe site montre le document de reçu.\n", 3, 16,
       "« le document de reçu » est un document : il ne se publie pas (il s'imprime).");
    VE("L'écran des œuvres montre :\n    le texte « a ».\nLe site montre l'écran des œuvres.\nLe site montre l'écran des œuvres.\n", 4, 1,
       "Le site montre déjà l'écran « des œuvres » (ligne 3).");
    VE("Pour faire :\n    Le site montre l'écran des œuvres.\n", 2, 5, "se déclare au premier niveau du programme.");
    VE("Si 1 = 1 :\n    Le site montre l'écran des œuvres.\n", 2, 5, "se déclare au premier niveau du programme.");
    VE("Le site montre.\n", 1, 15, "Écris « Le site montre l'écran des œuvres. »");
    VE("Le site montre l'écran.\n", 1, 23, "Écris « Le site montre l'écran des œuvres. »");
    VE("Le site montre des œuvres.\n", 1, 16, "Écris « Le site montre l'écran des œuvres. »");
    VE("L'écran des œuvres montre :\n    le texte « a ».\nLe site montre l'écran des œuvres\n", 3, 34, "Point final manquant (ligne 3).");
    /* l'aide à la saisie : après « Le site », la tournure de la phrase ; les autres suites restent */
    VS("Le site ", "montre l'écran | vaut | devient");
    VS("Le site montre ", "l'écran");
    VS("Le site montre l'", "écran");
    VS("Le total vaut 1.\nLe site ", "montre l'écran | vaut | devient");

    /* 3.57 : ce que le site fait d'un champ, « Le site ne montre pas le courriel du membre. » (il le cache partout) et « Le
     * site montre le courriel du membre. » (il le publie, en connaissance de cause) ; l'entité et le champ se cherchent une
     * fois tout lu ; l'article s'accorde dans la forme canonique */
    const char *gens =
        "Une personne, conservée, a : un nom (texte), unique, un courriel (courriel), une adresse (texte).\n"
        "Un membre, conservé, est une personne.\n"
        "Un membre a : un téléphone (téléphone), une photo (image), facultative, un code (mot de passe).\n"
        "Une œuvre, conservée, a : un titre (texte), une partition (fichier).\n"
        "Une ligne de commande, conservée, a : un numéro de suivi (texte).\n"
        "Un dossier, conservé, a : un document (fichier).\n"
        "L'écran des membres montre :\n    la liste des membres conservés.\nLe site montre l'écran des membres.\n";
    const char *arbre_gens =
        "(entité [personne] [nom : texte unique] [courriel : courriel] [adresse : texte])\n"
        "(entité [membre] (est [personne]) [téléphone : téléphone] [photo : image facultatif] [code : mot de passe])\n"
        "(entité [œuvre] [titre : texte] [partition : fichier])\n"
        "(entité [ligne de commande] [numéro de suivi : texte])\n"
        "(entité [dossier] [document : fichier])\n"
        "(écran [des membres] (conservés [membre]))\n(site [des membres])\n";
    char *att;
#define SITE_CHAMP(phrase, noeud) do { src = grym_formater("%s%s", gens, phrase); att = grym_formater("%s%s", arbre_gens, noeud); \
    V(src, att); free(src); free(att); } while (0)
    SITE_CHAMP("Le site ne montre pas le courriel du membre.\n", "(site-cache [membre] [courriel])");
    SITE_CHAMP("Le site montre le téléphone du membre.\n", "(site-publie [membre] [téléphone])");
    SITE_CHAMP("Le site ne montre pas l'adresse de la personne.\n", "(site-cache [personne] [adresse])");
    SITE_CHAMP("Le site montre la partition de l'œuvre.\n", "(site-publie [œuvre] [partition])");
    SITE_CHAMP("Le site ne montre pas le numéro de suivi de la ligne de commande.\n", "(site-cache [ligne de commande] [numéro de suivi])");
    SITE_CHAMP("Le site montre le document du dossier.\n", "(site-publie [dossier] [document])");   /* un champ, pas un document */
    SITE_CHAMP("Le site ne montre pas le code du membre.\n", "(site-cache [membre] [code])");      /* inutile, mais permis */
    SITE_CHAMP("Le site ne montre pas la photo du membre.\nLe site montre le courriel de la personne.\n",
               "(site-cache [membre] [photo])\n(site-publie [personne] [courriel])");
#undef SITE_CHAMP
    /* avant la déclaration de l'entité et l'écran du site : tout se cherche une fois lu */
    V("Le site ne montre pas le courriel du membre.\nLe site montre l'écran des membres.\n"
      "Un membre, conservé, a : un nom (texte), unique, un courriel (courriel).\nL'écran des membres montre :\n    le texte « a ».\n",
      "(site-cache [membre] [courriel])\n(site [des membres])\n(entité [membre] [nom : texte unique] [courriel : courriel])\n"
      "(écran [des membres] (texte « a »))");
    /* les refus */
    src = grym_formater("%sLe site ne montre pas le courriel du client.\n", gens);
    VE(src, 10, 23, "L'entité « client » n'existe pas : le site ne peut rien en cacher ni en montrer.");
    free(src);
    src = grym_formater("%sLe site montre le fax du membre.\n", gens);
    VE(src, 10, 16, "Le membre n'a pas de champ « fax ».");
    free(src);
    src = grym_formater("Un point a : un x.\n%sLe site ne montre pas le x du point.\n", gens);
    VE(src, 11, 23, "« point » n'est pas une entité conservée : seul l'objet d'une entité paraît sur le site.");
    free(src);
    src = grym_formater("%sLe site ne montre pas le courriel du membre.\nLe site montre le courriel du membre.\n", gens);
    VE(src, 11, 1, "Le courriel du membre a déjà sa phrase (ligne 10) : une seule par champ.");
    free(src);
    src = grym_formater("%sLe site ne montre pas le courriel du membre.\nLe site ne montre pas le courriel du membre.\n", gens);
    VE(src, 11, 1, "Le courriel du membre a déjà sa phrase (ligne 10) : une seule par champ.");
    free(src);
    src = grym_formater("%sLe site montre le code du membre.\n", gens);
    VE(src, 10, 16, "Le code du membre est un mot de passe : il n'est jamais publié, aucune phrase ne le montre.");
    free(src);
    VE("Un membre, conservé, a : un courriel (courriel).\nLe site ne montre pas le courriel du membre.\n", 2, 1,
       "« Le site ne montre pas le courriel du membre. » parle d'un site que rien ne déclare : écris aussi « Le site montre l'écran … ».");
    VE("Pour faire :\n    Le site ne montre pas le courriel du membre.\n", 2, 5,
       "« Le site ne montre pas … » se déclare au premier niveau du programme.");
    VE("Si 1 = 1 :\n    Le site montre le courriel du membre.\n", 2, 5, "« Le site montre … » se déclare au premier niveau du programme.");
    VE("Le site ne montre pas.\n", 1, 22, "Écris « Le site ne montre pas le courriel du membre. »");
    VE("Le site ne montre pas le courriel.\n", 1, 23, "Écris « Le site ne montre pas le courriel du membre. »");
    VE("Le site ne montre pas l'écran des œuvres.\n", 1, 23, "Écris « Le site ne montre pas le courriel du membre. »");
}

/* 3.65 (§ 25.3) : « Quand un courriel arrive dans la messagerie du cabinet conservé : ». La messagerie est l'objet du
 * § 22.27, relu à chaque relève ; la clé de l'échéance est la phrase telle qu'écrite. « le courriel reçu » se lit par
 * ses parties, dans ce bloc seulement. */
#define MESS "La base est chiffrée.\nUn cabinet, conservé, a :\n    un nom (texte),\n    une adresse de courriel (texte),\n" \
             "    un serveur de courriel (texte),\n    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
#define MESS_ARBRE "(base chiffrée)\n(entité [cabinet] [nom : texte] [adresse de courriel : texte] [serveur de courriel : texte] " \
                   "[compte de courriel : texte] [clé de courriel : secret])\n"
#define RELEVE "Quand un courriel arrive dans la messagerie du cabinet conservé :\n"
#define RELEVE_ARBRE "(échéance «quand un courriel arrive dans la messagerie du cabinet conservé» (le-conservé [cabinet]) "
static void essais_releve(void) {
    V(MESS RELEVE "    Afficher l'objet du courriel reçu.\n    Afficher l'expéditeur annoncé du courriel reçu.\n",
      MESS_ARBRE RELEVE_ARBRE "(bloc (afficher (courriel-reçu objet)) (afficher (courriel-reçu expéditeur annoncé))))");
    V(MESS RELEVE "    Afficher le texte du courriel reçu.\n    Afficher la date du courriel reçu.\n    Afficher l'heure du courriel reçu.\n"
      "    Afficher l'identifiant du courriel reçu.\n    Afficher les pièces jointes du courriel reçu.\n",
      MESS_ARBRE RELEVE_ARBRE "(bloc (afficher (courriel-reçu texte)) (afficher (courriel-reçu date)) (afficher (courriel-reçu heure)) "
      "(afficher (courriel-reçu identifiant)) (afficher (courriel-reçu pièces jointes))))");
    /* les pièces jointes se comptent */
    V(MESS RELEVE "    Afficher le nombre de pièces jointes du courriel reçu.\n",
      MESS_ARBRE RELEVE_ARBRE "(bloc (afficher (nombre-de (courriel-reçu pièces jointes)))))");
    /* « de », « d' », un « dont » : la clé suit l'écrit */
    V("La base est chiffrée.\nUne clinique, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n"
      "    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
      "Quand un courriel arrive dans la messagerie de la clinique conservée :\n    Afficher 1.\n",
      "(base chiffrée)\n(entité [clinique] [adresse de courriel : texte] [serveur de courriel : texte] [compte de courriel : texte] "
      "[clé de courriel : secret])\n(échéance «quand un courriel arrive dans la messagerie de la clinique conservée» (le-conservé "
      "[clinique]) (bloc (afficher 1)))");
    /* deux messageries, deux blocs */
    V(MESS RELEVE "    Afficher 1.\nQuand un courriel arrive dans la messagerie du cabinet conservé dont le nom = « B » :\n    Afficher 2.\n",
      MESS_ARBRE RELEVE_ARBRE "(bloc (afficher 1)))\n(échéance «quand un courriel arrive dans la messagerie du cabinet conservé dont le "
      "nom = « B »» (le-conservé [cabinet] (dont (= (champ-dont [nom]) «B»))) (bloc (afficher 2)))");
    /* les refus de l'en-tête */
    VE(MESS "Quand un courriel arrive :\n    Afficher 1.\n", 8, 26,
       "« dans la messagerie de … » attendu : « Quand un courriel arrive dans la messagerie du cabinet conservé : ».");
    VE(MESS "Quand un courriel arrive dans « boîte » :\n    Afficher 1.\n", 8, 31,
       "« Quand un courriel arrive dans la messagerie du cabinet conservé : » attendu.");
    VE(MESS "Quand un courriel arrive dans la messagerie :\n    Afficher 1.\n", 8, 45,
       "« Quand un courriel arrive dans la messagerie du cabinet conservé : » attendu.");
    VE(MESS RELEVE "    Afficher 1.\n" RELEVE "    Afficher 2.\n", 10, 1,
       "« Quand un courriel arrive dans la messagerie du cabinet conservé » existe déjà (ligne 8) : réunis les deux blocs.");
    /* deux écritures d'une même messagerie : une seule échéance, la clé est la forme canonique */
    VE(MESS "Quand un courriel arrive dans la messagerie du cabinet conservé dont le nom = « B » :\n    Afficher 1.\n"
       "Quand un courriel arrive dans la messagerie du cabinet conservé dont nom = « B » :\n    Afficher 2.\n", 10, 1,
       "« Quand un courriel arrive dans la messagerie du cabinet conservé dont le nom = « B » » existe déjà (ligne 8) : réunis les "
       "deux blocs.");
    VE("Un cabinet, conservé, a :\n    un nom (texte),\n    une adresse de courriel (texte).\n" RELEVE "    Afficher 1.\n", 4, 48,
       "La messagerie n'a pas de champ « serveur de courriel ».");
    VE(MESS "Le n vaut 3.\nQuand un courriel arrive dans la messagerie de n :\n    Afficher 1.\n", 9, 48,
       "« n » est une variable du programme : une échéance ne la voit pas.");
    VE(MESS "Quand un courriel arrive dans la messagerie de 3 :\n    Afficher 1.\n", 8, 48,
       "La messagerie est un objet conservé, avec ses champs de courriel (§ 22.27) : « … dans la messagerie du cabinet conservé : ».");
    /* les refus du bloc */
    VE(MESS RELEVE "    Afficher l'expéditeur du courriel reçu.\n", 9, 14,
       "L'expéditeur d'un courriel n'est pas prouvé : écris « l'expéditeur annoncé du courriel reçu ».");
    VE(MESS RELEVE "    Afficher le courriel reçu.\n", 9, 14,
       "« le courriel reçu » se lit par ses parties : l'expéditeur annoncé, l'objet, le texte, la date, l'heure, l'identifiant, "
       "les pièces jointes.");
    VE(MESS RELEVE "    Afficher la date prévue.\n", 9, 14, "Un courriel reçu n'a pas de date prévue : « la date du courriel reçu ».");
    VE(MESS RELEVE "    Afficher le fichier arrivé.\n", 9, 14, "« le fichier arrivé » ne vaut que dans « Quand un fichier arrive dans");
    VE(MESS RELEVE "    Le n vaut la réponse à « Nom ? ».\n", 9, 15, "Une échéance ne pose pas de question");
    /* hors du bloc */
    VE("Afficher l'objet du courriel reçu.\n", 1, 10, "« le courriel reçu » ne vaut que dans « Quand un courriel arrive dans … : ».");
    VE("Chaque jour à 7:00 :\n    Afficher le texte du courriel reçu.\n", 2, 14,
       "« le courriel reçu » ne vaut que dans « Quand un courriel arrive dans … : ».");
    /* aucun mot réservé : un nom déclaré, un champ gardent leur sens */
    V("Le courriel reçu vaut 3.\nAfficher le courriel reçu.\n", "(créer [courriel reçu] 3)\n(afficher [courriel reçu])");
    V("Une lettre, conservée, a : un objet (texte), un courriel reçu (texte).\nLe l vaut une nouvelle lettre :\n    L'objet vaut « a ».\n"
      "Afficher l'objet de l.\n",
      "(entité [lettre] [objet : texte] [courriel reçu : texte])\n(créer [l] (nouveau [lettre] ([objet] «a»)))\n(afficher (champ [objet] [l]))");
}
#undef RELEVE_ARBRE
#undef RELEVE
#undef MESS_ARBRE
#undef MESS

static void essais_dossier_surveille(void) {
    V("Quand un fichier arrive dans « à traiter » :\n    Afficher le nom de fichier du fichier arrivé.\n",
      "(échéance «quand un fichier arrive dans « à traiter »» (bloc (afficher (champ [nom de fichier] (fichier-arrivé)))))");
    V("Quand un fichier arrive dans « ~/Documents/Drogman/à transcrire » :\n    Afficher la taille du fichier arrivé.\n",
      "(échéance «quand un fichier arrive dans « ~/Documents/Drogman/à transcrire »» (bloc (afficher (champ [taille] (fichier-arrivé)))))");
    /* la clé : la barre finale et « ./ » en tête ne font pas un autre dossier */
    V("Quand un fichier arrive dans « ./entrée/ » :\n    Afficher 1.\n",
      "(échéance «quand un fichier arrive dans « entrée »» (bloc (afficher 1)))");
    V("Une note, conservée, a : un titre (texte), une pièce (fichier).\nQuand un fichier arrive dans « a » :\n"
      "    Le n vaut une nouvelle note :\n        Le titre vaut le nom de fichier du fichier arrivé.\n        La pièce vaut le fichier arrivé.\n"
      "    Conserver le n.\n",
      "(entité [note] [titre : texte] [pièce : fichier])\n(échéance «quand un fichier arrive dans « a »» (bloc (créer [n] (nouveau [note] "
      "([titre] (champ [nom de fichier] (fichier-arrivé))) ([pièce] (fichier-arrivé)))) (conserver [n])))");
    /* les refus */
    VE("Quand un fichier arrive dans dossier :\n    Afficher 1.\n", 1, 30,
       "Le dossier s'écrit entre guillemets, tel quel : « Quand un fichier arrive dans « à traiter » : ».");
    VE("Quand un fichier arrive dans (« a » suivi de « b ») :\n    Afficher 1.\n", 1, 30,
       "Le dossier s'écrit entre guillemets, tel quel : « Quand un fichier arrive dans « à traiter » : ».");
    VE("Quand un fichier arrive :\n    Afficher 1.\n", 1, 25, "« dans » attendu : « Quand un fichier arrive dans « à traiter » : ».");
    VE("Quand un fichier arrivé dans « a » :\n    Afficher 1.\n", 1, 18, "« Quand un fichier arrive dans « à traiter » : » attendu.");
    VE("Quand un fichier arrive dans « » :\n    Afficher 1.\n", 1, 30, "Le dossier surveillé a un nom : « Quand un fichier arrive dans « à traiter » : ».");
    VE("Quand un fichier arrive dans « a ».\n", 1, 35, "« : » attendu : une échéance s'écrit en bloc.");
    VE("Quand un fichier arrive dans « a » :\n    Afficher 1.\nQuand un fichier arrive dans « a/ » :\n    Afficher 2.\n", 3, 1,
       "« Quand un fichier arrive dans « a » » existe déjà (ligne 1) : réunis les deux blocs.");
    V("Quand un fichier arrive dans « a » :\n    Afficher 1.\nQuand un fichier arrive dans « b » :\n    Afficher 2.\n",
      "(échéance «quand un fichier arrive dans « a »» (bloc (afficher 1)))\n(échéance «quand un fichier arrive dans « b »» (bloc (afficher 2)))");
    VE("Si vrai :\n    Quand un fichier arrive dans « a » :\n        Afficher 1.\n", 2, 5, "Une formule se définit au premier niveau");
    VE("Le total vaut 3.\nQuand un fichier arrive dans « a » :\n    Afficher total.\n", 3, 14,
       "« total » est une variable du programme : une échéance ne la voit pas. Crée-la dans le bloc, ou lis la base.");
    VE("Quand un fichier arrive dans « a » :\n    Le n vaut la réponse à « Nom ? ».\n", 2, 15,
       "Une échéance ne pose pas de question : personne n'est devant l'écran.");
    VE("L'écran x montre :\n    un bouton « OK », qui ferme l'écran.\nQuand un fichier arrive dans « a » :\n    Ouvrir l'écran x.\n", 4, 5,
       "Une échéance n'ouvre rien : personne ne le verrait.");
    VE("Quand un fichier arrive dans « a » :\n    Afficher la date prévue.\n", 2, 14,
       "Un fichier arrivé n'a pas de date prévue : « aujourd'hui » suffit.");
    VE("Quand un fichier arrive dans « a » :\n    Afficher l'heure prévue.\n", 2, 14,
       "Un fichier arrivé n'a pas d'heure prévue : « maintenant » suffit.");
    /* « le fichier arrivé » : dans ce bloc seulement */
    VE("Afficher le fichier arrivé.\n", 1, 10, "« le fichier arrivé » ne vaut que dans « Quand un fichier arrive dans « … » : ».");
    VE("Chaque jour à 7:00 :\n    Afficher la taille du fichier arrivé.\n", 2, 27,
       "« le fichier arrivé » ne vaut que dans « Quand un fichier arrive dans « … » : ».");
    VE("Scénario « a » :\n    Afficher le fichier arrivé.\n", 2, 14, "« le fichier arrivé » ne vaut que dans");
    /* aucun mot réservé : « fichier », « fichier arrivé », « dossier » gardent leur sens */
    V("Le fichier arrivé vaut 3.\nAfficher le fichier arrivé.\n", "(créer [fichier arrivé] 3)\n(afficher [fichier arrivé])");
    V("Le dossier vaut « a ».\nAfficher le dossier.\n", "(créer [dossier] «a»)\n(afficher [dossier])");
    V("Le fichier vaut 2.\nAfficher le fichier + 1.\n", "(créer [fichier] 2)\n(afficher (+ [fichier] 1))");
    V("Pour classer un fichier :\n    Afficher le nom de fichier du fichier.\n",
      "(action [classer] ([fichier]) (bloc (afficher (champ [nom de fichier] [fichier]))))");
    V("Une pièce, conservée, a : un fichier arrivé (fichier).\nPour chaque pièce conservée :\n    Afficher la taille du fichier arrivé de la pièce.\n",
      "(entité [pièce] [fichier arrivé : fichier])\n(pour-chaque-conservé [pièce] (conservés [pièce]) (bloc (afficher (champ [taille] (champ [fichier arrivé] [pièce])))))");
    V("Quand un fichier arrive dans « a » :\n    Le fichier arrivé vaut 3.\n    Afficher le fichier arrivé.\n",
      "(échéance «quand un fichier arrive dans « a »» (bloc (créer [fichier arrivé] 3) (afficher [fichier arrivé])))");
    /* le geste du scénario */
    V("Quand un fichier arrive dans « à traiter » :\n    Afficher 1.\nScénario « s » :\n    On dépose le fichier « essais/a.wav » dans « à traiter ».\n",
      "(échéance «quand un fichier arrive dans « à traiter »» (bloc (afficher 1)))\n(scénario «s» (bloc (geste dépose «essais/a.wav» «à traiter»)))");
    VE("On dépose le fichier « a.wav » dans « b ».\n", 1, 1, "Un geste (« On clique sur … ») s'écrit dans un scénario (§ 9.7).");
    VE("Scénario « s » :\n    On dépose le fichier (« a » suivi de « .wav ») dans « b ».\n", 2, 26,
       "« On dépose le fichier « essais/court.wav » dans « à traiter ». » attendu : le fichier et le dossier, entre guillemets.");
    VE("Scénario « s » :\n    On dépose le fichier « a.wav » dans le dossier.\n", 2, 41,
       "« On dépose le fichier « essais/court.wav » dans « à traiter ». » attendu : le fichier et le dossier, entre guillemets.");
    /* une action nommée « on dépose », « on attend », « on rallume » garde son appel (art. 13) : le geste ne l'emporte
     * que si aucune action ne porte ce nom (défaut de la 3.52 pour « On attend » et « On rallume », corrigé en 3.54) */
    V("Pour on dépose :\n    Afficher 1.\nOn dépose.\n", "(action [on dépose] () (bloc (afficher 1)))\n(action-appel [on dépose])");
    V("Pour on attend :\n    Afficher 1.\nOn attend.\n", "(action [on attend] () (bloc (afficher 1)))\n(action-appel [on attend])");
    V("Pour on rallume :\n    Afficher 1.\nOn rallume.\n", "(action [on rallume] () (bloc (afficher 1)))\n(action-appel [on rallume])");
    /* les événements d'écran gardent leur sens et leurs refus */
    VE("Quand une chose arrive :\n    Afficher 1.\n", 1, 7, "« Quand on … » attendu");
    VE("Quand on dépose un fichier dans l'écran x :\n    Afficher 1.\n", 1, 10, "Événement attendu");
}

/* Les plans dessinés d'une ligne de temps (3.136, § 22.31, décision du 6 décembre 2026) : « , les plans dessinés d'après
 * le chemin du média, l'entrée et la vitesse ». Trois colonnes de fin : le chemin du fichier (un texte ou une vidéo),
 * l'entrée (des images) et la vitesse (un nombre) ; la ligne de temps dessine vignettes et forme d'onde comme Le Clap. */
#define DESSIN "Un média, conservé, a :\n    un chemin (texte),\n    un rush (vidéo), facultatif,\n    un poids (nombre entier).\n" \
               "Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n" \
               "    un média (média), facultatif,\n    une entrée (nombre entier),\n    une vitesse (nombre),\n" \
               "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n" \
               "    un nom (texte).\n"
#define DESSIN_ARBRE "(entité [média] [chemin : texte] [rush : vidéo facultatif] [poids : nombre entier])\n" \
                     "(entité [plan] [piste : nombre entier] [début : nombre entier] [durée : nombre entier] [média : média facultatif] " \
                     "[entrée : nombre entier] [vitesse : nombre] [ouverture au noir : nombre entier facultatif] " \
                     "[fermeture au noir : nombre entier facultatif] [nom : texte])\n"
static void essais_plans_dessines(void) {
    /* seule ; d'après une vidéo ; après les fondus et avant la coupe */
    V(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse.\n",
      DESSIN_ARBRE "(écran [du montage] (conservés [plan]))");
    V(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le rush du média, l'entrée et la vitesse.\n",
      DESSIN_ARBRE "(écran [du montage] (conservés [plan]))");
    V(DESSIN "L'écran du montage montre :\n    un bouton « Couper »,\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et "
      "la fermeture au noir, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, la coupe par « Couper ».\nQuand on clique sur « Couper » dans l'écran du montage :\n    Fermer l'écran.\n",
      DESSIN_ARBRE "(écran [du montage] (bouton « Couper ») (conservés [plan]))\n(quand clic « Couper » [du montage] (bloc (fermer-écran)))");
    /* ce que l'analyse refuse */
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés le chemin du média, l'entrée et la vitesse.\n", 16, 101,
       "Forme attendue : « , les plans dessinés d'après le chemin du média, l'entrée et la vitesse ».");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média et l'entrée.\n", 16, 101,
       "Forme attendue : « , les plans dessinés d'après le chemin du média, l'entrée et la vitesse ».");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée.\n", 16, 101,
       "Forme attendue : « , les plans dessinés d'après le chemin du média, l'entrée et la vitesse ».");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la teinte.\n", 16, 150,
       "Colonne « la teinte » : un champ de « plan », ou le champ d'un objet qu'il désigne (« le nom de la piste »).");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le poids du média, l'entrée et la vitesse.\n", 16, 118,
       "Un plan se dessine d'après le chemin de son fichier : « le poids du média » n'est ni un texte ni une vidéo.");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, la vitesse et la vitesse.\n", 16, 138,
       "L'entrée se compte en images : « la vitesse » n'est pas un nombre entier.");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et le nom.\n", 16, 150,
       "La vitesse est un nombre : « le nom » n'en est pas un.");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, les plans dessinés d'après le chemin du média, l'entrée et la vitesse.\n", 16, 162,
       "Les plans se dessinent une seule fois.");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, les fondus par l'ouverture au noir et la fermeture au noir.\n", 16, 162,
       "Les plans se dessinent après les fondus et avant la coupe : « …, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, la coupe par « Couper » ».");
    VE(DESSIN "L'écran du montage montre :\n    un bouton « Couper »,\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, la coupe par « Couper », les plans dessinés d'après le chemin du média, l'entrée et la vitesse.\n"
       "Quand on clique sur « Couper » dans l'écran du montage :\n    Fermer l'écran.\n", 17, 116,
       "Les plans se dessinent après les fondus et avant la coupe : ");
    VE(DESSIN "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, les plans dessinés d'après le chemin du média, l'entrée et la vitesse.\n", 16, 72,
       "Les plans se dessinent sur une ligne de temps : « …, avec la piste, le début, la durée et le nom, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse ».");
}

/* Les poignées de fondu d'une ligne de temps (3.124, § 22.31, décision du 6 décembre 2026) : la clause « , les fondus par
 * … et …, ou par … et … », l'événement « Quand on fond un plan dans l'écran X : » et le geste « On fond … ». */
#define FONDUS "Un plan, conservé, a :\n    une piste (nombre entier),\n    un début (nombre entier),\n    une durée (nombre entier),\n" \
               "    une ouverture au noir (nombre entier), facultative,\n    une fermeture au noir (nombre entier), facultative,\n" \
               "    un fondu entrant (nombre entier), facultatif,\n    un fondu sortant (nombre entier), facultatif,\n" \
               "    une nature (« vidéo » en bleu ou « image » en turquoise),\n    un nom (texte).\n"
#define FONDUS_ARBRE "(entité [plan] [piste : nombre entier] [début : nombre entier] [durée : nombre entier] [ouverture au noir : nombre entier facultatif] " \
                     "[fermeture au noir : nombre entier facultatif] [fondu entrant : nombre entier facultatif] [fondu sortant : nombre entier facultatif] " \
                     "[nature : texte] [nom : texte])\n"
static void essais_fondus(void) {
    /* la clause : une paire, deux paires, après les couleurs, avant la coupe */
    V(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n",
      FONDUS_ARBRE "(écran [du montage] (conservés [plan]))");
    V(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant et le fondu sortant.\n",
      FONDUS_ARBRE "(écran [du montage] (conservés [plan]))");
    V(FONDUS "L'écran du montage montre :\n    un bouton « Couper »,\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, "
      "les couleurs selon la nature, les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant et le fondu sortant, la coupe par « Couper ».\n"
      "Quand on clique sur « Couper » dans l'écran du montage :\n    Fermer l'écran.\n",
      FONDUS_ARBRE "(écran [du montage] (bouton « Couper ») (conservés [plan]))\n(quand clic « Couper » [du montage] (bloc (fermer-écran)))");
    /* ce que l'analyse refuse */
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus l'ouverture au noir et la fermeture au noir.\n", 12, 102,
       "Forme attendue : « , les fondus par l'ouverture au noir et la fermeture au noir ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir.\n", 12, 102,
       "Forme attendue : « , les fondus par l'ouverture au noir et la fermeture au noir ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant.\n", 12, 151,
       "Forme attendue : « , ou par le fondu entrant et le fondu sortant ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, ou le fondu entrant et le fondu sortant.\n", 12, 151,
       "Forme attendue : « , ou par le fondu entrant et le fondu sortant ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la teinte.\n", 12, 129,
       "Colonne « la teinte » : un champ de « plan », ou le champ d'un objet qu'il désigne (« le nom de la piste »).");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et le nom.\n", 12, 129,
       "Un fondu se compte en images : « le nom » n'est pas un nombre entier.");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, ou par la nature et le fondu sortant.\n", 12, 158,
       "Un fondu se compte en images : « la nature » n'est pas un nombre entier.");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, les fondus par le fondu entrant et le fondu sortant.\n", 12, 151,
       "Les fondus se disent une seule fois.");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, les couleurs selon la nature.\n", 12, 151,
       "Les fondus se disent après les couleurs et avant la coupe : « …, en ligne de temps, les couleurs selon la nature, les fondus par l'ouverture au noir et la fermeture au noir, la coupe par « Couper » ».");
    VE(FONDUS "L'écran du montage montre :\n    un bouton « Couper »,\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, la coupe par « Couper », les fondus par l'ouverture au noir et la fermeture au noir.\n", 13, 116,
       "Les fondus se disent après les couleurs et avant la coupe : ");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, les fondus par l'ouverture au noir et la fermeture au noir.\n", 12, 72,
       "Les fondus se disent sur une ligne de temps : « …, avec la piste, le début, la durée et le nom, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir ».");
    /* l'événement, ses deux valeurs d'arrivée (des nombres entiers), et ses refus */
    V(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n"
      "Quand on fond un plan dans l'écran du montage :\n    L'ouverture au noir du plan devient le fondu d'entrée d'arrivée de l'écran.\n"
      "    La fermeture au noir du plan devient le fondu de sortie d'arrivée de l'écran.\n",
      FONDUS_ARBRE "(écran [du montage] (conservés [plan]))\n"
      "(quand fond [plan] [du montage] (bloc (modifier-champ [ouverture au noir] [plan] (champ [fondu d'entrée d'arrivée] (écran-en-cours))) "
      "(modifier-champ [fermeture au noir] [plan] (champ [fondu de sortie d'arrivée] (écran-en-cours)))))");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps.\nQuand on fond un plan dans l'écran du montage :\n    Afficher 1.\n", 13, 15,
       "L'écran « du montage » n'a pas de fondus sur sa ligne de temps de « plan » : « …, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec le nom.\nQuand on fond un plan dans l'écran du montage :\n    Afficher 1.\n", 13, 15,
       "L'écran « du montage » n'a pas de ligne de temps de « plan ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\nQuand on fond un plan et un nombre dans l'écran du montage :\n    Afficher 1.\n", 13, 15,
       "Un seul objet : « Quand on fond un plan dans … ».");
    /* le geste d'un scénario : l'objet, puis deux expressions entières */
    V(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n"
      "Scénario « a » :\n    On fond le plan conservé dont le nom est « a » de 30 images en entrée et de 0 en sortie dans l'écran du montage.\n",
      FONDUS_ARBRE "(écran [du montage] (conservés [plan]))\n"
      "(scénario «a» (bloc (geste fond du montage (le-conservé [plan] (dont (= (champ-dont [nom]) «a»))) 30 0)))");
    V(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\n"
      "Scénario « a » :\n    Le p vaut le plan conservé dont le nom est « a ».\n    On fond le p de (10 + 5) images en entrée et de 1 image en sortie dans l'écran du montage.\n",
      FONDUS_ARBRE "(écran [du montage] (conservés [plan]))\n"
      "(scénario «a» (bloc (créer [p] (le-conservé [plan] (dont (= (champ-dont [nom]) «a»)))) (geste fond du montage [p] (groupe (+ 10 5)) 1)))");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\nScénario « a » :\n    On fond le plan conservé dont le nom est « a » dans l'écran du montage.\n", 14, 52,
       "« de 30 images en entrée et de 0 en sortie » attendu : les deux fondus de l'objet.");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\nScénario « a » :\n    On fond le plan conservé dont le nom est « a » de 30 images dans l'écran du montage.\n", 14, 65,
       "« en entrée » attendu : « de 30 images en entrée et de 0 en sortie ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\nScénario « a » :\n    On fond le plan conservé dont le nom est « a » de 30 images en entrée dans l'écran du montage.\n", 14, 75,
       "« et de 0 en sortie » attendu : le fondu de sortie.");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\nScénario « a » :\n    On fond le plan conservé dont le nom est « a » de 30 images en entrée et de 0 dans l'écran du montage.\n", 14, 83,
       "« en sortie » attendu : « de 30 images en entrée et de 0 en sortie ».");
    VE(FONDUS "L'écran du montage montre :\n    la liste des plans conservés, avec la piste, le début et la durée, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir.\nScénario « a » :\n    On fond le plan conservé dont le nom est « a » de 30 images en entrée et de 0 en sortie.\n", 14, 92,
       "« dans l'écran … » attendu.");
}

/* « L'application parle … » (conception 7, étape 1) : les langues de l'interface, une fois, au premier niveau. */
static void essais_langues(void) {
    V("L'application parle français.", "(langues français)");
    V("L'application parle français et allemand.", "(langues français allemand)");
    V("L'application parle anglais, français et allemand.", "(langues anglais français allemand)");
    V("L'application parle Anglais, Français et ALLEMAND.", "(langues anglais français allemand)");
    V("L'application parle italien, anglais, allemand et français.", "(langues italien anglais allemand français)");
    V("L'application parle français.\nAfficher 1.", "(langues français)\n(afficher 1)");
    V("Afficher 1.\nL'application parle français.", "(afficher 1)\n(langues français)");
    V("L'application parle français.\nL'écran x montre :\n    le texte « a ».",
      "(langues français)\n(écran [x] (texte « a »))");
    V("L'écran x montre :\n    le texte « a ».\nL'application parle allemand et français.",
      "(écran [x] (texte « a »))\n(langues allemand français)");
    VE("L'application parle français et roumain.", 1, 33, "« L'application parle » attend des langues connues : « roumain » n'en est pas une (français, allemand, italien ou anglais).");
    VE("L'application parle français.\nL'application parle allemand.", 2, 1, "« L'application parle … » se dit une seule fois.");
    VE("L'application parle français et français.", 1, 33, "« français » est nommé deux fois.");
    VE("Pour faire :\n    L'application parle français.\n", 2, 5, "« L'application parle … » s'écrit au premier niveau.");
    VE("L'application parle français, allemand.", 1, 31, "Forme attendue : « L'application parle anglais, français et allemand. »");
    VE("L'application parle.", 1, 20, "Langue attendue");
    V("L'application parle français, allemand, italien et anglais.", "(langues français allemand italien anglais)");
    VE("L'application parle français et allemand, anglais.", 1, 41, "inattendu, attendu : un point final");
    VE("L'application parle français et allemand et italien.", 1, 42, "inattendu, attendu : un point final");
    VE("L'application parle français, allemand, italien, anglais.", 1, 50, "Forme attendue : « L'application parle anglais, français et allemand. »");
    VE("L'application parle francais.", 1, 21, "« francais » n'en est pas une (français, allemand, italien ou anglais).");
    /* l'application reste un nom ordinaire ailleurs */
    V("L'application vaut 3.", "(créer [application] 3)");
    /* 3.128 : « Passer l'application en … », « la langue de l'application » */
    V("L'application parle français et allemand.\nPasser l'application en allemand.",
      "(langues français allemand)\n(passer-langue allemand)");
    V("L'application parle français et allemand.\nPasser l'application en Allemand.",
      "(langues français allemand)\n(passer-langue allemand)");
    V("L'application parle français et allemand.\nPasser l'application en italien.",
      "(langues français allemand)\n(passer-langue italien)");   /* une langue non parlée échoue à l'exécution, sorte langue */
    V("L'application parle français.\nPour changer :\n    Passer l'application en anglais.",
      "(langues français)\n(action [changer] () (bloc (passer-langue anglais)))");
    V("Afficher la langue de l'application.", "(afficher (langue-application))");
    V("L'application parle français.\nSi la langue de l'application = « français », afficher 1.",
      "(langues français)\n(si (= (langue-application) «français») (bloc (afficher 1)))");
    VE("Passer l'application en allemand.", 1, 1, "« Passer l'application » demande « L'application parle … » en tête du programme.");
    VE("L'application parle français.\nPasser l'application en klingon.", 2, 25,
       "« klingon » n'est pas une langue connue (français, allemand, italien ou anglais).");
    VE("L'application parle français.\nPasser l'application en de.", 2, 25,
       "« de » n'est pas une langue connue (français, allemand, italien ou anglais).");   /* les noms, pas les codes */
    VE("L'application parle français.\nPasser l'application en.", 2, 24, "Langue attendue");
    VE("L'application parle français.\nPasser l'application en allemand et italien.", 2, 34, "attendu");
    /* 3.158 : « , en allemand », « , dans la langue de x » à la fin d'un document (valeur, Ouvrir, Enregistrer), d'un
     * courriel (avant « et le texte suivant : »), d'un export ; une portée de langue autour */
#define PORTEE_SOURCE "L'application parle français et allemand.\nUn patient, conservé, a : un nom (texte), une langue (texte).\n" \
    "Le document de reçu montre :\n    le texte « Merci ».\n"
#define PORTEE_ARBRE "(langues français allemand)\n(entité [patient] [nom : texte] [langue : texte])\n(écran [document de reçu] (texte « Merci »))\n"
    V(PORTEE_SOURCE "Ouvrir le document de reçu, en allemand.", PORTEE_ARBRE "(dans-la-langue allemand (ouvrir [document de reçu]))");
    V(PORTEE_SOURCE "Ouvrir le document de reçu, en Allemand.", PORTEE_ARBRE "(dans-la-langue allemand (ouvrir [document de reçu]))");
    V(PORTEE_SOURCE "Ouvrir le document de reçu, en italien.",   /* une langue non parlée échoue à l'exécution, sorte langue */
      PORTEE_ARBRE "(dans-la-langue italien (ouvrir [document de reçu]))");
    V(PORTEE_SOURCE "Le x vaut « de ».\nOuvrir le document de reçu, dans la langue de x.",
      PORTEE_ARBRE "(créer [x] «de»)\n(dans-la-langue [x] (ouvrir [document de reçu]))");
    V(PORTEE_SOURCE "Le p vaut un nouveau patient.\nOuvrir le document de reçu, dans la langue du p.",
      PORTEE_ARBRE "(créer [p] (nouveau [patient]))\n(dans-la-langue [p] (ouvrir [document de reçu]))");
    V(PORTEE_SOURCE "Le d vaut le document de reçu, en allemand.",
      PORTEE_ARBRE "(créer [d] (dans-la-langue allemand (document « document de reçu »)))");
    V(PORTEE_SOURCE "Enregistrer le document de reçu dans « r.pdf », en allemand.",
      PORTEE_ARBRE "(dans-la-langue allemand (enregistrer (document « document de reçu ») «r.pdf»))");
    V(PORTEE_SOURCE "Le m vaut 1.\nEnvoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, et le texte « t », en allemand.",
      PORTEE_ARBRE "(créer [m] 1)\n(dans-la-langue allemand (courriel «a@b.ch» «o» [m] «t»))");
    V(PORTEE_SOURCE "Le m vaut 1.\nLe x vaut « de ».\nEnvoyer un courriel à « a@b.ch », avec l'objet « o », depuis m, dans la langue de x, "
      "et le texte suivant :\n    Bonjour.",
      PORTEE_ARBRE "(créer [m] 1)\n(créer [x] «de»)\n(dans-la-langue [x] (courriel «a@b.ch» «o» [m] (gabarit «Bonjour.»)))");
    V(PORTEE_SOURCE "Exporter les patients conservés dans « p.csv », en allemand.",
      PORTEE_ARBRE "(dans-la-langue allemand (exporter (conservés [patient]) «p.csv»))");
    VE("Le document de reçu montre :\n    le texte « Merci ».\nOuvrir le document de reçu, en allemand.", 3, 27,
       "« , en allemand » demande « L'application parle … » en tête du programme.");
    VE("Le document de reçu montre :\n    le texte « Merci ».\nLe x vaut « de ».\nOuvrir le document de reçu, dans la langue de x.", 4, 27,
       "« , dans la langue de … » demande « L'application parle … » en tête du programme.");
    VE(PORTEE_SOURCE "Ouvrir le document de reçu, en klingon.", 5, 32,
       "« klingon » n'est pas une langue connue (français, allemand, italien ou anglais).");
    VE(PORTEE_SOURCE "Ouvrir le document de reçu, en de.", 5, 32,
       "« de » n'est pas une langue connue (français, allemand, italien ou anglais).");   /* les noms, pas les codes */
#undef PORTEE_SOURCE
#undef PORTEE_ARBRE
    /* 3.163 : « la traduction de « … » avec … », un gabarit à trous ; un texte écrit entre guillemets, seul ; autant de valeurs
     * que de trous, numérotés de {1} sans en sauter ; un nom ou un champ « traduction » déclaré l'emporte */
#define GAB "L'application parle français et allemand.\n"
    V(GAB "Afficher la traduction de « Bonjour ».", "(langues français allemand)\n(afficher (traduction «Bonjour»))");
    V(GAB "Le m vaut « espèces ».\nAfficher la traduction de « , en {1}. » avec m.",
      "(langues français allemand)\n(créer [m] «espèces»)\n(afficher (traduction «, en {1}.» [m]))");
    V(GAB "Afficher la traduction de « {2} a payé {1} » avec 12 et « Ana ».",
      "(langues français allemand)\n(afficher (traduction «{2} a payé {1}» 12 «Ana»))");
    V(GAB "Afficher la traduction de « {1}, {2}, {3} » avec 1, 2 + 3 et « x ».",
      "(langues français allemand)\n(afficher (traduction «{1}, {2}, {3}» 1 (+ 2 3) «x»))");
    V(GAB "Afficher la traduction de « {1} {1} » avec 1.", "(langues français allemand)\n(afficher (traduction «{1} {1}» 1))");
    V(GAB "Afficher la traduction de « {1} » avec 1 suivi de « ! ».",   /* « suivi de » colle au gabarit, pas à la valeur */
      "(langues français allemand)\n(afficher (suivi (traduction «{1}» 1) «!»))");
    V(GAB "Afficher la traduction de « {1} » avec 1, sans passer à la ligne.",
      "(langues français allemand)\n(afficher-sans-ligne (traduction «{1}» 1))");
    V(GAB "Si la traduction de « {1} » avec 1 = « 1 », afficher 2.",
      "(langues français allemand)\n(si (= (traduction «{1}» 1) «1») (bloc (afficher 2)))");
    /* revue, fix 1 : la virgule qui ferme un « Si » en forme courte n'est pas celle de la liste */
    V(GAB "Le t vaut « a ».\nLe x vaut 1.\nLe y vaut 2.\n"
          "Si t = la traduction de « {1} » avec x, afficher la traduction de « {1} et {2} » avec x et y.",
      "(langues français allemand)\n(créer [t] «a»)\n(créer [x] 1)\n(créer [y] 2)\n"
      "(si (= [t] (traduction «{1}» [x])) (bloc (afficher (traduction «{1} et {2}» [x] [y]))))");
    /* « refuser « a » et « b » » n'est pas une phrase (sans gabarit non plus) : le refus est celui de « refuser », plus
       « « refuser » inconnu » */
    VE(GAB "Le t vaut « a ».\nLe x vaut 1.\nSi t ≠ la traduction de « {1} » avec x, refuser « a » et « b ».", 4, 55,
       "« et » relie deux conditions : ce qui précède n'est ni vrai ni faux.");
    V(GAB "Le t vaut « a ».\nLe x vaut 1.\nSi t ≠ la traduction de « {1} » avec x, refuser « a ».",
      "(langues français allemand)\n(créer [t] «a»)\n(créer [x] 1)\n(si (≠ [t] (traduction «{1}» [x])) (bloc (refuser «a»)))");
    V(GAB "Le t vaut « a ».\nLe x vaut 1.\nLe y vaut 2.\nLe z vaut 3.\n"
          "Si t = « a », afficher la traduction de « {1}, {2} ou {3} » avec x, y + 1 et z.",
      "(langues français allemand)\n(créer [t] «a»)\n(créer [x] 1)\n(créer [y] 2)\n(créer [z] 3)\n"
      "(si (= [t] «a») (bloc (afficher (traduction «{1}, {2} ou {3}» [x] (+ [y] 1) [z]))))");
    V(GAB "Le x vaut 1.\nLe y vaut 2.\nPour relancer :\n    Afficher 1.\nSi la traduction de « {1} » avec x ≠ « 1 », relancer.",
      "(langues français allemand)\n(créer [x] 1)\n(créer [y] 2)\n(action [relancer] () (bloc (afficher 1)))\n"
      "(si (≠ (traduction «{1}» [x]) «1») (bloc (action-appel [relancer])))");
    V(GAB "Le t vaut « a ».\nLe x vaut 1.\nLe y vaut 2.\nPour relancer un a et un b :\n    Afficher a.\n"
          "Si t = la traduction de « {1} » avec x, relancer x et y.",   /* « , relancer … et … » : une action déclarée */
      "(langues français allemand)\n(créer [t] «a»)\n(créer [x] 1)\n(créer [y] 2)\n(action [relancer] ([a] [b]) (bloc (afficher [a])))\n"
      "(si (= [t] (traduction «{1}» [x])) (bloc (action-appel [relancer] [x] [y])))");
    /* 3.168 : une action dont le nom commence par un article ne coupe pas « avec le total, le reste et la date » */
    V(GAB "Le total vaut 1.\nLe reste vaut 2.\nLa date vaut 3.\nPour le saluer :\n    Afficher 1.\n"
          "Afficher la traduction de « {1} {2} {3} » avec le total, le reste et la date.",
      "(langues français allemand)\n(créer [total] 1)\n(créer [reste] 2)\n(créer [date] 3)\n"
      "(action [le saluer] () (bloc (afficher 1)))\n(afficher (traduction «{1} {2} {3}» [total] [reste] [date]))");
    /* « d'« … » » : l'élision devant le guillemet */
    V(GAB "Afficher la traduction d'« Ouvrir ».", "(langues français allemand)\n(afficher (traduction «Ouvrir»))");
    /* revue, fix 3 : un champ « traduction » se lit toujours ; suivie d'un texte entre guillemets, c'est le gabarit */
    V(GAB "Un mot a : une traduction.\nLe m vaut un nouveau mot.\nAfficher la traduction du m.\n"
          "Afficher la traduction de « {1} » avec la traduction du m.",
      "(langues français allemand)\n(classe [mot] [traduction])\n(créer [m] (nouveau [mot]))\n(afficher (champ [traduction] [m]))\n"
      "(afficher (traduction «{1}» (champ [traduction] [m])))");
    V("Un mot a : une traduction.\nLe m vaut un nouveau mot.\nAfficher la traduction du m.",   /* le champ l'emporte */
      "(classe [mot] [traduction])\n(créer [m] (nouveau [mot]))\n(afficher (champ [traduction] [m]))");
    VE(GAB "Le m vaut « x ».\nAfficher la traduction de m.", 3, 27,
       "« la traduction de » attend un texte écrit entre guillemets : un texte calculé ne se donne pas au traducteur.");
    VE(GAB "Le m vaut « x ».\nAfficher la traduction du m.", 3, 24,
       "« la traduction de » attend un texte écrit entre guillemets : un texte calculé ne se donne pas au traducteur.");
    VE(GAB "Afficher la traduction de (« a » suivi de « b »).", 2, 27,
       "« la traduction de » attend un texte écrit entre guillemets : un texte calculé ne se donne pas au traducteur.");
    VE(GAB "Afficher la traduction de « , en {1}. » avec 1 et 2.", 2, 27, "« , en {1}. » a 1 trou : 2 valeurs sont données.");
    VE(GAB "Afficher la traduction de « , en {1}. ».", 2, 27, "« , en {1}. » a 1 trou : aucune valeur n'est donnée.");
    VE(GAB "Afficher la traduction de « Bonjour » avec 1.", 2, 27, "« Bonjour » n'a aucun trou : 1 valeur est donnée.");
    VE(GAB "Afficher la traduction de « {1} {2} » avec 1, 2 et 3.", 2, 27, "« {1} {2} » a 2 trous : 3 valeurs sont données.");
    VE(GAB "Afficher la traduction de « {1} {3} » avec 1 et 2.", 2, 27,
       "« {1} {3} » n'a pas de trou {2} : ses trous se numérotent à partir de {1}, sans en sauter.");
    VE(GAB "Afficher la traduction de « {0} » avec 1.", 2, 27,
       "« {0} » écrit {0} : ses trous se numérotent à partir de {1}, sans en sauter.");
    /* revue finale, ruling : sans « L'application parle … », tout se lit comme avant (anti-but) ; un calcul « traduction »
     * visible l'emporte sur le gabarit (charte, art. 13.2) */
    /* 3.168 : le refus nomme la déclaration qui manque, au lieu de « « traduction de » inconnu. » */
    VE("Afficher la traduction de « Bonjour ».", 1, 10,
       "« la traduction de « … » » demande « L'application parle … » en tête du programme.");
    VE("Afficher la traduction d'« Ouvrir ».", 1, 10,
       "« la traduction de « … » » demande « L'application parle … » en tête du programme.");
    /* un texte calculé, sans déclaration : le message d'avant, rien ne change */
    VE("Afficher la traduction de x.", 1, 13, "« traduction de x » inconnu.");
    V("La traduction d'un texte vaut le texte suivi de « ! ».\nAfficher la traduction de « mot ».",
      "(calcul [traduction] ([texte]) (suivi [texte] «!»))\n(afficher (appel [traduction] «mot»))");
    V(GAB "La traduction d'un texte vaut le texte suivi de « ! ».\nAfficher la traduction de « mot ».",
      "(langues français allemand)\n(calcul [traduction] ([texte]) (suivi [texte] «!»))\n(afficher (appel [traduction] «mot»))");
    /* 3.163 : le bloc « Dans la langue de x : », une portée de langue autour d'une suite de phrases (« du », « d' », « de ») ;
     * « Dans les v, … » reste l'écriture dans une table (§ 13.11, essais plus bas) */
    V(GAB "Le x vaut « de ».\nDans la langue de x :\n    Afficher 1.\n    Afficher 2.\nAfficher 3.",
      "(langues français allemand)\n(créer [x] «de»)\n(dans-la-langue [x] (bloc (afficher 1) (afficher 2)))\n(afficher 3)");
    V(GAB "Un patient a : une langue.\nLe p vaut un nouveau patient.\nDans la langue du p :\n    Afficher 1.",
      "(langues français allemand)\n(classe [patient] [langue])\n(créer [p] (nouveau [patient]))\n"
      "(dans-la-langue [p] (bloc (afficher 1)))");
    V(GAB "Dans la langue d'« allemand » :\n    Dans la langue de « français » :\n        Afficher 1.\n    Afficher 2.",
      "(langues français allemand)\n(dans-la-langue «allemand» (bloc (dans-la-langue «français» (bloc (afficher 1))) (afficher 2)))");
    VE("Le x vaut « de ».\nDans la langue de x :\n    Afficher 1.", 2, 1,
       "« Dans la langue de … » demande « L'application parle … » en tête du programme.");
    VE(GAB "Le x vaut « de ».\nDans la langue de x, afficher 1.", 3, 20,
       "« Dans la langue de x » ouvre un bloc : écris « Dans la langue du patient : », puis les phrases sur les lignes "
       "suivantes, indentées.");
    VE(GAB "Le x vaut « de ».\nDans la langue de x :\nAfficher 1.", 4, 1, "Bloc vide");
#undef GAB
    /* 3.143 : « un choix de langue », un élément d'écran sans texte ; il demande au moins deux langues déclarées plus haut */
    V("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue,\n    le texte « t ».",
      "(langues français allemand)\n(écran [x] (choix-langue) (texte « t »))");
    V("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue, visible si vrai.",
      "(langues français allemand)\n(écran [x] (choix-langue (visible-si vrai)))");
    V("L'application parle français et allemand.\nL'écran x montre :\n    le menu « Réglages » :\n        un choix de langue,\n"
      "        un bouton « OK ».\nQuand on clique sur « OK » dans l'écran x :\n    Fermer l'écran.",
      "(langues français allemand)\n(écran [x] (fin-bloc)) (choix-langue) (bouton « OK ») (fin-bloc))\n"
      "(quand clic « OK » [x] (bloc (fermer-écran)))");   /* le menu se décrit ainsi depuis 2.x */
    V("L'application parle français et allemand.\nL'écran x montre :\n    en position libre :\n"
      "        un choix de langue, à 10 de la gauche et 20 du haut.",
      "(langues français allemand)\n(écran [x] (position-libre) (choix-langue @10,20) (fin-bloc))");
    VE("L'écran x montre :\n    un choix de langue.", 2, 5,
       "« un choix de langue » demande « L'application parle … » en tête du programme.");
    VE("L'application parle français.\nL'écran x montre :\n    un choix de langue.", 3, 5,
       "« un choix de langue » n'a rien à choisir : l'application ne parle qu'une langue.");
    V("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue, actif si vrai.",
      "(langues français allemand)\n(écran [x] (choix-langue (actif-si vrai)))");
    VE("L'application parle français et allemand.\nLe document de reçu montre :\n    un choix de langue.", 3, 5,
       "Un document se lit sur papier");
    VS("L'application parle français et allemand.\nL'écran x montre :\n    le menu « M » :\n        ", "un bouton « | un choix de langue");
    /* 3.143 : le geste d'un scénario, « On choisit l'allemand dans le choix de langue de l'écran X. » */
    V("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue.\n"
      "Scénario « s » :\n    On choisit l'allemand dans le choix de langue de l'écran x.",
      "(langues français allemand)\n(écran [x] (choix-langue))\n(scénario «s» (bloc (geste langue [allemand] x)))");
    V("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue.\n"
      "Scénario « s » :\n    On choisit le français dans le choix de langue de l'écran x.",
      "(langues français allemand)\n(écran [x] (choix-langue))\n(scénario «s» (bloc (geste langue [français] x)))");
    VE("L'application parle français et allemand.\nL'écran x montre :\n    un choix de langue.\n"
       "Scénario « s » :\n    On choisit l'italien dans le choix de langue de l'écran x.", 5, 18,
       "L'application ne parle pas italien : elle parle français et allemand.");
    VE("L'application parle français et allemand.\nL'écran x montre :\n    le texte « t ».\n"
       "Scénario « s » :\n    On choisit l'allemand dans le choix de langue de l'écran x.", 5, 5,
       "L'écran x n'a pas de choix de langue.");
    /* passer reste la sortie de boucle ailleurs */
    V("Pour chaque i de 1 à 3 :\n    Si i = 2, passer au tour suivant.",
      "(pour-chaque [i] 1 3 (bloc (si (= [i] 2) (bloc (passer)))))");
    /* 3.133 : le catalogue des traductions, dans le programme ou dans un fichier à côté */
    V("L'application parle français et allemand.\nEn allemand, « Facture » se dit « Rechnung ».",
      "(langues français allemand)\n(traduction allemand «Facture» «Rechnung»)");
    V("L'application parle français et allemand.\nEn Allemand, « à payer » se dit « zu bezahlen ».",
      "(langues français allemand)\n(traduction allemand «à payer» «zu bezahlen»)");
    V("L'application parle français, italien et anglais.\nEn anglais, « Facture » se dit « Invoice ».\n"
      "En italien, « Facture » se dit « Fattura ».",
      "(langues français italien anglais)\n(traduction anglais «Facture» «Invoice»)\n(traduction italien «Facture» «Fattura»)");
    V("L'application parle français et allemand.\nLes traductions se lisent dans « traductions.csv ».",
      "(langues français allemand)\n(traductions «traductions.csv»)");
    VE("En allemand, « Facture » se dit « Rechnung ».", 1, 1,
       "« En allemand, … se dit … » demande « L'application parle … » en tête du programme.");
    VE("En allemand, « Facture » se dit « Rechnung ».\nL'application parle français et allemand.", 1, 1,
       "« En allemand, … se dit … » demande « L'application parle … » en tête du programme.");
    VE("L'application parle français et allemand.\nEn italien, « Facture » se dit « Fattura ».", 2, 4,
       "L'application ne parle pas italien : elle parle français et allemand.");
    VE("L'application parle allemand.\nEn anglais, « Facture » se dit « Invoice ».", 2, 4,
       "L'application ne parle pas anglais : elle parle allemand.");
    VE("L'application parle français.\nEn klingon, « Facture » se dit « Rechnung ».", 2, 4,
       "« klingon » n'est pas une langue connue (français, allemand, italien ou anglais).");
    VE("L'application parle français.\nEn de, « Facture » se dit « Rechnung ».", 2, 4,
       "« de » n'est pas une langue connue (français, allemand, italien ou anglais).");   /* les noms, pas les codes */
    VE("L'application parle français et allemand.\nEn français, « Facture » se dit « Facture ».", 2, 4,
       "« En français » ne se dit pas : le texte entre guillemets est déjà le français.");
    VE("L'application parle français et allemand.\nPour faire :\n    En allemand, « a » se dit « b ».", 3, 5,
       "« En allemand, … se dit … » s'écrit au premier niveau.");
    VE("L'application parle français et allemand.\nEn allemand, « Facture » vaut « Rechnung ».", 2, 26,
       "Forme attendue : « En allemand, « Facture » se dit « Rechnung ». »");
    VE("L'application parle français et allemand.\nEn allemand, facture se dit « Rechnung ».", 2, 14,
       "Forme attendue : « En allemand, « Facture » se dit « Rechnung ». »");
    VE("L'application parle français et allemand.\nEn allemand, « Facture » se dit « ».", 2, 33,
       "Traduction vide : sans traduction, le français s'affiche.");
    VE("Les traductions se lisent dans « traductions.csv ».", 1, 1,
       "« Les traductions se lisent dans … » demande « L'application parle … » en tête du programme.");
    VE("L'application parle français et allemand.\nLes traductions se lisent dans « a.csv ».\n"
       "Les traductions se lisent dans « b.csv ».", 3, 1, "« Les traductions se lisent dans … » se dit une seule fois.");
    VE("L'application parle français et allemand.\nLes traductions se lisent dans « ».", 2, 32, "Nom de fichier vide.");
    VE("L'application parle français et allemand.\nLes traductions se lisent dans « ../x.csv ».", 2, 32,
       "Le catalogue « ../x.csv » doit être dans le dossier du programme.");
    VE("L'application parle français et allemand.\nLes traductions se lisent dans « textes/../../x.csv ».", 2, 32,
       "Le catalogue « textes/../../x.csv » doit être dans le dossier du programme.");
    VE("L'application parle français et allemand.\nLes traductions se lisent dans « /tmp/x.csv ».", 2, 32,
       "Le catalogue « /tmp/x.csv » doit être dans le dossier du programme.");
    VE("L'application parle français et allemand.\nLes traductions se lisent dans « C:\\x.csv ».", 2, 32,
       "Le catalogue « C:\\x.csv » doit être dans le dossier du programme.");
    VE("L'application parle français et allemand.\nLes traductions se lisent dans « ..\\x.csv ».", 2, 32,
       "Le catalogue « ..\\x.csv » doit être dans le dossier du programme.");
    V("L'application parle français et allemand.\nLes traductions se lisent dans « textes/traductions.csv ».",
      "(langues français allemand)\n(traductions «textes/traductions.csv»)");   /* un sous-dossier reste dedans */
    V("L'application parle français et allemand.\nLes traductions se lisent dans « ..traductions.csv ».",
      "(langues français allemand)\n(traductions «..traductions.csv»)");   /* « .. » seul fait un segment, pas un préfixe */
    VE("L'application parle français et allemand.\nPour faire :\n    Les traductions se lisent dans « t.csv ».", 3, 5,
       "« Les traductions se lisent dans … » s'écrit au premier niveau.");
}

int main(void) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif

    /* --- Exemple de la spécification (§ 2.1, § 4) --- */
    V("Le prix unitaire vaut 12,50.\n"
      "La quantité vaut 3.\n"
      "Le total vaut prix unitaire × quantité.\n"
      "Le total devient total + 5.\n"
      "Afficher « Total à payer : » puis le total.",
      "(créer [prix unitaire] 12.50)\n"
      "(créer [quantité] 3)\n"
      "(créer [total] (× [prix unitaire] [quantité]))\n"
      "(modifier [total] (+ [total] 5))\n"
      "(afficher «Total à payer :» [total])");
    V("", "");
    V("Remarque : seulement une remarque", "(remarque «seulement une remarque»)");

    /* --- Priorités et associativité (§ 3.1) --- */
    V("Le x vaut 1 + 2 × 3.", "(créer [x] (+ 1 (× 2 3)))");
    V("Le x vaut 10 − 3 − 2.", "(créer [x] (− (− 10 3) 2))");
    V("Le x vaut 8 ÷ 4 ÷ 2.", "(créer [x] (÷ (÷ 8 4) 2))");
    V("Le x vaut 2 ^ 3 ^ 2.", "(créer [x] (^ 2 (^ 3 2)))");
    V("Le x vaut 2 × 3 ^ 2.", "(créer [x] (× 2 (^ 3 2)))");
    V("Le x vaut −2 ^ 2.", "(créer [x] (− (^ 2 2)))");
    V("Le x vaut (−2) ^ 2.", "(créer [x] (^ (groupe (− 2)) 2))");
    V("Le x vaut 2 × −3.", "(créer [x] (× 2 (− 3)))");
    V("Le x vaut 3 – 1.", "(créer [x] (− 3 1))");
    V("Le x vaut 2 ^ −1.", "(créer [x] (^ 2 (− 1)))");
    V("Le x vaut −2 ^ −2.", "(créer [x] (− (^ 2 (− 2))))");
    V("Le x vaut - - 3.", "(créer [x] (− (− 3)))");
    V("Le x vaut (1 + 2) × 3.", "(créer [x] (× (groupe (+ 1 2)) 3))");
    V("Le x vaut 2 * 3 / 4 - 1.", "(créer [x] (− (÷ (× 2 3) 4) 1))");

    /* --- Noms composés, plus longue correspondance (§ 2.2) --- */
    V("Le prix vaut 1.\nLe prix unitaire vaut 2.\n"
      "Le x vaut prix unitaire × 2.\nLe y vaut prix × 2.",
      "(créer [prix] 1)\n(créer [prix unitaire] 2)\n"
      "(créer [x] (× [prix unitaire] 2))\n(créer [y] (× [prix] 2))");
    V("Le prix de l'article vaut 5.\nLa date de la vente vaut 3.\n"
      "Afficher le prix de l'article puis la date de la vente.",
      "(créer [prix de l'article] 5)\n(créer [date de la vente] 3)\n"
      "(afficher [prix de l'article] [date de la vente])");

    /* --- Articles, élision, casse (§ 2.3, charte art. 4) --- */
    V("Le prix vaut 2.\nLa quantité vaut 3.\nLe total vaut le prix × la quantité.",
      "(créer [prix] 2)\n(créer [quantité] 3)\n(créer [total] (× [prix] [quantité]))");
    V("L'addition vaut 5.\nLe x vaut l'addition + 1.",
      "(créer [addition] 5)\n(créer [x] (+ [addition] 1))");
    V("LE TOTAL VAUT 3.\nAfficher Le Total.", "(créer [total] 3)\n(afficher [total])");
    V("L’addition vaut 5.\nLa addition devient 6.\nLa addition devient 7.",
      "(créer [addition] 5)\n(modifier [addition] 6)\n(modifier [addition] 7)");

    /* --- Afficher (§ 4) --- */
    V("Afficher « a » puis 1 + 1 puis « b ».", "(afficher «a» (+ 1 1) «b»)");
    V("Afficher 3.", "(afficher 3)");

    /* --- Remarques (§ 1.7) --- */
    V("Remarque : début\nLe x vaut 1.\nRemarque : fin",
      "(remarque «début»)\n(créer [x] 1)\n(remarque «fin»)");

    /* --- Plusieurs phrases sur une ligne, une phrase sur plusieurs lignes --- */
    V("Le a vaut 1. Le b vaut a + 1.", "(créer [a] 1)\n(créer [b] (+ [a] 1))");
    V("Le a vaut 1\n  + 2.", "(créer [a] (+ 1 2))");

    /* --- Erreurs de référence (§ 6) --- */
    /* Listes et rangs (§ 13.10) */
    /* Scénarios (§ 9.7) */
    V("Scénario « a » :\n    Le x vaut 1.\n    Vérifier que x = 1.", "(scénario «a» (bloc (créer [x] 1) (vérifier (= [x] 1))))");
    /* Contrats d'aptitude (§ 13.7 bis) */
    V("Une chose payable a :\n    un montant.\nUne chose payable doit savoir : le montant dû d'une chose payable.\n"
      "Une chose payable doit savoir : encaisser une chose payable et un mode.\nLe montant dû d'une chose payable vaut 1.\n"
      "Pour encaisser une chose payable et un mode :\n    Afficher mode.",
      "(aptitude [payable] [montant])\n(contrat payable calcul [montant dû] ([chose]))\n(contrat payable action [encaisser] ([chose] [mode]))\n"
      "(calcul [montant dû] ([chose]) 1)\n(action [encaisser] ([chose] [mode]) (bloc (afficher [mode])))");
    /* Types nommés (§ 16.16) : un champ « (état) » a les valeurs permises du type */
    V("Un état est « a » ou « b ».\nUne tâche, conservée, a : un statut (état).\nLe p (état) vaut « a ».\nLe p devient « b ».",
      "(type état «a|b»)\n(entité [tâche] [statut : texte])\n(créer [p] «a»)\n(modifier [p] «b»)");
    /* Paramètres facultatifs (§ 9.3 bis) : l'appel porte tous les paramètres, la valeur de départ recopiée */
    V("Pour relancer un c, avec un délai de 30 :\n    Afficher délai.\nRelancer 1.\nRelancer 1, avec le délai de 2.",
      "(action [relancer] ([c] [délai]) (bloc (afficher [délai])))\n(action-appel [relancer] 1 30)\n(action-appel [relancer] 1 2)");
    /* Trier (§ 13.12) ; le genre écrit ne paraît pas dans l'arbre */
    V("Les n valent la liste 2 et 1.\nAfficher les n triées puis les n triés par ordre décroissant puis les n triés par nom décroissant.\n"
      "Pour chaque x parmi les n triés, afficher x.",
      "(créer [n] (liste 2 1))\n(afficher (tri [n]) (tri-décroissant [n]) (tri-décroissant [n] nom))\n"
      "(pour-chaque-ligne [x] (tri [n]) (bloc (afficher [x])))");
    V("Le poids d'un m vaut m.\nLes n valent la liste 2 et 1.\nAfficher les n triés par le calcul poids décroissant.",
      "(calcul [poids] ([m]) [m])\n(créer [n] (liste 2 1))\n(afficher (tri-décroissant [n] calcul poids))");
    /* § 3.7 */
    V("Les n valent la liste 1 et 2.\nAfficher la racine carrée de 2 puis le plus grand de 1, de 2 et de 3.\n"
      "Afficher la somme des n puis la moyenne des n puis le plus grand élément des n puis le plus petit élément des n.",
      "(créer [n] (liste 1 2))\n(afficher (racine 2) (plus-grand 1 2 3))\n"
      "(afficher (somme [n]) (moyenne [n]) (plus-grand-élément [n]) (plus-petit-élément [n]))");
    /* Le texte suivant (§ 4.7) */
    V("Le n vaut 2.\nLe x vaut le texte suivant :\n    a {n + 1} {{b}}\nAfficher le texte suivant :\n    {x}",
      "(créer [n] 2)\n(créer [x] (gabarit «a » (+ [n] 1) « {b}»))\n(afficher (gabarit [x]))");
    V("Le texte vaut vrai.\nSi le texte :\n    Afficher 1.", "(créer [texte] vrai)\n(si [texte] (bloc (afficher 1)))");
    VE("Le x vaut le texte suivant :\nAfficher x.", 1, 28, "« le texte suivant : » attend ses lignes à la suite, plus indentées.");
    VE("Le x vaut le texte suivant :\n    a {1 2} b", 2, 10, "« } » attendu : une seule expression entre accolades");
    /* Les sortes d'échec (§ 18.2) */
    V("Essayer :\n    Afficher 1.\nEn cas d'échec d'unicité ou de réseau :\n    Afficher la sorte de l'échec.\nEn cas d'échec, afficher 2.",
      "(essayer (bloc (afficher 1)) échec-de unicité|réseau (bloc (afficher (sorte-échec))) échec (bloc (afficher 2)))");
    VE("Essayer :\n    Afficher 1.\nEn cas d'échec de unicite, afficher 2.", 3, 19,
       "« unicite » n'est pas une sorte d'échec : division, nombre, lecture, absence, clé, rang, texte, unicité, lien, fichier, "
       "réseau, port, saisie, refus, commande, natif, conflit, langue ou autre.");
    VE("Essayer :\n    Afficher 1.\nEn cas d'échec de réseau, afficher 2.\nEn cas d'échec de fichier ou de réseau, afficher 3.", 4, 33,
       "La sorte « réseau » a déjà son bloc, ligne 3.");
    VE("Essayer :\n    Afficher 1.\nEn cas d'échec, afficher 2.\nEn cas d'échec de réseau, afficher 3.", 4, 1,
       "« En cas d'échec » sans sorte vient après les blocs qui en ont une.");
    VE("Afficher la sorte de l'échec.", 1, 10, "« la sorte de l'échec » ne s'emploie que dans un bloc « En cas d'échec ».");
    /* Tables (§ 13.11) */
    V("Les t valent la table où « a » vaut 1 et « b » vaut 2.\nLes v valent une table vide.\nDans les v, « x » vaut 0.\n"
      "Dans les v, « x » devient la valeur de « x » dans les v + 1.\nLes t perdent « a ».\nAfficher les clés des t puis les valeurs des t.\n"
      "Pour chaque k parmi les clés des t, afficher k.\nAfficher le nombre de t puis (« a » est parmi les clés des t).",
      "(créer [t] (table «a» 1 «b» 2))\n(créer [v] (table))\n(modifier [v] (vaut-dans [v] «x» 0))\n"
      "(modifier [v] (devient-dans [v] «x» (+ (valeur «x» [v]) 1)))\n(modifier [t] (perd-clé [t] «a»))\n"
      "(afficher (clés [t]) (valeurs [t]))\n(pour-chaque-ligne [k] (clés [t]) (bloc (afficher [k])))\n"
      "(afficher (nombre-de [t]) (groupe (? «a» (clés [t]))))");
    V("Un client a : une valeur.\nLe c vaut un nouveau client.\nAfficher la valeur du c.",
      "(classe [client] [valeur])\n(créer [c] (nouveau [client]))\n(afficher (champ [valeur] [c]))");
    VE("Les t valent une table vide.\nLes t gagnent 1.", 2, 7, "Une table ne gagne pas : écris « Dans les t, … vaut … ».");
    VE("Les t valent une table vide.\nSi 1 est parmi les t, afficher 1.", 2, 20, "« t » est une table : « parmi les clés des t ».");
    VE("Les c valent 1 et 2.\nLes c deviennent une table vide.", 2, 5, "« c » n'est pas une table : il ne devient pas une table.");
    VE("Les t valent une table vide.\nLes t deviennent 1 et 2.", 2, 18, "« t » est une table : « une table vide » ou « la table où … vaut … ».");
    VE("Le x vaut 1.\nDans les x, 1 vaut 2.", 2, 6, "« Dans » ouvre « Dans les tarifs, « a » vaut 1. » : une table attendue (§ 13.11).");
    VE("Les t valent une table vide.\nDans les t « a » vaut 1.", 2, 12, "Virgule attendue : « Dans les tarifs, « a » vaut 1. »");
    VE("Les t valent une table vide.\nDans les t, « a » est 1.", 2, 19, "« vaut » (une clé nouvelle) ou « devient » (une clé présente) attendu.");
    VE("Pour dans un x :\n    Afficher 1.", 1, 6, "« dans » commence une construction du langage");
    /* Découper un texte (§ 4.6) */
    V("La r vaut « FA; ».\nAfficher la r après « F » avant « ; ».\nAfficher les caractères 1 à 2 de la r.\n"
      "Afficher le 2e caractère de la r puis le dernier caractère de la r.\nAfficher les 2 premiers caractères de la r.\n"
      "Afficher la position de « A » dans la r.\nLes c valent les morceaux de la r séparés par « A ».",
      "(créer [r] «FA;»)\n(afficher (avant (après [r] «F») «;»))\n(afficher (caractères [r] 1 2))\n"
      "(afficher (caractère [r] 2) (dernier-caractère [r]))\n(afficher (début [r] 2))\n(afficher (position «A» [r]))\n"
      "(créer [c] (morceaux [r] «A»))");
    V("Le jour après vaut 1.\nLe jour avant vaut jour après + 1.", "(créer [jour après] 1)\n(créer [jour avant] (+ [jour après] 1))");
    VE("Afficher le 0e caractère de « a ».", 1, 13, "Le premier caractère a le rang 1 : « le 1er caractère ».");
    VE("Afficher le 1re caractère de « a ».", 1, 13, "« caractère » est masculin : écris « 1er ».");
    VE("Afficher les caractères 1 2 de « a ».", 1, 27, "« à » attendu : « les caractères 3 à 7 de t ».");
    VE("Afficher la position de « a » en « b ».", 1, 31, "« dans » attendu : « la position de « x » dans t ».");
    VE("Afficher les morceaux de « a » par « b ».", 1, 32, "« séparés par » attendu");
    V("Les étapes valent la liste « a », « b » et « a ».\nLes v valent une liste vide.\nAfficher le 3e élément des étapes.\n"
      "Afficher le premier élément des étapes puis le dernier élément des v.\nAfficher l'élément de rang 1 + 1 des étapes.",
      "(créer [étapes] (liste «a» «b» «a»))\n(créer [v] (liste))\n(afficher (rang [étapes] 3))\n"
      "(afficher (premier [étapes]) (dernier [v]))\n(afficher (rang [étapes] (+ 1 1)))");
    V("Les m valent les mots de « a b ».\nLes c valent 1 et 2.\nAfficher le 1er élément des c.",
      "(créer [m] (mots «a b»))\n(créer [c] (ensemble 1 2))\n(afficher (rang [c] 1))");
    VE("Les l valent la liste 1.\nAfficher le 0e élément des l.", 2, 13, "Le premier élément a le rang 1 : « le 1er élément ».");
    VE("Les l valent la liste 1.\nAfficher le 1re élément des l.", 2, 13, "« élément » est masculin : écris « 1er ».");
    VE("Le x vaut 3.\nAfficher le 2e élément des x.", 2, 24, "« le 3e élément des … » : une liste ou un ensemble attendu");
    VE("Les c valent 1 et 2.\nLes c deviennent la liste 1 et 1.", 2, 18, "« c » est un ensemble : il ne devient pas une liste.");
    VE("Les c valent 1 et 2.\nLes c deviennent une liste vide.", 2, 18, "« c » est un ensemble : il ne devient pas une liste.");
    VE("Les c valent 1 et 2.\nLes c deviennent les mots de « a ».", 2, 18, "« c » est un ensemble : il ne devient pas une liste.");
    VE("Les l valent la liste 1.\nLes l deviennent un ensemble vide.", 2, 18, "« l » est une liste : « une liste vide ».");
    VE("Les l valent la liste 1.\nLes c valent 1.\nLes l deviennent les c.", 3, 18,
       "« l » est une liste et « c » un ensemble : l'un ne devient pas l'autre.");
    VE("Le total vaut 3.\nLe total vaut 4.", 2, 4,
       "« total » existe déjà (ligne 1). Pour le modifier, écris : Le total devient …");
    VE("Le total devient 4.", 1, 4,
       "« total » n'existe pas. Pour le créer, écris : Le total vaut …");
    VE("Le total vaut 3.\nLe totl devient 4.", 2, 4, "« totl » inconnu, voulais-tu « total » ?");
    VE("Le total vaut 3.\nLe x vaut totl + 1.", 2, 11, "« totl » inconnu, voulais-tu « total » ?");
    VE("Le solde vaut 3.\nAfficher le soldee.", 2, 13, "voulais-tu « solde » ?");
    VE("Le total vaut 3.\nLa total devient 4.", 2, 1, "« total » est masculin (déclaré ligne 1).");
    VE("L'addition vaut 3.\nLa addition devient 4.\nLe x vaut le addition.", 3, 11,
       "« addition » est féminin (déclaré ligne 2).");
    VE("Le x vaut 3", 1, 12, "Point final manquant (ligne 1).");
    VE("Le x vaut 3\nLe y vaut 4.", 1, 12, "Point final manquant (ligne 1).");
    VE("Le x vaut 1 / 0.\nLe x vaut 3.5.", 2, 11, "Écris « 3,5 »");

    /* --- Autres erreurs --- */
    VE("Le prix unitaire vaut 1.\nLe x vaut prix unitair × 2.", 2, 11,
       "« prix unitair » inconnu, voulais-tu « prix unitaire » ?");
    VE("Le x vaut y.", 1, 11, "« y » inconnu.");
    VE("Le total vaut total + 1.", 1, 15, "« total » inconnu");
    VE("3 + 4.", 1, 1, "une phrase commence par Le, La, L', Afficher, Si, Pour ou le nom d'une action");
    VE("Le x vaut 3. Remarque : non", 1, 14, "Une remarque doit commencer une ligne");
    VE("Le x vaut 1 +\nRemarque : coupe\n2.", 2, 1, "ne peut pas couper une phrase");
    VE("Le x vaut (1 + 2.", 1, 17, "Parenthèse fermante manquante");
    VE("Le x vaut 1 +.", 1, 14, "Expression incomplète");
    V("Le x vaut « a ».", "(créer [x] «a»)");
    VE("Afficher.", 1, 9, "Rien à afficher");
    VE("Afficher 1 puis.", 1, 16, "Élément manquant après « puis »");
    VE("Le vaut 3.", 1, 4, "Nom manquant entre « le » et « vaut ».");
    VE("Le x 3.", 1, 1, "Verbe manquant");
    VE("Le x vaut 1 2.", 1, 13, "« 2 » inattendu, attendu : un opérateur, une comparaison (est, =, <…), « sur », « suivi de » ou un point final.");
    VE("Le x vaut (1 2).", 1, 14, "Parenthèse fermante manquante");
    VE("Afficher 1 2.", 1, 12, "« 2 » inattendu, attendu : un opérateur, une comparaison (est, =, <…), « puis », « sur », « suivi de », « , sans passer à la ligne » ou un point final.");
    VE("Le x vaut 1 puis 2.", 1, 13, "« puis » inattendu, attendu : un opérateur, une comparaison (est, =, <…), « sur », « suivi de » ou un point final.");
    VE("Le x vaut vaut.", 1, 11, "« vaut » inattendu, attendu : un nombre, un nom, une parenthèse, « vrai » ou « faux ».");
    VE("Le prix puis vaut 3.", 1, 9, "« puis » est un mot réservé");
    VE("Le la vaut 3.", 1, 4, "Un nom ne peut pas commencer par « la ».");
    VE("Le x vaut 1.\nAfficher le x puis le.", 2, 20, "Nom attendu après « le ».");
    VE("Le x 3 vaut 2.", 1, 6, "« 3 » ne peut pas faire partie d'un nom.");
    VE("Afficher « a » « b ».", 1, 16, "Texte « b » inattendu, attendu : « puis », « sur », « suivi de », « , sans passer à la ligne » ou un point final.");
    VE("Afficher « a » + 1.", 1, 16, "« + » inattendu, attendu : « puis », « sur », « suivi de », « , sans passer à la ligne » ou un point final.");

    /* --- Boucle interactive (§ 3.3) --- */
    {
        const char *s[] = { "1,1 + 2,2" };
        const char *a[] = { "(évaluer (+ 1.1 2.2))" };
        SESSION(s, a);
    }
    {   /* les noms persistent d'une saisie à l'autre */
        const char *s[] = { "Le total vaut 3.", "le total", "Le total devient total × 2", "total + 1" };
        const char *a[] = { "(créer [total] 3)", "(évaluer [total])",
                            "(modifier [total] (× [total] 2))", "(évaluer (+ [total] 1))" };
        SESSION(s, a);
    }
    {   /* une saisie ratée ne déclare rien, même la phrase réussie qui la précède */
        const char *s[] = { "Le a vaut 1. Le b vaut c.", "Le a vaut 2.", "b" };
        const char *a[] = { "~« c » inconnu", "(créer [a] 2)", "~« b » inconnu" };
        SESSION(s, a);
    }
    {   /* un genre fixé par une saisie ratée est annulé aussi */
        const char *s[] = { "L'addition vaut 1.", "La addition devient c.", "Le addition devient 2." };
        const char *a[] = { "(créer [addition] 1)", "~« c » inconnu", "(modifier [addition] 2)" };
        SESSION(s, a);
    }

    /* --- Conditions (§ 5) --- */
    V("Le x vaut 3.\nSi x est positif, afficher x.",
      "(créer [x] 3)\n(si (positif [x]) (bloc (afficher [x])))");
    V("Le x vaut 1.\nAfficher x < 2 puis x ≥ 1 puis x <> 1 puis x = 1.",
      "(créer [x] 1)\n(afficher (< [x] 2) (≥ [x] 1) (≠ [x] 1) (= [x] 1))");
    V("Le x vaut 1.\nAfficher x est égal à 1 puis x est différent de 2 puis x est inférieur ou égal à 3 "
      "puis x n'est pas supérieur à 0.",
      "(créer [x] 1)\n(afficher (= [x] 1) (≠ [x] 2) (≤ [x] 3) (non (> [x] 0)))");
    V("La quantité vaut 3.\nAfficher la quantité est supérieure à 2 puis la quantité est nulle.",
      "(créer [quantité] 3)\n(afficher (> [quantité] 2) (nul [quantité]))");
    V("Le prix vaut 3.\nLe x vaut 1.\nAfficher x est inférieur au prix puis x est différent du prix.",
      "(créer [prix] 3)\n(créer [x] 1)\n(afficher (< [x] [prix]) (≠ [x] [prix]))");
    V("Le x vaut 1.\nAfficher (x > 0 et x < 2) ou x = 5.",
      "(créer [x] 1)\n(afficher (ou (groupe (et (> [x] 0) (< [x] 2))) (= [x] 5)))");
    V("Le x vaut 1.\nAfficher (x + 1) × 2 > 3.",
      "(créer [x] 1)\n(afficher (> (× (groupe (+ [x] 1)) 2) 3))");
    V("Le t vaut 1 < 2.\nSi le t est vrai, afficher 1.",
      "(créer [t] (< 1 2))\n(si (vrai [t]) (bloc (afficher 1)))");
    V("Si faux, afficher 1. Sinon, afficher 2.",
      "(si faux (bloc (afficher 1)) (sinon (bloc (afficher 2))))");
    V("Le x vaut 5.\nSi x > 3 :\n    Afficher « grand ».\n    Afficher x.\nSinon :\n    Afficher « petit ».\n"
      "Afficher « fin ».",
      "(créer [x] 5)\n(si (> [x] 3) (bloc (afficher «grand») (afficher [x])) (sinon (bloc (afficher «petit»))))\n"
      "(afficher «fin»)");
    V("Le x vaut 5.\nSi x > 3 :\n    Afficher 1.\nSinon si x > 1 :\n    Afficher 2.\nSinon :\n    Afficher 3.",
      "(créer [x] 5)\n(si (> [x] 3) (bloc (afficher 1)) (sinon (bloc (si (> [x] 1) (bloc (afficher 2)) "
      "(sinon (bloc (afficher 3)))))))");
    V("Le x vaut 5.\nSi x > 0 :\n  Si x > 3 :\n    Afficher 1.\n  Sinon :\n    Afficher 2.\n  Afficher 3.",
      "(créer [x] 5)\n(si (> [x] 0) (bloc (si (> [x] 3) (bloc (afficher 1)) (sinon (bloc (afficher 2)))) "
      "(afficher 3)))");
    V("Si vrai :\n    Le y vaut 2.\nLe y vaut 3.",
      "(si vrai (bloc (créer [y] 2)))\n(créer [y] 3)");
    V("Si vrai :\n    Remarque : commentaire libre\n    Afficher 1.",
      "(si vrai (bloc (remarque «commentaire libre») (afficher 1)))");
    V("  Le x vaut 1.\n  Afficher x.", "(créer [x] 1)\n(afficher [x])");

    /* --- Noms entre crochets (§ 2.2) --- */
    V("Le [frais et port] vaut 3.\nAfficher [frais et port] × 2.",
      "(créer [frais et port] 3)\n(afficher (× [frais et port] 2))");
    V("Le total vaut 1.\nAfficher [total] puis le [total].", "(créer [total] 1)\n(afficher [total] [total])");
    VE("Le frais et port vaut 3.", 1, 10,
       "« et » est un mot réservé : pour l'utiliser dans un nom, écris [frais et port].");
    VE("Le [a et b] vaut 1.\nLe [a et b] vaut 2.", 2, 4, "Pour le modifier, écris : Le [a et b] devient …");
    VE("Le [a et b] 3 vaut 2.", 1, 13, "un nom entre crochets s'écrit seul");
    VE("Afficher [inconnu].", 1, 10, "« [inconnu] » inconnu.");

    /* --- Erreurs de conditions --- */
    VE("La quantité vaut 3.\nAfficher la quantité est positif.", 2, 26,
       "« quantité » est féminin (déclaré ligne 1) : écris « positive ».");
    VE("L'addition vaut 3.\nAfficher l'addition est positive.\nLe x vaut le addition.", 3, 11,
       "« addition » est féminin (déclaré ligne 2).");
    VE("Le x vaut 1.\nAfficher x est inférieur à le x.", 2, 26, "« à le » s'écrit « au ».");
    VE("La quantité vaut 1.\nAfficher 3 est supérieur au quantité.", 2, 26, "« quantité » est féminin");
    VE("Le x vaut 1.\nAfficher x > 0 et x < 2 ou x = 5.", 2, 25, "mélangés sans parenthèses");
    VE("Le x vaut 1.\nAfficher x et 3.", 2, 12, "ce qui suit n'est ni vrai ni faux");
    VE("Si 3 + 4, afficher 1.", 1, 1, "Condition attendue après « Si »");
    VE("Le x vaut 1.\nAfficher x n'est égal à 1.", 2, 18, "« n'est » doit être suivi de « pas ».");
    VE("Le x vaut 1.\nSi x > 0 :\n    Le y vaut 2.\nAfficher y.", 4, 10, "« y » inconnu.");
    VE("Le x vaut 1.\n  Afficher x.", 2, 3, "Indentation inattendue");
    VE("Si vrai :\n    Afficher 1.\n  Afficher 2.", 3, 3, "Indentation inattendue");
    VE("Si vrai :\nAfficher 1.", 2, 1, "plus indentées que « Si »");
    VE("Si vrai : Afficher 1.", 1, 9, "Bloc vide");
    VE("Si vrai :\n    Afficher 1.\n  Sinon :\n    Afficher 2.", 3, 3, "doit être aligné sur son « Si »");
    VE("Sinon, afficher 1.", 1, 1, "« Sinon » sans « Si » correspondant.");
    VE("Si vrai, si vrai, afficher 1.", 1, 10, "la forme courte n'accepte qu'une phrase simple");
    VE("Si vrai afficher 1.", 1, 9, "attendu : « et », « ou », « , » ou « : »");

    /* --- Formules (§ 9) --- */
    V("Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré de 7.",
      "(calcul [carré] ([nombre]) (× [nombre] [nombre]))\n(afficher (appel [carré] 7))");
    V("La moyenne d'un premier nombre et d'un second nombre vaut (premier nombre + second nombre) ÷ 2.\n"
      "Afficher la moyenne de 4 et de 6.",
      "(calcul [moyenne] ([premier nombre] [second nombre]) (÷ (groupe (+ [premier nombre] [second nombre])) 2))\n"
      "(afficher (appel [moyenne] 4 6))");
    V("La valeur absolue d'un nombre :\n    Si nombre est négatif, rendre −nombre.\n    Rendre nombre.",
      "(calcul [valeur absolue] ([nombre]) (bloc (si (négatif [nombre]) (bloc (rendre (− [nombre])))) (rendre [nombre])))");
    V("Le carré d'un nombre vaut nombre × nombre.\nLe prix vaut 3.\nAfficher le carré du prix + 1 puis carré de (2 + 1).",
      "(calcul [carré] ([nombre]) (× [nombre] [nombre]))\n(créer [prix] 3)\n"
      "(afficher (+ (appel [carré] [prix]) 1) (appel [carré] (groupe (+ 2 1))))");
    V("Le total vaut 0.\nPour relancer un client :\n    Si le client est négatif, afficher « Relance ».\n"
      "    Le total devient total + 1.\nRelancer −3.",
      "(créer [total] 0)\n(action [relancer] ([client]) (bloc (si (négatif [client]) (bloc (afficher «Relance»))) "
      "(modifier [total] (+ [total] 1))))\n(action-appel [relancer] (− 3))");
    V("Pour saluer :\n    Afficher « Bonjour ».\nSaluer.", "(action [saluer] () (bloc (afficher «Bonjour»)))\n(action-appel [saluer])");
    V("Pour payer un montant et une remise :\n    Afficher montant − remise.\nPayer 10 et 2.",
      "(action [payer] ([montant] [remise]) (bloc (afficher (− [montant] [remise]))))\n(action-appel [payer] 10 2)");
    V("La factorielle d'un nombre :\n    Si nombre ≤ 1, rendre 1.\n    Rendre nombre × la factorielle de (nombre − 1).",
      "(calcul [factorielle] ([nombre]) (bloc (si (≤ [nombre] 1) (bloc (rendre 1))) "
      "(rendre (× [nombre] (appel [factorielle] (groupe (− [nombre] 1)))))))");
    V("Le double d'une quantité vaut quantité × 2.\nAfficher la quantité est positive.",
      "ERREUR 2:13 « quantité » inconnu.");
    V("Le x vaut 1.\nLe carré d'un nombre vaut nombre × nombre.\nLe nombre vaut 2.",
      "(créer [x] 1)\n(calcul [carré] ([nombre]) (× [nombre] [nombre]))\n(créer [nombre] 2)");

    /* --- Erreurs de formules --- */
    VE("Le taux vaut 2.\nLe double d'un nombre vaut nombre × taux.", 2, 37,
       "« taux » n'est pas visible dans un calcul");
    VE("Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré de 1 et de 2.", 2, 10, "« carré » attend 1 paramètre, 2 donnés.");
    VE("Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré.", 2, 18, "« carré » est un calcul");
    VE("Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré de le x.", 2, 19, "« de le » s'écrit « du ».");
    VE("La valeur d'un nombre :\n    Si nombre > 0, rendre 1.", 1, 1, "doit se terminer par « Rendre … »");
    VE("Le double d'un nombre :\n    Afficher nombre.\n    Rendre nombre.", 2, 5, "Un calcul n'affiche rien");
    VE("Rendre 1.", 1, 1, "« Rendre » ne s'emploie que dans un calcul ou une action.");   /* 2.57 : une action peut rendre */
    VE("Pour saluer :\n    Afficher 1.\nLe f d'un nombre :\n    Saluer.\n    Rendre 1.", 4, 5,
       "Un calcul n'appelle pas d'action");
    VE("Si vrai :\n    Pour saluer :\n        Afficher 1.", 2, 5, "au premier niveau du programme");
    VE("Pour saluer un client :\n    Afficher 1.\nSaluer.", 3, 1, "« saluer » attend 1 paramètre, 0 donné.");
    VE("Pour saluer :\n    Afficher 1.\nAfficher saluer.", 3, 10, "« saluer » est une action");
    VE("Le carré d'un nombre vaut nombre × nombre.\nLe carré devient 3.", 2, 4, "« carré » est un calcul : il ne se modifie pas.");
    VE("Le carré d'un nombre vaut nombre × nombre.\nLe carré d'un x vaut x.", 2, 4, "« carré » existe déjà.");
    VE("Le f d'un a et d'un a vaut a.", 1, 21, "Paramètre « a » déjà nommé.");
    VE("Pour saluer, afficher 1.", 1, 12, "« : » attendu");
    VE("Le carré d'un nombre devient 3.", 1, 22, "Un calcul ne se modifie pas");

    /* --- Boucles et Selon (§ 10) --- */
    V("Le x vaut 3.\nTant que x > 0, le x devient x − 1.",
      "(créer [x] 3)\n(tant-que (> [x] 0) (bloc (modifier [x] (− [x] 1))))");
    V("Répéter 3 fois :\n    Afficher 1.", "(répéter 3 (bloc (afficher 1)))");
    V("Le n vaut 2.\nRépéter n fois, afficher n.", "(créer [n] 2)\n(répéter [n] (bloc (afficher [n])))");
    V("Pour chaque mois de 1 à 12, afficher mois.", "(pour-chaque [mois] 1 12 (bloc (afficher [mois])))");
    V("Pour chaque t de 0 à 1 par pas de 0,25, afficher t.", "(pour-chaque [t] 0 1 0.25 (bloc (afficher [t])))");
    V("Le début vaut 1.\nLa fin vaut 3.\nPour chaque i du début à la fin, afficher i.",
      "(créer [début] 1)\n(créer [fin] 3)\n(pour-chaque [i] [début] [fin] (bloc (afficher [i])))");
    V("Le début vaut 1.\nLa fin vaut 3.\nPour chaque i de début à fin par pas de 1, afficher i.",
      "(créer [début] 1)\n(créer [fin] 3)\n(pour-chaque [i] [début] [fin] 1 (bloc (afficher [i])))");
    V("Tant que vrai :\n    Sortir de la boucle.", "(tant-que vrai (bloc (sortir)))");
    V("Pour chaque i de 1 à 3 :\n    Si i = 2, passer au tour suivant.\n    Afficher i.",
      "(pour-chaque [i] 1 3 (bloc (si (= [i] 2) (bloc (passer))) (afficher [i])))");
    V("Le x vaut 1.\nSelon x :\n    Cas 1 ou 2 :\n        Afficher « a ».\n    Cas de 3 à 5 ou négatif, afficher « b ».\n"
      "    Autrement, afficher « c ».",
      "(créer [x] 1)\n(selon [x] (cas (= (sujet) 1) (= (sujet) 2) (bloc (afficher «a»))) "
      "(cas (entre 3 5) (négatif (sujet)) (bloc (afficher «b»))) (autrement (bloc (afficher «c»))))");
    V("Le x vaut 1.\nSelon x :\n    Cas supérieur ou égal à 10, afficher 1.",
      "(créer [x] 1)\n(selon [x] (cas (≥ (sujet) 10) (bloc (afficher 1))))");
    V("La somme d'un n :\n    Le total vaut 0.\n    Pour chaque i de 1 à n, le total devient total + i.\n    Rendre total.",
      "(calcul [somme] ([n]) (bloc (créer [total] 0) (pour-chaque [i] 1 [n] (bloc (modifier [total] (+ [total] [i])))) "
      "(rendre [total])))");

    /* --- Erreurs de boucles --- */
    VE("Pour chaque i de 1 à 3, le i devient 5.", 1, 28, "« i » est le compteur de la boucle");
    VE("Pour chaque i de 1 à 3, afficher i.\nAfficher i.", 2, 10, "« i » inconnu.");
    VE("Sortir de la boucle.", 1, 1, "« Sortir de la boucle » hors d'une boucle.");
    VE("Tant que vrai :\n    Passer au tour.", 2, 19, "« . » inattendu, attendu : « suivant »");
    VE("Tant que 3, afficher 1.", 1, 1, "Condition attendue après « Tant que »");
    VE("Répéter 3, afficher 1.", 1, 10, "attendu : un opérateur, « sur », « suivi de » ou « fois »");
    VE("Pour chaque de 1 à 3, afficher 1.", 1, 13, "Nom du compteur attendu");
    VE("Le i vaut 1.\nPour chaque i de 1 à 3, afficher i.", 2, 13, "« i » existe déjà");
    VE("Selon 1 :\n    Afficher 1.", 2, 5, "« Cas » ou « Autrement » attendu");
    VE("Selon 1 :\n    Autrement, afficher 1.\n    Cas 1, afficher 2.", 3, 5, "« Autrement » vient après tous les cas.");
    VE("Selon 1 :\nAfficher 1.", 2, 1, "« Selon » sans cas");
    VE("Cas 1, afficher 1.", 1, 1, "« Cas » hors d'un « Selon ».");
    VE("Pour répéter :\n    Afficher 1.", 1, 6, "commence une construction du langage");
    VE("Pour chaque i de 1 à 2 :\n    Pour saluer :\n        Afficher 1.", 2, 5, "au premier niveau");
    VE("Tant que vrai :\n    Le carré d'un n vaut n.", 2, 5, "au premier niveau");

    /* --- Classes et objets (§ 13) --- */
    V("Un client a :\n    un nom,\n    un solde.\nLe c vaut un nouveau client :\n    Le nom vaut « Dupont ».\n"
      "Afficher le nom du c.",
      "(classe [client] [nom] [solde])\n(créer [c] (nouveau [client] ([nom] «Dupont»)))\n(afficher (champ [nom] [c]))");
    V("Un point a : un x, un y.\nLe p vaut un nouveau point.\nLe x du p devient 3.",
      "(classe [point] [x] [y])\n(créer [p] (nouveau [point]))\n(modifier-champ [x] [p] 3)");
    V("Un employé a : un nom.\nUne facture a : un employé.\nLe e vaut un nouvel employé.\nLa f vaut une nouvelle facture.\n"
      "Afficher le nom de l'employé de la f.",
      "(classe [employé] [nom])\n(classe [facture] [employé])\n(créer [e] (nouveau [employé]))\n"
      "(créer [f] (nouveau [facture]))\n(afficher (champ [nom] (champ [employé] [f])))");
    V("Un client a : un nom.\nLe nom vaut 1.\nLe c vaut un nouveau client.\nAfficher nom du c puis nom.",
      "(classe [client] [nom])\n(créer [nom] 1)\n(créer [c] (nouveau [client]))\n(afficher (champ [nom] [c]) [nom])");
    V("Un article a : un prix.\nLe prix de vente vaut 3.\nAfficher prix de vente.",
      "(classe [article] [prix])\n(créer [prix de vente] 3)\n(afficher [prix de vente])");
    V("Un client a : un solde.\nLe carré d'un n vaut n × n.\nLe c vaut un nouveau client.\nAfficher le carré du solde du c.",
      "(classe [client] [solde])\n(calcul [carré] ([n]) (× [n] [n]))\n(créer [c] (nouveau [client]))\n"
      "(afficher (appel [carré] (champ [solde] [c])))");
    VE("Un client a : un nom.\nLe c vaut une nouvelle client.", 2, 11, "« client » est masculin : écris « un nouveau client ».");
    VE("Le c vaut un nouveau fournisseur.", 1, 22, "Classe « fournisseur » inconnue.");
    VE("Un client a : un nom.\nUn client a : un solde.", 2, 4, "La classe « client » existe déjà.");
    VE("Un client a : un nom, un nom.", 1, 26, "Champ « nom » déjà nommé.");
    VE("Le carré d'un n vaut n × n.\nUn client a : un carré.", 2, 18, "« carré » est un calcul");
    VE("Un client a : un carré.\nLe carré d'un n vaut n × n.", 2, 4, "« carré » est un champ");
    VE("Un client a : un nom.\nUne facture a : une nom.", 2, 21, "« nom » est déjà un champ masculin");
    VE("Un client a : un nom.\nLe c vaut un nouveau client.\nLe nom du c vaut 1.", 3, 13, "Un champ se modifie avec « devient »");
    VE("Un client a : un nom.\nAfficher la nom du c.", 2, 10, "« nom » est un champ masculin.");
    VE("Un client a : un nom.\nLe c vaut un nouveau client :\n    Le solde vaut 1.", 3, 8, "Un « client » n'a pas de champ « solde ».");
    VE("Un client a : un nom.\nLe c vaut un nouveau client :\n    Le nom vaut 1.\n    Le nom vaut 2.", 4, 8, "Champ « nom » déjà initialisé.");
    VE("Un client a : un solde.\nLa f d'un c :\n    Le solde du c devient 0.\n    Rendre 1.", 3, 5, "Un calcul ne modifie pas les champs");
    VE("Si vrai :\n    Un client a : un nom.", 2, 5, "au premier niveau");
    VE("Un client : un nom.", 1, 11, "« : » inattendu");

    /* --- Héritage (§ 13.5) --- */
    V("Une personne a : un nom.\nUn membre est une personne.\nUn membre a :\n    une licence.\n"
      "Le m vaut un nouveau membre :\n    Le nom vaut « Ana ».\nAfficher nom du m.",
      "(classe [personne] [nom])\n(classe [membre] (est [personne]) [licence])\n"
      "(créer [m] (nouveau [membre] ([nom] «Ana»)))\n(afficher (champ [nom] [m]))");
    V("Une personne a : un nom.\nUn membre est une personne. Un membre a : une licence.\nUn invité est une personne.",
      "(classe [personne] [nom])\n(classe [membre] (est [personne]) [licence])\n(classe [invité] (est [personne]))");
    V("Un objet a : un nom.\nUn outil est un objet.\nUn marteau est un outil.\nUn marteau a : un poids.",
      "(classe [objet] [nom])\n(classe [outil] (est [objet]))\n(classe [marteau] (est [outil]) [poids])");
    VE("Un membre est une personne.", 1, 19, "Classe « personne » inconnue");
    VE("Une personne a : un nom.\nUn membre est un personne.", 2, 15, "« personne » est féminin : écris « une personne ».");
    VE("Une personne a : un nom.\nUn membre est une personne.\nUn membre a : un nom.", 3, 18,
       "« nom » est déjà un champ hérité de « personne ».");
    VE("Une personne a : un nom.\nUn membre est une personne.\nLe x vaut 1.\nUn membre a : une licence.", 4, 4,
       "La classe « membre » existe déjà.");
    VE("Une personne a : un nom.\nUn membre est une personne.\nLe m vaut un nouveau membre :\n    La licence vaut 1.", 4, 8,
       "Un « membre » n'a pas de champ « licence ».");

    /* --- Méthodes (§ 13.6) --- */
    V("Une personne a : un nom.\nUn membre est une personne.\nPour saluer une personne :\n    Afficher 1.\n"
      "Pour saluer un membre :\n    Afficher 2.\nLe m vaut un nouveau membre.\nSaluer m.",
      "(classe [personne] [nom])\n(classe [membre] (est [personne]))\n(action [saluer] ([personne]) (bloc (afficher 1)))\n"
      "(action [saluer] ([membre]) (bloc (afficher 2)))\n(créer [m] (nouveau [membre]))\n(action-appel [saluer] [m])");
    VE("Une personne a : un nom.\nPour saluer une personne :\n    Afficher 1.\nPour saluer une personne :\n    Afficher 2.",
       4, 6, "« saluer » existe déjà pour « personne ».");
    VE("Une personne a : un nom.\nPour saluer un truc :\n    Afficher 1.\nPour saluer une personne :\n    Afficher 2.",
       4, 6, "chaque version d'une formule a pour premier paramètre une classe différente");
    VE("Une personne a : un nom.\nUn membre est une personne.\nPour saluer une personne :\n    Afficher 1.\n"
       "Pour saluer un membre et un mot :\n    Afficher 2.", 5, 6, "« saluer » a déjà 1 paramètre");
    VE("Une personne a : un nom.\nUn membre est une personne.\nPour saluer une personne :\n    Afficher 1.\n"
       "Le saluer d'un membre vaut 2.", 5, 4, "« saluer » est déjà une action");

    /* --- Aptitudes (§ 13.7) --- */
    V("Une chose horodatée a : une date.\nUne chose active (actif) a : un état.\nUne personne a : un nom.\n"
      "Un membre est une personne horodatée et active.\nUn document est une chose horodatée.\n"
      "Un employé est une personne.\nUn contrat est un employé horodaté et actif.\n"
      "Pour dater une chose horodatée :\n    La date de la chose devient 1.",
      "(aptitude [horodatée] [date])\n(aptitude [active] [état])\n(classe [personne] [nom])\n"
      "(classe [membre] (est [personne]) «horodatée» «active»)\n(classe [document] «horodatée»)\n"
      "(classe [employé] (est [personne]))\n(classe [contrat] (est [employé]) «horodatée» «active»)\n"
      "(action [dater] ([chose]) (bloc (modifier-champ [date] [chose] 1)))");
    VE(APT "Un membre est une personne horodaté.", 4, 28, "Accord : « personne horodatée ».");
    VE(APT "Un membre est une personne datée.", 4, 28, "Aptitude « datée » inconnue.");
    VE(APT "Un document est une chose.", 4, 26, "Aptitude attendue");
    VE(APT "Un membre est une personne horodatée, horodatée.", 4, 39, "adoptée deux fois");
    VE("Une chose nommée a : un nom.\nUne personne a : un nom.\nUn membre est une personne nommée.", 3, 28,
       "« nom » : l'aptitude « nommée » apporte un champ que « personne » a déjà.");
    VE(APT "Un membre est une personne horodatée.\nUn membre a : une date.", 5, 19, "« date » est déjà un champ de l'aptitude « horodatée ».");
    VE(APT "Une chose horodatée a : un jour.", 4, 11, "L'aptitude « horodatée » existe déjà.");
    VE(APT "Une horodatée a : un jour.", 4, 5, "« horodatée » est une aptitude, pas une classe.");
    VE(APT "Un membre est une personne horodatée et numérotée.\n"
       "Pour décrire une chose horodatée :\n    Afficher 1.\nPour décrire une chose numérotée :\n    Afficher 2.", 4, 1,
       "« décrire » est défini par les aptitudes « horodatée » et « numérotée » de « membre » : "
       "définis sa version pour « membre » afin de trancher.");
    V(APT "Un membre est une personne horodatée et numérotée.\n"
      "Pour décrire une chose horodatée :\n    Afficher 1.\nPour décrire une chose numérotée :\n    Afficher 2.\n"
      "Pour décrire un membre :\n    Afficher 3.",
      "(aptitude [horodatée] [date])\n(aptitude [numérotée] [numéro])\n(classe [personne] [nom])\n"
      "(classe [membre] (est [personne]) «horodatée» «numérotée»)\n(action [décrire] ([chose]) (bloc (afficher 1)))\n"
      "(action [décrire] ([chose]) (bloc (afficher 2)))\n(action [décrire] ([membre]) (bloc (afficher 3)))");

    /* --- Dates (§ 14) --- */
    V("Le jour vaut 21.09.2026 + 30.", "(créer [jour] (+ (date 2026-09-21) 30))");
    /* Durées (§ 14.2) : l'unité suit le terme de droite d'un « + » ou d'un « − » */
    V("Le jour vaut 21.09.2026 + 3 mois − 1 an.",
      "(créer [jour] (− (+ (date 2026-09-21) (durée 3 mois)) (durée 1 an)))");
    V("Le n vaut 2.\nLe jour vaut 21.09.2026 + 2 × n semaines.",
      "(créer [n] 2)\n(créer [jour] (+ (date 2026-09-21) (durée (× 2 [n]) semaines)))");
    V("Pour chaque e du 31.01.2026 au 31.12.2026 par pas de 1 mois, afficher e.",
      "(pour-chaque [e] (date 2026-01-31) (date 2026-12-31) (durée 1 mois) (bloc (afficher [e])))");
    VE("Le jour vaut 21.09.2026 + 2 an.", 1, 29, "Accord : « 2 ans ».");
    VE("Le jour vaut 21.09.2026 + 1 années.", 1, 29, "Accord : « 1 année ».");
    /* Arrondi (§ 3.4) */
    V("Le r vaut l'arrondi de 2 × 3 à 0,05.", "(créer [r] (arrondi (× 2 3) 0.05))");
    V("Le r vaut l'arrondi de 2 à 1 vers le bas + 1.", "(créer [r] (+ (arrondi-bas 2 1) 1))");
    V("Le r vaut l'arrondi de 2 à 1 vers le haut.", "(créer [r] (arrondi-haut 2 1))");
    V("Le r vaut l'arrondi de 2 à 1 au pair.", "(créer [r] (arrondi-pair 2 1))");
    VE("Le r vaut l'arrondi de 3.", 1, 25, "L'arrondi se fait à un pas : « l'arrondi de x à 0,05 », « l'arrondi de x à 1 ».");
    VE("Le prix vaut 3.\nLe r vaut l'arrondi de le prix à 1.", 2, 21, "« de le » s'écrit « du ».");
    /* Textes (§ 4.5) */
    V("Le n vaut « a ».\nLe r vaut n en majuscules suivi de « b ».", "(créer [n] «a»)\n(créer [r] (suivi (en [n] majuscules) «b»))");
    V("Le n vaut « a ».\nLe r vaut n contient « b » et n ne commence pas par « c ».",
      "(créer [n] «a»)\n(créer [r] (et (contient [n] «b») (non (commence-par [n] «c»))))");
    V("Le r vaut « 3 » en nombre entier + la longueur de « ab ».", "(créer [r] (+ (en «3» nombre entier) (champ [longueur] «ab»)))");
    /* « en vrai ou faux » après un nom : « vrai » clôt les mots du nom, la conversion se voit quand même */
    V("Le t vaut « oui ».\nLe r vaut t en vrai ou faux.", "(créer [t] «oui»)\n(créer [r] (en [t] vrai ou faux))");
    VE("Le n vaut « a ».\nLe r vaut n commence « b ».", 2, 22, "« commence » se suit de « par » : « commence par « A » ».");
    VE("Le n vaut « a ».\nLe r vaut n ne contient « b ».", 2, 25, "« ne contient » doit être suivi de « pas ».");
    VE("Le jour vaut 21.09.2026 + 12'000 jour.", 1, 34, "Accord : « 12'000 jours ».");
    VE("Le délai vaut 3 mois.", 1, 17, "Une durée ne se range pas seule");
    VE("Le délai vaut 3 mois + 21.09.2026.", 1, 17, "Une durée ne se range pas seule");
    V("Si aujourd'hui > 01.01.2026, afficher aujourd'hui.",
      "(si (> aujourd'hui (date 2026-01-01)) (bloc (afficher aujourd'hui)))");
    V("Pour chaque j du 01.01.2026 au 03.01.2026, afficher j.",
      "(pour-chaque [j] (date 2026-01-01) (date 2026-01-03) (bloc (afficher [j])))");
    VE("Le délai d'une date vaut aujourd'hui − date.", 1, 26,
       "Un calcul ne dépend pas du jour : passe la date en paramètre.");
    VE("Le jour vaut 30.02.2026.", 1, 14, "Le 30 février 2026 n'existe pas.");

    /* --- Fichiers (§ 15) --- */
    V("La photo vaut le fichier « a.jpg ».\nAfficher la taille de la photo puis le nom de fichier de la photo.\n"
      "Afficher le format du fichier « b.png ».\nEnregistrer la photo dans « c.jpg ».",
      "(créer [photo] (fichier «a.jpg»))\n(afficher (champ [taille] [photo]) (champ [nom de fichier] [photo]))\n"
      "(afficher (champ [format] (fichier «b.png»)))\n(enregistrer [photo] «c.jpg»)");
    V("Le chemin vaut « a.jpg ».\nLa photo vaut le fichier (chemin).", "(créer [chemin] «a.jpg»)\n(créer [photo] (fichier (groupe [chemin])))");
    V("Le fichier vaut 3.\nAfficher le fichier.", "(créer [fichier] 3)\n(afficher [fichier])");
    V("La taille d'un nombre vaut nombre × 2.\nAfficher la taille de 3.", "(calcul [taille] ([nombre]) (× [nombre] 2))\n(afficher (appel [taille] 3))");
    VE("Le poids d'un nom vaut taille du fichier (nom).", 1, 34, "Un calcul ne lit pas le disque");
    V("Pour sauver un x :\n    Enregistrer x dans « a ».", "(action [sauver] ([x]) (bloc (enregistrer [x] «a»)))");
    VE("Le f d'un x vaut x.\nPour g un x :\n    Enregistrer f de x dans « a ».\nLe h d'un x :\n"
       "    Enregistrer x dans « b ».\n    Rendre 1.", 5, 5, "Un calcul n'écrit pas sur le disque");
    VE("Pour enregistrer un x :\n    Afficher x.", 1, 6, "« enregistrer » commence une construction du langage");
    VE("Enregistrer 3 « a ».", 1, 15, "attendu : un opérateur, « sur », « suivi de » ou « dans »");

    /* --- Entités : déclaration et typage strict (§ 16.1, § 16.2) --- */
    V("Un client, conservé, a :\n    un nom (texte),\n    un âge (nombre entier),\n    un statut (vrai ou faux),\n"
      "    un parrain (client),\n    une licence (texte), unique.",
      "(entité [client] [nom : texte] [âge : nombre entier] [statut : vrai ou faux] [parrain : client] "
      "[licence : texte unique])");
    V("Un cheval (chevaux), conservé, a : un nom (texte).\nUne facture, conservée, a : un cheval (cheval).",
      "(entité [cheval] (pluriel chevaux) [nom : texte])\n(entité [facture] [cheval : cheval])");
    V("Une chose datée a : une date (date).\nUn client, conservé, a : un nom (texte).\n"
      "Un membre, conservé, est un client daté.\nUn membre a : une cotisation (nombre).\n"
      "Un document, conservé, est une chose datée.",
      "(aptitude [datée] [date : date])\n(entité [client] [nom : texte])\n"
      "(entité [membre] (est [client]) «datée» [cotisation : nombre])\n(entité [document] «datée»)");
    VE("Un client, conservé, a : un nom.", 1, 32, "Type attendu entre parenthèses : « un nom (texte) ».");
    VE("Une personne a : un nom (texte).", 1, 25, "Seuls les champs d'une entité ou d'une aptitude ont un type");
    VE("Une personne a : un nom, unique.", 1, 26, "Seul un champ d'entité est unique.");
    VE("Un client, conservée, a : un nom (texte).", 1, 12, "Accord : « conservé ».");
    VE("Un client (clients) a : un nom.", 1, 12, "Seule une entité déclare son pluriel");
    VE("Un client, conservé, a : un nom (chaîne).", 1, 34, "Type « chaîne » inconnu");
    VE("Une personne a : un nom.\nUn client, conservé, a : un ami (personne).", 2, 34,
       "« personne » n'est pas une entité : un lien pointe vers une entité conservée.");
    VE("Une personne a : un nom.\nUn membre, conservé, est une personne.", 2, 30,
       "« personne » n'est pas une entité : une entité hérite d'une entité.");
    VE("Un client, conservé, a : un nom (texte).\nUn membre est un client.", 2, 18,
       "« client » est une entité : écris « Un membre, conservé, est un client. ».");
    VE("Une chose datée a : une date.\nUn client, conservé, est une chose datée.", 2, 36,
       "L'aptitude « datée » a un champ sans type (« date ») : une entité ne l'adopte pas.");
    VE("Un client, conservé, a : un solde (nombre).\nLe c vaut un nouveau client :\n    Le solde vaut « abc ».", 3, 19,
       "Le champ « solde » attend un nombre, pas un texte.");
    VE("Un client, conservé, a : un âge (nombre entier).\nLe c vaut un nouveau client :\n    L'âge vaut 2,5.", 3, 16,
       "Le champ « âge » attend un nombre entier, pas un nombre à virgule.");
    V("Un client, conservé, a : un âge (nombre entier).\nLe c vaut un nouveau client :\n    L'âge vaut 3,0.",
      "(entité [client] [âge : nombre entier])\n(créer [c] (nouveau [client] ([âge] 3.0)))");
    VE("Un client, conservé, a : un solde (nombre).\nLe c vaut un nouveau client.\nLe solde du c devient vrai.", 3, 23,
       "Le champ « solde » attend un nombre, pas vrai ou faux.");
    V("Un client, conservé, a : un solde (nombre).\nUne personne a : un solde.\nLe c vaut un nouveau client.\n"
      "Le solde du c devient vrai.",
      "(entité [client] [solde : nombre])\n(classe [personne] [solde])\n(créer [c] (nouveau [client]))\n"
      "(modifier-champ [solde] [c] vrai)");
    VE("Un client, conservé, a : un parrain (client).\nUne facture, conservée, a : un client (client).\n"
       "La f vaut une nouvelle facture :\n    Le client vaut une nouvelle facture.", 4, 20,
       "Le champ « client » attend un client, pas une facture.");
    V("Un client, conservé, a : un parrain (client).\nUn membre, conservé, est un client.\n"
      "Le c vaut un nouveau client :\n    Le parrain vaut un nouveau membre.",
      "(entité [client] [parrain : client])\n(entité [membre] (est [client]))\n"
      "(créer [c] (nouveau [client] ([parrain] (nouveau [membre]))))");
    VE("Une chose datée a : une date (date).\nUn doc, conservé, est une chose datée.\nLe d vaut un nouveau doc :\n"
       "    La date vaut 3.", 4, 18, "Le champ « date » attend une date, pas un nombre.");

    /* --- Conserver, supprimer (§ 16.3) --- */
    V("Un client, conservé, a : un nom (texte).\nLe c vaut un nouveau client.\nConserver le c.\nSupprimer c.",
      "(entité [client] [nom : texte])\n(créer [c] (nouveau [client]))\n(conserver [c])\n(supprimer [c])");
    VE("Le f d'un x :\n    Conserver x.\n    Rendre 1.", 2, 5, "Un calcul ne conserve pas : faites-le dans une action.");
    VE("Le f d'un x :\n    Supprimer x.\n    Rendre 1.", 2, 5, "Un calcul ne supprime pas");
    VE("Pour conserver un x :\n    Afficher x.", 1, 6, "« conserver » commence une construction du langage");
    VE("Conserver.", 1, 10, "Expression incomplète");

    /* --- Retrouver (§ 16.4) --- */
#define CL "Un client, conservé, a : un nom (texte), un solde (nombre), un actif (vrai ou faux), un parrain (client).\n"
    V(CL "Pour chaque client conservé dont le solde est négatif et l'actif est vrai, par nom décroissant :\n"
      "    Afficher client.",
      "(entité [client] [nom : texte] [solde : nombre] [actif : vrai ou faux] [parrain : client])\n"
      "(pour-chaque-conservé [client] (conservés [client] (dont (et (négatif (champ-dont [solde])) "
      "(vrai (champ-dont [actif])))) (par [nom] décroissant)) (bloc (afficher [client])))");
    V(CL "Le a vaut le client conservé dont le nom est « Ana ».\nAfficher le nombre de clients conservés dont le parrain est a.",
      "(entité [client] [nom : texte] [solde : nombre] [actif : vrai ou faux] [parrain : client])\n"
      "(créer [a] (le-conservé [client] (dont (= (champ-dont [nom]) «Ana»))))\n"
      "(afficher (nombre-conservés [client] (dont (= (champ-dont [parrain]) [a]))))");
    V(CL "Le plafond vaut 3.\nAfficher le nombre de clients conservés dont 0 < solde ou le solde n'est pas supérieur au plafond.",
      "(entité [client] [nom : texte] [solde : nombre] [actif : vrai ou faux] [parrain : client])\n(créer [plafond] 3)\n"
      "(afficher (nombre-conservés [client] (dont (ou (> (champ-dont [solde]) 0) (non (> (champ-dont [solde]) [plafond]))))))");
    V("Un cheval (chevaux), conservé, a : un nom (texte).\nAfficher le nombre de chevaux conservés.",
      "(entité [cheval] (pluriel chevaux) [nom : texte])\n(afficher (nombre-conservés [cheval]))");
    /* 3.151 : un pluriel de plusieurs mots, tel que la forme canonique l'écrit */
    V("Une image clé (images clés), conservée, a : une valeur (nombre).\nAfficher le nombre d'images clés conservées.",
      "(entité [image clé] (pluriel images clés) [valeur : nombre])\n(afficher (nombre-conservés [image clé]))");
    VE(CL "Afficher le client conservée.", 2, 20, "Accord : « conservé ».");
    VE(CL "Afficher le nombre de clients conservé.", 2, 31, "Accord : « conservés ».");
    VE(CL "Afficher la client conservé.", 2, 10, "« client » est masculin : « le client conservé ».");
    VE(CL "Le x vaut 3.\nAfficher le nombre de clients conservés dont x est nul.", 3, 46, "Une condition « dont » compare un champ du client");
    VE(CL "Afficher le nombre de clients conservés dont le nom est positif.", 2, 53, "« nom » : positif, négatif et nul s'appliquent à un nombre.");
    VE(CL "Le a vaut 1.\nAfficher le nombre de clients conservés dont le parrain > a.", 3, 57, "« parrain » : ce champ ne se compare que par égalité.");
    VE(CL "Afficher le nombre de clients conservés dont le solde est « a ».", 2, 59, "Le champ « solde » attend un nombre, pas un texte.");
    /* 3.26 : deux champs se comparent, de même type ; un nombre et un texte, non */
    VE(CL "Afficher le nombre de clients conservés dont le solde = le nom.", 2, 55, "« solde » (nombre) et « nom » (texte) ne se comparent pas");
    VE(CL "Afficher le nombre de clients conservés dont le solde < le solde.", 2, 55, "« solde » se compare à lui-même");
    VE(CL "Afficher le nombre de clients conservés dont l'actif < l'actif du parrain.", 2, 54, "ce champ ne se compare que par égalité");
    VE(CL "Afficher le nombre de clients conservés dont le nom contient le nom du parrain.", 2, 53, "Deux champs se comparent par");
    VE(CL "Afficher le nombre de clients conservés dont le solde < le solde du parrain + 1.", 2, 46, "pas à un calcul qui lit un champ");
    /* un calcul lit la base (décidé le 28 septembre 2026, § 9.4) ; il n'y écrit pas (plus haut : « ne conserve pas ») */
    VE(CL "Le client vaut 1.\nPour chaque client conservé, afficher 1.", 3, 13, "« client » existe déjà : renomme-le");
    VE(CL "Pour chaque client conservé, par âge, afficher 1.", 2, 34, "« âge » n'est pas un champ du client.");
    VE(CL "Pour chaque client conservé, par parrain, afficher 1.", 2, 34, "Tri attendu sur un champ");

    /* --- Valeur de départ (§ 16.7) --- */
    V("Un client, conservé, a : un pays (texte), « Suisse » au départ, un code (texte), unique, « x » au départ, "
      "un solde (nombre), −3,5 au départ, un actif (vrai ou faux), faux au départ, une date (date), 01.01.2026 au départ.",
      "(entité [client] [pays : texte départ «Suisse»] [code : texte unique départ «x»] [solde : nombre départ (− 3.5)] "
      "[actif : vrai ou faux départ faux] [date : date départ (date 2026-01-01)])");
    /* 29 novembre 2026, trouvé par les essais par mutation sous AddressSanitizer : une déclaration d'entité coupée après
     * son dernier champ, sans point final, faisait lire un jeton après la fin du tableau (« au départ » était cherché à des
     * rangs non bornés). Sans sanitizer, l'essai passe avant comme après : c'est sous ASan qu'il échouait. */
    VE("Un client, conservé, a : un nom (texte), unique, un code (mot de passe), facultatif", 1, 84, "ou un point final");
    VE("Un client, conservé, a : un nom (texte)", 1, 40, "ou un point final");
    VE("Un client, conservé, a : un solde (nombre), −", 1, 45, "Champ attendu");
    VE("Un client, conservé, a : un âge (nombre entier), 2,5 au départ.", 1, 50,
       "Le champ « âge » attend un nombre entier, pas un nombre à virgule.");
    VE("Un client, conservé, a : un pays (texte), 3 au départ.", 1, 43, "Le champ « pays » attend un texte, pas un nombre.");
    VE("Une personne a : un nom, « a » au départ.", 1, 26, "Seul un champ d'entité a une valeur de départ.");
    VE("Un client, conservé, a : une photo (image), « a » au départ.", 1, 45, "Le champ « photo » attend une image");

    /* --- Champs facultatifs (§ 16.9) --- */
    V("Une partition, conservée, a : un titre (texte), un arrangeur (texte), facultatif, une édition (date), facultative, "
      "un code (texte), unique, facultatif.\nLa p vaut une nouvelle partition :\n    L'édition vaut absente.\n"
      "L'arrangeur de p devient absent.\nSi l'arrangeur de p est présent et l'édition de p n'est pas absente, afficher 1.",
      "(entité [partition] [titre : texte] [arrangeur : texte facultatif] [édition : date facultatif] "
      "[code : texte unique facultatif])\n(créer [p] (nouveau [partition] ([édition] absent)))\n"
      "(modifier-champ [arrangeur] [p] absent)\n"
      "(si (et (présent (champ [arrangeur] [p])) (non (absent (champ [édition] [p])))) (bloc (afficher 1)))");
    V("Une note, conservée, a : un texte (texte), facultatif.\nAfficher le nombre de notes conservées dont le texte est absent.",
      "(entité [note] [texte : texte facultatif])\n(afficher (nombre-conservés [note] (dont (absent (champ-dont [texte])))))");
    VE("Une p, conservée, a : une date (date), facultatif.", 1, 40, "Accord : « facultative ».");
    VE("Une p, conservée, a : une date (date), facultative.\nLa x vaut une nouvelle p :\n    La date vaut absent.", 3, 18,
       "Accord : « absente ».");
    VE("Une p, conservée, a : une date (date), facultative.\nLa x vaut une nouvelle p.\nLa date de x devient absent.", 3, 22,
       "Accord : « absente ».");

    /* --- Relations inverses (§ 16.10) --- */
#define CH "Une personne, conservée, a : un nom (texte).\n" \
           "Une chanson, conservée, a : un titre (texte), un compositeur (personne), un auteur (personne), facultatif.\n" \
           "La brel vaut la personne conservée dont le nom est « Brel ».\n"
#define CH_ARBRE "(entité [personne] [nom : texte])\n(entité [chanson] [titre : texte] [compositeur : personne] " \
                 "[auteur : personne facultatif])\n(créer [brel] (le-conservé [personne] (dont (= (champ-dont [nom]) «Brel»))))\n"
    V(CH "Pour chaque chanson de brel dont le titre > « b », par titre :\n    Afficher chanson.",
      CH_ARBRE "(pour-chaque-conservé [chanson] (conservés [chanson] (de [brel]) (dont (> (champ-dont [titre]) «b»)) "
      "(par [titre])) (bloc (afficher [chanson])))");
    V(CH "Afficher le nombre de chansons de brel puis le nombre de chansons conservées dont brel n'est pas l'auteur.",
      CH_ARBRE "(afficher (nombre-conservés [chanson] (de [brel])) "
      "(nombre-conservés [chanson] (dont (non (= (champ-dont [auteur]) [brel])))))");
    V(CH "Pour chaque chanson de 1 à 2, afficher chanson.", CH_ARBRE "(pour-chaque [chanson] 1 2 (bloc (afficher [chanson])))");
    VE("Un instrument, conservé, a : un nom (texte).\nLe x vaut 1.\nAfficher le nombre d'instruments de x.", 3, 34,
       "Un « instrument » n'a aucun lien vers un autre objet : « les instruments de … » ne désigne rien.");
    VE(CH "Afficher le nombre de chansons conservées dont brel est le prix.", 4, 60, "« prix » inconnu");
    VE("Le prix dont vaut 3.", 1, 9, "« dont » est un mot réservé");

    /* --- Corbeille et cascade (§ 16.12) --- */
#define PU "Une partition, conservée, a : un titre (texte).\n" \
           "Un pupitre, conservé, a : une partition (partition), et disparaît avec elle, un rang (nombre).\n"
#define PU_ARBRE "(entité [partition] [titre : texte])\n(entité [pupitre] [partition : partition disparaît-avec] [rang : nombre])\n"
    V(PU "La p vaut la partition supprimée dont le titre est « a ».\nRétablir p.\nSupprimer p définitivement.\nSupprimer p.\n"
         "Pour chaque pupitre supprimé, afficher pupitre.\nAfficher le nombre de partitions supprimées.",
      PU_ARBRE "(créer [p] (le-supprimé [partition] (dont (= (champ-dont [titre]) «a»))))\n(rétablir [p])\n"
      "(supprimer-définitivement [p])\n(supprimer [p])\n"
      "(pour-chaque-conservé [pupitre] (supprimés [pupitre]) (bloc (afficher [pupitre])))\n"
      "(afficher (nombre-supprimés [partition]))");
    VE("Une partition, conservée, a : un titre (texte).\nUn pupitre, conservé, a : une partition (partition), et disparaît avec lui.",
       2, 72, "Accord : « avec elle ».");
    VE("Un pupitre, conservé, a : un rang (nombre), et disparaît avec lui.", 1, 48,
       "Seul un lien d'entité « disparaît avec » l'objet qu'il désigne.");
    VE(PU "Afficher le nombre de partitions supprimés.", 3, 34, "Accord : « supprimées ».");

    /* --- Plusieurs vers plusieurs (§ 16.13) --- */
#define MU "Une personne, conservée, a : un nom (texte).\n" \
           "Une œuvre, conservée, a : un titre (texte), des interprètes (personne), des travaux (travail) (personne).\n" \
           "La o vaut l'œuvre conservée dont le titre est « a ».\n"
#define MU_ARBRE "(entité [personne] [nom : texte])\n(entité [œuvre] [titre : texte] [interprètes : personne multiple] " \
                 "[travaux : personne multiple singulier travail])\n" \
                 "(créer [o] (le-conservé [œuvre] (dont (= (champ-dont [titre]) «a»))))\n"
    V(MU "Les interprètes de o gagnent la personne conservée dont le nom est « b ».",
      MU_ARBRE "(gagner [interprètes] [o] (le-conservé [personne] (dont (= (champ-dont [nom]) «b»))))");
    V(MU "Les travaux de la o perdent o.", MU_ARBRE "(perdre [travaux] [o] [o])");
    V(MU "Pour chaque interprète de o, par nom, afficher interprète.",
      MU_ARBRE "(pour-chaque-conservé [interprète] (conservés [personne] (parmi [interprètes] [o]) (par [nom])) "
      "(bloc (afficher [interprète])))");
    V(MU "Pour chaque travail de o dont le nom = « x », afficher travail.",
      MU_ARBRE "(pour-chaque-conservé [travail] (conservés [personne] (parmi [travaux] [o]) (dont (= (champ-dont [nom]) «x»))) "
      "(bloc (afficher [travail])))");
    V(MU "Afficher le nombre d'interprètes de o.", MU_ARBRE "(afficher (nombre-conservés [personne] (parmi [interprètes] [o])))");
    V(MU "Afficher le nombre d'œuvres conservées dont o n'est pas parmi les travaux.",
      MU_ARBRE "(afficher (nombre-conservés [œuvre] (dont (non (parmi (champ-dont [travaux]) [o])))))");
    V("Une personne, conservée, a : un nom (texte), des pièces jointes (personne).\nLa p vaut 1.\n"
      "Pour chaque pièce jointe de p, afficher 1.",
      "(entité [personne] [nom : texte] [pièces jointes : personne multiple])\n(créer [p] 1)\n"
      "(pour-chaque-conservé [pièce jointe] (conservés [personne] (parmi [pièces jointes] [p])) (bloc (afficher 1)))");
    VE("Une personne, conservée, a : des amis (personne), facultatif.", 1, 51,
       "« amis » est multiple : il n'est pas facultatif, un ensemble vide lui suffit.");
    VE("Une personne, conservée, a : des amis (personne), « x » au départ.", 1, 51,
       "« amis » est multiple : il n'a pas de valeur de départ, il part vide.");
    VE("Une personne, conservée, a : des amis (personne), et disparaît avec elle.", 1, 51,
       "« amis » est multiple : « disparaît avec » ne vaut que pour un lien simple.");
    VE("Une personne, conservée, a : des amis (texte).", 1, 40, "« amis » est multiple : son type est une entité");
    VE("Une personne, conservée, a : des ami (personne).", 1, 34, "un champ multiple porte un nom au pluriel");
    VE("Une personne a : des amis (personne).", 1, 18, "Seule une entité a un champ multiple");
    VE("Une personne, conservée, a : un nom (texte), des amis (personne).\nLa p vaut 1.\nAfficher les amis de p.",
       3, 10, "« amis » est un champ multiple, pas une valeur");
    VE("Une personne, conservée, a : un nom (texte), des amis (personne).\nLa p vaut 1.\nAfficher le amis de p.",
       3, 13, "« amis » est un champ multiple, pas une valeur : il se lit avec « Pour chaque ami de … »");
    VE("Une personne, conservée, a : un nom (texte), des amis (personne).\nLa p vaut 1.\nSi p est parmi les amis, afficher 1.",
       3, 20, "« amis » est un champ multiple : de quel objet ? « est parmi les amis de p ».");
    VE("Une personne, conservée, a : un nom (texte), des amis (personne).\nLa p vaut 1.\nLes noms de p gagnent 2.",
       3, 5, "Champ multiple attendu après « Les »");
    VE("Une personne, conservée, a : un nom (texte), des amis (personne).\nLa p vaut 1.\nLes amis de p gagnent 2.",
       3, 23, "Le champ « amis » attend une personne, pas un nombre.");
    VE("Une personne, conservée, a : un nom (texte), des amis (personne).\n"
       "Le carré d'un x :\n    Les amis de x gagnent x.\n    Rendre 1.", 3, 5, "Un calcul ne modifie pas la base");
    VE("Une personne, conservée, a : un nom (texte), des amis (personne).\nUn membre, conservé, est une personne.\n"
       "Un membre a : un amis (texte).", 3, 18, "« amis » est déjà un champ hérité de « personne ».");

    /* --- Années (§ 14.5) --- */
    V("Une œuvre, conservée, a : une composition (année), unique, une reprise (année), 1900 au départ.",
      "(entité [œuvre] [composition : année unique] [reprise : année départ 1900])");
    V("Le d vaut 01.01.2000.\nAfficher l'année de d.", "(créer [d] (date 2000-01-01))\n(afficher (champ [année] [d]))");
    VE("Une œuvre, conservée, a : une composition (année).\nL'o vaut une nouvelle œuvre :\n    La composition vaut 2,5.",
       3, 25, "Le champ « composition » attend une année (de 1 à 9999), pas 2,5.");
    VE("Une œuvre, conservée, a : une composition (année).\nL'o vaut une nouvelle œuvre :\n    La composition vaut 10000.",
       3, 25, "attend une année (de 1 à 9999), pas 10'000.");
    VE("Une œuvre, conservée, a : une composition (année), 0 au départ.", 1, 52, "attend une année (de 1 à 9999), pas 0.");
    VE("Une œuvre, conservée, a : une composition (année).\nAfficher le nombre d'œuvres conservées dont la composition "
       "est positive.", 2, 60, "positif, négatif et nul s'appliquent à un nombre");
    VE("Une année, conservée, a : un x (texte).", 1, 5, "« année » est un type : une entité ne peut pas porter ce nom.");
    VE("Une date, conservée, a : un x (texte).", 1, 5, "« date » est un type");
    VE("Une œuvre, conservée, a : un x (texte).\nAfficher le nombre d'œuvres conservées dont 3 est nul.", 2, 45,
       "Une condition « dont » compare un champ de l'œuvre à une valeur");

    /* --- Questions à l'utilisateur (§ 17) --- */
    V("Le nom vaut la réponse à « Nom ? ».", "(créer [nom] (réponse texte «Nom ?»))");
    V("L'âge vaut la réponse en nombre entier à « Âge ? ».", "(créer [âge] (réponse nombre entier «Âge ?»))");
    V("La q vaut « ? ».\nLe x vaut la réponse en vrai ou faux à (q).",
      "(créer [q] «?»)\n(créer [x] (réponse vrai ou faux (groupe [q])))");
    V("Un client, conservé, a : un nom (texte), un âge (nombre entier).\nLe c vaut un nouveau client :\n"
      "    Le nom vaut la réponse à « Nom ? ».\n    L'âge vaut la réponse en nombre entier à « Âge ? ».",
      "(entité [client] [nom : texte] [âge : nombre entier])\n(créer [c] (nouveau [client] ([nom] (réponse texte «Nom ?»)) "
      "([âge] (réponse nombre entier «Âge ?»))))");
    VE("Un client, conservé, a : un nom (texte).\nLe c vaut un nouveau client :\n"
       "    Le nom vaut la réponse en nombre à « Nom ? ».", 3, 17, "Le champ « nom » attend un texte, pas un nombre.");
    VE("Le double d'un x vaut la réponse en nombre à « ? ».", 1, 23,
       "Un calcul ne pose pas de question : demande dans une action.");

    V("Effacer l'écran.", "(effacer-écran)");
    /* États des éléments d'écran (§ 22.6) */
    V("L'écran x montre :\n    une note (texte), facultative, sur plusieurs lignes, en lecture seule, active si vrai, "
      "visible si 1 < 2,\n    le texte « T », visible si faux.",
      "(écran [x] [note] (plusieurs-lignes) (lecture-seule) (actif-si vrai) (visible-si (< 1 2)) (texte « T » (visible-si faux)))");
    V("L'écran x montre :\n    le texte « T », visible si la note de l'écran est présente,\n    une note (texte), facultative.",
      "(écran [x] (texte « T » (visible-si (présent (champ [note] (écran-en-cours))))) [note])");   /* zone écrite plus bas */
    /* groupe titré, zone à valeurs permises (§ 22.7) */
    V("L'écran x montre :\n    le groupe « Statut » :\n        un état (« a » ou « b »), « a » au départ,\n    le texte « t ».",
      "(écran [x] (groupe « Statut ») [état] (fin-bloc) (texte « t »))");
    VE("L'écran x montre :\n    un état (« a » ou « b »), « c » au départ.", 2, 31,
       "« c » n'est pas une valeur permise de « état » : « a » ou « b ».");
    VE("L'écran x montre :\n    le groupe « » :\n        le texte « t ».", 2, 15, "Un groupe porte un titre");
    VE("L'écran x montre :\n    un état (« a » ou « b »), sur plusieurs lignes.", 2, 31, "Une zone à valeurs permises se choisit");
    /* l'image (§ 22.8) : un fichier image, vérifié dès l'analyse */
    V("L'écran x montre :\n    l'image « exemples/pixel.png », visible si vrai,\n    le texte « t ».",
      "(écran [x] (image « exemples/pixel.png » (visible-si vrai)) (texte « t »))");
    VE("L'écran x montre :\n    l'image « rien.png ».", 2, 13, "Fichier « rien.png » introuvable ou illisible.");
    /* l'écoute (2.69) */
    VE("L'écran x montre :\n    une écoute « A »,\n    une écoute « A ».", 3, 16, "L'écoute « A » existe déjà");
    VE("L'écran x montre :\n    une écoute « A », coupée après 0 secondes de silence.", 2, 36, "de 1 à 60 secondes");
    VE("L'écran x montre :\n    une écoute « A », coupée après 3 minutes de silence.", 2, 23, "Forme attendue : « , coupée après");
    VE("L'écran x montre :\n    un bouton « B ».\nQuand une écoute capte un son dans l'écran x :\n    Afficher 1.", 3, 11,
       "L'écran « x » n'a pas d'écoute");
    VE("L'écran x montre :\n    une écoute « A ».\nQuand l'écoute « Z » capte un son dans l'écran x :\n    Afficher 1.", 3, 16,
       "L'écran « x » n'a pas d'écoute « Z »");
    VE("L'écran x montre :\n    une écoute « A ».\nQuand une écoute entend un son dans l'écran x :\n    Afficher 1.", 3, 18,
       "« capte un son » attendu");
    VE("Le document x montre :\n    une écoute « A ».", 2, 5, "Un document se lit sur papier");
    /* les écoutes des postes conservés (2.70) */
#define PO "Un poste, conservé, a : un nom (texte), unique.\n"
    VE("Un poste, conservé, a : une sorte (texte).\nL'écran x montre :\n    les écoutes des postes conservés.", 3, 5,
       "n'a pas de champ texte unique");
    VE(PO "L'écran x montre :\n    les écoutes des postes conservés, avec le nom.", 3, 39, "pas de colonnes");
    VE(PO "L'écran x montre :\n    les écoutes des postes conservés,\n    les écoutes des postes conservés.", 4, 5,
       "Deux fois les écoutes");
    VE(PO "L'écran x montre :\n    les écoutes des postes conservés, coupées après 99 secondes de silence.", 3, 53,
       "de 1 à 60 secondes");
    VE(PO "L'écran x montre :\n    un bouton « B ».\nQuand un poste capte un son dans l'écran x :\n    Afficher 1.", 4, 10,
       "n'a pas d'écoutes de « poste »");
    VE(PO "Le document x montre :\n    les écoutes des postes conservés.", 3, 5, "Un document se lit sur papier");
#undef PO
    VE("L'écran x montre :\n    l'image « exemples/pixel.png », active si vrai.", 2, 37, "Une image ne se clique pas");
    VE("L'écran x montre :\n    un bouton « B », active si vrai.", 2, 22, "Accord : « actif si ».");
    /* une heure comme valeur de départ, d'une zone d'écran et d'un champ (§ 14.7) */
    V("L'écran x montre :\n    un début (heure), 08:00 au départ.", "(écran [x] [début])");
    V("Une tâche, conservée, a :\n    un début (heure), 08:00 au départ.", "(entité [tâche] [début : heure départ (heure 08:00)])");
    VE("L'écran x montre :\n    un début (texte), 08:00 au départ.", 2, 23, "Valeur de départ attendue pour une zone (texte).");
    VE("Une tâche, conservée, a :\n    un début (heure), « x » au départ.", 2, 23, "attend une heure, pas un texte");
    /* des choix multiples (§ 22.1) : parmi les objets d'une entité conservée ; lus par les tournures du § 16.13 */
    VE("L'écran x montre :\n    des couleurs (texte).", 2, 19, "Des choix multiples se font parmi les objets d'une entité conservée");
    VE("Un genre, conservé, a :\n    un nom (texte), unique.\n" "L'écran x montre :\n    des genres.", 4, 15, "Type attendu entre parenthèses : « des genres (genre) ».");
    /* l'unité (§ 22.6) : une zone de nombre ou de texte, une fois, un texte non vide */
    VE("L'écran x montre :\n    un jour (date), avec l'unité « j ».", 2, 21, "Seule une zone de nombre ou de texte a une unité");
    VE("L'écran x montre :\n    un prix (nombre), avec l'unité « CHF », avec l'unité « € ».", 2, 45, "L'unité est déjà donnée.");
    /* la transcription d'une zone (§ 15.8) : une zone (texte), d'une zone (son) déclarée avant */
    VE("L'écran x montre :\n    un lieu (texte),\n    une note (texte), transcrite du lieu.", 3, 5, "« lieu » : une zone (son) de l'écran");
    VE("L'écran x montre :\n    un mémo (son),\n    un nombre (nombre), transcrit du mémo.", 3, 25, "Seule une zone (texte) est transcrite");
    /* la transcription (§ 15.8) : un champ de texte, d'un champ (son) déclaré avant, accordé */
    VE("Une visite, conservée, a :\n    un mémo (son),\n    une note (nombre), transcrite du mémo.", 3, 24, "Seul un champ de texte d'une entité est transcrit");
    VE("Une visite, conservée, a :\n    un lieu (texte),\n    une note (texte), transcrite du lieu.", 3, 37, "« lieu » : un champ (son) de l'entité");
    VE("Une visite, conservée, a :\n    un mémo (son),\n    une note (texte), transcrit du mémo.", 3, 23, "Accord : « transcrite ».");
    /* le masque (§ 22.6) : une zone de texte sur une ligne */
    VE("L'écran x montre :\n    un code (nombre), masqué.", 2, 23, "Seule une zone de texte sur une ligne se masque");
    VE("L'écran x montre :\n    un code (texte), sur plusieurs lignes, masqué.", 2, 44, "Seule une zone de texte sur une ligne se masque");
    VE("L'écran x montre :\n    un code (texte), masqué, masqué.", 2, 30, "« masqué » est déjà dit.");
    /* les bornes (§ 22.6) : en caractères pour un texte, sans pour un nombre ; dans l'ordre ; une fois */
    VE("L'écran x montre :\n    un code (texte), au plus 30.", 2, 22, "Une zone de texte se borne en caractères");
    VE("L'écran x montre :\n    une quantité (nombre), de 1 à 99 caractères.", 2, 28, "Une zone de nombre se borne sans « caractères »");
    VE("L'écran x montre :\n    une quantité (nombre), de 9 à 1.", 2, 28, "La première borne dépasse la seconde");
    VE("L'écran x montre :\n    un jour (date), au moins 3.", 2, 21, "Seule une zone de texte ou de nombre a des bornes.");
    VE("L'écran x montre :\n    un âge (nombre), au moins 16, au moins 18.", 2, 35, "Cette borne est déjà donnée.");
    /* la recherche (§ 22.6) : une zone qui désigne un objet conservé, et elle seule */
    VE("L'écran x montre :\n    un nom (texte), avec recherche.", 2, 21, "Seule une zone qui désigne un objet conservé se cherche");
    VE("Un membre, conservé, a :\n    un nom (texte), unique.\n" "L'écran x montre :\n    un membre (membre), avec recherche, avec recherche.", 4, 41, "« avec recherche » est déjà dit.");
    /* l'indication (§ 22.6) : une fois, un texte non vide */
    VE("L'écran x montre :\n    un code (texte), avec l'indication « a », avec l'indication « b ».", 2, 47, "L'indication est déjà donnée.");
    VE("L'écran x montre :\n    un code (texte), avec l'indication 4.", 2, 40, "Texte attendu : « , avec l'indication");
    /* l'interrupteur (§ 22.6) : une présentation d'une zone (vrai ou faux), et d'elle seule */
    V("L'écran x montre :\n    un actif (vrai ou faux), en interrupteur.", "(écran [x] [actif])");
    VE("L'écran x montre :\n    un nom (texte), en interrupteur.", 2, 21, "Seule une zone (vrai ou faux) se montre en interrupteur.");
    VE("L'écran x montre :\n    un actif (vrai ou faux), en interrupteur, en interrupteur.", 2, 47, "« en interrupteur » est déjà dit.");
    /* le curseur (3.141) : une zone de nombre bornée des deux côtés, montrée en curseur ; son pas, facultatif */
    V("L'écran x montre :\n    une valeur (nombre), de -1 à 1, en curseur, par 0,05.", "(écran [x] [valeur])");
    V("L'écran x montre :\n    une valeur (nombre entier), de 0 à 10, en curseur.", "(écran [x] [valeur])");
    VE("L'écran x montre :\n    un nom (texte), au plus 5 caractères, en curseur.", 2, 43, "Seule une zone de nombre se montre en curseur.");
    VE("L'écran x montre :\n    une valeur (nombre), en curseur.", 2, 26, "Un curseur va d'une borne à l'autre");
    VE("L'écran x montre :\n    une valeur (nombre), au moins 0, en curseur.", 2, 38, "Un curseur va d'une borne à l'autre");
    VE("L'écran x montre :\n    une valeur (nombre), de 0 à 1, en curseur, en curseur.", 2, 48, "« en curseur » est déjà dit.");
    VE("L'écran x montre :\n    une valeur (nombre), de 0 à 1, par 0,05.", 2, 36, "« par … » suit « en curseur »");
    VE("L'écran x montre :\n    une valeur (nombre), de 0 à 1, en curseur, par 0.", 2, 48, "Le pas d'un curseur");
    VE("L'écran x montre :\n    une valeur (nombre), de 0 à 1, en curseur, par 2.", 2, 48, "Le pas d'un curseur");
    VE("L'écran x montre :\n    une valeur (nombre), de 0 à 1, en curseur, par 0,1, par 0,2.", 2, 57, "Le pas est déjà donné.");
    /* le menu (§ 22.12) : au premier niveau, des boutons seulement */
    VE("L'écran x montre :\n    le groupe « G » :\n        le menu « M » :\n            un bouton « B ».", 3, 9,
       "Un menu s'écrit au premier niveau de l'écran");
    VE("L'écran x montre :\n    le menu « M » :\n        le texte « t ».", 3, 9, "Un menu ne contient que des boutons.");
    VE("L'écran x montre :\n    le menu « M » :\n        côte à côte :\n            un bouton « B ».", 3, 9,
       "Un menu ne contient que des boutons.");
    VE("L'écran x montre :\n    le menu « » :\n        un bouton « B ».", 2, 13, "Un menu porte un titre");
    /* le graphique (§ 22.11) : une liste regroupée ; par, avec la somme de, en secteurs ; refus */
    VE("Une tâche, conservée, a :\n    un titre (texte).\nL'écran x montre :\n    le graphique des tâches conservées.", 4, 39,
       "Un graphique dit son regroupement");
    VE("Une tâche, conservée, a :\n    un titre (texte).\nL'écran x montre :\n    le graphique des tâches conservées, par couleur.",
       4, 45, "Regroupement attendu");
    /* l'image calculée (§ 22.8) : « de », « du », « d' » ; lue en fin de déclaration ; refus d'une valeur qui n'est pas une image */
    V("L'écran x montre :\n    l'image du fichier « exemples/pixel.png », visible si vrai,\n    le texte « t ».",
      "(écran [x] (image (image-de (fichier «exemples/pixel.png»)) (visible-si vrai)) (texte « t »))");
    VE("L'écran x montre :\n    l'image de « a »,\n    le texte « t ».", 2, 16, "« l'image de » attend une image");
    VE("L'écran x montre :\n    l'image de le nom,\n    le texte « t ».", 2, 13, "« de le » s'écrit « du ».");
    VE("L'écran x montre :\n    l'image de,\n    le texte « t ».", 2, 13, "Valeur attendue");
    /* la position libre (§ 22.9) : place obligatoire dans le bloc, refusée ailleurs ; taille accordée ; bornes */
    V("L'écran x montre :\n    en position libre :\n        le texte « B », à 8 de la gauche et 4 du haut, large de 100,\n"
      "        l'image « exemples/pixel.png », à 0 de la gauche et 40 du haut, haute de 20, visible si vrai,\n"
      "        une note (texte), à 0 de la gauche et 80 du haut, haute de 30,\n    le texte « t ».",
      "(écran [x] (position-libre) (texte « B » @8,4 l100) (image « exemples/pixel.png » (visible-si vrai) @0,40 h20) "
      "[note] @0,80 h30 (fin-bloc) (texte « t »))");
    VE("L'écran x montre :\n    un bouton « B », à 8 de la gauche et 4 du haut.", 2, 22, "ne vaut que dans un bloc « en position libre : »");
    VE("L'écran x montre :\n    un bouton « B », large de 80.", 2, 22, "Une taille ne vaut que dans un bloc");
    VE("L'écran x montre :\n    en position libre :\n        le texte « t ».", 3, 9, "Un élément en position libre dit sa place");
    VE("L'écran x montre :\n    en position libre :\n        côte à côte :\n            le texte « t », à 1 de la gauche et 1 du haut.",
       3, 9, "Un bloc en position libre dit sa place");
    /* les onglets (§ 22.10) : seulement des onglets dedans, un onglet seulement là, titré ; placés comme un bloc */
    V("L'écran x montre :\n    les onglets :\n        l'onglet « A » :\n            le texte « a »,\n"
      "        l'onglet « B » :\n            le texte « b »,\n    le texte « t ».",
      "(écran [x] (onglets) (onglet « A ») (texte « a ») (fin-bloc) (onglet « B ») (texte « b ») (fin-bloc) (fin-bloc) (texte « t »))");
    VE("L'écran x montre :\n    les onglets :\n        le texte « a ».", 3, 9, "seulement des « l'onglet « … » : »");
    VE("L'écran x montre :\n    l'onglet « A » :\n        le texte « a ».", 2, 5, "« l'onglet » se met dans « les onglets : »");
    VE("L'écran x montre :\n    les onglets :\n        l'onglet « » :\n            le texte « a ».", 3, 18, "Un onglet porte un titre");
    VE("L'écran x montre :\n    les onglets :\n    le texte « a ».", 3, 5, "contient des éléments, plus indentés");
    V("L'écran x montre :\n    en position libre :\n        les onglets, à 0 de la gauche et 0 du haut, large de 400 :\n"
      "            l'onglet « A » :\n                le texte « a »,\n    le texte « t ».",
      "(écran [x] (position-libre) (onglets @0,0 l400) (onglet « A ») (texte « a ») (fin-bloc) (fin-bloc) (fin-bloc) (texte « t »))");
    /* un bloc placé dans un bloc libre garde sa règle à l'intérieur (1.81) */
    V("L'écran x montre :\n    en position libre :\n        le groupe « G », à 8 de la gauche et 0 du haut, large de 200 :\n"
      "            le texte « a »,\n            en position libre :\n                le texte « b », à 4 de la gauche et 4 du haut,\n"
      "        côte à côte, à 0 de la gauche et 90 du haut :\n            le texte « c »,\n            le texte « d ».",
      "(écran [x] (position-libre) (groupe « G » @8,0 l200) (texte « a ») (position-libre) (texte « b » @4,4) (fin-bloc) (fin-bloc) "
      "(côte-à-côte @0,90) (texte « c ») (texte « d ») (fin-bloc) (fin-bloc))");
    VE("L'écran x montre :\n    le groupe « G », à 8 de la gauche et 0 du haut :\n        le texte « a ».", 2, 22,
       "ne vaut que dans un bloc « en position libre : »");
    VE("L'écran x montre :\n    en position libre :\n        côte à côte, à 0 de la gauche et 9 du haut, visible si vrai :\n"
       "            le texte « a ».", 3, 51, "seule la place s'écrit avant « : »");
    VE("L'écran x montre :\n    en position libre :\n        l'image « exemples/pixel.png », à 1 de la gauche et 1 du haut, haut de 9.",
       3, 72, "Accord : « haute de ».");
    VE("L'écran x montre :\n    en position libre :\n        le texte « t », à 5000 de la gauche et 1 du haut.", 3, 27,
       "La place va de 0 à 4000 pixels.");
    VE("L'écran x montre :\n    en position libre :\n        le texte « t », à 1 de la gauche et 1 du haut, large de 2.", 3, 65,
       "La taille va de 8 à 4000 pixels.");
    VE("L'écran x montre :\n    en position libre :\n        le texte « t », à 1 de la gauche et 1 du haut, à 2 de la gauche et 2 du haut.",
       3, 56, "est déjà dit pour cet élément");
    VE("L'écran x montre :\n    en position libre :\n        le texte « t », à 1 de la droite.", 3, 25, "Place attendue");
    VE("L'écran x montre :\n    en position libre :\n    le texte « t ».", 3, 5, "contient des éléments, plus indentés");
    VE("L'écran x montre :\n    un n (nombre), sur plusieurs lignes.", 2, 20, "Seule une zone (texte) s'écrit sur plusieurs lignes.");
    VE("L'écran x montre :\n    le texte « T », actif si vrai.", 2, 21, "Un texte fixe ne se clique pas : « visible si » seulement.");
    VE("L'écran x montre :\n    un bouton « B », visible si 3.", 2, 33, "« visible si » attend une condition");
    VE("L'écran x montre :\n    un bouton « B », actif si vrai, actif si faux.", 2, 37, "« actif si » est déjà dit pour cet élément.");
    /* « , au clavier « N » » (2.68) : une lettre ou un chiffre, pas celles du système, un raccourci par bouton dans l'écran */
    VE("L'écran x montre :\n    un bouton « B », au clavier « NN ».", 2, 33, "Une lettre ou un chiffre attendu");
    VE("L'écran x montre :\n    un bouton « B », au clavier « q ».", 2, 33, "« Q » sert déjà au système");
    VE("L'écran x montre :\n    un bouton « B », au clavier « N », au clavier « S ».", 2, 40, "« au clavier » est déjà dit.");
    VE("L'écran x montre :\n    un bouton « A », au clavier « N »,\n    un bouton « B », au clavier « n ».", 3, 5,
       "est déjà le raccourci de « A » dans cet écran.");
    /* 3.94 : une touche seule, « Suppr », « , », « ; » ou « . », sans Ctrl ; une autre ponctuation est refusée */
    VE("L'écran x montre :\n    un bouton « B », au clavier « + ».", 2, 33, "ou une touche seule : « Suppr », « , », « ; » ou « . »");
    VE("L'écran x montre :\n    un bouton « B », au clavier « Échap ».", 2, 33, "ou une touche seule : « Suppr », « , », « ; » ou « . »");
    /* 3.103 : « à la touche « S » », la lettre seule (tests/touches-lettres) ; les touches nommées restent à « au clavier » */
    VE("L'écran x montre :\n    un bouton « A », à la touche « Suppr ».", 2, 34, "« Suppr » s'écrit « au clavier « Suppr » »");
    VE("L'écran x montre :\n    un bouton « A », à la touche « S »,\n    un bouton « B », à la touche « s ».", 3, 5,
       "« à la touche « S » » est déjà la touche de « A » dans cet écran.");
    VE("L'écran x montre :\n    un bouton « A », au clavier « Suppr »,\n    un bouton « B », au clavier « suppr ».", 3, 5,
       "« au clavier « Suppr » » est déjà le raccourci de « A » dans cet écran.");
    VE("L'écran x montre :\n    un bouton « A », au clavier « , »,\n    un bouton « B », au clavier « , ».", 3, 5,
       "« au clavier « , » » est déjà le raccourci de « A » dans cet écran.");
    VE("Pour effacer un x :\n    Afficher 1.", 1, 6, "« effacer » commence une construction du langage");

    V("Essayer :\n    Afficher 1.\nEn cas d'échec, afficher le motif de l'échec.",
      "(essayer (bloc (afficher 1)) échec (bloc (afficher (motif))))");
    V("Essayer :\n    Afficher 1.\nEn cas d'échec :\n    Afficher motif de l'échec.",
      "(essayer (bloc (afficher 1)) échec (bloc (afficher (motif))))");
    VE("Essayer :\n    Afficher 1.\nAfficher 2.", 3, 1, "attend son « En cas d'échec »");
    VE("Afficher 1.\nEn cas d'échec, afficher 2.", 2, 1, "sans « Essayer » correspondant");
    VE("Afficher le motif de l'échec.", 1, 10, "ne s'emploie que dans un bloc « En cas d'échec »");
    VE("Essayer, afficher 1.", 1, 8, "« Essayer » ouvre un bloc");
    V("Un point a : un x.\nLe p vaut un nouveau point.\nAfficher la fiche de p.",
      "(classe [point] [x])\n(créer [p] (nouveau [point]))\n(fiche [p])");
    V("Un client, conservé, a : un nom (texte).\nLe c vaut un nouveau client saisi.",
      "(entité [client] [nom : texte])\n(créer [c] (nouveau-saisi [client]))");

    /* --- Aide à la saisie (§ 8) --- */
    /* « Utiliser » en tête du fichier seulement (§ 21) : après une autre phrase, il n'est plus proposé */
    VS("", "Le | La | L' | Afficher | Si | Tant que | Répéter | Pour chaque | Selon | Essayer | Refuser | Signaler | Chaque | Saisir à nouveau | Pour | Quand on | Ouvrir l'écran | Les écrans ont | Les nombres s'affichent | Remarque : | Utiliser");
    VS("Remarque : x.\n", "Le | La | L' | Afficher | Si | Tant que | Répéter | Pour chaque | Selon | Essayer | Refuser | Signaler | Chaque | Saisir à nouveau | Pour | Quand on | Ouvrir l'écran | Les écrans ont | Les nombres s'affichent | Remarque : | Utiliser");
    VS("Ut", "Utiliser");
    VS("Le x vaut 1.\n", "Le | La | L' | Afficher | Si | Tant que | Répéter | Pour chaque | Selon | Essayer | Refuser | Signaler | Chaque | Saisir à nouveau | Pour | Quand on | Ouvrir l'écran | Les écrans ont | Les nombres s'affichent | Remarque :");
    VS("Af", "Afficher");
    VS("l", "Le | La | L' | Les écrans ont | Les nombres s'affichent");
    /* Les réglages en « Les » : style des nombres (§ 4.1) et apparence des écrans (§ 22.5) */
    VS("Les ", "écrans ont | nombres s'affichent");
    /* après une liste ou un graphique : ce qui suit la virgule, et les champs de l'entité après « par » (§ 8) */
    VS("Une tâche, conservée, a :\n    un titre (texte),\n    un état (texte).\nL'écran x montre :\n    le graphique des tâches conservées, ",
       "par | avec la somme de | en secteurs");
    VS("Une tâche, conservée, a :\n    un titre (texte),\n    un état (texte).\nL'écran x montre :\n    le graphique des tâches conservées, par ",
       "titre | état");
    VS("Une tâche, conservée, a :\n    un titre (texte),\n    un état (texte).\nL'écran x montre :\n    la liste des tâches conservées, par é",
       "état");
    /* dans un écran (§ 8, § 22) : les débuts d'un élément selon le bloc ouvert ; après la virgule, ses états accordés, sa place */
    VS("L'écran x montre :\n    ", "un bouton « | le texte « | un | une | la liste des | le graphique des | l'image « | l'image de | "
       "côte à côte : | l'un sous l'autre : | le groupe « | en position libre : | les onglets : | le menu «");
    VS("L'écran x montre :\n    le menu « M » :\n        ", "un bouton «");
    VS("L'écran x montre :\n    les onglets :\n        ", "l'onglet «");
    VS("L'écran x montre :\n    l'", "image « | image de | un sous l'autre :");
    VS("L'écran x montre :\n    le ", "texte « | graphique des | groupe « | menu «");
    VS("L'écran x montre :\n    une note (texte), fac", "facultative");
    VS("L'écran x montre :\n    un bouton « B », ", "principal | actif si | visible si | en tuile | avec la description « | avec l'image « | à côté du titre | à confirmer par « | au clavier « | à la touche « | destructif | qui ferme l'écran | un bouton « | le texte « | un | une | la liste des | "
       "le graphique des | l'image « | l'image de | côte à côte : | l'un sous l'autre : | le groupe « | en position libre : | "
       "les onglets : | le menu «");
    VS("L'écran x montre :\n    en position libre :\n        le texte « t », à 1 de la gauche et 1 du haut, l", "large de | le texte « | "
       "la liste des | le graphique des | l'image « | l'image de | l'un sous l'autre : | le groupe « | les onglets :");
    VS("Les écrans ", "ont");
    VS("Les écrans ont ", "la couleur | le fond | la police | le logo | la signature");
    VS("Les écrans ont la couleur ", "bleue | verte | turquoise | violette | grise | « … »");
    VS("Les écrans ont la couleur vi", "violette");
    VS("Les écrans ont la couleur verte ", "et le fond | et la police | et le logo | et la signature | .");
    VS("Les écrans ont la couleur verte et ", "le fond | la police | le logo | la signature");
    VS("Les écrans ont la couleur « #46433B », le fond « #E8E2D6 » ", "et la police | et le logo | et la signature | .");
    VS("Les écrans ont le logo ", "« … »");
    VS("Les nombres s'affichent ", "à la suisse | à la française | sans séparateur");
    VS("Le total vaut 1.\nLe ", "total | (nouveau nom)");
    VS("Le total vaut 1.\nLe to", "total");
    VS("Le total vaut 1.\nLe total ", "vaut | devient");
    VS("Le total vaut 1.\nLe total d", "devient");
    VS("Le prix vaut 1.\nLe prix unitaire vaut 2.\nLe prix ", "unitaire | vaut | devient");
    VS("Le prix unitaire vaut 2.\nLe x vaut ", "prix unitaire | (nombre) | ( | − | vrai | faux");
    VS("Le prix unitaire vaut 2.\nLe x vaut pr", "prix unitaire");
    VS("Le prix vaut 1.\nLe prix unitaire vaut 2.\nLe x vaut prix ",
       "unitaire | sur | suivi de | + | − | × | ÷ | ^ | est | n'est pas | = | ≠ | < | > | ≤ | ≥ | et | ou | .");
    VS("Le prix vaut 1.\nLe prix unitaire vaut 2.\nLe x vaut prix u", "unitaire");
    VS("Le x vaut (1 + 2", "jour | jours | semaine | semaines | mois | an | ans | année | années | minute | minutes | heure | heures | sur | suivi de | + | − | × | ÷ | ^ | )");
    VS("Le d vaut 01.01.2026.\nLe x vaut d + 3 se", "semaine | semaines");
    VS("Le x vaut 1.\nAfficher ", "x | (nombre) | ( | − | vrai | faux | « … »");
    VS("Le x vaut 1.\nAfficher x ", "sur | suivi de | , sans passer à la ligne | + | − | × | ÷ | ^ | est | n'est pas | = | ≠ | < | > | ≤ | ≥ | et | ou | puis | .");
    VS("Le x vaut 1.\nAfficher x p", "puis");
    VS("Afficher « a » ", "sur | suivi de | , sans passer à la ligne | puis | .");
    VS("Le prix de l'article vaut 1.\nAfficher le prix de ", "l'");
    VS("Le prix de l'article vaut 1.\nAfficher le prix de l'", "article");
    VS("Le prix de l'article vaut 1.\nAfficher le prix d", "de");
    VS("Le x vaut 1 +\nLe y", "");            /* erreur plus haut : pas de suggestion */
    VS("Afficher « ouvert", "");              /* au milieu d'un texte : rien */
    VS("Le x vaut 1.\nSi ", "x | (nombre) | ( | − | vrai | faux");
    VS("Le x vaut 1.\nSi x ",
       "sur | suivi de | + | − | × | ÷ | ^ | est | n'est pas | = | ≠ | < | > | ≤ | ≥ | et | ou | , | :");
    VS("Le x vaut 1.\nSi x est ",
       "égal à | différent de | inférieur à | inférieur ou égal à | supérieur à | supérieur ou égal à | "
       "positif | négatif | nul | vrai | faux | absent | présent");
    VS("La quantité vaut 1.\nSi la quantité est s", "supérieure à | supérieure ou égale à");
    VS("Le x vaut 1.\nSi x est inférieur ", "ou | à | au");
    VS("Le [a et b] vaut 1.\nAfficher ", "[a et b] | (nombre) | ( | − | vrai | faux | « … »");
    VS("Le [a et b] vaut 1.\nAfficher [a", "[a et b]");
    VS("Pour relancer :\n    Afficher 1.\nRel", "Relancer");
    VS("Le taux vaut 2.\nLe double d'un nombre vaut ", "double | nombre | (nombre) | ( | − | vrai | faux");
    VS("Le carré d'un nombre vaut nombre × nombre.\nAfficher le carré ", "de | du");
    VS("Tant que vrai :\n    Afficher 1.\n    S", "Si | Selon | Signaler | Saisir à nouveau | Sortir de la boucle");
    VS("Répéter 3 ", "sur | suivi de | fois | + | − | × | ÷ | ^");

    essais_echeances();
    essais_dossier_surveille();   /* 3.54 */
    essais_releve();              /* 3.65 */
    essais_site();                /* 3.55 */
    essais_annulation();          /* 3.67 */
    essais_video();               /* 3.68 */
    essais_fondus();              /* 3.124 */
    essais_langues();             /* conception 7 */
    essais_plans_dessines();      /* 3.136 */

    /* plusieurs erreurs (1er novembre 2026) : trois déclarations fautives, une saine entre elles */
    VP("Le a vaut 1 +.\nLe b vaut 2.\nPour doubler un nombre :\n    Rendre nombre ×.\nAfficher b.\nAfficher (3.\n",
       "1:14|4:20|6:12");
    VP("Le a vaut 1.\nAfficher a.\n", "aucune");
    VP("Le a vaut 1 +.\n", "1:14");   /* une seule : rien après */
    VP("Une note, conservée, a :\n    un texte (texte),\n    un rang (nombre entier.\nAfficher 1 +.\n", "3:27|4:13");
    /* limites d'une expression (3.13) : 1000 opérations enchaînées passent, la 1001e est refusée à son opérateur */
    {
        char *t = chaine_longue("Le x vaut 1.\nAfficher x ", "+ x ", 1000, ".\n");
        verifier_sans_erreur(__LINE__, t);
        free(t);
        t = chaine_longue("Le x vaut 1.\nAfficher x ", "+ x ", 1001, ".\n");
        VE(t, 2, 4012, "Expression trop longue : plus de 1000 opérations enchaînées");
        free(t);
        t = chaine_longue("Le x vaut 1.\nAfficher x ", "× x ", 5000, ".\n");
        VE(t, 2, 4012, "Expression trop longue");
        free(t);
        t = chaine_longue("Le x vaut vrai.\nAfficher x ", "et x ", 1001, ".\n");
        VE(t, 2, 5012, "Expression trop longue");
        free(t);
        t = chaine_longue("Le t vaut « a » ", "suivi de « a » ", 1001, ".\n");
        VE(t, 1, 15017, "Expression trop longue");
        free(t);
        /* les parenthèses comptent dans la hauteur : 1000 opérations sous une parenthèse dépassent */
        t = chaine_longue("Le x vaut 1.\nAfficher (x ", "+ x ", 1000, ") + x.\n");
        VE(t, 2, 4015, "Expression trop longue");
        free(t);
    }
    /* 10 novembre 2026 : un chemin de « dont » de 60 maillons ; avant la borne de chemin_de, son analyse croissait d'un
     * facteur 1,5 par maillon (24 : 1,6 s ; 60 : des jours). L'essai ne finirait pas. */
    VE("Un état, conservé, a :\n    un nom (texte), unique.\nUne tâche, conservée, a :\n    un état (état), facultatif.\n"
       "Afficher le nombre de tâches conservées dont le nom de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état de l'état est « x ».", 5, 46, "n'est pas un champ");
    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
