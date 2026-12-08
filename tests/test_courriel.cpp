// Essai du client SMTP de l'atelier (grammaire, § 22.27), contre tests/faux_smtp.py, lancé par tests/courriel.
// test_courriel port sortie : trois courriels, au faux serveur en mode « ok » ; le script vérifie aussi les refus.
// test_courriel port sortie refus_auth|refus_rcpt : un courriel, qui doit être refusé avec la réponse du serveur.
// test_courriel port sortie langue : un programme GrymoiR envoie deux courriels par la machine et ce client, l'un dans une
// portée « , en allemand », l'autre sans (grammaire 3.158, § 26.6) ; le faux serveur les reçoit dans cet ordre.
// test_courriel port sortie gabarit : le texte suivant d'un courriel traduit d'un seul tenant (grammaire 3.163).
#include <QCoreApplication>
#include <QFile>
#include <cstdio>
#include <cstring>

#include "courriel.h"

extern "C" {
#include "compilateur.h"
#include "vm.h"
}

static int echecs = 0, total = 0;

static void verifier(bool ok, const char *quoi) {
    total++;
    if (!ok) {
        echecs++;
        std::fprintf(stderr, "ÉCHEC : %s\n", quoi);
    }
}

// L'interface « courriel » de la machine, comme celle de l'atelier (execution.cpp, iface_courriel) : ce client SMTP.
static int envoyer(void *contexte, const char *serveur, const char *compte, const char *cle, const char *de, const char *a,
                   const char *objet, const char *texte, char **erreur) {
    (void)contexte;
    QString e;
    if (grym_courriel(QString::fromUtf8(serveur), QString::fromUtf8(compte), QString::fromUtf8(cle), QString::fromUtf8(de),
                      QString::fromUtf8(a), QString::fromUtf8(objet), QString::fromUtf8(texte), &e))
        return 1;
    *erreur = grym_dupliquer(e.toUtf8().constData());
    return 0;
}

// Le corps du n-ième courriel reçu (0, 1…) : le base64 après la ligne vide de son message, décodé.
static QByteArray corps_recu(const QByteArray &recu, int n) {
    QList<QByteArray> messages;   // chaque connexion finit par « ===== » (le base64 peut finir par « = »)
    for (qsizetype debut = 0, fin; (fin = recu.indexOf("\n=====\n", debut)) >= 0; debut = fin + 7)
        if (recu.mid(debut, fin - debut).contains("DATA:")) messages.append(recu.mid(debut, fin - debut));
    if (n >= messages.size()) return QByteArray();
    const QByteArray &m = messages[n];
    const qsizetype d = m.indexOf("\n\n");
    return d < 0 ? QByteArray() : QByteArray::fromBase64(m.mid(d + 2).replace("\n", ""));
}

static int essai_langue(const QString &sortie) {
    const char *src =
        "La base est chiffrée.\nL'application parle français et allemand.\n"
        "Une messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n"
        "    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
        "La m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n"
        "    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « cabinet@exemple.ch ».\n"
        "    La clé de courriel vaut « s3cret ».\n"
        "Envoyer un courriel à « ana@exemple.ch », avec l'objet « Rappel », depuis m, et le texte « Montant : » suivi de 1234,50 "
        "suivi de « / » suivi de (16.10.2026 en toutes lettres), en allemand.\n"
        "Envoyer un courriel à « ana@exemple.ch », avec l'objet « Rappel », depuis m, et le texte « Montant : » suivi de 1234,50 "
        "suivi de « / » suivi de (16.10.2026 en toutes lettres).\n"
        "Passer l'application en allemand.\n"
        "Envoyer un courriel à « ana@exemple.ch », avec l'objet « Rappel », depuis m, et le texte « Montant : » suivi de 1234,50 "
        "suivi de « / » suivi de (16.10.2026 en toutes lettres).\n";
    const QByteArray base = (sortie + ".grymd").toUtf8();
    Portee *portee = portee_creer();
    Machine *m = machine_creer();
    Interface i;
    std::memset(&i, 0, sizeof i);
    i.courriel = envoyer;
    machine_interface(m, &i);
    machine_base(m, base.constData());
    machine_mot_de_passe_base(m, "essai-essai");
    Programme p;
    Diagnostic d;
    bool ok = analyser(src, std::strlen(src), portee, 0, &p, &d);
    if (ok) {
        Module *b = compiler(&p, &d);
        Chaine s = {nullptr, 0, 0};
        ok = b && machine_executer(m, b, &s, &d);
        if (b) module_detruire(b);
        std::free(s.d);
        programme_liberer(&p);
    }
    if (!ok) std::fprintf(stderr, "  le programme échoue : %d:%d %s\n", d.ligne, d.colonne, d.message ? d.message : "");
    verifier(ok, "le programme envoie ses trois courriels");
    machine_detruire(m);
    portee_detruire(portee);
    QFile::remove(QString::fromUtf8(base));
    QFile f(sortie);
    verifier(f.open(QIODevice::ReadOnly), "le faux serveur a écrit ce qu'il a reçu");
    const QByteArray recu = f.readAll();
    const QByteArray allemand = corps_recu(recu, 0), francais = corps_recu(recu, 1), session = corps_recu(recu, 2);
    verifier(allemand == QByteArray("Montant :1'234.50/Freitag, 16. Oktober 2026"),
             "dans la portée allemande : le nombre et la date en toutes lettres en allemand");
    verifier(francais == QByteArray("Montant :1'234,50/vendredi 16 octobre 2026"), "sans portée : en français, comme avant");
    verifier(session == QByteArray("Montant :1'234,50/vendredi 16 octobre 2026"),
             "sans portée, en session allemande : la date en français (un courriel n'est pas un texte montré)");
    if (allemand.isEmpty() || francais.isEmpty() || session.isEmpty() || echecs)
        std::fprintf(stderr, "  reçus : « %s » ; « %s » ; « %s »\n", allemand.constData(), francais.constData(),
                     session.constData());
    std::printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? 1 : 0;
}

