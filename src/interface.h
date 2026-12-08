/* GrymoiR : interface d'entrée et de sortie de la machine.
 * Spécification : docs/vm.md (révision 1.32), § 13.
 *
 * Tout ce qui touche l'utilisateur passe par ici : poser des questions (une seule, ou un formulaire),
 * effacer l'écran. La console l'implémente (console.c) ; le navigateur l'implémentera (docs/v2.md).
 * L'affichage s'accumule dans une Chaine, que l'interface reçoit à chaque question.
 */
#ifndef GRYM_INTERFACE_H
#define GRYM_INTERFACE_H

#include "texte.h"
#include "langues.h"

#include <stddef.h>

/* Une ligne de la fiche d'un objet (grammaire, § 20) : un champ et sa valeur, écrite comme Afficher l'écrirait.
 * Une image porte aussi ses octets, pour qu'une interface riche la montre. */
/* Un élément d'écran, tel que l'interface le montre (grammaire, § 22.1). */
typedef enum { ELEMENT_LISTE, ELEMENT_BOUTON, ELEMENT_TEXTE, ELEMENT_ZONE,
               ELEMENT_COTE_A_COTE, ELEMENT_L_UN_SOUS_L_AUTRE, ELEMENT_FIN_DE_BLOC,
               ELEMENT_GROUPE,
               ELEMENT_IMAGE,
               ELEMENT_LIBRE,
               ELEMENT_ONGLETS, ELEMENT_ONGLET,
               ELEMENT_GRAPHIQUE,
               ELEMENT_MENU,      /* « le menu « T » : » (texte : le titre), fermé par une fin de bloc : § 22.12 */
               ELEMENT_ECOUTE,    /* « une écoute « Stryker » » (texte : son nom ; silence) : 2.69 */
               ELEMENT_ECOUTES,   /* « les écoutes des postes conservés » : une écoute par ligne, nommée par sa cellule (une
                                     colonne, la clé) ; silence comme ELEMENT_ECOUTE (2.70) */
               ELEMENT_LANGUE     /* « un choix de langue » (3.143) ; choix : les codes des langues de l'application (« fr »,
                                     « de »), dans l'ordre déclaré, que l'interface montre chacune dans sa langue
                                     (langue_autonyme) ; texte : le code de la langue de session. Choisir rend
                                     EVENEMENT_CHANGEMENT, texte : le code choisi. Une interface qui ne le connaît pas ne
                                     montre rien à sa place. */
             } SorteElement;   /* blocs : § 22.1 ; groupe titré (texte : le titre) : § 22.7 ;
                                  image (texte : son nom ; octets, taille, format) : § 22.8 ;
                                  bloc en position libre, fermé par ELEMENT_FIN_DE_BLOC : § 22.9 ;
                                  les onglets, un onglet (texte : son titre), fermés de même : § 22.10 */
/* Au-delà de ce nombre d'objets, une zone qui en désigne un devient un champ de recherche, sans qu'on l'écrive (§ 22.6). */
#define RECHERCHE_AU_DELA 20

