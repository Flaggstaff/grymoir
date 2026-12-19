/* GrymoiR : le chrome des interfaces (conception 7, § 4.5). Voir chrome.h. */
#include "chrome.h"

#include <stddef.h>

/* Un identifiant par ligne, ses quatre colonnes dans l'ordre de Langue : français, allemand, italien, anglais. Le français
 * est le texte d'avant l'étape 4, octet pour octet. Les trois autres colonnes : non relues par un locuteur (conception 7,
 * § 9.7) ; le vouvoiement pour l'allemand, comme le chrome des documents (§ 5.4). */
static const char *const CHROME[CH_NOMBRE][4] = {
    [CH_ENVOYER] = { "Envoyer", "Senden", "Invia", "Send" },
    [CH_ANNULER] = { "Annuler", "Abbrechen", "Annulla", "Cancel" },
    [CH_VALIDER] = { "Valider", "Bestätigen", "Conferma", "Confirm" },
    [CH_VALIDER_ZONES] = { "Valider les zones", "Felder bestätigen", "Conferma i campi", "Confirm fields" },
    [CH_FERMER_ECRAN] = { "Fermer l'écran", "Bildschirm schliessen", "Chiudi la schermata", "Close screen" },
    [CH_OBLIGATOIRE] = { "Obligatoire", "Pflichtfeld", "Obbligatorio", "Required" },
    [CH_DEPLACER] = { "Déplacer", "Verschieben", "Sposta", "Move" },
    [CH_SELECTIONNER_LIGNE] = { "Sélectionner la ligne", "Zeile auswählen", "Seleziona la riga", "Select row" },
    [CH_CHOISIR] = { "(choisir)", "(auswählen)", "(scegli)", "(choose)" },
    [CH_CONFIRMER_AVANT] = { "Ce qui suit ne se rattrape pas. Pour confirmer, tape « ", "Das lässt sich nicht rückgängig machen. Zur Bestätigung eingeben: „", "Questa azione non si può annullare. Per confermare, digita «", "This cannot be undone. To confirm, type “" },
    [CH_CONFIRMER_APRES] = { " ».", "“.", "».", "”." },
    [CH_MOT_FAUX] = { "Le mot tapé ne correspond pas.", "Das eingegebene Wort stimmt nicht überein.", "La parola digitata non corrisponde.", "The word you typed does not match." },
    [CH_RIEN_POUR_LINSTANT] = { "Rien pour l'instant.", "Vorerst nichts.", "Per ora niente.", "Nothing yet." },
    [CH_AUCUNE_LIGNE] = { "Aucune ligne.", "Keine Zeile.", "Nessuna riga.", "No rows." },
    [CH_AUCUNE_DONNEE] = { "Aucune donnée.", "Keine Daten.", "Nessun dato.", "No data." },
    [CH_APPLICATION_TERMINEE] = { "Application terminée.", "Anwendung beendet.", "Applicazione terminata.", "Application finished." },
    [CH_FERMER_ONGLET] = { "Tu peux fermer cet onglet.", "Sie können diesen Tab schliessen.", "Puoi chiudere questa scheda.", "You can close this tab." },
    [CH_IMAGE_INTROUVABLE] = { "Image introuvable.", "Bild nicht gefunden.", "Immagine non trovata.", "Image not found." },
    [CH_TROP_DE_SESSIONS] = { "Trop de sessions ouvertes : réessaie plus tard.", "Zu viele offene Sitzungen: bitte später erneut versuchen.", "Troppe sessioni aperte: riprova più tardi.", "Too many open sessions: try again later." },
    [CH_DEFAIRE_TITRE] = { "Annuler le dernier geste", "Letzte Aktion rückgängig machen", "Annulla l'ultima azione", "Undo the last action" },
    [CH_RIEN_A_ANNULER] = { "Rien à annuler", "Nichts rückgängig zu machen", "Niente da annullare", "Nothing to undo" },
    [CH_REFAIRE] = { "Refaire", "Wiederholen", "Ripeti", "Redo" },
    [CH_REFAIRE_TITRE] = { "Refaire le geste annulé", "Rückgängig gemachte Aktion wiederholen", "Ripeti l'azione annullata", "Redo the undone action" },
    [CH_RIEN_A_REFAIRE] = { "Rien à refaire", "Nichts zu wiederholen", "Niente da ripetere", "Nothing to redo" },
    [CH_NOM_CHOIX_LANGUE] = { "Langue", "Sprache", "Lingua", "Language" },
    [CH_OK] = { "OK", "OK", "OK", "OK" },
    [CH_CONSOLE_VIDER] = { " (- pour vider)", " (- zum Leeren)", " (- per svuotare)", " (- to clear)" },
    [CH_CONSOLE_ANNULER] = { " Tape « . » seul pour annuler.", " Nur „.“ eingeben, um abzubrechen.", " Digita solo «.» per annullare.", " Type just “.” to cancel." },
    [CH_AUCUNE_VALEUR] = { "Aucune valeur", "Keine Angabe", "Nessun valore", "No value" },
    [CH_TAPE_POUR_CHERCHER] = { "Tape pour chercher…", "Zum Suchen tippen…", "Digita per cercare…", "Type to search…" },
    [CH_CHOISIR_DOSSIER] = { "Choisir un dossier", "Ordner wählen", "Scegli una cartella", "Choose a folder" },
    [CH_CHOISIR_CALENDRIER] = { "Choisir dans le calendrier", "Im Kalender wählen", "Scegli dal calendario", "Choose from the calendar" },
    [CH_ECRIRE_A] = { "Écrire à ", "Schreiben an ", "Scrivi a ", "Write to " },
    [CH_OUVRIR] = { "Ouvrir ", "Öffnen ", "Apri ", "Open " },
    [CH_DEPLACEMENT_INVITE] = { "Déplacement : choisis un quart d'heure. ", "Verschieben: Wählen Sie eine Viertelstunde. ", "Spostamento: scegli un quarto d'ora. ", "Moving: choose a quarter of an hour. " },
    [CH_DEFAIRE] = { "Annuler", "Rückgängig", "Annulla", "Undo" },
    [CH_VIDER] = { "vider", "leeren", "svuota", "clear" },
    [CH_PROBLEME_UN] = { "Il y a un problème :", "Es gibt ein Problem:", "C'è un problema:", "There is a problem:" },
    [CH_PROBLEMES_AVANT] = { "Il y a ", "Es gibt ", "Ci sono ", "There are " },
    [CH_PROBLEMES_APRES] = { " problèmes :", " Probleme:", " problemi:", " problems:" },
    [CH_APERCU_ATELIER] = { "Aperçu : dans l'atelier seulement.", "Vorschau: nur im Atelier.", "Anteprima: solo nell'atelier.", "Preview: only in the atelier." },
    [CH_GRAPHIQUE] = { "Graphique", "Diagramm", "Grafico", "Chart" },
    [CH_REQUETE_MAL_FORMEE] = { "Requête mal formée.", "Fehlerhafte Anfrage.", "Richiesta non valida.", "Malformed request." },
    [CH_IMAGE_INCONNUE] = { "Image inconnue.", "Unbekanntes Bild.", "Immagine sconosciuta.", "Unknown image." },
    [CH_FEUILLE_INTROUVABLE] = { "Feuille introuvable.", "Stylesheet nicht gefunden.", "Foglio di stile non trovato.", "Stylesheet not found." },
    [CH_ENVOI_MAL_FORME] = { "Envoi mal formé.", "Fehlerhafte Übermittlung.", "Invio non valido.", "Malformed submission." },
    [CH_ENVOI_TROP_VOLUMINEUX] = { "Envoi trop volumineux.", "Übermittlung zu gross.", "Invio troppo grande.", "Submission too large." },
    [CH_PAGE_INCONNUE] = { "Page inconnue.", "Unbekannte Seite.", "Pagina sconosciuta.", "Unknown page." },
    [CH_ARRETER] = { "Arrêter", "Anhalten", "Interrompi", "Stop" },
    [CH_EN_COURS] = { "En cours…", "Läuft…", "In corso…", "Running…" },
    [CH_JOUR_LUN] = { "lun.", "Mo.", "lun.", "Mon" },
    [CH_JOUR_MAR] = { "mar.", "Di.", "mar.", "Tue" },
    [CH_JOUR_MER] = { "mer.", "Mi.", "mer.", "Wed" },
    [CH_JOUR_JEU] = { "jeu.", "Do.", "gio.", "Thu" },
    [CH_JOUR_VEN] = { "ven.", "Fr.", "ven.", "Fri" },
    [CH_JOUR_SAM] = { "sam.", "Sa.", "sab.", "Sat" },
    [CH_JOUR_DIM] = { "dim.", "So.", "dom.", "Sun" },
    [CH_CONFIRMER] = { "Confirmer", "Bestätigen", "Conferma", "Confirm" },
    [CH_ARRANGER] = { "Arranger", "Anordnen", "Disponi", "Arrange" },
    [CH_ARRANGER_AIDE] = { "Changer la place des boutons de cet écran (ou clic droit sur un bouton)", "Die Schaltflächen dieses Bildschirms umordnen (oder Rechtsklick auf eine Schaltfläche)", "Cambia la posizione dei pulsanti di questa schermata (o clic destro su un pulsante)", "Change the position of this screen's buttons (or right-click a button)" },
    [CH_ARRANGER_BOUTONS] = { "Arranger les boutons…", "Schaltflächen anordnen…", "Disponi i pulsanti…", "Arrange buttons…" },
    [CH_ARRANGER_BANDEAU] = { "Tire un bouton sur un autre pour le placer avant lui, ou dans un groupe.", "Ziehen Sie eine Schaltfläche auf eine andere, um sie davor oder in eine Gruppe zu setzen.", "Trascina un pulsante su un altro per metterlo prima, o in un gruppo.", "Drag a button onto another to place it before it, or into a group." },
    [CH_VERSION_ORIGINE] = { "Version d'origine", "Originalversion", "Versione originale", "Original version" },
    [CH_TERMINER] = { "Terminer", "Fertig", "Fine", "Done" },
    [CH_CHOISIR_FICHIER] = { "Choisir un fichier…", "Datei auswählen…", "Scegli un file…", "Choose a file…" },
    [CH_CHANGER_FICHIER] = { " (changer…)", " (ändern…)", " (cambia…)", " (change…)" },
    [CH_CHOISIR_FICHIERS] = { "Choisir des fichiers", "Dateien auswählen", "Scegli dei file", "Choose files" },
    [CH_TRAVAIL_EN_COURS] = { "Un instant : le travail est en cours…", "Einen Moment: Die Arbeit läuft…", "Un momento: il lavoro è in corso…", "One moment: the work is in progress…" },
    [CH_ACCES_REFUSE] = { "Accès refusé.", "Zugriff verweigert.", "Accesso negato.", "Access denied." },
    [CH_ACCES_REFUSE_ADRESSE] = { "Accès refusé : ouvre l'adresse affichée dans le terminal.", "Zugriff verweigert: Öffnen Sie die im Terminal angezeigte Adresse.", "Accesso negato: apri l'indirizzo mostrato nel terminale.", "Access denied: open the address shown in the terminal." },
    /* 1.143 : « Édité le » et « page » : non relus par un locuteur ; les intitulés de la QR-facture : SIX (chrome.h) */
    [CH_EDITE_LE] = { "Édité le ", "Erstellt am ", "Creato il ", "Created on " },
    [CH_PAGE] = { "page", "Seite", "pagina", "page" },
    [CH_QR_RECEPISSE] = { "Récépissé", "Empfangsschein", "Ricevuta", "Receipt" },
    [CH_QR_SECTION_PAIEMENT] = { "Section paiement", "Zahlteil", "Sezione pagamento", "Payment part" },
    [CH_QR_COMPTE] = { "Compte / Payable à", "Konto / Zahlbar an", "Conto / Pagabile a", "Account / Payable to" },
    [CH_QR_REFERENCE] = { "Référence", "Referenz", "Riferimento", "Reference" },
    [CH_QR_INFORMATIONS] = { "Informations supplémentaires", "Zusätzliche Informationen", "Informazioni supplementari", "Additional information" },
    [CH_QR_PAYABLE_PAR] = { "Payable par", "Zahlbar durch", "Pagabile da", "Payable by" },
    [CH_QR_PAYABLE_PAR_NOM] = { "Payable par (nom/adresse)", "Zahlbar durch (Name/Adresse)", "Pagabile da (nome/indirizzo)", "Payable by (name/address)" },
    [CH_QR_MONNAIE] = { "Monnaie", "Währung", "Valuta", "Currency" },
    [CH_QR_MONTANT] = { "Montant", "Betrag", "Importo", "Amount" },
    [CH_QR_POINT_DE_DEPOT] = { "Point de dépôt", "Annahmestelle", "Punto di accettazione", "Acceptance point" },
    [CH_QR_A_DETACHER] = { "A détacher avant le versement", "Vor der Einzahlung abzutrennen", "Da staccare prima del versamento", "Separate before paying in" },
};   /* non relu par un locuteur (conception 7, § 9.7) */

const char *chrome(Langue l, ChromeId id) {
    if ((int)id < 0 || (int)id >= (int)CH_NOMBRE) return NULL;
    if (l < LANGUE_FRANCAIS || l > LANGUE_ANGLAIS) l = LANGUE_FRANCAIS;
    return CHROME[id][l];
}

const char *langue_locale(Langue l) {
    switch (l) {
    case LANGUE_ALLEMAND: return "de_CH";
    case LANGUE_ITALIEN: return "it_CH";
    case LANGUE_ANGLAIS: return "en_GB";
    default: return "fr_CH";
    }
}
