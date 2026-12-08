/* GrymoiR : la table des messages de la machine et grym_dire (conception 7, § 4.4 ; grammaire 3.148). Voir messages.h.
 * Seuls les messages d'un geste de saisie ou d'enregistrement, et ceux qu'une personne lit au bout d'un échec rattrapé,
 * sont ici. Ceux de l'analyse, du compilateur, de la migration, de « grym » et des avertissements sont pour le développeur :
 * ils restent en français. Une erreur de programmation (« Division par zéro. ») n'est pas ici non plus : elle s'affiche
 * enveloppée (message_pour_affichage). tests/langues-inventaire relit cette table : trois traductions par ligne, aucun
 * « {n} » au-delà des arguments du fmt français, et chaque ligne a son appel dans le code. */
#include "messages.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "texte.h"

typedef struct {
    const char *francais;     /* le fmt français exact, tel que le site l'écrit */
    const char *traduit[3];   /* allemand, italien, anglais */
} Message;

/* non relu par un locuteur (conception 7, § 9.7)
 * Les arguments d'accord du français (« e », « la », « une autre », « un client ») s'ignorent : la traduction parle de
 * « l'enregistrement » sans nommer l'entité, jamais déclinée. {n} désigne le n-ième argument du fmt français. */
static const Message MESSAGES[] = {
    /* la saisie d'une zone : lire_reponse */
    { "Saisie annulée.",     /* la personne a annulé une question ou un formulaire */
      { "Eingabe abgebrochen.", "Inserimento annullato.", "Input cancelled." } },
    { "Une réponse est attendue.",
      { "Eine Antwort wird erwartet.", "È attesa una risposta.", "An answer is expected." } },
    { "Réponds par oui ou non.",
      { "Antworten Sie mit Ja oder Nein.", "Rispondere sì o no.", "Answer yes or no." } },
    { "« %s » n'est pas une heure : écris heures:minutes (14:30).",
      { "„{1}“ ist keine Uhrzeit: Schreiben Sie Stunden:Minuten (14:30).",
        "«{1}» non è un'ora: scrivere ore:minuti (14:30).",
        "“{1}” is not a time: write hours:minutes (14:30)." } },
    { "« %s » n'est pas une date : écris jour.mois.année (21.09.2026).",
      { "„{1}“ ist kein Datum: Schreiben Sie Tag.Monat.Jahr (21.09.2026).",
        "«{1}» non è una data: scrivere giorno.mese.anno (21.09.2026).",
        "“{1}” is not a date: write day.month.year (21.09.2026)." } },
    { "« %s » n'est pas un nombre.",
      { "„{1}“ ist keine Zahl.", "«{1}» non è un numero.", "“{1}” is not a number." } },
    { "« %s » n'est pas un nombre entier.",
      { "„{1}“ ist keine ganze Zahl.", "«{1}» non è un numero intero.", "“{1}” is not a whole number." } },
    { "« %s » n'est pas une année : de 1 à 9999.",
      { "„{1}“ ist kein Jahr: von 1 bis 9999.", "«{1}» non è un anno: da 1 a 9999.",
        "“{1}” is not a year: from 1 to 9999." } },
    { "Choisis un fichier.",     /* une zone de fichier envoyée sans fichier */
      { "Wählen Sie eine Datei.", "Scegliere un file.", "Choose a file." } },
    /* la forme d'un texte, d'un fichier : verifier_type_champ */
    { "« %s » n'est pas un courriel (nom@domaine.ch).",
      { "„{1}“ ist keine E-Mail-Adresse (name@domain.ch).", "«{1}» non è un indirizzo e-mail (nome@dominio.ch).",
        "“{1}” is not an e-mail address (name@domain.ch)." } },
    { "« %s » n'est pas un numéro de téléphone (+41 26 912 34 56).",
      { "„{1}“ ist keine Telefonnummer (+41 26 912 34 56).", "«{1}» non è un numero di telefono (+41 26 912 34 56).",
        "“{1}” is not a phone number (+41 26 912 34 56)." } },
    { "« %s » n'est pas une adresse web (https://exemple.ch).",
      { "„{1}“ ist keine Webadresse (https://beispiel.ch).", "«{1}» non è un indirizzo web (https://esempio.ch).",
        "“{1}” is not a web address (https://example.ch)." } },
    { "Le champ « %s » attend le chemin d'une vidéo, pas un texte vide.",
      { "Das Feld „{1}“ erwartet den Pfad eines Videos, keinen leeren Text.",
        "Il campo «{1}» richiede il percorso di un video, non un testo vuoto.",
        "The field “{1}” expects the path of a video, not an empty text." } },
    { "« %s » n'est pas une vidéo (MP4, MOV, MKV ou WebM).",
      { "„{1}“ ist kein Video (MP4, MOV, MKV oder WebM).", "«{1}» non è un video (MP4, MOV, MKV o WebM).",
        "“{1}” is not a video (MP4, MOV, MKV or WebM)." } },
    { "« %s » n'est pas une image (PNG, JPEG, GIF ou WebP).",
      { "„{1}“ ist kein Bild (PNG, JPEG, GIF oder WebP).", "«{1}» non è un'immagine (PNG, JPEG, GIF o WebP).",
        "“{1}” is not an image (PNG, JPEG, GIF or WebP)." } },
    { "« %s » ne se lit pas.",
      { "„{1}“ kann nicht gelesen werden.", "«{1}» non si può leggere.", "“{1}” cannot be read." } },
    { "« %s » n'est pas un son (WAV, MP3, M4A, Ogg, WebM ou FLAC).",
      { "„{1}“ ist keine Audiodatei (WAV, MP3, M4A, Ogg, WebM oder FLAC).",
        "«{1}» non è un file audio (WAV, MP3, M4A, Ogg, WebM o FLAC).",
        "“{1}” is not a sound file (WAV, MP3, M4A, Ogg, WebM or FLAC)." } },
    /* un lien choisi par sa clé : le formulaire, une zone */
    { "Aucun %s conservé n'a « %s » pour %s.",
      { "Kein gespeicherter Eintrag hat „{2}“ im Feld „{3}“.", "Nessun elemento salvato ha «{2}» nel campo «{3}».",
        "No saved record has “{2}” in the field “{3}”." } },
    { "Aucune %s conservée n'a « %s » pour %s.",
      { "Kein gespeicherter Eintrag hat „{2}“ im Feld „{3}“.", "Nessun elemento salvato ha «{2}» nel campo «{3}».",
        "No saved record has “{2}” in the field “{3}”." } },
    { "« %s » est déjà pris.",     /* une valeur unique, refusée dès la réponse d'un formulaire */
      { "„{1}“ ist bereits vergeben.", "«{1}» è già in uso.", "“{1}” is already taken." } },
    /* la valeur d'un champ : verifier_type_champ et la déclaration d'un type */
    { "« %s » n'est pas une valeur permise de « %s » : %s.",
      { "„{1}“ ist kein erlaubter Wert für „{2}“: {3}.", "«{1}» non è un valore consentito per «{2}»: {3}.",
        "“{1}” is not an allowed value for “{2}”: {3}." } },
    { "%s n'est pas une valeur permise de « %.*s » : %s.",
      { "{1} ist kein erlaubter Wert für „{2}“: {3}.", "{1} non è un valore consentito per «{2}»: {3}.",
        "{1} is not an allowed value for “{2}”: {3}." } },
    { "Le champ « %s » attend une année (de 1 à 9999), pas %s.",
      { "Das Feld „{1}“ erwartet ein Jahr (von 1 bis 9999), nicht {2}.",
        "Il campo «{1}» richiede un anno (da 1 a 9999), non {2}.",
        "The field “{1}” expects a year (from 1 to 9999), not {2}." } },
    /* les bornes d'une zone : hors_bornes */
    { "« %s » a %s caractères.",
      { "„{1}“ hat {2} Zeichen.", "«{1}» ha {2} caratteri.", "“{1}” has {2} characters." } },
    { "« %s » a de %s à %s caractères.",
      { "„{1}“ hat {2} bis {3} Zeichen.", "«{1}» ha da {2} a {3} caratteri.", "“{1}” has {2} to {3} characters." } },
    { "« %s » va de %s à %s.",
      { "„{1}“ liegt zwischen {2} und {3}.", "«{1}» va da {2} a {3}.", "“{1}” ranges from {2} to {3}." } },
    { "« %s » a au moins %s caractères.",
      { "„{1}“ hat mindestens {2} Zeichen.", "«{1}» ha almeno {2} caratteri.", "“{1}” has at least {2} characters." } },
    { "« %s » vaut au moins %s.",
      { "„{1}“ ist mindestens {2}.", "«{1}» vale almeno {2}.", "“{1}” is at least {2}." } },
    { "« %s » a au plus %s caractères.",
      { "„{1}“ hat höchstens {2} Zeichen.", "«{1}» ha al massimo {2} caratteri.", "“{1}” has at most {2} characters." } },
    { "« %s » vaut au plus %s.",
      { "„{1}“ ist höchstens {2}.", "«{1}» vale al massimo {2}.", "“{1}” is at most {2}." } },
    /* les zones obligatoires */
    { "Remplis « %s » : cette zone est obligatoire.",
      { "Füllen Sie „{1}“ aus: Dieses Feld ist obligatorisch.", "Compila «{1}»: questo campo è obbligatorio.",
        "Fill in “{1}”: this field is required." } },
    { "Remplis les zones obligatoires : %s.",
      { "Füllen Sie die Pflichtfelder aus: {1}.", "Compila i campi obbligatori: {1}.",
        "Fill in the required fields: {1}." } },
    { "%s et %s",     /* la fin d'une énumération de zones : « A, B et C » */
      { "{1} und {2}", "{1} e {2}", "{1} and {2}" } },
    { "%s ou %s",     /* la fin d'une énumération de valeurs permises : « a, b ou c » */
      { "{1} oder {2}", "{1} o {2}", "{1} or {2}" } },
    /* l'enregistrement : base.c et vm.c */
    { "Le champ « %s » n'a pas de valeur : %s %s ne se conserve pas.",
      { "Das Feld „{1}“ hat keinen Wert: Der Eintrag wird nicht gespeichert.",
        "Il campo «{1}» non ha un valore: la registrazione non viene salvata.",
        "The field “{1}” has no value: the record is not saved." } },
    { "Le champ « %s » n'a pas de valeur.",
      { "Das Feld „{1}“ hat keinen Wert.", "Il campo «{1}» non ha un valore.", "The field “{1}” has no value." } },
    { "« %s » est unique : %s appartient à %s %s supprimé%s. Rétablis-%s, ou supprime-%s définitivement.",
      { "„{1}“ ist eindeutig: {2} gehört zu einem gelöschten Eintrag. Stellen Sie ihn wieder her oder löschen Sie ihn endgültig.",
        "«{1}» è univoco: {2} appartiene a un elemento eliminato. Ripristinarlo o eliminarlo definitivamente.",
        "“{1}” is unique: {2} belongs to a deleted record. Restore it or delete it permanently." } },
    { "« %s » est unique : cette valeur appartient à %s %s supprimé%s. Rétablis-%s, ou supprime-%s définitivement.",
      { "„{1}“ ist eindeutig: Dieser Wert gehört zu einem gelöschten Eintrag. Stellen Sie ihn wieder her oder löschen Sie ihn endgültig.",
        "«{1}» è univoco: questo valore appartiene a un elemento eliminato. Ripristinarlo o eliminarlo definitivamente.",
        "“{1}” is unique: this value belongs to a deleted record. Restore it or delete it permanently." } },
    { "« %s » est unique : %s %s conservé%s a déjà %s.",
      { "„{1}“ ist eindeutig: Ein anderer Eintrag hat bereits {5}.",
        "«{1}» è univoco: un altro elemento ha già {5}.",
        "“{1}” is unique: another record already has {5}." } },
    { "« %s » est unique : %s %s conservé%s a déjà cette valeur.",
      { "„{1}“ ist eindeutig: Ein anderer Eintrag hat bereits diesen Wert.",
        "«{1}» è univoco: un altro elemento ha già questo valore.",
        "“{1}” is unique: another record already has this value." } },
    { "« %s » est unique : ce fichier appartient à %s %s supprimé%s. Rétablis-%s, ou supprime-%s définitivement.",
      { "„{1}“ ist eindeutig: Diese Datei gehört zu einem gelöschten Eintrag. Stellen Sie ihn wieder her oder löschen Sie ihn endgültig.",
        "«{1}» è univoco: questo file appartiene a un elemento eliminato. Ripristinarlo o eliminarlo definitivamente.",
        "“{1}” is unique: this file belongs to a deleted record. Restore it or delete it permanently." } },
    { "« %s » est unique : %s %s conservé%s a déjà ce fichier.",
      { "„{1}“ ist eindeutig: Ein anderer Eintrag hat diese Datei bereits.",
        "«{1}» è univoco: un altro elemento ha già questo file.",
        "“{1}” is unique: another record already has this file." } },
    { "%s %s est encore désigné%s par le champ « %s » de %ld %s.",
      { "Dieser Eintrag wird noch vom Feld „{4}“ von {5} anderen Einträgen verwendet.",
        "Questo elemento è ancora usato dal campo «{4}» di altri {5} elementi.",
        "This record is still used by the field “{4}” of {5} other records." } },
    { "%s %s est encore désigné%s par le champ « %s » de %ld %s supprimé%ss : supprime-%s définitivement d'abord.",
      { "Dieser Eintrag wird noch vom Feld „{4}“ von {5} anderen Einträgen verwendet, die im Papierkorb liegen: Löschen Sie diese zuerst endgültig.",
        "Questo elemento è ancora usato dal campo «{4}» di altri {5} elementi, che sono nel cestino: eliminarli prima definitivamente.",
        "This record is still used by the field “{4}” of {5} other records, which are in the trash: delete them permanently first." } },
    { "%s %s est encore désigné%s par le champ « %s » d'%s.",
      { "Dieser Eintrag wird noch vom Feld „{4}“ eines anderen Eintrags verwendet.",
        "Questo elemento è ancora usato dal campo «{4}» di un altro elemento.",
        "This record is still used by the field “{4}” of another record." } },
    { "%s %s est encore désigné%s par le champ « %s » d'%s supprimé%s : supprime-%s définitivement d'abord.",
      { "Dieser Eintrag wird noch vom Feld „{4}“ eines anderen Eintrags verwendet, der im Papierkorb liegt: Löschen Sie ihn zuerst endgültig.",
        "Questo elemento è ancora usato dal campo «{4}» di un altro elemento, che è nel cestino: eliminarlo prima definitivamente.",
        "This record is still used by the field “{4}” of another record, which is in the trash: delete it permanently first." } },
    { "Le champ « %s » désigne %s qui n'est pas conservé%s : conserve-%s d'abord.",
      { "Das Feld „{1}“ verweist auf einen Eintrag, der nicht gespeichert ist: Speichern Sie ihn zuerst.",
        "Il campo «{1}» rimanda a un elemento non salvato: salvarlo prima.",
        "The field “{1}” points to a record that is not saved: save it first." } },
    { "Le champ « %s » désignerait %s %s supprimé%s : rétablis-%s d'abord.",
      { "Das Feld „{1}“ würde auf einen gelöschten Eintrag verweisen: Stellen Sie ihn zuerst wieder her.",
        "Il campo «{1}» rimanderebbe a un elemento eliminato: ripristinarlo prima.",
        "The field “{1}” would point to a deleted record: restore it first." } },
    { "Un lien désigne un objet qui n'est plus conservé.",
      { "Ein Verweis zeigt auf einen Eintrag, der nicht mehr gespeichert ist.",
        "Un collegamento rimanda a un elemento non più salvato.",
        "A link points to a record that is no longer saved." } },
    { "%s déjà conservé%s ne se conserve pas deux fois.",
      { "Dieser Eintrag ist bereits gespeichert und wird nicht zweimal gespeichert.",
        "Questo elemento è già salvato e non si salva due volte.",
        "This record is already saved and is not saved twice." } },
    /* un échec d'entrée-sortie montré */
    { "Fichier « %s » introuvable ou illisible.",
      { "Datei „{1}“ nicht gefunden oder nicht lesbar.", "File «{1}» non trovato o illeggibile.",
        "File “{1}” not found or unreadable." } },
    /* la langue d'un document, d'un courriel, d'un export (3.158) : « , dans la langue du patient », sa langue absente ; le
     * français nomme ce qui manque tel que le programme l'écrit (« du patient de la séance »), la traduction parle du
     * destinataire sans le nommer */
    { "La langue %s est absente.",
      { "Die Sprache des Empfängers fehlt.", "Manca la lingua del destinatario.", "The recipient's language is missing." } },
    /* la connexion (3.17), dans la langue de départ : l'utilisateur n'est pas encore connu (3.153) ; vm.c, connecter */
    { "Premier compte : ton nom d'utilisateur ?",
      { "Erstes Konto: Ihr Benutzername?", "Primo account: il tuo nome utente?", "First account: your user name?" } },
    { "Nom d'utilisateur ?",
      { "Benutzername?", "Nome utente?", "User name?" } },
    { "Ton mot de passe (huit caractères au moins) ?",
      { "Ihr Passwort (mindestens acht Zeichen)?", "La tua password (almeno otto caratteri)?",
        "Your password (at least eight characters)?" } },
    { "Mot de passe ?",
      { "Passwort?", "Password?", "Password?" } },
    { "Le même, encore ?",
      { "Noch einmal dasselbe?", "Di nuovo la stessa?", "The same again?" } },
    { "Le nom est vide.",
      { "Der Name ist leer.", "Il nome è vuoto.", "The name is empty." } },
    { "Le mot de passe a huit caractères au moins.",
      { "Das Passwort hat mindestens acht Zeichen.", "La password ha almeno otto caratteri.",
        "The password has at least eight characters." } },
    { "Les deux mots de passe diffèrent.",
      { "Die beiden Passwörter stimmen nicht überein.", "Le due password non coincidono.", "The two passwords differ." } },
    { "Nom ou mot de passe faux.",
      { "Name oder Passwort falsch.", "Nome o password errati.", "Wrong name or password." } },
    { "Cinq essais sans connexion : le programme s'arrête.",
      { "Fünf Versuche ohne Anmeldung: Das Programm wird beendet.", "Cinque tentativi senza accesso: il programma si arresta.",
        "Five attempts without logging in: the program stops." } },
    /* le mot de passe d'une base chiffrée, demandé par une page (2.37), dans la langue de départ ; serveur.c */
    { "Les données sont chiffrées : choisis leur mot de passe (au moins huit caractères), et note-le en lieu sûr.",
      { "Die Daten sind verschlüsselt: Wählen Sie ihr Passwort (mindestens acht Zeichen) und bewahren Sie es sicher auf.",
        "I dati sono cifrati: scegli la loro password (almeno otto caratteri) e conservala in un luogo sicuro.",
        "The data is encrypted: choose its password (at least eight characters) and keep it somewhere safe." } },
    { "Les données sont chiffrées : leur mot de passe ?",
      { "Die Daten sind verschlüsselt: Ihr Passwort?", "I dati sono cifrati: la loro password?",
        "The data is encrypted: its password?" } },
    { "Le même, encore",
      { "Noch einmal dasselbe", "Di nuovo la stessa", "The same again" } },
    { "Donne le mot de passe.",
      { "Geben Sie das Passwort ein.", "Inserisci la password.", "Enter the password." } },
    { "Au moins huit caractères.",
      { "Mindestens acht Zeichen.", "Almeno otto caratteri.", "At least eight characters." } },
    { "Retape-le aussi.",
      { "Geben Sie es ebenfalls erneut ein.", "Ridigitala anche qui.", "Retype it too." } },
    { "Les deux saisies diffèrent.",
      { "Die beiden Eingaben stimmen nicht überein.", "I due inserimenti non coincidono.", "The two entries differ." } },
};