typedef struct {
    SorteElement sorte;
    const char *texte;              /* libellé du bouton, texte fixe ; pour une liste, l'entité */
    const char *const *colonnes;    /* liste : les titres des colonnes */
    size_t nb_colonnes;
    const char *type;               /* zone de saisie : son type (« texte », « vrai ou faux », une entité) */
    int facultatif;
    const char *const *choix;       /* zone liée à une entité : les clés de ses objets, pour un menu */
    size_t nb_choix;
    int plusieurs_lignes;           /* zone (texte) « sur plusieurs lignes » : Entrée va à la ligne (§ 22.6) */
    int lecture_seule;              /* zone « en lecture seule » : montrée, jamais modifiée par l'utilisateur */
    const unsigned char *octets;    /* image (§ 22.8) : son contenu, lu à l'ouverture de l'écran */
    size_t taille;
    const char *format;             /* PNG, JPEG, GIF ou WebP */
    int place;                      /* élément d'un bloc en position libre (§ 22.9) : 1, et les quatre mesures */
    int gauche, haut;               /* en pixels, depuis le coin en haut à gauche du bloc */
    int largeur, hauteur;           /* en pixels ; 0 : la taille naturelle */
    int calculee;                   /* image calculée (§ 22.8) : sans octets à l'ouverture ; ecran_image les donne */
    int graphique;                  /* graphique (§ 22.11) : 2 en secteurs, 4 une somme ; ses lignes : libellé, valeur */
    int interrupteur;               /* zone (vrai ou faux) « en interrupteur » : un interrupteur plutôt qu'une case (§ 22.6) */
    const char *indication;         /* zone : « , avec l'indication « … » », ou NULL (§ 22.6) */
    const char *unite;              /* zone : « , avec l'unité « CHF » », ou NULL ; unite_devant : à gauche du champ */
    int unite_devant;
    const char *borne_min, *borne_max;   /* zone : ses bornes en forme canonique (« 1 », « -2.5 »), en caractères pour un
                                            texte ; NULL sans borne (§ 22.6) */
    int curseur;                    /* zone de nombre « en curseur » (3.141) : un curseur de borne_min à borne_max */
    const char *pas;                /* son pas, en forme canonique (« 0.05 ») ; NULL : l'interface choisit (3.141) */
    int masque;                     /* zone de texte « masqué » : la frappe cachée, un mot de passe (§ 22.6) */
    int dossier;                    /* zone de texte « avec le choix d'un dossier » : le sélecteur de dossiers (2.32) */
    int largeur_caracteres;         /* « , large de 12 caractères » (2.34) ; 0 : la largeur de la colonne */
    int recherche;                  /* zone d'un objet « avec recherche » : un champ où l'on tape, avec des propositions ;
                                       les interfaces le font aussi d'elles-mêmes au-delà de RECHERCHE_AU_DELA objets */
    int multiple;                   /* « des genres (genre) » : des choix multiples parmi `choix` ; sa valeur (ecran_valeurs)
                                       et son changement : les clés cochées, séparées par U+001E (§ 22.1) */
    /* Texte d'une fiche déduite (« Libellé : valeur », § 22.3) : la valeur commence à texte + valeur_depuis (0 : texte
       ordinaire). Une interface qui l'ignore montre le texte entier, ce qui reste juste. Une image ou un son de la fiche
       (§ 15.7) porte en plus ses octets, sa taille et son format, comme ELEMENT_IMAGE ; la valeur est alors son nom. */
    size_t valeur_depuis;
    char etiquette;                 /* la valeur en étiquette, de cette couleur (b v t p g r o, § 16.15) ; 0 : non */
    int lien;                       /* la valeur en lien : LIEN_COURRIEL (écrire), LIEN_WEB (ouvrir) ; 0 : non */
    int principal;                  /* un bouton « , principal » : l'action attendue, à la couleur d'accent (2.14) */
    int a_cote_du_titre;            /* un bouton « , à côté du titre » (2.17) : sur la ligne du titre, à droite */
    int inverse;                    /* un groupe « , en couleur inversée » (2.18) : fond d'accent, texte clair */
    int cartes;                     /* une liste « , en cartes » (2.19) : une carte par ligne (voir ecran_lignes) */
    int capitales;                  /* un texte « , en petites capitales » (2.20) : surtitre, titre de section */
    const char *confirmation;       /* un bouton « , à confirmer par « … » » : la question, ou NULL (2.65) */
    const char *confirmation_mot;   /* « … en tapant « effacer » » : le mot à taper, ou NULL (2.65) */
    char touche;                    /* un bouton « , à la touche « S » » : la lettre pressée seule, sans Ctrl ni Cmd, 0 sinon (3.103) */
    char raccourci;                 /* un bouton « , au clavier « N » » : sa lettre (Cmd+N sous macOS, Ctrl+N ailleurs), 0 sinon (2.68) */
    int confirmation_si_modifie;    /* « … si l'écran est modifié » (2.67) : la question, seulement quand l'état du bouton
                                       a le bit ETAT_MODIFIE, ou qu'une zone a encore une saisie que l'interface n'a pas
                                       envoyée ; sinon le clic part sans question */
    int tuile;                      /* un bouton « , en tuile » (2.15) : grand, son titre, sa description (indication) et
                                       son image (octets, taille, format) ; des tuiles qui se suivent forment une grille */
    int silence;                    /* une écoute (2.69) : le silence qui finit un passage, en millisecondes ; 0 : 1500 */
    int destructif;                 /* un bouton « , destructif » (2.72) : en rouge */
    int agenda;                     /* une liste « , en agenda selon … » (2.74) : une grille horaire ; ses trois premières
                                       colonnes sont la date, l'heure et la durée en minutes ; la grille arrive par
                                       ecran_texte (l'élément de la liste), avant chaque attente (§ 22.24) */
    int objets;                     /* zone liée à une entité conservée (3 novembre 2026) : un menu, même sans objet encore ;
                                       1 : ecran_choix le remplit quand des objets arrivent ; 2 : filtrée (2.48), ses clés
                                       restent celles de l'ouverture */
    int ligne_de_temps;             /* une liste « , en ligne de temps » (3.69, § 22.31) : chaque objet sur sa piste, à son début,
                                       sur sa durée, en images, par ses trois premières colonnes. Une interface qui ne la
                                       dessine pas la montre en liste. Des drapeaux s'y ajoutent : 2 (3.91), une colonne de fin
                                       nomme les pistes ; 4 (3.97), la colonne de fin suivante colore les objets ; 8 (3.124),
                                       les deux dernières colonnes sont le fondu d'entrée et le fondu de sortie de chaque
                                       objet, en images (une cellule vide : pas de valeur) ; 16, avec 8 : quatre colonnes,
                                       deux paires, la seconde pour les objets qui n'ont rien dans la première. Les colonnes
                                       de fin se suivent dans cet ordre : le nom de la piste, la couleur, les fondus, puis le
                                       dessin ; 32 (3.136), les trois toutes dernières sont le chemin du fichier, l'entrée (des
                                       images) et la vitesse de chaque objet, que la ligne de temps dessine comme Le Clap ;
                                       64 (3.151), la toute dernière, après le dessin, est un texte : les images clés de
                                       chaque objet, depuis son début, séparées par « ; » */
    int apercu;                     /* une liste qui est l'aperçu (3.76, § 22.32) : l'image du montage à la tête, et sa
                                       lecture. Ses colonnes : la piste, le début, la durée (en images, comme la ligne de
                                       temps), le fichier, l'entrée (en images du fichier), puis la vitesse et la cadence
                                       s'il les nomme. Une interface qui ne le dessine pas dit « aperçu : dans l'atelier
                                       seulement » */
    int choisit;                    /* un bouton « , qui choisit des fichiers pour … » (3.112) : 1, et `tete` est l'élément de sa zone */
    int mobile;                     /* un bouton que la personne peut ranger ailleurs : « Les boutons se déplacent. » (3.118) */
    long voix;                      /* un aperçu « , qui enregistre la voix dans … » (3.115) : 1 + l'élément de sa zone (son) ;
                                       0 : il n'enregistre pas */
    int support;                    /* une liste (3.109) : les pistes de la ligne de temps qui la précède dans l'écran, « , en ligne
                                       de temps sur les pistes conservées dont … » ; elle ne se montre pas : la ligne de temps
                                       dessine chacune de ses lignes (le rang, puis le nom), même sans objet */
    long tete;                      /* l'aperçu : l'élément de la zone de la tête de lecture (nombre entier), ou −1 ; une ligne
                                       de temps (3.106) : l'élément du bouton que clique l'onglet de sa tête, ou −1 ; un bouton
                                       (3.112) : l'élément de la zone qui reçoit les fichiers qu'il fait choisir, ou −1 */
    const char *source;             /* 3.133 : le texte français écrit dans le programme quand `texte` en est la traduction, NULL
                                       sinon ; un geste qui nomme un bouton (scénario, « clic=Enregistrer », Échap sur « Fermer »)
                                       le cherche par ce nom-là, quelle que soit la langue affichée */
} ElementEcran;

