# Chantier « Recevoir du monde » : conception

28 novembre 2026. Grammaire de référence : 3.49. Charte : 1.72. Rien n'est implémenté ; tout ce qui est cité du dépôt a été lu, sauf mention « non vérifié ».

## 1. Thèse

GrymoiR parle au monde, il ne l'écoute pas. Ce chantier lui donne trois entrées : une **porte web** déclarée (un envoi ou une lecture reçus sur une adresse), un **courriel qui arrive** dans une messagerie relevée, et un **calendrier** iCalendar écrit ou lu.
Pour qui : le développeur seul dont l'application de cabinet doit apprendre une chose sans qu'on clique.
Exemple réel : Praxis relit Calendly par un bouton, « Relire les rendez-vous » (`projets/Praxis/Praxis/Praxis.grym`, ligne 2134 ; `actions.grym`, « Pour relire les réservations », ligne 385), page après page, cent pages au plus. Avec une porte signée, chaque réservation arrive seule, une fois, au moment où elle est prise ; et l'agenda des séances se lit sur le téléphone du thérapeute.
Le principe : une porte se déclare en entier (adresse, champs, garde, réponse), ou le programme est refusé. Rien n'écoute qui n'est pas écrit.

## 2. Ce qui existe déjà et qu'on réutilise

**Le serveur HTTP de `grym`** (`src/serveur.c`, 3002 lignes).
- `lire_requete` : ligne de requête, en-têtes, refus d'un `Host`, `Cookie`, `Origin` ou `Content-Type` en double.
- `lire_envoi` : corps `application/x-www-form-urlencoded` et `multipart/form-data`, contrôle UTF-8 par `utf8_valide`.
- `recevoir_prise` : `ENTETES_MAX`, `CORPS_MAX`, réponses 413 et 431, attente par `attendre` (tranches d'une seconde, Ctrl+C vu).
- `meme_jeton` : comparaison en temps constant ; `echapper` : rien de saisi ne devient du HTML.
- `serveur_ouvrir` : `bind` sur `htonl(0x7F000001)` seulement, en dur.
- Le type `Transport` (`src/serveur.h`) : des requêtes fournies par une liste, pour les essais (`test_serveur`). La porte s'éprouvera de la même façon.

**L'aiguilleur** (`src/aiguilleur.c`, `docs/v2.md` § 11 et § 12).
- `frein` : fenêtre de 600 s, limite de 10, table de 64 adresses, réponse 429 avec `Retry-After: 600`.
- `MAX_ENTETES` (64 Ko), `MAX_CORPS` (64 Mo), `prise_delai(fd, 5)` sur la poignée de main et les en-têtes.
- `parmi` : hôte et origine attendus ; `refuser` et `repondre_simple` : en-têtes stricts (`nosniff`, `X-Frame-Options: DENY`, `Connection: close`).
- Les fichiers `--plist`, `--systemd`, `--tache` : le service qui démarre seul (`docs/v2.md` § 12).

**TLS** (`src/tls.c`, Mbed TLS 3.6.7, `vendor/mbedtls/PROVENANCE.md`). Côté serveur seulement : `tls_serveur_creer`, `tls_accepter`, `tls_lire`, `tls_ecrire`. Aucune fonction de client TLS dans le cœur (vérifié : `src/tls.h`).

**L'envoi sortant** (§ 22.18). `I_ENVOI_DEBUT` et `I_ENVOI` (`src/bytecode.h`) ; dans `src/vm.c` vers la ligne 6880 : `adresse_envoyable`, `pourcent_encoder`, `valeur_en_json`, `valider_jusqu_ici` (l'envoi valide ce qui précède), puis `m->iface.envoyer`. Le drapeau `envoi_ouvert` de la machine (ligne 237) est ce qui permet à un secret d'être lu.

**Le courriel sortant** (§ 22.27). `I_COURRIEL` ; `m->iface.courriel` (`src/interface.h`, ligne 264) ; implémenté en Qt par `grym_courriel` (`src/atelier/courriel.cpp`, `QSslSocket`, TLS implicite 465). La messagerie est reconnue par quatre champs nommés ; la clé est lue par l'instruction elle-même (`src/vm.c`, ligne 8471).

Fait important : `serveur_interface` (`src/serveur.c`, ligne 2799) met `envoyer` et `courriel` à `NULL`. **Le cœur `grym` n'envoie rien ; seuls l'atelier et l'application fabriquée envoient**, par Qt.

**Le secret** (§ 22.17) : vérifications dans `src/vm.c` lignes 9682 à 9707 (lu seulement pour être envoyé, rangé seulement dans une base chiffrée), masqué en « •••••• » (ligne 3418).

**La lecture de documents** : `json.c` (`json_chemin`, `json_est_xml`), `document_lu` et `I_JSON_LISTE` dans `src/vm.c`. `le champ « … » de x` lit déjà JSON et XML (§ 22.18, 2.84). L'iCalendar s'y ajoutera comme troisième format lu.

