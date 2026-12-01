/* Un outil d'essai des échéances jouées (3.52, grammaire § 23.6), pour le script tests/echeances-jouees : ce que fera le
 * veilleur de l'étape 4, sans horloge ni boucle, une commande à la fois. Ce n'est pas une commande de grym : rien ne joue
 * d'échéance seul avant le veilleur.
 *
 *   essai_echeance jouer programme.grym base.grymd « chaque jour à 07:00 » 2027-03-15T07:00
 *       joue cette occurrence (machine_executer_echeance) ; écrit « jouée », « déjà faite », « échouée : … » ou
 *       « pas commencée : … »
 *   essai_echeance due programme.grym base.grymd « chaque jour à 07:00 » 2027-03-16T09:00
 *       ce qu'il y a à jouer à ce moment, heure locale (machine_echeance_due) : « due 2027-03-16T07:00 » ou « rien »
 *   essai_echeance messagerie programme.grym base.grymd « quand un courriel arrive dans la messagerie … »
 *       la messagerie de la relève (machine_messagerie) : « serveur|compte|clé » (3.65)
 *   essai_echeance courriels programme.grym base.grymd clé uidvalidite 3,5,9
 *       ce que la base connaît de ces UID (machine_courriels_connus) : « née ; connus : … », « repartie ; connus : … » ou
 *       « connus : … »
 *   essai_echeance courriel programme.grym base.grymd clé uidvalidite uid message.eml
 *       joue ce courriel (machine_executer_courriel) : « traité », « déjà traité », « échoué : … » ou « pas commencé : … »
 *   essai_echeance requete base.grymd « SELECT … »
 *       chaque ligne de la requête, ses colonnes séparées par « | » (la base ouverte en lecture seule)
 *
 * Code de sortie : 0 si la commande a pu se faire (quelle qu'en soit l'issue), 2 sinon. */
#include "analyseur.h"
#include "base.h"
#include "compilateur.h"
#include "echeances.h"
#include "sqlite3.h"
#include "texte.h"
#include "vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Le programme, compilé pour une échéance ; NULL et un message sur la sortie d'erreur sinon. */
static Module *compiler_pour_x(const char *chemin, const char *cle, int messagerie) {
    FILE *f = fopen(chemin, "rb");
    if (!f) { fprintf(stderr, "Impossible d'ouvrir « %s ».\n", chemin); return NULL; }
    Chaine c = {0};
    char tampon[4096];
    size_t n;
    while ((n = fread(tampon, 1, sizeof tampon - 1, f)) > 0) { tampon[n] = '\0'; chaine_ajouter(&c, tampon); }
    fclose(f);
    char *src = chaine_rendre(&c);
    if (!src) src = grym_dupliquer("");
    Programme p;
    Diagnostic d;
    Portee *portee = portee_creer();
    Module *m = NULL;
    if (analyser(src, strlen(src), portee, 0, &p, &d)) {
        compilateur_mode_echeance(cle);
        compilateur_mode_messagerie(messagerie);
        m = compiler(&p, &d);
        compilateur_mode_messagerie(0);
        compilateur_mode_echeance(NULL);
        programme_liberer(&p);
    }
    if (!m) {
        fprintf(stderr, "%s:%d:%d : erreur : %s\n", chemin, d.ligne, d.colonne, d.message ? d.message : "");
        diagnostic_liberer(&d);
    }
    portee_detruire(portee);
    free(src);
    return m;
}

static Module *compiler_pour(const char *chemin, const char *cle) { return compiler_pour_x(chemin, cle, 0); }

static int messagerie(const char *programme, const char *base, const char *cle) {
    Module *mod = compiler_pour_x(programme, cle, 1);
    if (!mod) return 2;
    Machine *m = machine_creer();
    machine_base(m, base);
    char *champs[3];
    Diagnostic d;
    const int r = machine_messagerie(m, mod, champs, &d);
    if (r) {
        printf("%s|%s|%s\n", champs[0], champs[1], champs[2]);
        for (int k = 0; k < 3; k++) free(champs[k]);
    } else {
        printf("erreur : %s\n", d.message ? d.message : "");
        diagnostic_liberer(&d);
    }
    machine_detruire(m);
    module_detruire(mod);
    return 0;
}