const char *message_traduit(Langue l, const char *francais) {
    if (!francais || l <= LANGUE_FRANCAIS || l > LANGUE_ANGLAIS) return NULL;
    for (size_t k = 0; k < sizeof MESSAGES / sizeof *MESSAGES; k++)
        if (strcmp(MESSAGES[k].francais, francais) == 0) return MESSAGES[k].traduit[l - 1];
    return NULL;
}

/* non relu par un locuteur (conception 7, § 9.7) */
static const char *const ENVELOPPES[3] = {
    "Fehler im Programm (Meldung für den Entwickler): ",
    "Errore nel programma (messaggio per lo sviluppatore): ",
    "Program error (message for the developer): ",
};

/* non relu par un locuteur (conception 7, § 9.7) : les guillemets de chaque langue, comme dans les traductions */
static const char *const GUILLEMETS[4][2] = { { "« ", " »" }, { "„", "“" }, { "«", "»" }, { "“", "”" } };

char *message_citer(Langue l, const char *texte) {
    const int k = l > LANGUE_FRANCAIS && l <= LANGUE_ANGLAIS ? (int)l : 0;
    return grym_formater("%s%s%s", GUILLEMETS[k][0], texte ? texte : "", GUILLEMETS[k][1]);
}

char *message_pour_affichage(Langue l, const char *motif, int traduit) {
    if (traduit || l <= LANGUE_FRANCAIS || l > LANGUE_ANGLAIS) return grym_dupliquer(motif);
    return grym_formater("%s%s", ENVELOPPES[l - 1], motif);
}