**Le XML déclaré** (§ 22.19) : `Le XML de x, « racine », montre :` puis `le XML de x` rend un fichier. Le calendrier déclaré en reprend la forme.

**Les moments** : `en date locale`, `en heure locale`, `en format universel` (§ 22.18, 2.60).

**Les empreintes** : `sha256` et un HMAC-SHA256 interne (`src/empreinte.c`, fonctions statiques `hmac_preparer`, `hmac`, RFC 2104). Il faut seulement exposer le HMAC dans `src/empreinte.h`.

**Les tables internes créées à la demande** : `grym_journal` naît par `CREATE TABLE IF NOT EXISTS` dans `base_journaliser` (`src/base.c`, ligne 3904), sans changer `BASE_FORMAT` (2, `src/base.h`). La table des reçus suivra ce précédent.

**Le chantier « Le programme qui vit seul »** (`1-programme-qui-vit-seul.md`, absent au moment où j'écris). Je suppose seulement son interface : un hôte qui exécute des déclencheurs sans humain ; chaque occurrence est une transaction ; un échec s'inscrit au journal d'échecs et n'arrête pas l'hôte. Les portes et la relève sont deux sortes de déclencheurs de plus dans cet hôte.

## 3. Le langage

### 3.1 La porte web

```
La base est chiffrée.

Une demande de contact, conservée, a :
    un nom (texte),
    un courriel (courriel),
    un téléphone (téléphone), facultatif,
    un message (texte),
    une date (date).

Quand on reçoit un envoi à « /contact », ouvert à tous, depuis « https://cabinet.example », avec :
    un nom (texte), de 100 caractères au plus,
    un courriel (courriel),
    un téléphone (téléphone), facultatif,
    un message (texte), de 2000 caractères au plus.
    La d vaut une nouvelle demande de contact.
    Le nom de la d devient le nom de l'envoi reçu.
    Le courriel de la d devient le courriel de l'envoi reçu.
    Le téléphone de la d devient le téléphone de l'envoi reçu.
    Le message de la d devient le message de l'envoi reçu.
    La date de la d devient aujourd'hui.
    Conserver la d.
    Renvoyer vers « https://cabinet.example/merci.html ».

Quand on reçoit un envoi à « /calendly », signé dans l'en-tête « Calendly-Webhook-Signature » par la clé de webhook du cabinet conservé :
    Si le champ « event » de l'envoi reçu = « invitee.created » :
        Importer la réservation (le champ « payload.scheduled_event » de l'envoi reçu).
    Répondre « reçu ».

Quand on reçoit une lecture de « /agenda.ics », gardée par la clé d'agenda du cabinet conservé dans l'adresse :
    Répondre par le calendrier des séances.
```

- **`Quand on reçoit un envoi à « /x »`** : une requête POST. **`Quand on reçoit une lecture de « /x »`** : GET (et HEAD). La symétrie avec `l'envoi à` et `la lecture de` (§ 22.18) est voulue : on reçoit ce qu'on sait envoyer.
- **La garde est obligatoire**, une parmi trois, juste après l'adresse. Elle s'accorde : `signé`, `gardé`, `ouvert` pour un envoi ; `signée`, `gardée`, pour une lecture ; l'autre accord est accepté et la forme canonique le corrige.
  - `, signé dans l'en-tête « H » par K` : HMAC-SHA256 du corps brut avec le secret K. La machine accepte, dans l'en-tête, la forme horodatée `t=<secondes>,v1=<hex>` (charge signée : `t`, un point, le corps), ou une signature seule, hexadécimale, avec ou sans `sha256=` devant, ou en base64. La forme horodatée est celle de Calendly : en-tête `Calendly-Webhook-Signature`, `t=…,v1=…`, HMAC SHA-256 sur l'horodatage, un point et le corps brut (Calendly, « Webhook Signatures », developer.calendly.com/api-docs/overview/webhooks/webhook-signatures, consulté le 28 novembre 2026 ; leur exemple rejette au-delà de 180 secondes). Les autres services : à vérifier un par un, au moment de l'essai.
  - `, gardé par K dans l'en-tête « H »` ou `, gardée par K dans l'adresse` : un jeton fixe, comparé en temps constant. Pour un service qui ne sait pas signer, et pour un téléphone qui s'abonne à un calendrier (il ne pose pas d'en-tête). Dans l'adresse, le jeton est le paramètre `cle` : `https://…/agenda.ics?cle=…`.
  - `, ouvert à tous, depuis « https://site »` : sans secret, pour le formulaire d'un site statique (un secret dans une page serait public). L'origine est obligatoire et vérifiée.