static int courriels(const char *programme, const char *base, const char *cle, const char *validite, const char *liste) {
    Module *mod = compiler_pour(programme, cle);
    if (!mod) return 2;
    long long uids[256];
    size_t n = 0;
    for (const char *p = liste; *p && n < 256;) {
        char *f = NULL;
        uids[n++] = strtoll(p, &f, 10);
        p = f && *f == ',' ? f + 1 : "";
    }
    unsigned char connus[256];
    memset(connus, 0, sizeof connus);
    Machine *m = machine_creer();
    machine_base(m, base);
    char *erreur = NULL;
    const int r = machine_courriels_connus(m, mod, cle, strtoll(validite, NULL, 10), n, uids, connus, &erreur);
    if (r < 0) printf("erreur : %s\n", erreur ? erreur : "");
    else {
        printf("%sconnus : ", r == ECHEANCE_NAISSANCE ? "née ; " : r == ECHEANCE_FAUSSEE ? "repartie ; " : "");
        int premier = 1;
        for (size_t k = 0; k < n; k++)
            if (connus[k]) { printf("%s%lld", premier ? "" : ",", uids[k]); premier = 0; }
        putchar('\n');
    }
    free(erreur);
    machine_detruire(m);
    module_detruire(mod);
    return r < 0 ? 2 : 0;
}

static int courriel(const char *programme, const char *base, const char *cle, const char *validite, const char *uid,
                    const char *eml) {
    FILE *f = fopen(eml, "rb");
    if (!f) { fprintf(stderr, "Impossible d'ouvrir « %s ».\n", eml); return 2; }
    Chaine c = {0};
    char tampon[4096];
    size_t n;
    while ((n = fread(tampon, 1, sizeof tampon - 1, f)) > 0) { tampon[n] = '\0'; chaine_ajouter(&c, tampon); }
    fclose(f);
    Module *mod = compiler_pour(programme, cle);
    if (!mod) {   /* une clé qui n'est pas celle d'une échéance : la machine le dit, sans module */
        mod = compiler_pour(programme, NULL);
        if (!mod) { free(c.d); return 2; }
    }
    Machine *m = machine_creer();
    machine_base(m, base);
    Chaine sortie = {0};
    Diagnostic d;
    const int r = machine_executer_courriel(m, mod, cle, strtoll(validite, NULL, 10), strtoll(uid, NULL, 10), c.d ? c.d : "",
                                            c.n, &sortie, &d);
    if (sortie.d) fputs(sortie.d, stdout);
    free(sortie.d);
    if (r == 1) puts("traité");
    else if (r == 0) puts("déjà traité");
    else {
        printf("%s : %s\n", r == -1 ? "échoué" : "pas commencé", d.message ? d.message : "");
        diagnostic_liberer(&d);
    }
    free(c.d);
    machine_detruire(m);
    module_detruire(mod);
    return 0;
}

static int jouer(const char *programme, const char *base, const char *cle, const char *occurrence) {
    Module *mod = compiler_pour(programme, cle);
    if (!mod) return 2;
    Machine *m = machine_creer();
    machine_base(m, base);
    Chaine sortie = {0};
    Diagnostic d;
    const int r = machine_executer_echeance(m, mod, cle, occurrence, &sortie, &d);
    if (sortie.d) fputs(sortie.d, stdout);
    free(sortie.d);
    if (r == 1) puts("jouée");
    else if (r == 0) puts("déjà faite");
    else {
        printf("%s : %s\n", r == -1 ? "échouée" : "pas commencée", d.message ? d.message : "");
        diagnostic_liberer(&d);
    }
    machine_detruire(m);
    module_detruire(mod);
    return 0;
}

