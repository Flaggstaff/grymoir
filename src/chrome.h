/* GrymoiR : le chrome des interfaces (conception 7, § 4.5). Les mots fixes que le navigateur, la console et l'atelier
 * écrivent eux-mêmes (« Envoyer », « Annuler », « Aucune valeur »…), dans la langue de session. Une table à identifiants,
 * pas à clés françaises : ces textes ne sont pas dans le programme. Les pages « Accès refusé » y sont (étape 6) ; les
 * questions de la connexion passent par grym_dire (messages.c). Les mots fixes des documents (étape 7, atelier 1.143) y sont
 * aussi : « Édité le », le pied de page et les intitulés de la QR-facture, dans la langue du document. */
#ifndef GRYM_CHROME_H
#define GRYM_CHROME_H

#include "langues.h"

typedef enum {
    CH_ENVOYER, CH_ANNULER, CH_VALIDER, CH_VALIDER_ZONES, CH_FERMER_ECRAN, CH_OBLIGATOIRE, CH_DEPLACER,
    CH_SELECTIONNER_LIGNE, CH_CHOISIR,
    CH_CONFIRMER_AVANT,        /* « Ce qui suit ne se rattrape pas. Pour confirmer, tape « » : avant le mot à taper */
    CH_CONFIRMER_APRES,        /* » et le point : après le mot */
    CH_MOT_FAUX, CH_RIEN_POUR_LINSTANT, CH_AUCUNE_LIGNE, CH_AUCUNE_DONNEE, CH_APPLICATION_TERMINEE, CH_FERMER_ONGLET,
    CH_IMAGE_INTROUVABLE, CH_TROP_DE_SESSIONS,
    CH_DEFAIRE_TITRE, CH_RIEN_A_ANNULER, CH_REFAIRE, CH_REFAIRE_TITRE, CH_RIEN_A_REFAIRE,
    CH_NOM_CHOIX_LANGUE,       /* le nom du menu des langues pour un lecteur d'écran */
    CH_OK,
    CH_CONSOLE_VIDER, CH_CONSOLE_ANNULER,
    CH_AUCUNE_VALEUR, CH_TAPE_POUR_CHERCHER, CH_CHOISIR_DOSSIER, CH_CHOISIR_CALENDRIER, CH_ECRIRE_A, CH_OUVRIR,
    CH_DEPLACEMENT_INVITE,     /* « Déplacement : choisis un quart d'heure. » (agenda) */
    CH_DEFAIRE,                /* le bouton qui défait le dernier geste (« Annuler » en français) */
    CH_VIDER,                  /* la case « vider » d'une question du navigateur */
    CH_PROBLEME_UN, CH_PROBLEMES_AVANT, CH_PROBLEMES_APRES,   /* le résumé des erreurs : « Il y a un problème : », « Il y a » n « problèmes : » */
    CH_APERCU_ATELIER, CH_GRAPHIQUE,
    CH_REQUETE_MAL_FORMEE, CH_IMAGE_INCONNUE, CH_FEUILLE_INTROUVABLE, CH_ENVOI_MAL_FORME, CH_ENVOI_TROP_VOLUMINEUX, CH_PAGE_INCONNUE,
    CH_ARRETER, CH_EN_COURS,
    CH_JOUR_LUN, CH_JOUR_MAR, CH_JOUR_MER, CH_JOUR_JEU, CH_JOUR_VEN, CH_JOUR_SAM, CH_JOUR_DIM,   /* les jours abrégés de l'agenda */
    CH_CONFIRMER,              /* le bouton d'une confirmation sans libellé propre */
    CH_ARRANGER, CH_ARRANGER_AIDE, CH_ARRANGER_BOUTONS, CH_ARRANGER_BANDEAU, CH_VERSION_ORIGINE, CH_TERMINER,   /* « Arranger » (atelier) */
    CH_CHOISIR_FICHIER, CH_CHANGER_FICHIER, CH_CHOISIR_FICHIERS, CH_TRAVAIL_EN_COURS,   /* fichiers et attente (atelier) */
    CH_ACCES_REFUSE, CH_ACCES_REFUSE_ADRESSE,   /* les pages « Accès refusé » du serveur (3.153), dans la langue de session */
    /* 1.143 : le chrome des documents, dans la langue du document (son attribut lang), jamais celle de session */
    CH_EDITE_LE,               /* « Édité le » : le pied d'un export HTML, avant la date */
    CH_PAGE,                   /* « page » : le pied de page du PDF, « page 1 / 2 » */
    /* les intitulés de la section paiement d'une QR-facture, mot pour mot : SIX, Swiss Implementation Guidelines for the
     * QR-bill, version 2.4 du 24.02.2026, annexe C, tableau 23 « Multilingual headings » (p. 62), dans les quatre langues */
    CH_QR_RECEPISSE, CH_QR_SECTION_PAIEMENT, CH_QR_COMPTE, CH_QR_REFERENCE, CH_QR_INFORMATIONS, CH_QR_PAYABLE_PAR,
    CH_QR_PAYABLE_PAR_NOM, CH_QR_MONNAIE, CH_QR_MONTANT, CH_QR_POINT_DE_DEPOT, CH_QR_A_DETACHER,
    CH_NOMBRE
} ChromeId;

/* Le texte de l'identifiant dans la langue ; le français pour LANGUE_AUCUNE ; NULL pour un identifiant hors table. Texte
 * statique, jamais à libérer. En français : exactement le texte d'avant l'étape 4 (un essai le compare). */
const char *chrome(Langue l, ChromeId id);

/* Le nom de la locale de la langue (« de_CH », « it_CH », « en_GB », « fr_CH ») : le tri et le calendrier de Qt. */
const char *langue_locale(Langue l);

#endif
