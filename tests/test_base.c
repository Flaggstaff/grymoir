/* Test de l'intégration de SQLite (vendor/sqlite) : version, réglages de compilation,
 * transactions, clés étrangères, texte UTF-8 et nombres décimaux gardés exacts. */
#include "sqlite3.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int total = 0, echecs = 0;

static void verifier(int ligne, int ok, const char *quoi) {
    total++;
    if (!ok) { echecs++; printf("ÉCHEC (test ligne %d) : %s\n", ligne, quoi); }
}
#define V(ok, quoi) verifier(__LINE__, (ok), (quoi))

static int executer(sqlite3 *b, const char *sql) {
    char *err = NULL;
    int rc = sqlite3_exec(b, sql, NULL, NULL, &err);
    sqlite3_free(err);
    return rc;
}

/* Première colonne de la première ligne, en texte (copie à libérer), ou NULL. */
static char *lire(sqlite3 *b, const char *sql) {
    sqlite3_stmt *st = NULL;
    char *r = NULL;
    if (sqlite3_prepare_v2(b, sql, -1, &st, NULL) == SQLITE_OK && sqlite3_step(st) == SQLITE_ROW) {
        const unsigned char *t = sqlite3_column_text(st, 0);
        if (t) {
            r = malloc(strlen((const char *)t) + 1);
            strcpy(r, (const char *)t);
        }
    }
    sqlite3_finalize(st);
    return r;
}

static int egal(char *obtenu, const char *attendu) {
    int ok = obtenu && strcmp(obtenu, attendu) == 0;
    if (!ok) printf("  attendu « %s », obtenu « %s »\n", attendu, obtenu ? obtenu : "(rien)");
    free(obtenu);
    return ok;
}