#define ARGUMENTS_MAX 16

static char *formater_va(const char *fmt, va_list ap) {
    va_list c;
    va_copy(c, ap);
    int n = vsnprintf(NULL, 0, fmt, c);
    va_end(c);
    if (n < 0) n = 0;
    char *s = grym_allouer((size_t)n + 1);
    va_copy(c, ap);
    vsnprintf(s, (size_t)n + 1, fmt, c);
    va_end(c);
    return s;
}

static void liberer_arguments(char **a, int n) {
    for (int i = 0; i < n; i++) free(a[i]);
}

/* Chaque argument du fmt français, formaté selon sa conversion ; rend leur nombre, ou -1 (conversion inconnue, trop
 * d'arguments) : les arguments déjà formatés sont alors libérés. */
static int formater_arguments(const char *fmt, va_list ap, char **sorties) {
    int nb = 0;
    for (const char *p = fmt; *p; p++) {
        if (*p != '%') continue;
        if (p[1] == '%') { p++; continue; }
        char spec[48];
        size_t n = 0;
        spec[n++] = *p++;
        while (*p && strchr("-+ #0", *p) && n < sizeof spec - 16) spec[n++] = *p++;
        for (int champ = 0; champ < 2; champ++) {   /* la largeur, puis la précision */
            if (champ == 1) {
                if (*p != '.') break;
                spec[n++] = *p++;
            }
            if (*p == '*') {
                n += (size_t)snprintf(spec + n, sizeof spec - n, "%d", va_arg(ap, int));
                p++;
            } else while (*p >= '0' && *p <= '9' && n < sizeof spec - 16) spec[n++] = *p++;
        }
        int longueur = 0;   /* 'l' ou 'z' */
        if (*p == 'l' || *p == 'z') longueur = *p++;
        const char conv = *p;
        if (!conv || nb >= ARGUMENTS_MAX) { liberer_arguments(sorties, nb); return -1; }
        spec[n++] = longueur ? (char)longueur : conv;
        if (longueur) spec[n++] = conv;
        spec[n] = '\0';
        if (conv == 's') {
            const char *s = va_arg(ap, const char *);
            sorties[nb] = grym_formater(spec, s ? s : "(null)");
        } else if (conv == 'c') {
            sorties[nb] = grym_formater(spec, va_arg(ap, int));
        } else if ((conv == 'd' || conv == 'i') && longueur == 'l') {
            sorties[nb] = grym_formater(spec, va_arg(ap, long));
        } else if ((conv == 'd' || conv == 'i') && !longueur) {
            sorties[nb] = grym_formater(spec, va_arg(ap, int));
        } else if (conv == 'u' && longueur == 'l') {
            sorties[nb] = grym_formater(spec, va_arg(ap, unsigned long));
        } else if (conv == 'u' && longueur == 'z') {
            sorties[nb] = grym_formater(spec, va_arg(ap, size_t));
        } else if (conv == 'u' && !longueur) {
            sorties[nb] = grym_formater(spec, va_arg(ap, unsigned));
        } else { liberer_arguments(sorties, nb); return -1; }
        nb++;
    }
    return nb;
}

