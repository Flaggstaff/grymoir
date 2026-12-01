// Essai du client IMAP de l'atelier (grammaire 3.65, § 25.3), contre tests/faux_imap.py, lancé par tests/releve.
// test_releve port sortie : la boîte listée, deux messages lus, un absent, une boîte changée ; puis ce que le serveur a reçu.
// test_releve port sortie refus_login : un compte refusé, avec la réponse du serveur.
#include <QCoreApplication>
#include <QFile>
#include <cstdio>

#include "releve.h"

static int echecs = 0, total = 0;

static void verifier(bool ok, const char *quoi) {
    total++;
    if (!ok) {
        echecs++;
        std::fprintf(stderr, "ÉCHEC : %s\n", quoi);
    }
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc < 3) return 2;
    const QString port = QString::fromUtf8(argv[1]);
    const QString sortie = QString::fromUtf8(argv[2]);
    qputenv("GRYM_ESSAI_IMAP", ("imap.exemple.ch=127.0.0.1:" + port).toUtf8());
    QString erreur;
    qint64 validite = 0;
    QList<qint64> uids;
    if (argc > 3) {   // un compte refusé
        const bool ok = grym_relever("imap.exemple.ch", "cabinet@exemple.ch", "faux", &validite, &uids, &erreur);
        std::printf("%s\n", erreur.toUtf8().constData());
        verifier(!ok, "le refus est signalé");
        verifier(erreur.contains("Le compte ou la clé de courriel est refusé : le serveur a répondu NO"), "la réponse NO est dans le motif");
    } else {
        // 1. la boîte : son UIDVALIDITY et ses UID
        bool ok = grym_relever("imap.exemple.ch", "cabinet@exemple.ch", "clé \"àé\"\\", &validite, &uids, &erreur);
        verifier(ok, "la boîte se liste");
        if (!ok) std::fprintf(stderr, "  motif : %s\n", erreur.toUtf8().constData());
        verifier(validite == 1234, "son UIDVALIDITY");
        verifier(uids == QList<qint64>({3, 7}), "ses UID");
        // 2. deux messages, octet pour octet, le littéral lu en entier
        QByteArray octets;
        ok = grym_relever_message("imap.exemple.ch", "cabinet@exemple.ch", "k", 1234, 3, &octets, &erreur);
        verifier(ok && octets == QByteArray("From: Ana <ana@exemple.ch>\r\nSubject: Bonjour\r\nMessage-ID: <m3@exemple.ch>\r\n\r\n"
                                            "Premier message.\r\n"), "le message 3, tel quel");
        if (!ok) std::fprintf(stderr, "  motif : %s\n", erreur.toUtf8().constData());
        ok = grym_relever_message("imap.exemple.ch", "c", "k", 1234, 7, &octets, &erreur);
        verifier(ok && octets.contains(QByteArray("Je décale ma séance.\r\n.Ligne qui commence par un point.\r\n")),
                 "le message 7, en UTF-8, une ligne commençant par un point");
        // 3. un message qui n'est plus là
        ok = grym_relever_message("imap.exemple.ch", "c", "k", 1234, 99, &octets, &erreur);
        verifier(!ok && erreur.contains("Le courriel n° 99 n'est plus dans la boîte de réception"), "un message absent");
        // 4. une boîte refaite entre la liste et la lecture
        ok = grym_relever_message("imap.exemple.ch", "c", "k", 999, 3, &octets, &erreur);
        verifier(!ok && erreur.contains("La boîte de réception a changé (UIDVALIDITY 1234, pas 999)"), "une boîte refaite");
        // 5. un port impossible, un serveur vide
        ok = grym_relever("imap.exemple.ch:0", "c", "k", &validite, &uids, &erreur);
        verifier(!ok && erreur.contains("nombre de 1 à 65535"), "un port impossible est refusé");
        ok = grym_relever(" ", "c", "k", &validite, &uids, &erreur);
        verifier(!ok && erreur.contains("Le serveur de courriel est vide"), "un serveur vide est refusé");
        QFile f(sortie);
        verifier(f.open(QIODevice::ReadOnly), "le faux serveur a écrit ce qu'il a reçu");
        const QByteArray recu = f.readAll();
        verifier(recu.contains("LOGIN \"cabinet@exemple.ch\" \"clé \"àé\"\\\""), "un mot de passe accentué en littéral, tel quel");
        verifier(recu.contains("EXAMINE INBOX") && !recu.contains("SELECT"), "la boîte ouverte en lecture seule");
        verifier(recu.contains("UID FETCH 3 (UID BODY.PEEK[])") && !recu.contains("STORE"),
                 "les messages lus sans être marqués");
        verifier(!recu.contains("EXPUNGE") && !recu.contains("COPY") && !recu.contains("MOVE"), "rien n'est déplacé ni effacé");
        verifier(recu.contains("LOGOUT"), "la session se ferme");
    }
    std::printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? 1 : 0;
}
