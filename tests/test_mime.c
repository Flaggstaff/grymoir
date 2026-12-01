/* Le courriel reçu, décodé (grammaire 3.65, § 25.3 ; plan docs/conceptions/2-recevoir-du-monde.md, étape 5) : un
 * message brut tel qu'un serveur IMAP le rend (RFC 5322, MIME : RFC 2045 à 2047, RFC 2231) devient l'expéditeur
 * annoncé, l'objet, le texte, la date, l'identifiant et les pièces jointes. Les instants attendus sont calculés par
 * email.utils de Python (30 novembre 2026), pas de tête. Sans réseau, sans base : du décodage seulement. */
#include "mime.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int total, echecs;

static void texte(int ligne, const char *obtenu, const char *attendu) {
    total++;
    if (!obtenu || strcmp(obtenu, attendu)) {
        echecs++;
        printf("ÉCHEC (ligne %d) : attendu « %s », obtenu « %s »\n", ligne, attendu, obtenu ? obtenu : "(rien)");
    }
}

static void entier(int ligne, long long obtenu, long long attendu) {
    total++;
    if (obtenu != attendu) {
        echecs++;
        printf("ÉCHEC (ligne %d) : attendu %lld, obtenu %lld\n", ligne, attendu, obtenu);
    }
}

static void octets(int ligne, const unsigned char *obtenu, size_t n, const char *attendu) {
    total++;
    if (!obtenu || n != strlen(attendu) || memcmp(obtenu, attendu, n)) {
        echecs++;
        printf("ÉCHEC (ligne %d) : attendu %zu octets « %s », obtenu %zu octets\n", ligne, strlen(attendu), attendu, n);
    }
}

#define TEXTE(o, a) texte(__LINE__, (o), (a))
#define ENTIER(o, a) entier(__LINE__, (o), (a))
#define OCTETS(o, n, a) octets(__LINE__, (o), (n), (a))

static int lire(const char *brut, MimeCourriel *c) {
    char *erreur = NULL;
    const int ok = mime_lire(brut, strlen(brut), c, &erreur);
    if (!ok) {
        printf("(mime_lire : %s)\n", erreur ? erreur : "?");
        free(erreur);
    }
    return ok;
}