/* Le nom d'un élément tel que le programme l'écrit : le texte français, même quand l'écran en montre la traduction (3.133). */
static inline const char *element_nom(const ElementEcran *e) { return e->source ? e->source : e->texte; }

/* Les états d'un élément (ecran_etats, § 22.6) : bit 1 inactif, bit 2 caché ; bit 4 sur un bouton « … si l'écran est
   modifié » (2.67) : une zone de l'écran a reçu une saisie que rien n'a encore écrite dans la base. Ce bit n'empêche
   rien : seuls les bits 1 et 2 font ignorer un geste. */
#define ETAT_MODIFIE 4

#define LIEN_COURRIEL 1   /* « mailto: » + la valeur */
#define LIEN_WEB 2        /* la valeur elle-même, http:// ou https:// (§ 22.13) */

/* EVENEMENT_CAPTURE (2.69) : une écoute a capté un passage ; element : l'écoute, octets et taille : le son (WAV),
   texte : son nom de fichier */
/* EVENEMENT_DEPLACEMENT (2.74) : une ligne d'un agenda déposée ailleurs ; element : l'agenda, ligne : son rang dans la liste,
 * texte : « JJ.MM.AAAA|HH:MM », là où elle arrive. Sur une ligne de temps (3.69) : texte « piste|début », deux entiers.
 * EVENEMENT_RETAILLE (3.69) : un bord d'une ligne d'une ligne de temps tiré ; texte : « début|durée », deux entiers.
 * EVENEMENT_FONDU (3.124) : une poignée de fondu d'une ligne d'une ligne de temps tirée ; element : la ligne de temps,
 * ligne : son rang dans la liste, texte : « entrée|sortie », deux entiers, des images.
 * EVENEMENT_CLE (3.151) : une image clé d'une ligne d'une ligne de temps tirée ; element : la ligne de temps, ligne : son
 * rang dans la liste, texte : « départ|arrivée », deux entiers, des images depuis le début de l'objet. */