- **K est un `(secret)`** (§ 22.17), écrit comme un champ d'objet. La porte le lit elle-même, comme `Envoyer un courriel` lit la clé de courriel. Un texte à la place : « « jeton » n'est pas un secret : une porte se garde par un champ « (secret) », rangé dans une base chiffrée. ».
- **Les champs reçus** se déclarent comme ceux d'une entité, après `avec :` : types (`texte`, `nombre`, `nombre entier`, `date`, `heure`, `courriel`, `téléphone`, `adresse web`, `vrai ou faux`, valeurs permises), `facultatif`, et `de N caractères au plus` (par défaut 1000 ; de 1 à 100'000). Ils se lisent par `le nom de l'envoi reçu`. Un champ obligatoire absent, mal typé ou trop long : la requête est refusée (422) **avant toute exécution** ; le motif va au journal, pas au visiteur. Les champs non déclarés sont ignorés, cinquante au plus.
- **Le corps brut** : `l'envoi reçu` lui-même est un texte, lisible par `le champ « a.b » de l'envoi reçu` (JSON, XML, § 22.18). `l'en-tête « H » de l'envoi reçu` lit un en-tête. `la lecture reçue` lit les paramètres d'une lecture : `le paramètre « jour » de la lecture reçue`.
- **La réponse**, une phrase par porte, au plus une fois par exécution :
  - `Répondre « … ».` : 200, `text/plain; charset=utf-8`.
  - `Répondre de :` suivi de paires `« clé » : valeur`, comme le corps d'un envoi : 200, JSON.
  - `Répondre par x.` : un fichier (`le calendrier de …`, `le XML de …`, un rapport), avec son type.
  - `Renvoyer vers « https://… ».` : 303.
  - Sans phrase : 204.
  - Un échec (y compris `Refuser`) : 500 « La demande n'a pas été reçue. », toujours le même texte ; rien n'est écrit (§ 5.3).
- **Une porte ouverte à tous ne répond qu'avec une constante** : `Répondre « texte écrit »` ou `Renvoyer vers « adresse écrite »`. Une valeur calculée : « Une porte ouverte à tous répond par un texte écrit : elle ne dit rien de la base. » Ainsi aucun visiteur ne demande à la base « ce courriel est-il déjà client ? ». C'est la question 1 (§ 7).
- **Une lecture n'est jamais ouverte à tous** : « Une lecture rend des données : garde-la par un secret (« gardée par … dans l'adresse »). ».

### 3.2 Le courriel qui arrive

```
Quand un courriel arrive dans la messagerie du cabinet conservé :
    Si l'objet du courriel reçu contient « Annulation » :
        Le p vaut le patient conservé dont le courriel = l'expéditeur annoncé du courriel reçu.
        …
    Pour chaque pièce parmi les pièces jointes du courriel reçu :
        …
```

- La messagerie est l'objet du § 22.27 (quatre champs reconnus par leur nom) ; un cinquième champ, facultatif, `serveur de réception` (texte), donne l'hôte IMAP. Sans lui : l'hôte du `serveur de courriel`, port 993.
- **`le courriel reçu`** : `l'expéditeur annoncé`, `l'objet`, `le texte` (la partie texte, décodée en UTF-8), `la date`, `les pièces jointes` (une liste de `(fichier)`), `l'identifiant` (le Message-ID).
- **`annoncé` n'est pas décoratif.** L'adresse `From:` d'un courriel se falsifie. Le nom le dit à qui lit le programme. `l'expéditeur du courriel reçu`, sans le mot : « L'expéditeur d'un courriel n'est pas prouvé : écris « l'expéditeur annoncé du courriel reçu ». ».
- **Relève** : toutes les 5 minutes par défaut ; `, relevée toutes les 2 minutes` de 1 à 60. Dossier `INBOX` ; un message traité est déplacé dans le dossier « Traités par GrymoiR » (créé au besoin). Un message en échec reste à sa place, non lu, et s'inscrit au journal ; après trois échecs, il n'est plus repris (§ 4.4).
- **Forme compacte** : `_quand _courriel_arrive (messagerie) … _fin` ; `_reçu_courriel` ; `_expéditeur_annoncé`, `_pièces_jointes`.

### 3.3 Le calendrier

```
Le calendrier des séances, « Praxis », montre :
    Pour chaque séance conservée dont le statut = « prévue » et la date ≥ aujourd'hui :
        l'événement :
            l'identifiant : la séance,
            le début : la date de la séance à l'heure de la séance,
            la durée : la durée de la séance,
            le titre : « Séance ».

Le relevé vaut la lecture de (l'adresse de l'agenda du cabinet conservé).
Pour chaque e du champ « VEVENT » du relevé :
    Afficher le champ « SUMMARY » de e puis le champ « DTSTART » de e en date locale.