int main(void) {
    MimeCourriel c;

    /* 1. Un message simple, en UTF-8 sur 8 bits, fins de ligne CRLF */
    ENTIER(lire("Return-Path: <anne@exemple.ch>\r\n"
                "From: \"Anne Dupont\" <anne@exemple.ch>\r\n"
                "To: cabinet@exemple.ch\r\n"
                "Subject: Annulation de jeudi\r\n"
                "Date: Mon, 30 Nov 2026 10:23:00 +0100\r\n"
                "Message-ID: <a1b2c3@exemple.ch>\r\n"
                "MIME-Version: 1.0\r\n"
                "Content-Type: text/plain; charset=utf-8\r\n"
                "Content-Transfer-Encoding: 8bit\r\n"
                "\r\n"
                "Bonjour,\r\n"
                "je ne pourrai pas venir à la séance de jeudi.\r\n"
                "Anne\r\n", &c), 1);
    TEXTE(c.expediteur, "anne@exemple.ch");
    TEXTE(c.nom_expediteur, "Anne Dupont");
    TEXTE(c.objet, "Annulation de jeudi");
    TEXTE(c.texte, "Bonjour,\nje ne pourrai pas venir à la séance de jeudi.\nAnne");
    TEXTE(c.identifiant, "a1b2c3@exemple.ch");
    ENTIER(c.a_date, 1);
    ENTIER(c.instant, 1796030580LL);
    ENTIER((long long)c.nb_pieces, 0);
    mime_liberer(&c);

    /* 2. Les mots encodés de l'objet et du nom (RFC 2047) : B et Q, UTF-8 et ISO-8859-1 ; deux mots encodés voisins se
     * joignent sans l'espace qui les sépare ; un en-tête plié se déplie ; fins de ligne LF seules ; une date d'un autre
     * fuseau */
    ENTIER(lire("From: =?ISO-8859-1?Q?Ren=E9e_B=E9guin?= <renee@exemple.ch>\n"
                "Subject: =?UTF-8?B?U8OpYW5jZSBhbm51bMOpZQ==?=\n"
                "  =?ISO-8859-1?Q?_pour_l'=E9t=E9?= suite\n"
                "Date: Tue, 1 Dec 2026 08:05:30 -0500\n"
                "\n"
                "Corps.\n", &c), 1);
    TEXTE(c.nom_expediteur, "Renée Béguin");
    TEXTE(c.objet, "Séance annulée pour l'été suite");
    TEXTE(c.texte, "Corps.");
    ENTIER(c.instant, 1796130330LL);
    TEXTE(c.identifiant, "");
    mime_liberer(&c);

    /* 3. Quoted-printable en ISO-8859-1 : coupures douces, « =3D », accents */
    ENTIER(lire("From: bob@exemple.ch\r\n"
                "Subject: Facture\r\n"
                "Date: 30 Nov 2026 23:59:59 GMT\r\n"
                "Content-Type: text/plain; charset=\"iso-8859-1\"\r\n"
                "Content-Transfer-Encoding: quoted-printable\r\n"
                "\r\n"
                "Le montant d=FB est de 120 CHF, r=E9gl=E9 par virement. Une ligne tr=\r\n"
                "=E8s longue, coup=E9e. 2 + 2 =3D 4.\r\n", &c), 1);
    TEXTE(c.expediteur, "bob@exemple.ch");
    TEXTE(c.nom_expediteur, "");
    TEXTE(c.texte, "Le montant dû est de 120 CHF, réglé par virement. Une ligne très longue, coupée. 2 + 2 = 4.");
    ENTIER(c.instant, 1796083199LL);
    mime_liberer(&c);

    /* 4. multipart/alternative : la partie texte l'emporte sur le HTML ; un commentaire après la date */
    ENTIER(lire("From: Cl\xc3\xa9ment <clement@exemple.ch>\r\n"
                "Subject: Rendez-vous\r\n"
                "Date: Sun, 29 Nov 2026 07:00:00 +0000 (UTC)\r\n"
                "Content-Type: multipart/alternative; boundary=\"=_frontiere_1\"\r\n"
                "\r\n"
                "Ceci est un message en plusieurs parties.\r\n"
                "--=_frontiere_1\r\n"
                "Content-Type: text/plain; charset=UTF-8\r\n"
                "Content-Transfer-Encoding: base64\r\n"
                "\r\n"
                "UmVuZGV6LXZvdXMgZGUgbHVuZGkgOiBkw6lwbGFjw6kgw6AgMTQgaC4=\r\n"
                "--=_frontiere_1\r\n"
                "Content-Type: text/html; charset=UTF-8\r\n"
                "\r\n"
                "<p>Rendez-vous <b>HTML</b></p>\r\n"
                "--=_frontiere_1--\r\n"
                "\r\n", &c), 1);
    TEXTE(c.nom_expediteur, "Clément");   /* de l'UTF-8 brut dans un en-tête : courant, toléré */
    TEXTE(c.texte, "Rendez-vous de lundi : déplacé à 14 h.");
    ENTIER(c.instant, 1795935600LL);
    mime_liberer(&c);

    /* 5. Du HTML seul : le texte sans balises, les blocs en lignes, les entités décodées, ni style ni script */
    ENTIER(lire("From: lettre@exemple.ch\r\n"
                "Subject: Nouvelles\r\n"
                "Content-Type: text/html; charset=utf-8\r\n"
                "\r\n"
                "<html><head><style>p { color: red; }</style><script>alert(1)</script></head>\r\n"
                "<body><p>Caf&eacute; &amp; th&#233;&nbsp;:</p><p>ligne&nbsp;2<br>ligne 3</p>\r\n"
                "<div>&lt;fin&gt; &#x2192; &quot;ok&quot; &inconnu;</div></body></html>\r\n", &c), 1);
    TEXTE(c.texte, "Café & thé\xc2\xa0:\nligne\xc2\xa0" "2\nligne 3\n<fin> \xe2\x86\x92 \"ok\" &inconnu;");
    ENTIER(c.a_date, 0);
    mime_liberer(&c);

    /* 6. multipart/mixed : une alternative imbriquée, deux pièces jointes ; le nom de l'une en RFC 2231 (UTF-8, coupé en
     * deux morceaux), de l'autre en mot encodé ; une partie « inline » avec un nom de fichier est une pièce aussi */
    ENTIER(lire("From: Anne <anne@exemple.ch>\r\n"
                "Subject: Pieces\r\n"
                "Content-Type: multipart/mixed; boundary=EXTERIEUR\r\n"
                "\r\n"
                "--EXTERIEUR\r\n"
                "Content-Type: multipart/alternative; boundary=INTERIEUR\r\n"
                "\r\n"
                "--INTERIEUR\r\n"
                "Content-Type: text/plain; charset=utf-8\r\n"
                "\r\n"
                "Voici les documents.\r\n"
                "--INTERIEUR\r\n"
                "Content-Type: text/html\r\n"
                "\r\n"
                "<p>Voici</p>\r\n"
                "--INTERIEUR--\r\n"
                "--EXTERIEUR\r\n"
                "Content-Type: application/pdf; name=\"x.pdf\"\r\n"
                "Content-Disposition: attachment;\r\n"
                " filename*0*=UTF-8''s%C3%A9ance%20du;\r\n"
                " filename*1*=%2030.pdf\r\n"
                "Content-Transfer-Encoding: base64\r\n"
                "\r\n"
                "JVBERi0x\r\n"
                "LjQgZXNzYWkK\r\n"
                "--EXTERIEUR\r\n"
                "Content-Type: text/plain; name=\"=?UTF-8?Q?r=C3=A9sum=C3=A9.txt?=\"\r\n"
                "Content-Disposition: inline; filename=\"=?UTF-8?Q?r=C3=A9sum=C3=A9.txt?=\"\r\n"
                "\r\n"
                "abc\r\n"
                "--EXTERIEUR--\r\n", &c), 1);
    TEXTE(c.texte, "Voici les documents.");
    ENTIER((long long)c.nb_pieces, 2);
    if (c.nb_pieces == 2) {
        TEXTE(c.pieces[0].nom, "séance du 30.pdf");
        TEXTE(c.pieces[0].type, "application/pdf");
        OCTETS(c.pieces[0].octets, c.pieces[0].taille, "%PDF-1.4 essai\n");
        TEXTE(c.pieces[1].nom, "résumé.txt");
        OCTETS(c.pieces[1].octets, c.pieces[1].taille, "abc");
    }
    mime_liberer(&c);

    /* 7. Windows-1252 (l'apostrophe typographique, l'euro) ; un jeu inconnu : les octets hors ASCII deviennent U+FFFD ;
     * de l'UTF-8 invalide aussi */
    ENTIER(lire("From: x@exemple.ch\r\nContent-Type: text/plain; charset=windows-1252\r\n"
                "Content-Transfer-Encoding: 8bit\r\n\r\nL\x92" "acompte : 50 \x80.\r\n", &c), 1);
    TEXTE(c.texte, "L\xe2\x80\x99" "acompte : 50 \xe2\x82\xac.");
    mime_liberer(&c);
    ENTIER(lire("From: x@exemple.ch\r\nContent-Type: text/plain; charset=koi8-r\r\n\r\nA\xc1Z\r\n", &c), 1);
    TEXTE(c.texte, "A\xef\xbf\xbdZ");
    mime_liberer(&c);
    ENTIER(lire("From: x@exemple.ch\r\nContent-Type: text/plain; charset=utf-8\r\n\r\nA\xc3Z\xff.\r\n", &c), 1);
    TEXTE(c.texte, "A\xef\xbf\xbdZ\xef\xbf\xbd.");
    mime_liberer(&c);

    /* 8. Ce que les messageries écrivent de travers : sans en-tête de type (texte en US-ASCII), une frontière jamais
     * fermée, un nom d'expéditeur sans guillemets, une adresse entre parenthèses, des majuscules dans le domaine */
    ENTIER(lire("From: Bob Martin <Bob.Martin@Exemple.CH>\r\nSubject: sans type\r\n\r\nTexte brut.\r\n", &c), 1);
    TEXTE(c.expediteur, "Bob.Martin@exemple.ch");   /* le domaine en minuscules, la partie locale telle quelle */
    TEXTE(c.nom_expediteur, "Bob Martin");
    TEXTE(c.texte, "Texte brut.");
    mime_liberer(&c);
    ENTIER(lire("From: carole@exemple.ch (Carole)\r\nContent-Type: multipart/mixed; boundary=B\r\n\r\n"
                "--B\r\nContent-Type: text/plain\r\n\r\nPartie sans fin.\r\n", &c), 1);
    TEXTE(c.expediteur, "carole@exemple.ch");
    TEXTE(c.nom_expediteur, "Carole");
    TEXTE(c.texte, "Partie sans fin.");
    mime_liberer(&c);

    /* 9. Les limites : un message vide est refusé ; sans ligne vide, tout est en-tête ; des parties imbriquées sans fin
     * s'arrêtent à 16 niveaux sans planter ; une date illisible n'est pas une date */
    {
        char *erreur = NULL;
        ENTIER(mime_lire("", 0, &c, &erreur), 0);
        TEXTE(erreur, "Le courriel est vide.");
        free(erreur);
    }
    ENTIER(lire("From: d@exemple.ch\r\nSubject: rien d'autre\r\nDate: le 30 novembre\r\n", &c), 1);
    TEXTE(c.objet, "rien d'autre");
    TEXTE(c.texte, "");
    ENTIER(c.a_date, 0);
    mime_liberer(&c);
    {
        char brut[8192] = "From: e@exemple.ch\r\n";
        for (int k = 0; k < 40; k++) {
            char x[128];
            snprintf(x, sizeof x, "Content-Type: multipart/mixed; boundary=N%d\r\n\r\n--N%d\r\n", k, k);
            strcat(brut, x);
        }
        strcat(brut, "Content-Type: text/plain\r\n\r\nau fond\r\n");
        ENTIER(lire(brut, &c), 1);
        TEXTE(c.texte, "");   /* au-delà de 16 niveaux, rien n'est lu */
        mime_liberer(&c);
    }

    printf("%d/%d tests réussis\n", total - echecs, total);
    return echecs ? EXIT_FAILURE : EXIT_SUCCESS;
}
