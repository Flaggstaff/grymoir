/* Tests du noyau des langues (conception 7). */
#include "langues.h"
#include "libelles.h"
#include "chrome.h"
#include "messages.h"
#include "texte.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int total = 0, echecs = 0;

#define EGAL(a, b) do { total++; long va_ = (long)(a), vb_ = (long)(b); \
    if (va_ != vb_) { echecs++; printf("ECHEC ligne %d : %s = %ld, attendu %ld\n", __LINE__, #a, va_, vb_); } } while (0)

static void texte_egal(int ligne, const char *obtenu, const char *attendu, int liberer) {
    total++;
    if (!obtenu || strcmp(obtenu, attendu) != 0) {
        echecs++;
        printf("ECHEC ligne %d : « %s », attendu « %s »\n", ligne, obtenu ? obtenu : "(null)", attendu);
    }
    if (liberer) free((char *)obtenu);
}
#define TEXTE(a, b) texte_egal(__LINE__, (a), (b), 0)
#define TEXTE_ALLOUE(a, b) texte_egal(__LINE__, (a), (b), 1)

int main(void) {
    EGAL(langue_par_nom("Allemand"), LANGUE_ALLEMAND);
    EGAL(langue_par_nom("it"), LANGUE_ITALIEN);
    EGAL(langue_par_nom("ANGLAIS"), LANGUE_ANGLAIS);
    EGAL(langue_par_nom("fr"), LANGUE_FRANCAIS);
    EGAL(langue_par_nom("FRAN\xC3\x87" "AIS"), LANGUE_FRANCAIS);   /* « FRANÇAIS » */
    EGAL(langue_par_nom("fran\xC3\xA7" "ais"), LANGUE_FRANCAIS);
    EGAL(langue_par_nom("romanche"), LANGUE_AUCUNE);
    EGAL(langue_par_nom(NULL), LANGUE_AUCUNE);
    TEXTE(langue_nom(LANGUE_ALLEMAND), "allemand");
    TEXTE(langue_code(LANGUE_ALLEMAND), "de");
    /* 3.143 : chaque langue dans sa langue, pour le choix de langue */
    TEXTE(langue_autonyme(LANGUE_FRANCAIS), "Fran\xC3\xA7" "ais");
    TEXTE(langue_autonyme(LANGUE_ALLEMAND), "Deutsch");
    TEXTE(langue_autonyme(LANGUE_ITALIEN), "Italiano");
    TEXTE(langue_autonyme(LANGUE_ANGLAIS), "English");
    EGAL(langue_autonyme(LANGUE_AUCUNE) == NULL, 1);
    /* 16.10.2026 est un vendredi (jour_sem 4) ; 1.10.2026 un jeudi (3) */
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_FRANCAIS, 4, 16, 10, 2026), "vendredi 16 octobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_FRANCAIS, 3, 1, 10, 2026), "jeudi 1er octobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ALLEMAND, 4, 16, 10, 2026), "Freitag, 16. Oktober 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ALLEMAND, 3, 1, 10, 2026), "Donnerstag, 1. Oktober 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ITALIEN, 4, 16, 10, 2026), "venerdì 16 ottobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ITALIEN, 3, 1, 10, 2026), "giovedì 1º ottobre 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ANGLAIS, 4, 16, 10, 2026), "Friday 16 October 2026");
    TEXTE_ALLOUE(langue_date_en_lettres(LANGUE_ANGLAIS, 3, 1, 10, 2026), "Thursday 1 October 2026");
    TEXTE(langue_mois(LANGUE_ALLEMAND, 3), "März");
    TEXTE(langue_jour(LANGUE_ITALIEN, 0), "lunedì");
    TEXTE(langue_jour(LANGUE_FRANCAIS, 6), "dimanche");
    TEXTE(langue_mois(LANGUE_FRANCAIS, 12), "décembre");
    EGAL(langue_mois(LANGUE_FRANCAIS, 0) == NULL, 1);
    EGAL(langue_jour(LANGUE_FRANCAIS, 7) == NULL, 1);
    TEXTE(langue_vrai(LANGUE_ALLEMAND), "wahr");
    TEXTE(langue_faux(LANGUE_ITALIEN), "falso");
    TEXTE(langue_absent(LANGUE_ANGLAIS), "absent");
    TEXTE(langue_absent(LANGUE_ALLEMAND), "fehlt");
    TEXTE(langue_absent(LANGUE_ITALIEN), "assente");
    TEXTE(langue_vrai(LANGUE_FRANCAIS), "vrai");

    /* étape 3 (grammaire 3.138) : les mots que GrymoiR écrit lui-même, dans la table livrée ; NULL hors de la table */
    TEXTE(libelle_livre(LANGUE_ALLEMAND, "Total"), "Summe");
    EGAL(libelle_livre(LANGUE_FRANCAIS, "Total") == NULL, 1);
    EGAL(libelle_livre(LANGUE_ALLEMAND, "Inconnu") == NULL, 1);
    TEXTE(libelle_livre(LANGUE_ITALIEN, "Total"), "Totale");
    TEXTE(libelle_livre(LANGUE_ANGLAIS, "Supprimer"), "Delete");
    TEXTE(libelle_livre(LANGUE_ALLEMAND, "Fermer"), "Schliessen");
    TEXTE(libelle_livre(LANGUE_ALLEMAND, "Modifier"), "Bearbeiten");
    TEXTE(libelle_livre(LANGUE_ITALIEN, "Modifier"), "Modifica");
    TEXTE(libelle_livre(LANGUE_ANGLAIS, "Modifier"), "Edit");
    TEXTE(libelle_livre(LANGUE_ITALIEN, "Document"), "Documento");
    TEXTE(libelle_livre(LANGUE_ANGLAIS, "Affichage"), "Display");
    TEXTE(libelle_livre(LANGUE_ALLEMAND, "Nombre"), "Anzahl");
    TEXTE(libelle_livre(LANGUE_ITALIEN, "Nombre"), "Numero");
    TEXTE(libelle_livre(LANGUE_ANGLAIS, "Nombre"), "Count");
    TEXTE(libelle_livre(LANGUE_ALLEMAND, "{1} : aucun"), "{1}: keine");
    TEXTE(libelle_livre(LANGUE_ITALIEN, "{1} : aucun"), "{1}: nessuno");
    EGAL(libelle_livre(LANGUE_ALLEMAND, "Nouveau") == NULL, 1);   /* la phrase entière, jamais le mot seul */
    EGAL(libelle_livre(LANGUE_AUCUNE, "Total") == NULL, 1);
    EGAL(libelle_livre(LANGUE_ALLEMAND, NULL) == NULL, 1);

    /* étape 4 (grammaire 3.143) : le chrome des interfaces, par identifiant ; chaque identifiant a ses quatre colonnes, et le
     * français est, octet pour octet, le texte d'avant */
    {
        static const struct { ChromeId id; const char *francais; } FR[] = {
            { CH_ENVOYER, "Envoyer" }, { CH_ANNULER, "Annuler" }, { CH_VALIDER, "Valider" },
            { CH_VALIDER_ZONES, "Valider les zones" }, { CH_FERMER_ECRAN, "Fermer l'\xC3\xA9" "cran" },
            { CH_OBLIGATOIRE, "Obligatoire" }, { CH_DEPLACER, "D\xC3\xA9" "placer" },
            { CH_SELECTIONNER_LIGNE, "S\xC3\xA9" "lectionner la ligne" }, { CH_CHOISIR, "(choisir)" },
            { CH_CONFIRMER_AVANT, "Ce qui suit ne se rattrape pas. Pour confirmer, tape \xC2\xAB " },
            { CH_CONFIRMER_APRES, " \xC2\xBB." }, { CH_MOT_FAUX, "Le mot tap\xC3\xA9 ne correspond pas." },
            { CH_RIEN_POUR_LINSTANT, "Rien pour l'instant." }, { CH_AUCUNE_LIGNE, "Aucune ligne." },
            { CH_AUCUNE_DONNEE, "Aucune donn\xC3\xA9" "e." }, { CH_APPLICATION_TERMINEE, "Application termin\xC3\xA9" "e." },
            { CH_FERMER_ONGLET, "Tu peux fermer cet onglet." }, { CH_IMAGE_INTROUVABLE, "Image introuvable." },
            { CH_TROP_DE_SESSIONS, "Trop de sessions ouvertes : r\xC3\xA9" "essaie plus tard." },
            { CH_DEFAIRE_TITRE, "Annuler le dernier geste" }, { CH_RIEN_A_ANNULER, "Rien \xC3\xA0 annuler" },
            { CH_REFAIRE, "Refaire" }, { CH_REFAIRE_TITRE, "Refaire le geste annul\xC3\xA9" },
            { CH_RIEN_A_REFAIRE, "Rien \xC3\xA0 refaire" }, { CH_NOM_CHOIX_LANGUE, "Langue" }, { CH_OK, "OK" },
            { CH_CONSOLE_VIDER, " (- pour vider)" }, { CH_CONSOLE_ANNULER, " Tape \xC2\xAB . \xC2\xBB seul pour annuler." },
            { CH_AUCUNE_VALEUR, "Aucune valeur" }, { CH_TAPE_POUR_CHERCHER, "Tape pour chercher\xE2\x80\xA6" },
            { CH_CHOISIR_DOSSIER, "Choisir un dossier" }, { CH_CHOISIR_CALENDRIER, "Choisir dans le calendrier" },
            { CH_ECRIRE_A, "\xC3\x89" "crire \xC3\xA0 " }, { CH_OUVRIR, "Ouvrir " }, { CH_DEFAIRE, "Annuler" },
            { CH_DEPLACEMENT_INVITE, "D\xC3\xA9" "placement : choisis un quart d'heure. " },
            { CH_VIDER, "vider" },
            { CH_PROBLEME_UN, "Il y a un probl\xC3\xA8me :" },
            { CH_PROBLEMES_AVANT, "Il y a " },
            { CH_PROBLEMES_APRES, " probl\xC3\xA8mes :" },
            { CH_APERCU_ATELIER, "Aper\xC3\xA7u : dans l'atelier seulement." },
            { CH_GRAPHIQUE, "Graphique" },
            { CH_REQUETE_MAL_FORMEE, "Requ\xC3\xAAte mal form\xC3\xA9" "e." },
            { CH_IMAGE_INCONNUE, "Image inconnue." },
            { CH_FEUILLE_INTROUVABLE, "Feuille introuvable." },
            { CH_ENVOI_MAL_FORME, "Envoi mal form\xC3\xA9." },
            { CH_ENVOI_TROP_VOLUMINEUX, "Envoi trop volumineux." },
            { CH_PAGE_INCONNUE, "Page inconnue." },
            { CH_ARRETER, "Arr\xC3\xAAter" },
            { CH_EN_COURS, "En cours\xE2\x80\xA6" },
            { CH_JOUR_LUN, "lun." },
            { CH_JOUR_MAR, "mar." },
            { CH_JOUR_MER, "mer." },
            { CH_JOUR_JEU, "jeu." },
            { CH_JOUR_VEN, "ven." },
            { CH_JOUR_SAM, "sam." },
            { CH_JOUR_DIM, "dim." },
            { CH_CONFIRMER, "Confirmer" },
            { CH_ARRANGER, "Arranger" },
            { CH_ARRANGER_AIDE, "Changer la place des boutons de cet écran (ou clic droit sur un bouton)" },
            { CH_ARRANGER_BOUTONS, "Arranger les boutons…" },
            { CH_ARRANGER_BANDEAU, "Tire un bouton sur un autre pour le placer avant lui, ou dans un groupe." },
            { CH_VERSION_ORIGINE, "Version d'origine" },
            { CH_TERMINER, "Terminer" },
            { CH_CHOISIR_FICHIER, "Choisir un fichier…" },
            { CH_CHANGER_FICHIER, " (changer…)" },
            { CH_CHOISIR_FICHIERS, "Choisir des fichiers" },
            { CH_TRAVAIL_EN_COURS, "Un instant : le travail est en cours…" },
            { CH_ACCES_REFUSE, "Accès refusé." },   /* 3.153 */
            { CH_ACCES_REFUSE_ADRESSE, "Accès refusé : ouvre l'adresse affichée dans le terminal." },
            { CH_EDITE_LE, "Édité le " },   /* 1.143 : le chrome des documents, le texte d'avant */
            { CH_PAGE, "page" },
            { CH_QR_RECEPISSE, "Récépissé" },
            { CH_QR_SECTION_PAIEMENT, "Section paiement" },
            { CH_QR_COMPTE, "Compte / Payable à" },
            { CH_QR_REFERENCE, "Référence" },
            { CH_QR_INFORMATIONS, "Informations supplémentaires" },
            { CH_QR_PAYABLE_PAR, "Payable par" },
            { CH_QR_PAYABLE_PAR_NOM, "Payable par (nom/adresse)" },
            { CH_QR_MONNAIE, "Monnaie" },
            { CH_QR_MONTANT, "Montant" },
            { CH_QR_POINT_DE_DEPOT, "Point de dépôt" },
            { CH_QR_A_DETACHER, "A détacher avant le versement" },
        };
        for (size_t k = 0; k < sizeof FR / sizeof FR[0]; k++) {
            TEXTE(chrome(LANGUE_FRANCAIS, FR[k].id), FR[k].francais);
            for (int l = LANGUE_ALLEMAND; l <= LANGUE_ANGLAIS; l++) {
                const char *t = chrome((Langue)l, FR[k].id);
                EGAL(t != NULL && *t != '\0', 1);
            }
        }
        EGAL((int)(sizeof FR / sizeof FR[0]), (int)CH_NOMBRE);   /* aucun identifiant sans son essai */
        TEXTE(chrome(LANGUE_ALLEMAND, CH_ENVOYER), "Senden");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_ANNULER), "Abbrechen");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_OBLIGATOIRE), "Pflichtfeld");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_AUCUNE_VALEUR), "Keine Angabe");
        TEXTE(chrome(LANGUE_ITALIEN, CH_ENVOYER), "Invia");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_ENVOYER), "Send");
        TEXTE(chrome(LANGUE_AUCUNE, CH_ENVOYER), "Envoyer");   /* une langue inconnue : le français */
        EGAL(chrome(LANGUE_FRANCAIS, CH_NOMBRE) == NULL, 1);
        TEXTE(chrome(LANGUE_ANGLAIS, CH_NOM_CHOIX_LANGUE), "Language");
        /* 1.143 : les intitulés de la QR-facture, mot pour mot (SIX, IG QR-bill 2.4 du 24.02.2026, annexe C, tableau 23) */
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_RECEPISSE), "Empfangsschein");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_SECTION_PAIEMENT), "Zahlteil");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_COMPTE), "Konto / Zahlbar an");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_REFERENCE), "Referenz");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_INFORMATIONS), "Zusätzliche Informationen");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_PAYABLE_PAR), "Zahlbar durch");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_PAYABLE_PAR_NOM), "Zahlbar durch (Name/Adresse)");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_MONNAIE), "Währung");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_MONTANT), "Betrag");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_POINT_DE_DEPOT), "Annahmestelle");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_QR_A_DETACHER), "Vor der Einzahlung abzutrennen");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_RECEPISSE), "Ricevuta");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_SECTION_PAIEMENT), "Sezione pagamento");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_COMPTE), "Conto / Pagabile a");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_REFERENCE), "Riferimento");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_INFORMATIONS), "Informazioni supplementari");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_PAYABLE_PAR), "Pagabile da");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_PAYABLE_PAR_NOM), "Pagabile da (nome/indirizzo)");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_MONNAIE), "Valuta");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_MONTANT), "Importo");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_POINT_DE_DEPOT), "Punto di accettazione");
        TEXTE(chrome(LANGUE_ITALIEN, CH_QR_A_DETACHER), "Da staccare prima del versamento");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_RECEPISSE), "Receipt");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_SECTION_PAIEMENT), "Payment part");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_COMPTE), "Account / Payable to");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_REFERENCE), "Reference");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_INFORMATIONS), "Additional information");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_PAYABLE_PAR), "Payable by");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_PAYABLE_PAR_NOM), "Payable by (name/address)");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_MONNAIE), "Currency");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_MONTANT), "Amount");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_POINT_DE_DEPOT), "Acceptance point");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_QR_A_DETACHER), "Separate before paying in");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_PAGE), "Seite");
        TEXTE(chrome(LANGUE_ITALIEN, CH_PAGE), "pagina");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_PAGE), "page");
        TEXTE(chrome(LANGUE_ALLEMAND, CH_EDITE_LE), "Erstellt am ");
        TEXTE(chrome(LANGUE_ITALIEN, CH_EDITE_LE), "Creato il ");
        TEXTE(chrome(LANGUE_ANGLAIS, CH_EDITE_LE), "Created on ");
        EGAL(strcmp(langue_locale(LANGUE_ALLEMAND), "de_CH"), 0);
        EGAL(strcmp(langue_locale(LANGUE_ITALIEN), "it_CH"), 0);
        EGAL(strcmp(langue_locale(LANGUE_ANGLAIS), "en_GB"), 0);
        EGAL(strcmp(langue_locale(LANGUE_FRANCAIS), "fr_CH"), 0);
    }

    /* Étape 5 : les messages de la machine dans la langue de session (grym_dire, conception 7, § 4.4) */
    {
        /* en français : exactement grym_formater, y compris pour un fmt hors de la table, sans enveloppe */
        char *a = grym_dire(LANGUE_FRANCAIS, "Remplis « %s » : cette zone est obligatoire.", "Nom");
        char *b = grym_formater("Remplis « %s » : cette zone est obligatoire.", "Nom");
        TEXTE(a, b);
        free(a); free(b);
        TEXTE_ALLOUE(grym_dire(LANGUE_FRANCAIS, "Division par z\xC3\xA9ro."), "Division par z\xC3\xA9ro.");
        TEXTE_ALLOUE(grym_dire(LANGUE_AUCUNE, "Rang %ld.", 3L), "Rang 3.");
        /* le texte de la table, écrit en dur */
        TEXTE_ALLOUE(grym_dire(LANGUE_ALLEMAND, "Remplis « %s » : cette zone est obligatoire.", "Name"),
                     "F\xC3\xBCllen Sie \xE2\x80\x9E" "Name\xE2\x80\x9C aus: Dieses Feld ist obligatorisch.");
        TEXTE_ALLOUE(grym_dire(LANGUE_ITALIEN, "Remplis « %s » : cette zone est obligatoire.", "Nome"),
                     "Compila \xC2\xAB" "Nome\xC2\xBB: questo campo \xC3\xA8 obbligatorio.");
        TEXTE_ALLOUE(grym_dire(LANGUE_ANGLAIS, "Remplis « %s » : cette zone est obligatoire.", "Name"),
                     "Fill in \xE2\x80\x9C" "Name\xE2\x80\x9D: this field is required.");
        /* point 2 : un argument tapé par l'utilisateur ne se remplit pas deux fois */
        TEXTE_ALLOUE(grym_dire(LANGUE_ALLEMAND, "« %s » n'est pas un nombre.", "{1}%"),
                     "\xE2\x80\x9E{1}%\xE2\x80\x9C ist keine Zahl.");
        TEXTE_ALLOUE(grym_dire(LANGUE_ALLEMAND, "« %s » n'est pas un nombre.", "%s{2}"),
                     "\xE2\x80\x9E%s{2}\xE2\x80\x9C ist keine Zahl.");
        /* point 3 : un fmt hors de la table : le français nu (jamais vide, jamais enveloppé dans le motif), non traduit */
        char *nu = grym_dire(LANGUE_ALLEMAND, "Division par z\xC3\xA9ro.");
        TEXTE(nu, "Division par z\xC3\xA9ro.");
        EGAL(grym_est_traduit(nu), 0);
        char *vu = message_pour_affichage(LANGUE_ALLEMAND, nu, grym_est_traduit(nu));
        TEXTE(vu, "Fehler im Programm (Meldung f\xC3\xBCr den Entwickler): Division par z\xC3\xA9ro.");
        free(vu); free(nu);
        nu = grym_dire(LANGUE_ITALIEN, "Rang %ld.", 3L);
        TEXTE(nu, "Rang 3.");
        TEXTE_ALLOUE(message_pour_affichage(LANGUE_ITALIEN, nu, 0), "Errore nel programma (messaggio per lo sviluppatore): Rang 3.");
        TEXTE_ALLOUE(message_pour_affichage(LANGUE_ANGLAIS, nu, 0), "Program error (message for the developer): Rang 3.");
        TEXTE_ALLOUE(message_pour_affichage(LANGUE_FRANCAIS, nu, 0), "Rang 3.");   /* en français : jamais d'enveloppe */
        TEXTE_ALLOUE(message_pour_affichage(LANGUE_ALLEMAND, nu, 1), "Rang 3.");   /* traduit : tel quel */
        free(nu);
        /* 3.148 : une citation entre les guillemets de la langue ; en français, exactement « « %s » » */
        TEXTE_ALLOUE(message_citer(LANGUE_FRANCAIS, "A-1"), "\xC2\xAB A-1 \xC2\xBB");
        TEXTE_ALLOUE(message_citer(LANGUE_ALLEMAND, "A-1"), "\xE2\x80\x9E" "A-1\xE2\x80\x9C");
        TEXTE_ALLOUE(message_citer(LANGUE_ITALIEN, "A-1"), "\xC2\xAB" "A-1\xC2\xBB");
        TEXTE_ALLOUE(message_citer(LANGUE_ANGLAIS, "A-1"), "\xE2\x80\x9C" "A-1\xE2\x80\x9D");
        TEXTE_ALLOUE(message_citer(LANGUE_AUCUNE, "x"), "\xC2\xAB x \xC2\xBB");
        /* un motif traduit se reconnaît ; un motif recopié ou français non */
        char *tr = grym_dire(LANGUE_ALLEMAND, "\xC2\xAB %s \xC2\xBB n'est pas un nombre.", "x");
        EGAL(grym_est_traduit(tr), 1);
        char *copie = grym_dupliquer(tr);
        EGAL(grym_est_traduit(copie), 0);
        TEXTE_ALLOUE(message_pour_affichage(LANGUE_ALLEMAND, tr, grym_est_traduit(tr)), "\xE2\x80\x9E" "x\xE2\x80\x9C ist keine Zahl.");
        free(copie); free(tr);
        nu = grym_dire(LANGUE_FRANCAIS, "\xC2\xAB %s \xC2\xBB n'est pas un nombre.", "x");
        EGAL(grym_est_traduit(nu), 0);
        free(nu);
        /* grym_echec_dire hors table : français nu, sorte posée, non traduit */
        nu = grym_echec_dire(LANGUE_ALLEMAND, "rang", "Pas de %ld%s \xC3\xA9l\xC3\xA9ment.", 2L, "e");
        TEXTE(nu, "Pas de 2e \xC3\xA9l\xC3\xA9ment.");
        EGAL(grym_est_traduit(nu), 0);
        EGAL(strcmp(grym_echec_sorte(nu), "rang"), 0);
        free(nu);
        /* conversion inconnue dans le fmt d'une ligne de table : impossible ici ; message_composer rend NULL */
        EGAL(message_composer("%f", "{1}", 1.0) == NULL, 1);
        /* le lien désigné depuis la corbeille garde le fait (singulier et pluriel) */
        TEXTE_ALLOUE(grym_dire(LANGUE_ANGLAIS, "%s %s est encore d\xC3\xA9sign\xC3\xA9%s par le champ \xC2\xAB %s \xC2\xBB d'%s supprim\xC3\xA9%s : supprime-%s d\xC3\xA9" "finitivement d'abord.",
                               "Ce", "client", "", "Rue", "un client", "", "le"),
                     "This record is still used by the field \xE2\x80\x9C" "Rue\xE2\x80\x9D of another record, which is in the trash: delete it permanently first.");
        TEXTE_ALLOUE(grym_dire(LANGUE_ALLEMAND, "%s %s est encore d\xC3\xA9sign\xC3\xA9%s par le champ \xC2\xAB %s \xC2\xBB de %ld %s supprim\xC3\xA9%ss : supprime-%s d\xC3\xA9" "finitivement d'abord.",
                               "Ce", "client", "", "Rue", 3L, "clients", "", "les"),
                     "Dieser Eintrag wird noch vom Feld \xE2\x80\x9E" "Rue\xE2\x80\x9C von 3 anderen Eintr\xC3\xA4gen verwendet, die im Papierkorb liegen: L\xC3\xB6schen Sie diese zuerst endg\xC3\xBC" "ltig.");
        /* l'unicité sans valeur à citer a ses phrases : « cette valeur » n'entre jamais dans la traduction */
        TEXTE_ALLOUE(grym_dire(LANGUE_ALLEMAND, "\xC2\xAB %s \xC2\xBB est unique : %s %s conserv\xC3\xA9%s a d\xC3\xA9j\xC3\xA0 cette valeur.",
                               "Nom", "un autre", "client", ""),
                     "\xE2\x80\x9E" "Nom\xE2\x80\x9C ist eindeutig: Ein anderer Eintrag hat bereits diesen Wert.");
        /* arguments %ld et %.*s, par des lignes de la table */
        TEXTE_ALLOUE(grym_dire(LANGUE_ALLEMAND, "%s %s est encore d\xC3\xA9sign\xC3\xA9%s par le champ \xC2\xAB %s \xC2\xBB de %ld %s.",
                               "Ce", "client", "", "Rue", 3L, "clients"),
                     "Dieser Eintrag wird noch vom Feld \xE2\x80\x9E" "Rue\xE2\x80\x9C von 3 anderen Eintr\xC3\xA4gen verwendet.");
        TEXTE_ALLOUE(grym_dire(LANGUE_ALLEMAND, "%s n'est pas une valeur permise de \xC2\xAB %.*s \xC2\xBB : %s.",
                               "\xC2\xAB x \xC2\xBB", 3, "Abcdef", "a, b"),
                     "\xC2\xAB x \xC2\xBB ist kein erlaubter Wert f\xC3\xBCr \xE2\x80\x9E" "Abc\xE2\x80\x9C: a, b.");
        /* le remplissage lui-même : %d, %ld, %lu, %c, %.*s ; {2} avant {1} ; {n} répété, omis, hors de portée */
        TEXTE_ALLOUE(message_composer("%d/%ld/%lu/%c/%.*s", "{5} {4} {3} {2} {1}", -7, -8L, 9UL, 'z', 2, "abcdef"), "ab z 9 -8 -7");
        TEXTE_ALLOUE(message_composer("%s %s", "{2}, {1}, {2}", "un", "deux"), "deux, un, deux");
        TEXTE_ALLOUE(message_composer("%s %s", "{1} seul", "un", "deux"), "un seul");
        TEXTE_ALLOUE(message_composer("%s", "{1} {2} {0} {x} {", "un"), "un {2} {0} {x} {");
        TEXTE_ALLOUE(message_composer("100 %% %s", "{1} %", "un"), "un %");
        /* la sorte est celle du site, jamais celle de la langue */
        char *e = grym_echec_dire(LANGUE_ALLEMAND, "lecture", "\xC2\xAB %s \xC2\xBB n'est pas un nombre.", "x");
        TEXTE(e, "\xE2\x80\x9E" "x\xE2\x80\x9C ist keine Zahl.");
        EGAL(grym_echec_sorte(e) != NULL && strcmp(grym_echec_sorte(e), "lecture") == 0, 1);
        free(e);
        e = grym_echec_dire(LANGUE_FRANCAIS, "lecture", "\xC2\xAB %s \xC2\xBB n'est pas un nombre.", "x");
        TEXTE(e, "\xC2\xAB x \xC2\xBB n'est pas un nombre.");
        EGAL(grym_echec_sorte(e) != NULL && strcmp(grym_echec_sorte(e), "lecture") == 0, 1);
        free(e);
        /* la table : la traduction se cherche par le fmt français exact */
        EGAL(message_traduit(LANGUE_ALLEMAND, "Remplis \xC2\xAB %s \xC2\xBB : cette zone est obligatoire.") != NULL, 1);
        EGAL(message_traduit(LANGUE_FRANCAIS, "Remplis \xC2\xAB %s \xC2\xBB : cette zone est obligatoire.") == NULL, 1);
        EGAL(message_traduit(LANGUE_ALLEMAND, "Division par z\xC3\xA9ro.") == NULL, 1);
    }

    printf("%d essais, %d échec(s)\n", total, echecs);
    return echecs ? 1 : 0;
}