```

- **`Le calendrier de x, « nom », montre :`** se déclare comme un XML (§ 22.19), paramètres compris. **`le calendrier de x`** rend un fichier `nom.ics` (`text/calendar`, UTF-8, lignes en CRLF, pliées à 75 octets, `,` `;` `\` et retours à la ligne échappés, selon la RFC 5545, IETF, 2009 ; règles citées de mémoire, à relire avant le code).
- Un `l'événement :` porte `l'identifiant` (obligatoire : un objet conservé, ou un texte ; il devient l'UID, stable d'une publication à l'autre), `le début` (date et heure, écrit en UTC), `la durée` en minutes ou `la fin`, `le titre`, et au besoin `le lieu`, `la description`. `DTSTAMP` est ajouté par la machine. Sans identifiant : « Un événement a son identifiant : sans lui, le téléphone le dédouble à chaque lecture. ».
- **Ce qui part sur un téléphone s'écrit.** Le calendrier ne montre que ses lignes ; aucun champ n'y entre de lui-même. L'exemple écrit « Séance », pas le nom du patient : c'est un choix du programme, que la grammaire rend visible.
- **Lire** : `le champ « … » de x` reconnaît un texte ou un fichier qui commence par `BEGIN:VCALENDAR` (après marque d'ordre et blancs). `VCALENDAR` est la racine ; chaque composant (`VEVENT`, `VTODO`) se lit comme un élément répété (une liste, comme en XML, 2.84) ; chaque propriété comme un champ ; un paramètre comme un attribut (`« DTSTART@TZID »`). `en date locale` et `en heure locale` lisent en plus la forme de base `20261128T130000Z`, une heure flottante (sans fuseau : l'heure de l'ordinateur) et `TZID` égal au fuseau de l'ordinateur. Un autre `TZID` : « Le fuseau « America/New_York » n'est pas celui de l'ordinateur : GrymoiR ne le convertit pas encore. ». Les répétitions (`RRULE`) ne sont pas développées : le champ se lit tel quel.
- **Forme compacte** : `_calendrier séances « Praxis »` … `_fin`, `_événement` … `_fin`, `_identifiant v`, `_début v`, `_durée v`, `_fin_à v`, `_titre v`, `_lieu v`, `_description v` ; `_calendrier séances` dans une expression.

### 3.4 Formes compactes de la porte

`_quand _reçoit_envoi « /contact » _ouvert_à_tous « https://cabinet.example » _avec` … ; `_quand _reçoit_envoi « /calendly » _signé « Calendly-Webhook-Signature » (cle)` ; `_quand _reçoit_lecture « /agenda.ics » _gardé_adresse (cle)` ; `_gardé « H » (cle)` ; `_reçu_envoi`, `_reçu_lecture`, `_entête_reçu « H »`, `_paramètre « jour »` ; `_répondre t`, `_répondre_de` … `_fin`, `_répondre_par f`, `_renvoyer_vers « … »`.

### 3.5 Mots et refus à l'analyse

Aucun mot réservé. `reçoit`, `arrive`, `reçu`, `annoncé`, `Répondre`, `Renvoyer` ne comptent qu'ainsi placés ; une action déclarée « répondre … » l'emporte, comme `Envoyer` (§ 22.27). Une entité nommée « envoi » garde `Quand on reçoit un envoi` : la tournure est reconnue avant le nom, comme `créneau` en 2.75.

