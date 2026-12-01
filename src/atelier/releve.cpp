// La relève d'une messagerie (grammaire 3.65, § 25.3) : IMAP (RFC 9051, compatible RFC 3501) sur TLS implicite, port 993
// par défaut, LOGIN (les chaînes en littéraux dès qu'elles sortent de l'ASCII simple, RFC 9051 § 4.3). La boîte de réception
// s'ouvre par EXAMINE, en lecture seule ; les messages se lisent par « UID FETCH n (UID BODY.PEEK[]) », qui ne pose pas le
// drapeau \Seen. Aucune commande qui change la boîte (STORE, COPY, MOVE, EXPUNGE) n'est jamais envoyée. Chaque attente :
// 15 secondes au plus ; rien n'est réessayé ici : le veilleur reprend à la relève suivante.
#include "releve.h"

#include <QSslSocket>

namespace {

constexpr int ATTENTE = 15000;
constexpr qint64 TAILLE_MAX = 100LL * 1024 * 1024;   // un message de plus de 100 Mo n'est pas lu

// Une session : la socket, le numéro de la prochaine commande, et ce qui a été lu sans être encore consommé.
struct Session {
    QSslSocket s;
    int numero = 0;
    QByteArray tampon;
};

bool remplir(Session &x, QString *erreur) {
    if (x.s.bytesAvailable() == 0 && !x.s.waitForReadyRead(ATTENTE)) {
        *erreur = QStringLiteral("Le serveur de courriel n'a pas répondu en 15 secondes.");
        return false;
    }
    x.tampon += x.s.readAll();
    return true;
}

// Une ligne de réponse, sans sa fin de ligne ; un littéral « {n} » en fin de ligne est lu en entier dans *litteral, et la
// ligne continue après lui (« … BODY[] {42}<octets> FLAGS (…)) »).
bool ligne(Session &x, QByteArray *l, QByteArray *litteral, QString *erreur) {
    l->clear();
    if (litteral) litteral->clear();
    for (;;) {
        qsizetype fin;
        while ((fin = x.tampon.indexOf("\r\n")) < 0)
            if (!remplir(x, erreur)) return false;
        QByteArray morceau = x.tampon.left(fin);
        x.tampon.remove(0, fin + 2);
        *l += morceau;
        if (!morceau.endsWith('}')) return true;
        const qsizetype ouvre = morceau.lastIndexOf('{');
        bool ok = false;
        const qint64 n = ouvre >= 0 ? morceau.mid(ouvre + 1, morceau.size() - ouvre - 2).toLongLong(&ok) : -1;
        if (!ok || n < 0) return true;
        if (n > TAILLE_MAX) {
            *erreur = QStringLiteral("Le courriel dépasse 100 Mo : il n'est pas lu.");
            return false;
        }
        while (x.tampon.size() < n)
            if (!remplir(x, erreur)) return false;
        if (litteral) *litteral += x.tampon.left(n);
        x.tampon.remove(0, n);
    }
}

bool ecrire(Session &x, const QByteArray &octets, QString *erreur) {
    x.s.write(octets);
    while (x.s.bytesToWrite() > 0)
        if (!x.s.waitForBytesWritten(ATTENTE)) {
            *erreur = QStringLiteral("Le serveur de courriel ne reçoit plus : %1").arg(x.s.errorString());
            return false;
        }
    return true;
}

// Une chaîne IMAP : entre guillemets si elle est de l'ASCII simple, sans « " » ni « \ » ; sinon un littéral, que le serveur
// accepte par « + » avant qu'on l'envoie. Rend les morceaux à envoyer, chacun attendant la continuation avant le suivant.
QByteArray chaine(const QString &t, QList<QByteArray> *suite) {
    const QByteArray u = t.toUtf8();
    bool simple = true;
    for (const char c : u)
        if (static_cast<unsigned char>(c) < 0x20 || static_cast<unsigned char>(c) > 0x7E || c == '"' || c == '\\') simple = false;
    if (simple) return '"' + u + '"';
    suite->append(u);
    return '{' + QByteArray::number(u.size()) + '}';
}

// Une commande, ses lignes non étiquetées dans *reponses (et le littéral de chacune dans *litteraux), jusqu'à la réponse
// étiquetée : true si elle est OK, sinon *erreur avec ce que le serveur a dit ; quoi : l'étape, pour le message.
bool commander(Session &x, const QByteArray &commande, const QList<QByteArray> &litteraux_envoyes, const QString &quoi,
               QList<QByteArray> *reponses, QList<QByteArray> *litteraux, QString *erreur) {
    const QByteArray tag = 'g' + QByteArray::number(++x.numero);
    // un littéral coupe la commande : chaque morceau attend « + » du serveur
    QList<QByteArray> morceaux;
    {
        QByteArray reste = commande;
        for (qsizetype k = 0; k < litteraux_envoyes.size(); k++) {
            const QByteArray marque = '{' + QByteArray::number(litteraux_envoyes[k].size()) + '}';
            const qsizetype i = reste.indexOf(marque);
            morceaux.append(reste.left(i + marque.size()));
            reste = litteraux_envoyes[k] + reste.mid(i + marque.size());
        }
        morceaux.append(reste);
    }
    for (qsizetype k = 0; k < morceaux.size(); k++) {
        const QByteArray envoi = (k == 0 ? tag + ' ' : QByteArray()) + morceaux[k] + "\r\n";
        if (!ecrire(x, envoi, erreur)) return false;
        if (k + 1 < morceaux.size()) {   // la continuation
            QByteArray l;
            if (!ligne(x, &l, nullptr, erreur)) return false;
            if (!l.startsWith('+')) {
                *erreur = QStringLiteral("%1 : le serveur a répondu %2").arg(quoi, QString::fromUtf8(l.mid(l.indexOf(' ') + 1)));
                return false;
            }
        }
    }
    for (;;) {
        QByteArray l, lit;
        if (!ligne(x, &l, &lit, erreur)) return false;
        if (l.startsWith("* ")) {
            if (reponses) reponses->append(l.mid(2));
            if (litteraux) litteraux->append(lit);
            continue;
        }
        if (l.startsWith(tag + ' ')) {
            const QByteArray r = l.mid(tag.size() + 1);
            if (r.startsWith("OK")) return true;
            *erreur = QStringLiteral("%1 : le serveur a répondu %2").arg(quoi, QString::fromUtf8(r));
            return false;
        }
        // une autre ligne (« + », une étiquette inconnue) : ignorée
    }
}

// Joindre le serveur, s'identifier, ouvrir la boîte de réception en lecture seule ; *validite : son UIDVALIDITY.
bool ouvrir(Session &x, const QString &serveur, const QString &compte, const QString &cle, qint64 *validite, QString *erreur) {
    QString hote = serveur.trimmed();
    quint16 port = 993;
    if (const qsizetype deux = hote.lastIndexOf(QLatin1Char(':')); deux > 0) {
        bool ok = false;
        const uint p = hote.mid(deux + 1).toUInt(&ok);
        if (!ok || p == 0 || p > 65535) {
            *erreur = QStringLiteral("Le port du serveur de courriel est un nombre de 1 à 65535 : « %1 ».").arg(serveur);
            return false;
        }
        port = static_cast<quint16>(p);
        hote = hote.left(deux);
    }
    if (hote.isEmpty()) {
        *erreur = QStringLiteral("Le serveur de courriel est vide.");
        return false;
    }
    // pour les essais seulement : « imap.exemple.ch=127.0.0.1:2993 » relève un faux serveur local, dont le certificat fait
    // maison est accepté ; la cible ne peut être que cette machine elle-même, comme pour l'envoi (§ 22.27)
    bool essai = false;
    const QString redirection = qEnvironmentVariable("GRYM_ESSAI_IMAP");
    if (const qsizetype egal = redirection.indexOf(QLatin1Char('=')); egal > 0 && redirection.left(egal) == hote) {
        const QString cible = redirection.mid(egal + 1);
        const qsizetype deux = cible.lastIndexOf(QLatin1Char(':'));
        if (deux > 0 && (cible.left(deux) == QLatin1String("127.0.0.1") || cible.left(deux) == QLatin1String("localhost"))) {
            hote = cible.left(deux);
            port = static_cast<quint16>(cible.mid(deux + 1).toUInt());
            essai = true;
        }
    }
    if (!QSslSocket::supportsSsl()) {
        *erreur = QStringLiteral("Le chiffrement TLS n'est pas disponible sur cet ordinateur : la messagerie ne se relève pas.");
        return false;
    }
    if (essai) x.s.setPeerVerifyMode(QSslSocket::VerifyNone);
    x.s.connectToHostEncrypted(hote, port);
    if (!x.s.waitForEncrypted(ATTENTE)) {
        *erreur = QStringLiteral("Le serveur de courriel « %1 » ne se joint pas en TLS sur le port %2 : %3")
                      .arg(hote).arg(port).arg(x.s.errorString());
        return false;
    }
    QByteArray accueil;
    if (!ligne(x, &accueil, nullptr, erreur)) return false;
    if (!accueil.startsWith("* OK") && !accueil.startsWith("* PREAUTH")) {
        *erreur = QStringLiteral("Accueil du serveur de courriel : %1").arg(QString::fromUtf8(accueil));
        return false;
    }
    QList<QByteArray> lits;
    const QByteArray login = "LOGIN " + chaine(compte, &lits) + ' ' + chaine(cle, &lits);
    if (!commander(x, login, lits, QStringLiteral("Le compte ou la clé de courriel est refusé"), nullptr, nullptr, erreur))
        return false;
    QList<QByteArray> reponses;
    if (!commander(x, "EXAMINE INBOX", {}, QStringLiteral("La boîte de réception ne s'ouvre pas"), &reponses, nullptr, erreur))
        return false;
    *validite = -1;
    for (const QByteArray &r : reponses) {
        const qsizetype i = r.indexOf("[UIDVALIDITY ");
        if (i < 0) continue;
        const qsizetype f = r.indexOf(']', i);
        bool ok = false;
        const qint64 v = r.mid(i + 13, f - i - 13).toLongLong(&ok);
        if (ok) *validite = v;
    }
    if (*validite <= 0) {
        *erreur = QStringLiteral("Le serveur de courriel ne donne pas l'UIDVALIDITY de la boîte de réception : il ne se relève pas.");
        return false;
    }
    return true;
}

void fermer(Session &x) {
    QString ignore;
    commander(x, "LOGOUT", {}, QString(), nullptr, nullptr, &ignore);   // tout est lu : un adieu manqué n'y change rien
    x.s.disconnectFromHost();
}

}  // namespace