/* Un trou « {n} » commence-t-il en p ? Rend ce qui le suit, et *k son numéro ; NULL sinon. Des chiffres, au moins un, entre
 * les accolades ; le numéro s'arrête de grandir à 1000 (au-delà, ce n'est plus un trou). */
static const char *trou_en(const char *p, long *k) {
    if (*p != '{') return NULL;
    const char *q = p + 1;
    *k = 0;
    while (*q >= '0' && *q <= '9' && *k < 1000) *k = *k * 10 + (*q++ - '0');
    return q > p + 1 && *q == '}' ? q + 1 : NULL;
}

/* La traduction, où « {n} » (n de 1 au nombre d'arguments) devient le n-ième argument. Un « { » qui n'ouvre pas un
 * « {n} » valide reste tel quel. Ce qui a été inséré n'est jamais relu : on lit la traduction seule. */
char *message_remplir(const char *traduction, char *const *args, int nb) {
    Chaine c = {0};
    char un[2] = {0, 0};
    for (const char *p = traduction; *p;) {
        long k;
        const char *q = trou_en(p, &k);
        if (q && k >= 1 && k <= nb) {
            chaine_ajouter(&c, args[k - 1]);
            p = q;
            continue;
        }
        un[0] = *p++;
        chaine_ajouter(&c, un);
    }
    return chaine_rendre(&c);
}