| Cas | Message |
|---|---|
| Porte sans garde | « Une porte se garde : « signé dans l'en-tête « … » par … », « gardé par … » ou « ouvert à tous, depuis « https://… » ». » |
| `ouvert à tous` sans `depuis` | « Une porte ouverte à tous dit d'où elle est appelée : « depuis « https://votre-site.ch » ». » |
| Origine en `http://` | « L'origine d'une porte est en https:// : « http://… » enverrait en clair. » |
| Adresse mal formée | « L'adresse d'une porte commence par « / » : lettres, chiffres, « - », « _ », « . » et « / » seulement. » |
| Deux portes, même adresse et même sorte | « La porte « /contact » existe déjà (ligne 12). » |
| Plus de 32 portes | « Trente-deux portes au plus dans un programme. » |
| `Répondre` hors d'une porte | « « Répondre » ne vaut que dans une porte (« Quand on reçoit … »). » |
| Deux réponses possibles sur un même chemin | « Cette porte a déjà répondu (ligne 9). » (à l'exécution, sorte `réception`) |
| `l'envoi reçu` hors d'une porte | « « l'envoi reçu » ne se lit que dans « Quand on reçoit un envoi … ». » |
| Une porte qui ouvre un écran ou pose une question | « Une porte n'a personne devant elle : ni écran, ni question. » |
| Un calcul qui lit `l'envoi reçu` | refusé par la règle de pureté (§ 9.4) |

## 4. L'architecture

### 4.1 Où ça tourne

Les portes et la relève sont des déclencheurs de l'hôte du chantier 1. Deux cas, à trancher avec lui :
- l'hôte est l'atelier ou l'application fabriquée (Qt) : il a `envoyer` et `courriel`, donc une porte peut envoyer un SMS de confirmation ;
- l'hôte est `grym` seul : sans Qt, il n'envoie rien (`serveur_interface` met `envoyer` à `NULL`), et une porte qui envoie échoue avec le message actuel « Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée. ».

La conception ne dépend pas du choix : la machine voit une porte comme un événement, et l'écoute HTTP est écrite en C dans le cœur, appelable des deux.

### 4.2 Fichier par fichier

- **`src/porte.c`, `src/porte.h`** (nouveaux). L'écoute des portes. Reprend de `serveur.c` `lire_requete`, `lire_envoi`, `meme_jeton`, `recevoir_prise`, qu'on déplace dans un fichier commun `src/http.c` (lecture d'une requête, sans rien de l'affichage). `porte_ouvrir(port, table des portes, erreur)` : `bind` sur 127.0.0.1, en dur, comme `serveur_ouvrir` ; aucune option ne le change. `porte_attendre(…, Requete *)` rend une requête déjà gardée (§ 5) ; `porte_repondre(…)` l'achève. Un `Transport` pour les essais.
- **`src/aiguilleur.c`** : `frein` et sa table passent dans `src/http.c`, partagés ; l'aiguilleur garde ses limites. Les portes **n'utilisent jamais le port ni le processus de l'aiguilleur** : les sessions à jeton et les portes ne se mélangent pas.
- **`src/empreinte.h`** : exposer `hmac_sha256(cle, n, donnees, m, sortie[32])`, avec ses vecteurs de la RFC 4231 dans l'essai (de mémoire, à relire).
- **`src/analyseur.c`** : les tournures du § 3 ; un nœud `PORTE` (sorte, adresse, garde, origine, champs) ; `RECEPTION` pour la relève ; `CALENDRIER` calqué sur le XML déclaré (§ 22.19). Vérifications du § 3.5.
- **`src/compilateur.c`** : chaque porte devient une action, rangée dans une table du bytecode (adresse, sorte, garde, champs, rang de l'action), comme les événements d'écran. Nouvelles instructions :
  - `I_REPONDRE` (opérande : 0 texte, 1 JSON, 2 fichier, 3 renvoi) ;
  - `I_RECU` (opérande : 0 le corps, 1 un champ déclaré, 2 un en-tête, 3 un paramètre ; constante : le nom) ;
  - `I_COURRIEL_RECU` (opérande : la partie lue) ;
  - `I_CALENDRIER` (comme l'instruction du XML déclaré, qui rend un fichier).
- **`src/vm.c`** : `machine_recevoir(m, rang de la porte, Requete, Reponse *)` exécute une occurrence : valeurs reçues posées, action exécutée, réponse rendue, transaction validée **avant** que la réponse parte. Une porte ne lit le secret de sa garde que dans `porte.c`, avant l'exécution : la machine ne l'expose jamais au programme.
- **`src/json.c`** : `json_est_icalendar`, `icalendar_lire` (déplier les lignes, déséchapper, composants en éléments, propriétés en champs, paramètres en attributs). `document_lu` (`src/vm.c`) l'appelle après JSON et XML.
- **`src/date.c`** : la forme de base ISO 8601 et le `TZID` du fuseau local, pour `en date locale` (non vérifié : comment `date.c` lit le fuseau de l'ordinateur aujourd'hui).
- **`src/interface.h`** : une fonction de plus, `relever(contexte, serveur, compte, cle, dossier, derniers_vus, rappel par message, erreur)`. Implémentée en Qt (`src/atelier/releve.cpp`, sur le modèle de `courriel.cpp`, `QSslSocket`, IMAP sur TLS implicite 993, `LOGIN`, `UID SEARCH`, `UID FETCH`, `UID MOVE` de la RFC 6851 sinon `COPY` puis `STORE \Deleted` ; RFC citées de mémoire). `NULL` : la machine refuse « Un courriel se relève dans l'atelier ou dans une application fabriquée. ». Le client IMAP en Mbed TLS dans le cœur est possible, mais demande les autorités du système, que `tls.c` ne charge pas : hors de ce chantier (§ 8).
- **`src/grym.c`** : `grym portes app.grym` liste ce que le programme ouvre (§ 5.5). `grym servir app.grym --portes [--port N]` démarre l'écoute des portes (si l'hôte est `grym`).
- **`src/imprimeur.c`, `src/compact.c`, `src/lsp.c`** : forme canonique, forme compacte, suites et coloration des nouvelles tournures (§ 3.4).
- **`src/atelier`** : l'onglet du projet montre les portes et leur garde ; la fabrication écrit la configuration du frontal (§ 5.5).

### 4.3 Ce que la base range

Une table interne, créée à la demande comme `grym_journal` : `grym_recus (id, source TEXT, empreinte BLOB UNIQUE, moment TEXT, etat TEXT)`.
- `source` : « porte /calendly », ou « messagerie 3 » (l'objet).
- `empreinte` : SHA-256 de la signature et du corps (porte signée) ; de `UIDVALIDITY`, UID et Message-ID (courriel).
- `etat` : « fait » ou « échec n ».
- Elle s'écrit **dans la transaction de l'occurrence**. Si l'action échoue, la ligne disparaît avec le reste : la redemande du service sera traitée. Si elle réussit, une redemande identique reçoit la même réponse de succès, sans exécution.
- Gardée un an, puis effacée à la première écriture du jour suivant. Les portes ouvertes à tous n'y écrivent rien (un formulaire envoyé deux fois fait deux demandes : c'est au programme de le voir).

## 5. La sécurité et la compatibilité

### 5.1 Ce que GrymoiR écoute

- **Adresse** : 127.0.0.1, port 8088 par défaut (`--port`). Jamais une autre adresse, jamais en TLS, même avec `--reseau`. Une option qui le demanderait n'existe pas.
- **Derrière quoi** : un serveur frontal sur la même machine (Caddy, par exemple, cité par `docs/web.md` § 6.4) fait HTTPS et transmet. Il est le seul client attendu.
- **Méthodes** : POST pour un envoi, GET et HEAD pour une lecture. Autre chose : 405.
- **Adresses** : seules les portes déclarées. Une autre : 404, le même corps vide pour toutes ; aucune liste.

### 5.2 Les limites

- En-têtes : 16 Ko, lus en 5 secondes au plus. Corps : 1 Mo par défaut ; `, de 10 Mo au plus` sur la porte (50 Mo au plus, la borne de `docs/web.md` § 6.4). Lu en 15 secondes.
- `Transfer-Encoding` présent, ou `Content-Length` absent, en double ou illisible : 400. C'est la garde contre la contrebande de requêtes entre le frontal et `grym`.
- Une requête à la fois (la charte refuse la concurrence, art. 11). File de 16 requêtes ; au-delà, 503 avec `Retry-After: 30`. Une occurrence dure 20 secondes au plus : passé ce délai, la machine est interrompue (le mécanisme de `grym_interruption`, `src/vm.c` ligne 302), rien n'est écrit, 503.
- Frein par adresse (le `frein` de l'aiguilleur, partagé) : 10 gardes fausses en 10 minutes, ou 60 envois à une porte ouverte à tous, et l'adresse reçoit 429 jusqu'à la fin de la fenêtre.
- L'adresse du client vient du frontal : `grym` lit la **dernière** valeur de `X-Forwarded-For`, celle que le frontal ajoute, et seulement parce que la prise vient de 127.0.0.1. Sans cet en-tête, toutes les requêtes ont la même adresse, et le frein vaut pour tous ; `grym portes` le dit.
- Rejeu : forme horodatée, 5 minutes d'écart au plus avec l'horloge de la machine ; toute porte signée, la table `grym_recus` (§ 4.3).

### 5.3 Ce qui s'attaque, et la parade

| Attaque | Parade |
|---|---|
| Un faux webhook | HMAC vérifié avant toute exécution ; comparaison en temps constant (`meme_jeton`) |
| Le même webhook rejoué | horodatage, puis `grym_recus` |
| Un robot sur le formulaire | origine exigée, frein par adresse, taille des champs ; la porte crée une demande à trier, pas un patient (conseil du guide, pas une règle) |
| Sonder la base par un formulaire | une porte ouverte à tous répond par une constante (§ 3.1) |
| Une page du navigateur local qui vise 127.0.0.1:8088 (`docs/v2.md` § 5) | elle n'a pas le secret ; pour une porte ouverte à tous, elle n'a rien de plus qu'internet |
| Lire l'agenda par un jeton deviné | 128 bits au moins, exigés à l'écriture du secret ; frein sur les gardes fausses |
| Le jeton d'agenda dans le journal du frontal | dit dans le guide ; on change le secret, l'ancien lien meurt |
| Un courriel qui se fait passer pour un patient | `l'expéditeur annoncé` ; le guide dit de ne jamais agir sur la seule adresse |
| Une pièce jointe piégée | elle reste un `(fichier)` ; GrymoiR n'exécute rien ; 25 Mo par message au plus, au-delà le message est journalisé, pas traité |
| Un message d'erreur qui révèle l'intérieur | 500 au texte fixe ; le motif va au journal d'échecs |

### 5.4 Ce qu'on refuse de faire

- Écouter sur une autre adresse que 127.0.0.1. Faire HTTPS soi-même face à internet (`docs/web.md` § 6.4).
- Une porte sans garde déclarée. Une valeur par défaut qui ouvrirait.
- Des adresses à motifs (`/patient/{id}`) : chaque porte est une adresse fixe.
- Servir un fichier du disque par une porte (`docs/v2.md` § 5, règle 5) : seulement ce que le programme rend.
- Répondre avant d'avoir validé.
- Réessayer un courriel ou une requête en silence.

### 5.5 Un développeur qui n'est pas administrateur

- `grym portes app.grym` écrit, en français, chaque porte : adresse, garde, taille, et le secret qu'elle attend (présent ou absent dans la base, jamais sa valeur).
- La fabrication écrit le fichier du frontal, avec **seulement** les adresses déclarées transmises, le reste en 404. Esquisse (syntaxe Caddy de mémoire, à vérifier) :

```
praxis.exemple.ch {
    @portes path /contact /calendly /agenda.ics
    reverse_proxy @portes 127.0.0.1:8088
    respond 404
}
```

- Le guide (`docs/installation-multiposte.md`, une section neuve) dit le choix franc : **pour un cabinet sur un Mac, la relève de courriel n'ouvre aucun port** ; le formulaire du site peut écrire à une adresse que Praxis relève. La porte web demande une machine joignable depuis internet : un serveur loué, ou un tunnel. C'est le chemin pour qui l'a déjà.

### 5.6 Compatibilité (art. 13)

- **Sources** : aucun mot réservé ; un programme accepté aujourd'hui garde son sens. Une entité « envoi », « courriel » ou « calendrier » existante : la tournure n'est reconnue qu'après `Quand on reçoit`, `Quand un courriel arrive`, `Le calendrier de` suivi de `, « … », montre :`. À éprouver sur les cinq projets de `projets/` avant de livrer.
- **Bases** : `grym_recus` naît à la demande, `BASE_FORMAT` reste 2, comme pour `grym_journal`. Non vérifié : qu'une version plus ancienne ignore une table `grym_` qu'elle ne connaît pas ; le précédent du journal le laisse penser, l'essai le prouvera.
- **Sortes d'échec** : une sorte s'ajoute, `réception` : une relève qui échoue, un courriel illisible, une réponse déjà donnée. Une garde fausse, elle, n'exécute rien, donc n'est pas un échec du programme. Elle s'inscrit dans `tests/sortes`. Lire un iCalendar mal formé par `le champ « … » de` reste `lecture`, comme un XML.
- **La charte** : l'article 11 dit « à l'initiative du programme seulement » et « jamais directement depuis internet ». Ce chantier exige une révision : « le réseau entrant existe pour les portes déclarées, sur 127.0.0.1, derrière un frontal ; et pour la relève d'une messagerie ». Question 3.

## 6. Les étapes

1. **Lire un calendrier, écrire un calendrier.** `icalendar_lire` dans `json.c`, la forme de base dans `en date locale`, `Le calendrier de x, « … », montre :`. Essais d'abord : `PROG` de `test_machine` pour la lecture (lignes pliées, échappements, deux `VEVENT`, `TZID` local accepté, autre `TZID` refusé) et l'écriture (UID stable, pliage à 75 octets, CRLF) ; un fichier `.ics` témoin dans `tests/`. Ne fait pas : publier.
   *Lire : livré en 3.62 (29 novembre 2026), avec ces écarts :* une propriété à `TZID` garde `TZID=fuseau:` devant sa valeur (sinon `en date locale` ne verrait pas le fuseau) ; un jour entier (`20261224`) se lit, sans heure ; sous Windows le fuseau de l'ordinateur ne se connaît pas par son nom, une valeur à `TZID` y est refusée ; pas de fichier témoin, les calendriers sont écrits dans `test_machine`. Détail : grammaire § 25.1.
   *Écrire : livré en 3.63 (29 novembre 2026), avec ces écarts :* le mot qui lie fait partie du nom (`des séances`) ; un jour entier s'écrit (`le début : d` sans heure), sa fin est le dernier jour compris ; pas d'instruction nouvelle, celles du XML servent, la racine marquée ; `X-WR-CALNAME` et `CALSCALE` ajoutés ; les refus d'un événement se disent à l'exécution. Détail : grammaire § 25.2.
2. **Le HMAC exposé et `src/http.c`.** `hmac_sha256` et ses vecteurs ; `lire_requete`, `lire_envoi`, `frein` déplacés sans changer de comportement. Essais : `test_serveur` et `tests/sessions-reseau` passent tels quels ; un essai nouveau pour `Transfer-Encoding` et `Content-Length` en double. Ne fait pas : la porte.
3. **La porte dans le langage, sans réseau.** Analyse, refus du § 3.5, compilation, `I_REPONDRE`, `I_RECU`, `machine_recevoir`, `grym_recus`. Essais : `PROG` avec un `Transport` de requêtes écrites (garde fausse, rejouée, horodatage hors fenêtre, champ trop long, porte ouverte qui répond une constante, échec qui n'écrit rien et rend 500) ; formes canonique et compacte dans `test_imprimeur` et `test_compact`. Ne fait pas : écouter.
4. **La porte sur 127.0.0.1.** `porte_ouvrir`, `grym portes`, `grym servir --portes`, la file, le délai, le frein par `X-Forwarded-For`. Essai `tests/portes` en sh et Python, comme `tests/sessions-concurrentes` : signature Calendly fabriquée, rejeu, 429, 503, 413. Ne fait pas : le frontal, la relève.
5. **La relève de courriel.** `relever` dans l'interface, `releve.cpp` en Qt, `le courriel reçu`, `l'expéditeur annoncé`, MIME (texte, quoted-printable, base64, UTF-8 et ISO-8859-1), le dossier « Traités par GrymoiR ». Essais : `tests/test_releve.cpp` contre un faux serveur IMAP local, comme `tests/test_courriel.cpp` le fait pour SMTP (non vérifié : comment cet essai simule le serveur) ; `PROG` pour l'analyse et les refus. Ne fait pas : IMAP dans le cœur.
   *Livré en 3.65 (1er décembre 2026), avec ces écarts :* le courriel traité **reste dans la boîte**, ouverte en lecture seule (choix du 1er décembre 2026 ; pas de dossier « Traités par GrymoiR ») ; un courriel en échec est noté et n'est pas repris (pas trois essais) ; la cadence est fixe, 5 minutes (pas de `, relevée toutes les …`) ; `l'heure du courriel reçu` s'ajoute ; la forme compacte suit le dossier surveillé (`_quand_courriel`, `(_courriel_reçu).objet`) ; la sorte d'échec `réception` n'est pas faite. Le faux serveur IMAP est en Python (`tests/faux_imap.py`), comme `tests/faux_smtp.py`. Détail : grammaire § 25.3.
6. **Déployer.** Le fichier du frontal écrit par la fabrication, la section du guide, la révision de la charte (art. 11), `docs/mainteneur.md` (un fichier né : `porte.c`, `http.c`), le journal de la grammaire. Essai : le fichier produit, comparé à un témoin.

## 7. Les questions qui changent la logique du langage

**Q1. Une porte ouverte à tous peut-elle répondre avec des données ?**
- a) Non : un texte écrit ou un renvoi écrit, rien de calculé.
- b) Oui, avec un avertissement à l'analyse.
- c) Oui, sans rien dire.
Recommandation : **a**. Une réponse calculée sur une porte sans secret est un oracle sur la base. Le programme qui veut plus garde sa porte.

**Q2. Une porte qui envoie (un SMS, un courriel) puis échoue : au plus une fois, ou au moins une fois ?**
`l'envoi à` valide ce qui précède (§ 22.18). Si la porte envoie, puis échoue, le service redemande, et la porte renverrait le SMS.
- a) Au plus une fois : le premier envoi validé écrit aussi la ligne de `grym_recus` ; la redemande reçoit 200 sans exécution ; la suite perdue va au journal d'échecs.
- b) Au moins une fois : la ligne ne s'écrit qu'à la fin ; la redemande refait tout, SMS compris.
- c) Interdire l'envoi dans une porte.
Recommandation : **a**, la règle même de l'envoi : un effet hors de la base ne se refait pas en silence.