bool grym_relever(const QString &serveur, const QString &compte, const QString &cle, qint64 *uidvalidite, QList<qint64> *uids,
                  QString *erreur) {
    uids->clear();
    Session x;
    if (!ouvrir(x, serveur, compte, cle, uidvalidite, erreur)) return false;
    QList<QByteArray> reponses;
    if (!commander(x, "UID SEARCH ALL", {}, QStringLiteral("La boîte de réception ne se liste pas"), &reponses, nullptr, erreur))
        return false;
    for (const QByteArray &r : reponses) {
        if (!r.startsWith("SEARCH")) continue;
        for (const QByteArray &m : r.mid(6).simplified().split(' ')) {
            bool ok = false;
            const qint64 u = m.toLongLong(&ok);
            if (ok && u > 0) uids->append(u);
        }
    }
    fermer(x);
    return true;
}

bool grym_relever_message(const QString &serveur, const QString &compte, const QString &cle, qint64 uidvalidite, qint64 uid,
                          QByteArray *octets, QString *erreur) {
    octets->clear();
    Session x;
    qint64 validite = 0;
    if (!ouvrir(x, serveur, compte, cle, &validite, erreur)) return false;
    if (validite != uidvalidite) {
        *erreur = QStringLiteral("La boîte de réception a changé (UIDVALIDITY %1, pas %2) : la relève suivante la reprendra.")
                      .arg(validite).arg(uidvalidite);
        fermer(x);
        return false;
    }
    QList<QByteArray> reponses, litteraux;
    if (!commander(x, "UID FETCH " + QByteArray::number(uid) + " (UID BODY.PEEK[])", {},
                   QStringLiteral("Le courriel ne se lit pas"), &reponses, &litteraux, erreur))
        return false;
    bool trouve = false;
    for (qsizetype k = 0; k < reponses.size() && !trouve; k++) {
        const QByteArray &r = reponses[k];
        if (!r.contains(" FETCH (") || !r.contains("BODY[]")) continue;
        const qsizetype i = r.indexOf("UID ");
        if (i < 0 || r.mid(i + 4).split(' ').value(0).split(')').value(0).toLongLong() != uid) continue;
        *octets = litteraux.value(k);
        trouve = true;
    }
    fermer(x);
    if (!trouve) {
        *erreur = QStringLiteral("Le courriel n° %1 n'est plus dans la boîte de réception.").arg(uid);
        return false;
    }
    return true;
}
