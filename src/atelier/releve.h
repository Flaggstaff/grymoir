// La relève d'une messagerie (grammaire 3.65, § 25.3) : IMAP (RFC 9051, compatible RFC 3501) sur TLS implicite, port 993
// par défaut. La boîte de réception s'ouvre en lecture seule (EXAMINE) et les messages se lisent par BODY.PEEK[] : rien n'est
// marqué lu, déplacé ni effacé.
#ifndef GRYM_RELEVE_H
#define GRYM_RELEVE_H

#include <QByteArray>
#include <QList>
#include <QString>

// L'UIDVALIDITY de la boîte de réception et les UID qu'elle contient. true, ou false et *erreur.
bool grym_relever(const QString &serveur, const QString &compte, const QString &cle, qint64 *uidvalidite, QList<qint64> *uids,
                  QString *erreur);

// Les octets d'un message, tels que le serveur les garde, s'il est encore là et que la boîte a toujours cette UIDVALIDITY.
bool grym_relever_message(const QString &serveur, const QString &compte, const QString &cle, qint64 uidvalidite, qint64 uid,
                          QByteArray *octets, QString *erreur);

#endif