static int long_comparer(const void *a, const void *b) {
    const long x = *(const long *)a, y = *(const long *)b;
    return x < y ? -1 : x > y;
}

size_t message_trous(const char *gabarit, long **numeros) {
    size_t n = 0, cap = 0;
    long *t = NULL;
    for (const char *p = gabarit; p && *p;) {
        long k;
        const char *q = trou_en(p, &k);
        if (!q) { p++; continue; }
        p = q;
        int vu = 0;
        for (size_t i = 0; i < n && !vu; i++) vu = t[i] == k;
        if (vu) continue;
        if (n == cap) {
            cap = cap ? cap * 2 : 8;
            long *u = grym_allouer(cap * sizeof *u);
            if (n) memcpy(u, t, n * sizeof *u);
            free(t);
            t = u;
        }
        t[n++] = k;
    }
    if (n > 1) qsort(t, n, sizeof *t, long_comparer);
    if (numeros) *numeros = t;
    else free(t);
    return n;
}

static char *composer_va(const char *francais, const char *traduction, va_list ap) {
    char *args[ARGUMENTS_MAX];
    int nb = formater_arguments(francais, ap, args);
    if (nb < 0) return NULL;
    char *r = message_remplir(traduction, args, nb);
    liberer_arguments(args, nb);
    return r;
}

char *message_composer(const char *francais, const char *traduction, ...) {
    va_list ap;
    va_start(ap, traduction);
    char *r = composer_va(francais, traduction, ap);
    va_end(ap);
    return r;
}

/* La langue de session ; le français, ou une langue inconnue : exactement grym_formater. Hors de la table : le français nu,
 * jamais un texte vide (point 3) ; il n'est pas marqué traduit, l'affichage l'enveloppera. */
static char *dire_va(Langue l, const char *fmt, va_list ap) {
    if (l <= LANGUE_FRANCAIS || l > LANGUE_ANGLAIS) return formater_va(fmt, ap);
    const char *traduction = message_traduit(l, fmt);
    if (traduction) {
        va_list c;
        va_copy(c, ap);
        char *r = composer_va(fmt, traduction, c);
        va_end(c);
        if (r) return grym_traduit_poser(r);
    }
    return formater_va(fmt, ap);
}

char *grym_dire(Langue langue, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *r = dire_va(langue, fmt, ap);
    va_end(ap);
    return r;
}

char *grym_echec_dire(Langue langue, const char *sorte, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *r = dire_va(langue, fmt, ap);
    va_end(ap);
    return grym_echec_poser(sorte, r);
}