typedef enum { EVENEMENT_FERMETURE, EVENEMENT_CLIC, EVENEMENT_CHOIX, EVENEMENT_CHANGEMENT, EVENEMENT_CAPTURE,
               EVENEMENT_DEPLACEMENT,
               EVENEMENT_CRENEAU,
               EVENEMENT_MINUTERIE,
               EVENEMENT_ANNULER,     /* 3.67, § 22.30 : défaire le dernier geste de l'écran ; rien d'autre ne compte */
               EVENEMENT_REFAIRE,
               EVENEMENT_RETAILLE,
               EVENEMENT_FONDU,
               EVENEMENT_CLE } SorteEvenement;   /* 3.03 : l'échéance d'une minuterie (§ 22.2) ; rien d'autre ne compte */   /* 2.75 : un clic dans un agenda, hors des objets ; element : l'agenda ;
                                                        texte : « JJ.MM.AAAA|HH:MM », au quart d'heure */
typedef struct {
    SorteEvenement sorte;
    size_t element;   /* le bouton cliqué, la liste où l'on a choisi */
    size_t ligne;     /* choix : la ligne, à partir de 0 */
    const char *texte;          /* changement : le nouveau texte de la zone */
    const long *choisies;       /* pour chaque élément : la ligne sélectionnée d'une liste, ou −1 ; NULL : aucune */
    size_t nb_choisies;
    const unsigned char *octets;   /* changement d'une zone de fichier ou d'image : le fichier choisi (texte : son nom) */
    size_t taille;
} Evenement;

typedef struct {
    const char *libelle;
    const char *texte;
    const unsigned char *octets;
    size_t taille;
    const char *format;    /* PNG, JPEG, GIF, WebP ; NULL si ce n'est pas une image */
    char etiquette;        /* le texte en étiquette (§ 16.15), comme dans ElementEcran ; 0 : non */
    int lien;              /* LIEN_COURRIEL, LIEN_WEB ; 0 : non */
} LigneFiche;

/* Un champ à remplir : décrit par la machine, rempli par l'interface. */
typedef struct {
    const char *libelle;   /* nom du champ en capitale (« Date d'inscription »), ou question entière */
    int question;          /* 1 : « la réponse à » : le libellé se pose tel quel */
    const char *type;      /* texte, nombre, nombre entier, vrai ou faux, date, année, fichier, image, ou une entité */
    const char *valeur;    /* valeur montrée (actuelle, ou de départ), NULL sinon */
    int videable;          /* l'utilisateur peut demander que le champ devienne absent */
    /* rempli par l'interface avant chaque validation ; la machine prend possession de la ligne */
    char *ligne;           /* la réponse telle que tapée */
    int vider;             /* l'utilisateur demande l'absence (la ligne est alors vide) */
    /* décrits par la machine (interfaces riches, docs/v2.md, § 10) */
    int facultatif;                      /* une réponse vide laisse le champ absent */
    const char *const *suggestions;      /* lien : les clés des objets conservés, dans l'ordre du dictionnaire */
    size_t nb_suggestions;
    int suggestions_completes;           /* 1 : la liste contient tous les objets (au plus 1000) ; un menu suffit */
    /* fichier ou image reçus par l'interface, au lieu d'un chemin tapé ; la machine en prend possession */
    int fichier_recu;
    unsigned char *octets;
    size_t taille;
    char *nom_fichier;     /* nom d'origine, sans dossier */
} Champ;

typedef enum {
    ISSUE_REPONDU,   /* chaque champ a une réponse acceptée */
    ISSUE_ANNULE,    /* l'utilisateur a annulé (§ 17 : « . » en console) */
    ISSUE_FIN,       /* plus rien à lire */
    ISSUE_ARRET,     /* la validation a demandé l'arrêt ; la machine connaît le motif */
    ISSUE_INTERROMPU /* Ctrl+C pendant l'attente (docs/vm.md, § 6) */
} Issue;

/* Validation d'une réponse, appelée par l'interface : en console après chaque champ, dans un navigateur
 * après l'envoi de la page. Rend 0 (acceptée), 1 (refusée : *message, à libérer, dit pourquoi, et le
 * champ se redemande) ou -1 (arrêt). */
typedef int (*Validation)(void *contexte, size_t k, char **message);