// 3.163 : le texte suivant d'un courriel, traduit d'un seul tenant (un gabarit) dans la langue du destinataire ; l'objet par
// « la traduction de » ; le même courriel sans portée, en français.
static int essai_gabarit(const QString &sortie) {
    const char *src =
        "La base est chiffrée.\nL'application parle français et allemand.\n"
        "En allemand, « Rappel {1} » se dit « Mahnung {1} ».\n"
        "En allemand, « Bonjour {1}, vous devez {2} francs. » se dit « {1}, Sie schulden {2} Franken. Guten Tag! ».\n"
        "Une messagerie, conservée, a :\n    une adresse de courriel (texte),\n    un serveur de courriel (texte),\n"
        "    un compte de courriel (texte),\n    une clé de courriel (secret).\n"
        "Un patient, conservé, a : un prénom (texte), une langue (texte).\n"
        "La m vaut une nouvelle messagerie :\n    L'adresse de courriel vaut « cabinet@exemple.ch ».\n"
        "    Le serveur de courriel vaut « mail.exemple.ch ».\n    Le compte de courriel vaut « cabinet@exemple.ch ».\n"
        "    La clé de courriel vaut « s3cret ».\n"
        "Le p vaut un nouveau patient :\n    Le prénom vaut « Ana ».\n    La langue vaut « allemand ».\n"
        "Envoyer un courriel à « ana@exemple.ch », avec l'objet la traduction de « Rappel {1} » avec 3, depuis m, "
        "dans la langue du p, et le texte suivant :\n    Bonjour {prénom du p}, vous devez {1234,5} francs.\n"
        "Envoyer un courriel à « ana@exemple.ch », avec l'objet la traduction de « Rappel {1} » avec 3, depuis m, "
        "et le texte suivant :\n    Bonjour {prénom du p}, vous devez {1234,5} francs.\n";
    const QByteArray base = (sortie + ".grymd").toUtf8();
    Portee *portee = portee_creer();
    Machine *m = machine_creer();
    Interface i;
    std::memset(&i, 0, sizeof i);
    i.courriel = envoyer;
    machine_interface(m, &i);
    machine_base(m, base.constData());
    machine_mot_de_passe_base(m, "essai-essai");
    Programme p;
    Diagnostic d;
    bool ok = analyser(src, std::strlen(src), portee, 0, &p, &d);
    if (ok) {
        Module *b = compiler(&p, &d);
        Chaine s = {nullptr, 0, 0};
        ok = b && machine_executer(m, b, &s, &d);
        if (b) module_detruire(b);
        std::free(s.d);
        programme_liberer(&p);
    }
    if (!ok) std::fprintf(stderr, "  le programme échoue : %d:%d %s\n", d.ligne, d.colonne, d.message ? d.message : "");
    verifier(ok, "le programme envoie ses deux courriels");
    machine_detruire(m);
    portee_detruire(portee);
    QFile::remove(QString::fromUtf8(base));
    QFile f(sortie);
    verifier(f.open(QIODevice::ReadOnly), "le faux serveur a écrit ce qu'il a reçu");
    const QByteArray recu = f.readAll();
    const QByteArray allemand = corps_recu(recu, 0), francais = corps_recu(recu, 1);
    verifier(allemand == QByteArray("Ana, Sie schulden 1'234.5 Franken. Guten Tag!"),
             "dans la portée allemande : le texte suivant traduit d'un seul tenant, ses trous déplacés, le nombre en allemand");
    verifier(francais == QByteArray("Bonjour Ana, vous devez 1'234,5 francs."), "sans portée : le français, comme avant");
    verifier(recu.contains("Mahnung 3") && recu.contains("Rappel 3"), "l'objet par « la traduction de » : allemand, puis français");
    if (allemand.isEmpty() || francais.isEmpty() || echecs)
        std::fprintf(stderr, "  reçus : « %s » ; « %s »\n", allemand.constData(), francais.constData());
    std::printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? 1 : 0;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc < 3) return 2;
    const QString port = QString::fromUtf8(argv[1]);
    const QString sortie = QString::fromUtf8(argv[2]);
    qputenv("GRYM_ESSAI_SMTP", ("mail.exemple.ch=127.0.0.1:" + port).toUtf8());
    QString erreur;
    if (argc > 3 && QByteArray(argv[3]) == "langue") return essai_langue(sortie);   // 3.158
    if (argc > 3 && QByteArray(argv[3]) == "gabarit") return essai_gabarit(sortie);   // 3.163
    if (argc > 3) {   // un refus attendu
        const bool ok = grym_courriel("mail.exemple.ch", "cabinet@exemple.ch", "s3cret", "cabinet@exemple.ch",
                                      "ana@exemple.ch", "Objet", "Texte", &erreur);
        const QByteArray e = erreur.toUtf8();
        std::printf("%s\n", e.constData());
        verifier(!ok, "le refus est signalé");
        if (QByteArray(argv[3]) == "refus_auth") verifier(e.contains("Le compte ou la clé de courriel est refusé : le serveur "
                                                                      "a répondu 535"), "la réponse 535 est dans le motif");
        else verifier(e.contains("Le destinataire est refusé : le serveur a répondu 550"), "la réponse 550 est dans le motif");
    } else {
        // 1. un courriel accentué, sur plusieurs lignes, avec une ligne qui commence par un point
        bool ok = grym_courriel("mail.exemple.ch", "cabinet@exemple.ch", "clé àé", "cabinet@exemple.ch", "ana@exemple.ch",
                                "Votre séance", "Bonjour Ana,\n\nVotre séance est confirmée.\n.Point en tête.", &erreur);
        verifier(ok, "le courriel part");
        if (!ok) std::fprintf(stderr, "  motif : %s\n", erreur.toUtf8().constData());
        // 2. un objet tout ASCII, écrit tel quel
        ok = grym_courriel("mail.exemple.ch:999", "c", "k", "c@exemple.ch", "b@exemple.ch", "Rappel", "x", &erreur);
        verifier(ok, "le port écrit dans le serveur est remplacé par la redirection d'essai");
        // 3. la redirection d'essai ne vise que cette machine : un autre serveur n'est jamais redirigé
        ok = grym_courriel("autre.exemple.invalid", "c", "k", "c@exemple.ch", "b@exemple.ch", "x", "x", &erreur);
        verifier(!ok && erreur.contains("ne se joint pas en TLS"), "un serveur introuvable est signalé");
        // 4. un port impossible
        ok = grym_courriel("mail.exemple.ch:99999", "c", "k", "c@exemple.ch", "b@exemple.ch", "x", "x", &erreur);
        verifier(!ok && erreur.contains("nombre de 1 à 65535"), "un port impossible est refusé");
        QFile f(sortie);
        verifier(f.open(QIODevice::ReadOnly), "le faux serveur a écrit ce qu'il a reçu");
        const QByteArray recu = f.readAll();
        const QList<QByteArray> envois = recu.split('=');
        verifier(recu.contains("AUTH:|cabinet@exemple.ch|clé àé"), "l'identité est envoyée en AUTH PLAIN, en UTF-8");
        verifier(recu.contains("FROM:<cabinet@exemple.ch>") && recu.contains("TO:<ana@exemple.ch>"),
                 "l'expéditeur et le destinataire");
        verifier(recu.contains("Subject: =?UTF-8?B?" + QByteArray("Votre séance").toBase64() + "?="),
                 "un objet accentué en mot encodé");
        verifier(recu.contains("Subject: Rappel\n"), "un objet ASCII tel quel");
        verifier(recu.contains("Content-Type: text/plain; charset=UTF-8") && recu.contains("Content-Transfer-Encoding: base64"),
                 "le type du message");
        // le corps : les lignes base64 après la ligne vide du premier message
        const qsizetype d = recu.indexOf("\n\n");
        const qsizetype fin = recu.indexOf("\n=====", d);
        const QByteArray b64 = recu.mid(d + 2, fin - d - 2).replace("\n", "");
        verifier(QByteArray::fromBase64(b64) == QByteArray("Bonjour Ana,\r\n\r\nVotre séance est confirmée.\r\n.Point en tête."),
                 "le corps revient tel quel, en lignes CRLF");
        (void)envois;
    }
    std::printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? 1 : 0;
}