**Tranché le 29 novembre 2026 : Q3 = a (aucun port, aucune porte web). Q1 = a et Q2 = a, répondues aussi, restent sans objet tant qu'il n'y a pas de porte.** Les § 3.1, 3.4, 4 et 5 sur les portes, et les étapes 2, 3, 4 et 6, ne se font pas ; il reste le calendrier (étape 1) et la relève de courriel (étape 5).

**Q3. Jusqu'où la charte ouvre-t-elle l'entrée ?**
- a) Courriel et calendrier lu seulement : aucun port ouvert, jamais. Les portes web restent hors périmètre.
- b) Les portes aussi, sur 127.0.0.1, derrière un frontal ; la charte le dit, et le guide recommande la relève pour un cabinet.
- c) Les portes, et `grym` qui fait lui-même HTTPS face à internet.
Recommandation : **b**. Elle garde les règles de `docs/v2.md` § 5 (127.0.0.1, rien en clair dehors) et de `docs/web.md` § 6.4 (le frontal), et laisse le choix au déploiement, pas au langage.

## 8. Hors du chantier, et pourquoi

- **Client TLS dans le cœur** (IMAP ou HTTPS sans Qt) : Mbed TLS saurait, mais il faut les autorités du système sur trois systèmes (trousseau sous macOS, magasin sous Windows) ; c'est l'affaire du chantier 1 s'il veut un hôte sans Qt.
- **Écriture vers un agenda distant** (CalDAV, API d'un service) : c'est un envoi (§ 22.18), déjà possible.
- **Répétitions `RRULE` développées, fuseaux étrangers** : ils attendent le « moment complet et fuseaux horaires » de l'art. 12, reporté.
- **Adresses à motifs, WebSocket, flux continus** : pas un besoin d'application de gestion ; une porte, une requête, une transaction.
- **Comptes de visiteurs sur une porte** : c'est W3 et le § 16.20 ; une porte se garde par un secret de service, pas par un mot de passe d'utilisateur.
- **Vérifier DKIM, SPF ou `Authentication-Results`** : les règles dépendent du fournisseur ; le mot `annoncé` dit déjà la vérité.
- **Pièces jointes envoyées, courriels en HTML** : le sortant reste tel que le § 22.27 le fixe.
- **Un frontal embarqué** : `docs/web.md` § 6.4 le confie à un outil fait pour ça ; GrymoiR n'en refait pas un.