typedef struct {
    void *contexte;
    /* Une question peut-elle se poser ? (Sans lecteur, poser une question est une erreur, § 17.) */
    int (*disponible)(void *contexte);
    /* Montre ce qui attend dans *sortie, pose les n champs, valide chaque réponse. *arret : le champ où
     * l'interface s'est arrêtée, si l'issue n'est pas ISSUE_REPONDU. */
    Issue (*formulaire)(void *contexte, Chaine *sortie, Champ *champs, size_t n, size_t *arret,
                        Validation valider, void *vcontexte);
    /* « Effacer l'écran. » (grammaire, § 4.3) */
    void (*effacer)(void *contexte, Chaine *sortie);
    /* Interface riche : la machine lui fournit les suggestions des liens. */
    int riche;
    /* Afficher une image (PNG, JPEG, GIF, WebP) à cet endroit du fil ; NULL : sa description en texte. */
    void (*afficher_image)(void *contexte, Chaine *sortie, const unsigned char *octets, size_t taille,
                           const char *format, const char *description);
    /* « Afficher la fiche de p. » (grammaire, § 20) ; NULL : la machine l'écrit en colonnes. */
    void (*afficher_fiche)(void *contexte, Chaine *sortie, const char *titre, const LigneFiche *lignes, size_t n);
    /* Écrans (grammaire, § 22). NULL : l'interface n'en montre pas, et un programme qui en ouvre est refusé
     * avant toute exécution. */
    void (*ecran_ouvrir)(void *contexte, Chaine *sortie, const char *titre, const ElementEcran *elements, size_t n);
    /* Les lignes d'une liste : nb_lignes × nb_colonnes cellules, ligne par ligne ; remplace les précédentes. */
    /* Une cellule « ␝ lettre texte » est une étiquette (§ 16.15) : la lettre dit sa couleur (b bleu, v vert, t turquoise,
     * p violet, g gris, r rouge, o orange), le texte suit. Une ligne dont la première cellule commence par « ␜ » (U+001C)
     * est une ligne de total (§ 22.3) : montrée en gras, la dernière quel que soit le tri, jamais choisie ni sélectionnée. */
    void (*ecran_lignes)(void *contexte, size_t element, const char *const *cellules, size_t nb_lignes);
    /* Attend un événement ; ISSUE_INTERROMPU si l'exécution doit s'arrêter. */
    Issue (*ecran_attendre)(void *contexte, Chaine *sortie, Evenement *e);
    void (*ecran_erreur)(void *contexte, Chaine *sortie, const char *message);
    void (*ecran_fermer)(void *contexte, Chaine *sortie);
    /* Avant chaque attente : le texte de chaque zone de saisie (NULL pour un autre élément), à montrer. */
    void (*ecran_valeurs)(void *contexte, const char *const *valeurs, size_t n);
    /* « Les écrans ont la couleur verte et le logo « … ». » (§ 22.5) : couleur, rang dans la palette (0 bleue,
     * 1 verte, 2 turquoise, 3 violette, 4 grise) ou −1 ; logo : ses octets (image), ou NULL. NULL : sans effet. */
    void (*ecran_apparence)(void *contexte, int couleur, const unsigned char *logo, size_t taille, const char *format);
    /* Avant chaque attente : l'état de chaque élément (§ 22.6), bit 1 inactif (« actif si » faux), bit 2 caché
     * (« visible si » faux). NULL : l'interface montre tout, et la machine ignore quand même un geste sur un
     * élément inactif ou caché. */
    void (*ecran_etats)(void *contexte, const unsigned char *etats, size_t n);
    /* Avant chaque attente, pour chaque image calculée (§ 22.8) : ses octets, ou NULL si elle est absente. NULL :
     * l'interface ne les montre pas. */
    void (*ecran_image)(void *contexte, size_t element, const unsigned char *octets, size_t taille, const char *format);
    /* Juste avant ecran_ouvrir : la taille du titre, −1 « en petit », 0 celle du thème, 1 « en grand » (§ 22.5).
     * NULL : la taille du thème. */
    void (*ecran_taille_titre)(void *contexte, int taille);
    /* Juste avant ecran_erreur, quand des zones sont en faute : pour chacune, son élément et son message ; le message
     * d'ecran_erreur les résume (§ 22.6). NULL : seul le résumé se voit. */
    void (*ecran_erreurs_zones)(void *contexte, const size_t *elements, const char *const *messages, size_t n);
    /* Un rapport en PDF (§ 15.6) : la page HTML d'un export, mise en page ; les octets du PDF (malloc), ou NULL avec
     * *erreur. NULL : l'interface ne sait pas en fabriquer (console, navigateur). */
    unsigned char *(*rendre_pdf)(void *contexte, const char *html, size_t *taille, char **erreur);
    /* La transcription d'un son (§ 15.8) : son texte (malloc), ou NULL avec *erreur. NULL : l'interface ne sait pas
     * transcrire (console, navigateur) ; le champ transcrit reste alors tel quel. */
    char *(*transcrire)(void *contexte, const unsigned char *octets, size_t taille, char **erreur);
    /* « Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police « … » … » (§ 22.5, 2.13), juste après
     * ecran_apparence : les jetons dérivés (teinte.h), chacun son nom, sa valeur en clair, en sombre (NULL : celle du
     * thème) ; clair_impose : 1, un fond est donné, les écrans restent clairs ; 2 (3.85), « Les écrans sont sombres. », ils restent sombres ; 0, ils suivent le système ; la police (TrueType ou OpenType), ou NULL.
     * NULL : l'interface garde son thème. */
    void (*ecran_theme)(void *contexte, const char *const *noms, const char *const *clair, const char *const *sombre,
                        size_t n, int clair_impose, const unsigned char *police, size_t taille_police);
    /* « … et la signature « signature.png ». » (§ 22.5, 2.16), juste après ecran_theme : l'image d'en-tête de chaque
     * écran, en bandeau ; le logo ne sert plus alors qu'à l'icône de la fenêtre. NULL : sans en-tête. */
    void (*ecran_signature)(void *contexte, const unsigned char *octets, size_t taille, const char *format);
    /* Avant chaque attente, pour chaque texte calculé (§ 22.1, 2.24) : sa valeur, écrite comme Afficher. NULL :
     * l'interface garde le texte de l'ouverture. */
    void (*ecran_texte)(void *contexte, size_t element, const char *texte);
    /* « Ouvrir le document de quittance. » (2.25) : le PDF, à montrer dans un aperçu d'où l'on imprime. NULL : la
     * machine refuse « Ouvrir le document » (console, navigateur). */
    void (*montrer_document)(void *contexte, const unsigned char *octets, size_t taille, const char *nom);   /* nom : « document.pdf », « ticket.jpg » (2.26) */
    /* « Ouvrir le lien OneDoc du cabinet. » (2.41) : une adresse http:// ou https://, dans le navigateur du système. NULL :
     * la machine refuse (console, navigateur). */
    void (*ouvrir_adresse)(void *contexte, const char *adresse);
    /* « l'envoi à … de : » (2.42) : lecture 0, un POST du corps JSON ; 1, un GET de l'adresse déjà complétée. Rend 1 et la
     * réponse (allouée), avec son statut HTTP ; 0 et *erreur (allouée) si rien n'est revenu. NULL : la machine refuse. */
    int (*envoyer)(void *contexte, int lecture, const char *adresse, const char *corps, const char *entetes, long *statut,
                   char **reponse, char **erreur);   /* entetes : « Nom: valeur\n » par ligne, ou « » (2.60) */
    /* La transcription d'une zone d'écran en arrière-plan (24 octobre 2026) : le son de la zone vient de changer ; la
     * zone « transcrite du … » d'indice cible recevra le texte quand il sera prêt, par un événement de changement que
     * l'interface enverra elle-même ; la machine n'attend pas. NULL : la machine transcrit elle-même, et attend. */
    void (*ecran_transcrire)(void *contexte, size_t cible, const unsigned char *octets, size_t taille);
    /* L'interface capte le son des écoutes (2.69) : 1 dans l'atelier et les applications fabriquées. 0 : un écran qui a
     * une écoute est refusé à l'ouverture (console, navigateur). */
    int ecouter;
    /* « Signaler « … ». » (2.71) : un message qui ne bloque rien, après un geste réussi, montré quelques secondes au pied
     * de l'écran ; plusieurs lignes séparées par « \n ». NULL : la machine l'écrit dans la sortie. */
    void (*ecran_signaler)(void *contexte, Chaine *sortie, const char *message);
    /* « Amorcer la transcription avec t. » (2.80) : le vocabulaire attendu par le transcripteur, pour les transcriptions
     * suivantes de l'exécution ; NULL : l'amorce retirée. Sans transcripteur, NULL : la phrase ne fait rien. */
    void (*amorcer)(void *contexte, const char *texte);   /* 2.86 : U+001D en tête, « en toute langue » */
    /* Avant chaque attente, pour une zone liée à une entité dont les objets ont changé depuis l'ouverture (un poste
     * ajouté par un autre écran) : ses clés, comme à l'ouverture (3 novembre 2026). NULL : le menu garde celles de
     * l'ouverture. */
    void (*ecran_choix)(void *contexte, size_t element, const char *const *choix, size_t n);
    /* « Envoyer un courriel à … » (2.94, § 22.27) : SMTP sur TLS implicite ; serveur : « hôte » ou « hôte:port ». Rend 1 ;
     * 0 et *erreur (allouée) sinon. NULL : la machine refuse (console, navigateur). */
    int (*courriel)(void *contexte, const char *serveur, const char *compte, const char *cle, const char *de, const char *a,
                    const char *objet, const char *texte, char **erreur);
    /* « Toutes les 10 secondes dans l'écran X : » (3.03, § 22.2) : avant chaque attente, l'intervalle de la minuterie de
     * l'écran attendu, en millisecondes, 0 sans minuterie ; l'interface rend alors EVENEMENT_MINUTERIE à chaque échéance,
     * comptée depuis la précédente, pas depuis le dernier geste. NULL : pas de minuterie. */
    void (*ecran_minuterie)(void *contexte, long ms);
    /* « la sortie de la commande « rigctl » avec les arguments » (3.04, § 15.10) : le programme, lancé sans shell avec ses
     * arguments, attendu 30 secondes au plus. Rend 1 s'il a tourné : *sortie (allouée, *taille octets), *erreurs (allouée,
     * sa sortie d'erreur), *code (son code de sortie) ; 0 s'il n'a pas pu tourner ou a dépassé le délai : *erreur (allouée).
     * NULL : l'interface ne lance rien (le navigateur). */
    int (*commande)(void *contexte, const char *programme, const char *const *arguments, size_t nb, char **sortie,
                    size_t *taille, char **erreurs, int *code, char **erreur);
    /* « les segments de x » (3.39, § 15.8) : un son transcrit par segments, chacun dans sa langue ; un tableau JSON
     * (malloc) d'objets {"début", "fin" (secondes depuis le début du son), "langue" (ISO 639-1), "texte", "mots" : [{"mot",
     * "début", "fin", "douteux"}]}, ou NULL avec *erreur. NULL : l'interface ne sait pas transcrire (console, navigateur) ;
     * la liste est alors vide. */
    char *(*transcrire_segments)(void *contexte, const unsigned char *octets, size_t taille, char **erreur);
    /* « les voix de x » (3.40, § 15.8) : qui parle quand ; nombre : les personnes, ou 0 si inconnu. Un tableau JSON (malloc)
     * d'objets {"début", "fin" (secondes), "voix" (1, 2… dans l'ordre où chacune parle la première fois)}, ou NULL avec
     * *erreur (la séparation est un échec rattrapable). NULL : l'interface ne sépare pas les voix (console, navigateur) ;
     * la liste est alors vide. */
    char *(*separer_voix)(void *contexte, const unsigned char *octets, size_t taille, long nombre, char **erreur);
    /* « Écouter x[, de d à f]. » (3.41) : joue un son (les octets du fichier, copiés par l'interface), de la seconde debut à
     * la seconde fin (fin < 0 : jusqu'au bout), sans attendre ; octets NULL : l'écoute en cours s'arrête. NULL : l'interface
     * ne joue rien (console, navigateur). */
    void (*jouer)(void *contexte, const unsigned char *octets, size_t taille, double debut, double fin);
    /* « x en MP3 » (3.43) : un son allégé, en MP3 mono ; rend 1 et *sortie (malloc), *taille_sortie, ou 0 avec *erreur.
     * NULL : l'interface ne compresse pas (console, navigateur) ; le son reste tel quel. */
    int (*compresser)(void *contexte, const unsigned char *octets, size_t taille, unsigned char **sortie,
                      size_t *taille_sortie, char **erreur);
    /* « Quand un courriel arrive dans la messagerie … : » (3.65, § 25.3) : la relève, en IMAP sur TLS implicite (port 993 ;
     * serveur : « hôte » ou « hôte:port »). La boîte de réception (INBOX) s'ouvre en lecture seule (EXAMINE) : rien n'y est
     * marqué lu, déplacé ni effacé. relever rend son UIDVALIDITY et les UID présents (*uids, malloc, *n) ; relever_message,
     * les octets d'un courriel (*octets, malloc, *taille), s'il est encore là et que l'UIDVALIDITY n'a pas changé. 1, ou 0 et
     * *erreur (allouée). NULL : l'interface ne relève pas (console, navigateur) ; le veilleur laisse alors la relève à
     * l'application. */
    int (*relever)(void *contexte, const char *serveur, const char *compte, const char *cle, long long *uidvalidite,
                   long long **uids, size_t *n, char **erreur);
    int (*relever_message)(void *contexte, const char *serveur, const char *compte, const char *cle, long long uidvalidite,
                           long long uid, char **octets, size_t *taille, char **erreur);
    /* « L'écran X permet d'annuler. » (3.67, § 22.30) : avant chaque attente d'un écran, y a-t-il un geste à défaire, un
     * geste à refaire (1 ou 0) ? -1 et -1 : l'écran ne permet pas d'annuler. L'interface offre alors « Annuler » et
     * « Refaire », et rend EVENEMENT_ANNULER ou EVENEMENT_REFAIRE. NULL : l'interface n'offre rien. */
    void (*ecran_annulation)(void *contexte, int annuler, int refaire);
    /* « Copier t dans le presse-papiers. » (3.73) : le texte, en UTF-8, dans le presse-papiers de l'ordinateur. NULL : il
     * n'y en a pas ici (la console, le navigateur) ; l'instruction échoue en le disant. */
    void (*copier)(void *contexte, const char *texte);
    /* Avant une attente, pour une zone (son) dont la valeur a changé depuis la dernière fois : ses octets et son nom, ou
     * NULL s'il est absent (atelier 1.32) : l'interface peut alors l'écouter. Les octets ne sont prêtés que pendant
     * l'appel. NULL : l'interface ne reçoit que sa description (« un fichier de 64 Ko »). */
    void (*ecran_son)(void *contexte, size_t element, const unsigned char *octets, size_t taille, const char *nom);
    /* La durée d'un son, en millisecondes (§ 15.7, 3.115), pour ceux que la machine ne mesure pas seule (elle lit le WAV) ;
     * −1 : pas un son, ou illisible. NULL : l'interface ne sait pas (console, navigateur) ; la durée est alors absente. */
    long (*duree_son)(void *contexte, const unsigned char *octets, size_t taille);
    /* La langue de session de l'application (grammaire 3.128, § 26) : son code (« fr », « de », « it », « en »), dit quand
     * « L'application parle … » s'exécute et à chaque « Passer l'application en … » ; l'interface en fait l'attribut lang de
     * ses pages. NULL : l'interface n'en fait rien (l'atelier la garde pour son chrome, la console pour ses mots fixes) ; « fr » tant que rien n'a été dit. */
    void (*langue)(void *contexte, const char *code);
    /* La bascule de langue (3.143) : l'écran ouvert à la profondeur donnée (0 : celui du dessus, 1 : celui qu'il recouvre…),
     * redessiné dans la nouvelle langue : son titre et ses éléments, de même rang et de même sorte qu'à l'ouverture, avec
     * leurs textes traduits (libellés, indications, unités, confirmations, titres de colonnes, choix des menus). L'interface
     * garde ce qui y est tapé, la ligne choisie de chaque liste (par son rang : ses cellules vont changer de langue),
     * l'onglet ouvert, les états ; les lignes de l'écran du dessus arrivent ensuite par ecran_lignes, celles d'un écran du
     * dessous quand il reprend. Les éléments ne sont prêtés que pendant l'appel. NULL : l'écran garde ses textes jusqu'à sa
     * fermeture ; ceux qu'on ouvre ensuite sont dans la nouvelle langue. */
    void (*ecran_redessiner)(void *contexte, size_t profondeur, const char *titre, const ElementEcran *elements, size_t n);
} Interface;

