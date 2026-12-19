/* GrymoiR : la table des mots livrés avec GrymoiR (grammaire 3.138, conception 7, étape 3). Voir libelles.h.
 * « Nouveau » et « Nouvelle » n'y sont pas : un bouton de création se traduit par sa phrase entière (« Nouvelle séance »),
 * le genre se lit dans la phrase du traducteur, jamais dans un calcul. */
#include "libelles.h"

#include <stddef.h>
#include <string.h>

#include "texte.h"

typedef struct {
    const char *francais;
    const char *traduit[3];   /* allemand, italien, anglais */
} MotLivre;

/* non relu par un locuteur (conception 7, § 9.7) */
static const MotLivre MOTS[] = {
    { "Total",       { "Summe", "Totale", "Total" } },
    { "Supprimer",   { "Löschen", "Elimina", "Delete" } },
    { "Fermer",      { "Schliessen", "Chiudi", "Close" } },
    { "Modifier",    { "Bearbeiten", "Modifica", "Edit" } },      /* le bouton de la fiche */
    { "Document",    { "Dokument", "Documento", "Document" } },
    { "Affichage",   { "Anzeige", "Visualizzazione", "Display" } },
    { "Nombre",      { "Anzahl", "Numero", "Count" } },            /* la colonne d'un graphique compté */
    { "{1} : aucun", { "{1}: keine", "{1}: nessuno", "{1}: none" } },   /* une liste vide de la fiche */
};

const char *libelle_livre(Langue l, const char *francais) {
    if (!francais || l <= LANGUE_FRANCAIS || l > LANGUE_ANGLAIS) return NULL;
    for (size_t k = 0; k < sizeof MOTS / sizeof *MOTS; k++)
        if (strcmp(MOTS[k].francais, francais) == 0) return MOTS[k].traduit[l - 1];
    return NULL;
}

/* Première lettre en capitale (ASCII, Latin-1, œ) ; les sigles du programme en capitales (§ 2.4). */
char *libelle_capitale(const char *nom) {
    char *r = texte_avec_sigles(nom);
    unsigned char *u = (unsigned char *)r;
    if (u[0] >= 'a' && u[0] <= 'z') u[0] = (unsigned char)(u[0] - 32);
    else if (u[0] == 0xC3 && u[1] >= 0xA0 && u[1] <= 0xBE && u[1] != 0xB7) u[1] = (unsigned char)(u[1] - 0x20);
    else if (u[0] == 0xC5 && u[1] == 0x93) u[1] = 0x92;
    return r;
}

/* « ligne de commande » → « lignes de commande » : le pluriel déclaré, sinon un s au premier mot, sauf s'il finit par s, x
 * ou z (même règle que « la somme des débits », § 16.4). */
char *libelle_pluriel(const char *nom, const char *declare) {
    if (declare) return grym_dupliquer(declare);
    const size_t l = strcspn(nom, " ");
    const char der = l ? nom[l - 1] : 0;
    if (der == 's' || der == 'x' || der == 'z') return grym_dupliquer(nom);
    return grym_formater("%.*ss%s", (int)l, nom, nom + l);
}

char *libelle_de_creation(const char *nom, int feminin) {
    const unsigned char *u = (const unsigned char *)nom;
    int voyelle = strchr("aeiouyh", u[0]) != NULL
                  || (u[0] == 0xC3 && (u[1] == 0xA0 || u[1] == 0xA2 || (u[1] >= 0xA8 && u[1] <= 0xAA) || u[1] == 0xAE
                                       || u[1] == 0xB4 || u[1] == 0xBB))   /* à â è é ê î ô û */
                  || (u[0] == 0xC5 && u[1] == 0x93);                       /* œ */
    return grym_formater("%s %s", feminin ? "Nouvelle" : voyelle ? "Nouvel" : "Nouveau", nom);
}
