#!/usr/bin/env python3
"""Faux serveur IMAP sur TLS implicite, pour tests/test_releve.cpp (grammaire 3.65, § 25.3).

faux_imap.py port certificat clé sortie mode [connexions]
mode : « ok », « refuse_login » (NO au LOGIN), « nouveau » (un troisième message, d'UID 8, arrivé ; l'objet « rate » à l'UID
9 aussi). Il sert le nombre de connexions demandé (1 par défaut), écrit dans
« sortie » chaque commande reçue (le mot de passe d'un LOGIN en clair, pour que l'essai le vérifie), puis s'arrête. La
boîte de réception a l'UIDVALIDITY 1234 et deux messages, d'UID 3 et 7. Il n'écoute que sur 127.0.0.1.
"""
import os
import re
import socket
import ssl
import sys

MESSAGES = {
    3: b"From: Ana <ana@exemple.ch>\r\nSubject: Bonjour\r\nMessage-ID: <m3@exemple.ch>\r\n\r\nPremier message.\r\n",
    7: ("From: =?UTF-8?Q?Ren=C3=A9e?= <renee@exemple.ch>\r\nSubject: =?UTF-8?Q?S=C3=A9ance?=\r\n"
        "Content-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: 8bit\r\n\r\n"
        "Je décale ma séance.\r\n.Ligne qui commence par un point.\r\n").encode("utf-8"),
}
UIDVALIDITY = 1234


NOUVEAUX = {
    8: ("From: =?UTF-8?Q?Ren=C3=A9e_Dupont?= <renee@exemple.ch>\r\nSubject: Rendez-vous\r\nDate: Mon, 15 Mar 2027 07:30:00 +0100\r\n"
        "Message-ID: <m8@exemple.ch>\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Transfer-Encoding: 8bit\r\n\r\n"
        "Je décale mon rendez-vous.\r\n").encode("utf-8"),
    9: b"From: x@exemple.ch\r\nSubject: rate\r\nDate: Mon, 15 Mar 2027 08:00:00 +0100\r\n\r\nUn bloc qui \xc3\xa9choue.\r\n",
}


def servir(conn, notes, mode):
    boite = dict(MESSAGES)
    if mode == "nouveau":
        boite.update(NOUVEAUX)
    f = conn.makefile("rwb")

    def dire(octets):
        f.write(octets if isinstance(octets, bytes) else octets.encode("utf-8"))
        f.flush()

    def ligne():
        """Une commande entière : les littéraux {n} lus, avec la continuation « + »."""
        tout = b""
        while True:
            l = f.readline()
            if not l:
                return None
            m = re.search(rb"\{(\d+)\}\r?\n$", l)
            if not m:
                return (tout + l).rstrip(b"\r\n")
            tout += l[:m.start()]
            dire("+ prêt\r\n")
            tout += b'"' + f.read(int(m.group(1))) + b'"'

    dire("* OK [CAPABILITY IMAP4rev1] faux.grymoir prêt\r\n")
    ouverte = False
    while True:
        l = ligne()
        if l is None:
            break
        texte = l.decode("utf-8", "replace")
        notes.append(texte)
        parties = texte.split(" ", 2)
        if len(parties) < 2:
            dire("* BAD vide\r\n")
            continue
        tag, cmd = parties[0], parties[1].upper()
        reste = parties[2] if len(parties) > 2 else ""
        if cmd == "CAPABILITY":
            dire("* CAPABILITY IMAP4rev1\r\n%s OK fait\r\n" % tag)
        elif cmd == "LOGIN":
            if mode == "refuse_login":
                dire("%s NO [AUTHENTICATIONFAILED] Identifiants refusés\r\n" % tag)
            else:
                dire("%s OK [CAPABILITY IMAP4rev1] Bienvenue\r\n" % tag)
        elif cmd == "EXAMINE":
            ouverte = True
            dire("* %d EXISTS\r\n* 0 RECENT\r\n* OK [UIDVALIDITY %d] UIDs valides\r\n* OK [UIDNEXT 10] Prochain\r\n"
                 "* FLAGS (\\Seen)\r\n%s OK [READ-ONLY] EXAMINE terminé\r\n" % (len(boite), UIDVALIDITY, tag))
        elif cmd == "UID" and ouverte and reste.upper().startswith("SEARCH"):
            dire("* SEARCH %s\r\n%s OK SEARCH terminé\r\n" % (" ".join(str(u) for u in sorted(boite)), tag))
        elif cmd == "UID" and ouverte and reste.upper().startswith("FETCH"):
            uid = int(reste.split()[1])
            if uid in boite:
                corps = boite[uid]
                rang = sorted(boite).index(uid) + 1
                dire(b"* %d FETCH (UID %d BODY[] {%d}\r\n" % (rang, uid, len(corps)) + corps + b" FLAGS (\\Seen))\r\n")
            dire("%s OK FETCH terminé\r\n" % tag)
        elif cmd == "LOGOUT":
            dire("* BYE Au revoir\r\n%s OK LOGOUT terminé\r\n" % tag)
            break
        else:
            dire("%s BAD Commande inconnue\r\n" % tag)
    conn.close()


def main():
    port, cert, cle, sortie, mode = sys.argv[1:6]
    connexions = int(sys.argv[6]) if len(sys.argv) > 6 else 1
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, cle)
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", int(port)))
    s.listen(5)
    print("prêt", flush=True)
    notes = []
    for _ in range(connexions):
        c, _ = s.accept()
        try:
            servir(ctx.wrap_socket(c, server_side=True), notes, mode)
        except (ssl.SSLError, OSError):
            pass
        notes.append("=====")
        with open(sortie + ".tmp", "w", encoding="utf-8") as o:   # remplacé d'un coup : l'essai ne lit jamais un fichier à moitié
            o.write("\n".join(notes) + "\n")
        os.replace(sortie + ".tmp", sortie)
    s.close()


if __name__ == "__main__":
    main()