/* Forme console d'un champ : « Titre [L'Offrande musicale] (- pour vider) ? », ou la question telle quelle.
 * Sert aussi aux messages de la machine (« la réponse à « … » manque »). À libérer. */
char *champ_invite(const Champ *c);

/* Console : lire(contexte, sortie, invite) écrit *sortie, la vide, affiche l'invite, et rend la ligne
 * tapée sans son saut de ligne (NULL en fin d'entrée). */
typedef struct {
    char *(*lire)(void *contexte, Chaine *sortie, const char *invite);
    char *(*lire_masque)(void *contexte, Chaine *sortie, const char *invite);   /* sans écho ; NULL : lire (3.17) */
    void *contexte;
    int terminal;    /* la sortie est un terminal : « Effacer l'écran. » écrit sa séquence */
    int annonce;     /* « Tapez « . » seul pour annuler. » déjà dit */
    Langue langue;   /* 3.143 : la langue de session (LANGUE_FRANCAIS, 0, tant que la machine n'en a rien dit) : les mots fixes */
} Console;

/* Interface console sur c (qui doit vivre aussi longtemps qu'elle). */
Interface console_interface(Console *c);

/* La commande de la console (3.04) : fork et exec sous Mac et Linux ; sous Windows, refusée pour l'instant. */
int console_commande(void *contexte, const char *programme, const char *const *arguments, size_t nb, char **sortie,
                     size_t *taille, char **erreurs, int *code, char **erreur);

#endif