static int due(const char *programme, const char *base, const char *cle, const char *moment) {
    Moment mo;
    time_t t;
    if (!moment_lire(moment, &mo) || !moment_instant(mo, &t)) {
        fprintf(stderr, "« %s » : un moment local, sous la forme « 2027-03-15T06:59 ».\n", moment);
        return 2;
    }
    Module *mod = compiler_pour(programme, cle);
    if (!mod) return 2;
    Machine *m = machine_creer();
    machine_base(m, base);
    char occurrence[17] = "", *erreur = NULL;
    const int r = machine_echeance_due(m, mod, cle, t, occurrence, &erreur);
    if (r == 1) printf("due %s\n", occurrence);
    else if (r == 0) puts("rien");
    else printf("erreur : %s\n", erreur ? erreur : "");
    free(erreur);
    machine_detruire(m);
    module_detruire(mod);
    return r < 0 ? 2 : 0;
}

static int requete(const char *base, const char *sql) {
    char *fichier_cles = grym_formater("%s.clés", base);
    FILE *fc = fopen(fichier_cles, "rb");
    free(fichier_cles);
    if (fc && getenv("GRYM_MOT_DE_PASSE_BASE")) {   /* une base chiffrée (3.65) : par le module des bases */
        fclose(fc);
        char *erreur = NULL, *texte = NULL;
        Base *b = base_ouvrir_lecture(base, getenv("GRYM_MOT_DE_PASSE_BASE"), &erreur);
        if (!b || !base_lignes(b, sql, &texte, &erreur)) {
            fprintf(stderr, "Requête impossible : %s\n", erreur ? erreur : "?");
            free(erreur);
            if (b) base_fermer(b);
            return 2;
        }
        fputs(texte, stdout);
        free(texte);
        base_fermer(b);
        return 0;
    }
    if (fc) fclose(fc);
    sqlite3 *db = NULL;
    sqlite3_stmt *st = NULL;
    if (sqlite3_open_v2(base, &db, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK
        || sqlite3_prepare_v2(db, sql, -1, &st, NULL) != SQLITE_OK) {
        fprintf(stderr, "Requête impossible : %s\n", db ? sqlite3_errmsg(db) : "base introuvable");
        sqlite3_finalize(st);
        sqlite3_close(db);
        return 2;
    }
    while (sqlite3_step(st) == SQLITE_ROW) {
        for (int k = 0; k < sqlite3_column_count(st); k++) {
            const unsigned char *x = sqlite3_column_text(st, k);
            printf("%s%s", k ? "|" : "", x ? (const char *)x : "∅");
        }
        putchar('\n');
    }
    sqlite3_finalize(st);
    sqlite3_close(db);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 6 && strcmp(argv[1], "jouer") == 0) return jouer(argv[2], argv[3], argv[4], argv[5]);
    if (argc == 6 && strcmp(argv[1], "due") == 0) return due(argv[2], argv[3], argv[4], argv[5]);
    if (argc == 4 && strcmp(argv[1], "requete") == 0) return requete(argv[2], argv[3]);
    if (argc == 5 && strcmp(argv[1], "messagerie") == 0) return messagerie(argv[2], argv[3], argv[4]);
    if (argc == 7 && strcmp(argv[1], "courriels") == 0) return courriels(argv[2], argv[3], argv[4], argv[5], argv[6]);
    if (argc == 8 && strcmp(argv[1], "courriel") == 0) return courriel(argv[2], argv[3], argv[4], argv[5], argv[6], argv[7]);
    fputs("Usage :\n"
          "  essai_echeance jouer programme.grym base.grymd clé 2027-03-15T07:00\n"
          "  essai_echeance due programme.grym base.grymd clé 2027-03-16T09:00\n"
          "  essai_echeance requete base.grymd « SELECT … »\n", stderr);
    return 2;
}