int main(void) {
    V(strcmp(sqlite3_libversion(), "3.53.4") == 0, "version 3.53.4");
    V(strstr(sqlite3_sourceid(), "bf7c7f30031888f4e796e429ab3978879485813aaca6f641c7b33e4e09459bcc") != NULL,
      "identifiant de la version officielle");
    V(sqlite3_threadsafe() == 0, "compilé sans fils d'exécution (SQLITE_THREADSAFE=0)");
    V(sqlite3_compileoption_used("OMIT_LOAD_EXTENSION"), "chargement d'extensions retiré");
    V(strcmp(SQLITE3MC_VERSION_STRING, "SQLite3 Multiple Ciphers 2.5.1") == 0, "SQLite3 Multiple Ciphers 2.5.1 (21 octobre 2026)");

    {   /* le chiffrement au repos (SQLite3MC) : une base en clair se chiffre sur place ; sans la clé, ou avec une
           autre, elle ne s'ouvre pas ; avec la bonne, tout est là ; le texte n'est plus lisible dans le fichier */
        const char *f = "_essai_chiffree.db";
        remove(f);
        sqlite3 *c = NULL;
        sqlite3_open(f, &c);
        V(executer(c, "CREATE TABLE note (texte TEXT); INSERT INTO note VALUES ('secret-anamnese');") == SQLITE_OK, "base en clair");
        V(sqlite3_rekey(c, "essai-essai", -1) == SQLITE_OK, "chiffrée sur place (rekey)");
        sqlite3_close(c);
        sqlite3_open(f, &c);
        V(executer(c, "SELECT count(*) FROM note;") == SQLITE_NOTADB, "sans clé : pas une base");
        sqlite3_close(c);
        sqlite3_open(f, &c);
        sqlite3_key(c, "autre", -1);
        V(executer(c, "SELECT count(*) FROM note;") == SQLITE_NOTADB, "une autre clé : pas une base");
        sqlite3_close(c);
        sqlite3_open(f, &c);
        sqlite3_key(c, "essai-essai", -1);
        V(egal(lire(c, "SELECT texte FROM note"), "secret-anamnese"), "la bonne clé : le contenu");
        sqlite3_close(c);
        FILE *h = fopen(f, "rb");
        static char tout[65536];
        const size_t n = h ? fread(tout, 1, sizeof tout, h) : 0;
        if (h) fclose(h);
        int lisible = 0;
        for (size_t i = 0; i + 15 <= n; i++) if (memcmp(tout + i, "secret-anamnese", 15) == 0) lisible = 1;
        V(n > 0 && !lisible, "le texte n'est plus lisible dans le fichier");
        remove(f);
    }

    {   /* la lecture seule de la publication (3.56, base_ouvrir_lecture) : ce que SQLite garantit, et sur quoi elle compte.
           SQLITE_OPEN_READONLY ne crée pas un fichier absent ; une écriture y échoue (SQLITE_READONLY), dans une
           transaction comme dehors ; CREATE … IF NOT EXISTS d'un objet déjà là passe (la préparation des tables d'une
           base à jour ne change rien), d'un objet absent échoue (la base n'est pas à jour) ; BEGIN sans IMMEDIATE lit ;
           aucun journal ne naît à côté */
        const char *f = "_essai_lecture.db";
        remove(f);
        sqlite3 *c = NULL;
        V(sqlite3_open_v2(f, &c, SQLITE_OPEN_READONLY, NULL) != SQLITE_OK, "lecture seule : un fichier absent ne s'ouvre pas");
        sqlite3_close(c);
        FILE *h = fopen(f, "rb");
        V(h == NULL, "lecture seule : le fichier absent n'est pas créé");
        if (h) fclose(h);
        sqlite3_open(f, &c);
        executer(c, "CREATE TABLE t (a TEXT); CREATE INDEX i ON t (a); INSERT INTO t VALUES ('x');");
        sqlite3_close(c);
        V(sqlite3_open_v2(f, &c, SQLITE_OPEN_READONLY, NULL) == SQLITE_OK, "lecture seule : ouverte");
        V(executer(c, "INSERT INTO t VALUES ('y');") == SQLITE_READONLY, "lecture seule : une insertion échoue");
        V(executer(c, "BEGIN;") == SQLITE_OK, "lecture seule : BEGIN");
        V(egal(lire(c, "SELECT count(*) FROM t"), "1"), "lecture seule : on lit");
        V(executer(c, "UPDATE t SET a = 'z';") == SQLITE_READONLY, "lecture seule : une modification échoue dans la transaction");
        V(executer(c, "SAVEPOINT p; RELEASE p;") == SQLITE_OK, "lecture seule : les points de reprise d'« Essayer »");
        V(executer(c, "COMMIT;") == SQLITE_OK, "lecture seule : COMMIT d'une lecture");
        V(executer(c, "CREATE INDEX IF NOT EXISTS i ON t (a); CREATE TABLE IF NOT EXISTS t (a TEXT);") == SQLITE_OK,
          "lecture seule : CREATE … IF NOT EXISTS d'un objet présent ne change rien et passe");
        V(executer(c, "CREATE TABLE IF NOT EXISTS u (b TEXT);") == SQLITE_READONLY,
          "lecture seule : une table nouvelle échoue");
        V(executer(c, "ALTER TABLE t ADD COLUMN b TEXT;") == SQLITE_READONLY, "lecture seule : un champ nouveau échoue");
        V(executer(c, "PRAGMA user_version = 9;") == SQLITE_READONLY, "lecture seule : le format ne s'écrit pas");
        sqlite3_close(c);
        h = fopen("_essai_lecture.db-journal", "rb");
        V(h == NULL, "lecture seule : aucun journal à côté");
        if (h) fclose(h);
        remove(f);
    }

    sqlite3 *b = NULL;
    V(sqlite3_open(":memory:", &b) == SQLITE_OK, "ouverture d'une base en mémoire");
    V(egal(lire(b, "PRAGMA foreign_keys"), "1"), "clés étrangères actives par défaut");

    V(executer(b, "CREATE TABLE client (id INTEGER PRIMARY KEY, nom TEXT NOT NULL, solde TEXT NOT NULL);"
                  "CREATE TABLE facture (id INTEGER PRIMARY KEY, client INTEGER NOT NULL REFERENCES client(id));")
      == SQLITE_OK, "création des tables");
    /* Un décimal se range en texte : aucune perte, contrairement à un REAL binaire. */
    V(executer(b, "INSERT INTO client VALUES (1, 'Thérèse Müller', '0.1000000000000000000000000001');") == SQLITE_OK,
      "insertion");
    V(egal(lire(b, "SELECT solde FROM client WHERE id = 1"), "0.1000000000000000000000000001"), "décimal exact");
    V(egal(lire(b, "SELECT nom FROM client WHERE id = 1"), "Thérèse Müller"), "texte UTF-8");
    V(egal(lire(b, "SELECT length(nom) FROM client WHERE id = 1"), "14"), "longueur en caractères");

    /* Clé étrangère refusée. */
    V(executer(b, "INSERT INTO facture VALUES (1, 99);") == SQLITE_CONSTRAINT, "lien vers un client inexistant refusé");

    /* Transaction annulée : rien ne reste. */
    V(executer(b, "BEGIN; INSERT INTO client VALUES (2, 'Bo', '5'); ROLLBACK;") == SQLITE_OK, "transaction annulée");
    V(egal(lire(b, "SELECT count(*) FROM client"), "1"), "l'annulation efface l'insertion");

    /* Guillemets doubles pour les chaînes refusés (SQLITE_DQS=0). */
    V(executer(b, "SELECT \"pas une colonne\" FROM client;") != SQLITE_OK, "guillemets doubles réservés aux noms");

    V(sqlite3_close(b) == SQLITE_OK, "fermeture");
    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
