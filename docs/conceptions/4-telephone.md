# Chantier 4 : le téléphone

Conception du 28 novembre 2026. Rien n'est modifié dans le dépôt. Référence : charte 1.72, grammaire 3.49,
`docs/v2.md` 0.19, `docs/web.md` 0.25. Tout ce qui est marqué « vérifié » a été lu dans le code ; « non vérifié »
veut dire ce que le mot dit.

---

## 1. Thèse

Le thérapeute de Praxis note sa séance chez le patient, dicte un commentaire dans la voiture, retrouve l'agenda du
lendemain sur son téléphone. Aujourd'hui, le navigateur du téléphone peut déjà ouvrir Praxis par le VPN, mais quatre
défauts vérifiés l'en empêchent en pratique (§ 2.3). La voie A les corrige en quelques patchs, sans une phrase de plus
dans le langage. La voie B (l'application et sa base sur le téléphone, hors ligne) est une autre affaire : des semaines,
une révision de la charte (art. 7 : « Versions parallèles des données : horizon post-v1 »), et une réconciliation qu'on
ne peut faire honnêtement qu'en réutilisant la règle des conflits du § 16.6. Recommandation : A maintenant ; de B,
seulement le cœur natif (§ 6, B1 à B3), après un mois d'usage réel de A.

## 2. Ce qui existe déjà

### 2.1 Pour la voie A (vérifié)

- `src/serveur.c`, `debut_page()` et `page_ecran()` : chaque page porte déjà
  `<meta name="viewport" content="width=device-width, initial-scale=1">`.
- `feuille_de_style()` : `.cote{display:flex;flex-wrap:wrap}` avec `flex:1 1 16rem` (un `côte à côte` passe l'un sous
  l'autre sur 380 pixels) ; `.liste{overflow-x:auto}` et `.agenda{… overflow-x:auto}` (défilement horizontal) ;
  `.boutons{flex-wrap:wrap}` ; images à `max-width:100%`.
- `feuille_des_places()` (servie à `/ecran-style/série`) : sous la largeur du bloc libre plus 64 pixels, une règle
  `@media` empile les éléments dans l'ordre écrit (`docs/web.md`, annexe ; grammaire § 22.9). L'écran de la séance de
  Praxis (bloc de 1072 pixels) s'empile donc déjà sur un téléphone, dans l'ordre : patient, « Voir le patient », soin,
  date, heure, durée…
- `zone()` : une zone `(son)` devient `<input type="file" accept="audio/*" capture>`, commenté « le micro d'un
  téléphone » ; nombres en `inputmode="decimal"`, courriel et téléphone avec leur clavier (§ 22.13).
- L'agenda sans glisser (§ 22.24) : un bouton « Déplacer » par rendez-vous, puis un quart d'heure ; utilisable au doigt.
  L'écran du calendrier de Praxis offre déjà « Semaine » ou « Jour » : le choix « Jour » suffit à un téléphone.
- `src/aiguilleur.c` : TLS (`--reseau`), certificat du cabinet, jeton gardé dans le dossier des certificats, frein par
  adresse (`frein()`, dix essais en dix minutes). `docs/installation-multiposte.md` § 7 renvoie au VPN « que ce guide ne
  couvre pas encore ».

### 2.2 Pour la voie B (vérifié)

- `apprendre/construire` compile en wasm32-wasip1 : lexeur, analyse, compilateur, `vm.c`, `base.c`, `coffre.c`,
  monocypher, `morse.c`, `qr.c`, SQLite3MC (sans WAL, sans fils d'exécution, Argon2 sans fils). Ne sont **pas**
  compilés : `serveur.c`, `aiguilleur.c`, `tls.c`.
- `apprendre/moteur.c`, `grym_web_lancer()` : `machine_creer()` sans `machine_base`, donc base en mémoire ; réponses
  aux questions données d'avance. `LISEZMOI.md` : la page « ne peut pas suspendre le moteur en attendant le clavier sans
  les en-têtes d'isolation (COOP, COEP) » ; « pas d'écrans ». `moteur.js` : WASI « pas de fichiers ».
- `src/serveur.h` : tout le HTTP passe par un `Transport` (`recevoir`, `envoyer`) ; `serveur_creer(port, jeton, titre,
  Transport)` sert déjà `tests/test_serveur.c` sans réseau. C'est la pièce qui permettrait de garder **le même HTML**
  sur le téléphone, au lieu d'écrire un second rendu.
- `src/interface.h` : `ecran_attendre()` est **bloquante** (`Issue (*ecran_attendre)(void *, Chaine *, Evenement *)`).
- `src/base.c` : `grym_objet (id INTEGER PRIMARY KEY AUTOINCREMENT, classe, supprime, supprime_avec)` distribue les
  identifiants de toutes les entités ; un identifiant n'est jamais réattribué (§ 16.3). `BASE_FORMAT` vaut 2
  (`src/base.h`), lu par `PRAGMA user_version` avant toute écriture ; plus récent : refus, base intacte.
- `src/vm.c`, `fermer_attente()`, `vu_pareil()`, `objet_change_depuis_les_vues()` : les conflits entre sessions
  (§ 16.6, 3.16 et 3.19). Après une attente, si `base_changee_ailleurs()`, les valeurs que l'utilisateur a vues restent
  comme « vues » ; écrire un champ dont la base a changé depuis est refusé, sorte `conflit`. Champ par champ ; élément
  par élément pour un champ multiple ; une suppression contre un changement, et l'inverse. Essai : `tests/conflits`.
- `grym_journal` (§ 16.19) : moment, entité, objet, désignation, champ, avant, après, auteur. Il garde « (caché) » pour
  un secret et le **nom** d'un fichier : il ne suffit donc pas pour rejouer un changement.
- Base chiffrée (§ 16.18) : clé tirée au hasard, enveloppes dans `.clés` ; coffre de format 2 pour les sauvegardes.

### 2.3 Quatre défauts trouvés en lisant (à confirmer chacun par un essai écrit avant le correctif)

1. **Le marque-page refusé.** Un visiteur dont le cookie est encore valable rouvre l'adresse à jeton : dans
   `accueillir()`, la condition `!s && strncmp(e, "GET /?jeton=", 12) == 0` est fausse, la requête part telle quelle à
   la session (`transmettre()` ne récrit que les en-têtes), et la session compare ce jeton au sien (`serveur.c`, ligne
   2023 environ) : 403 « Accès refusé ». Le marque-page promis par `docs/v2.md` § 12 et l'icône d'écran d'accueil d'un
   téléphone tombent dessus. Aucun essai ne couvre la seconde visite avec cookie (`tests/sessions-*` lus).
2. **Les places de visiteurs ne se libèrent jamais.** `Session.visiteur` n'est rempli qu'à l'accueil d'un nouveau
   visiteur et n'est remis à vide nulle part (grep de `visiteur` dans `aiguilleur.c`) ; `arreter_session()` ne le touche
   pas. Au 33e visiteur depuis le lancement : 503 « Trop de sessions ouvertes » jusqu'au redémarrage. Un téléphone perd
   souvent son cookie (cookie de session, sans `Max-Age`).
3. **L'agenda et la largeur en caractères ont des styles écrits dans la page.** `agenda()` écrit
   `style="grid-template-columns:…"` et `style="grid-column:…"` sur chaque case ; `zone()` écrit
   `style="width:calc(…ch + 2em)"` pour `large de 12 caractères`. La politique envoyée par `repondre_octets()` est
   `style-src 'self'`, sans `'unsafe-inline'`. Selon MDN (« style-src-attr », consulté le 28 novembre 2026,
   https://developer.mozilla.org/en-US/docs/Web/HTTP/Reference/Headers/Content-Security-Policy/style-src-attr),
   `style-src` régit les attributs `style` quand `style-src-attr` manque ; d'après la spécification CSP, ils sont alors
   bloqués. `docs/web.md` l'a d'ailleurs écrit pour la position libre. L'agenda tomberait donc en une colonne sans
   grille dans un vrai navigateur. Non éprouvé dans un navigateur : c'est l'essai à faire en premier.
4. **Pas de manifeste**, et `manifest-src` retombe sur `default-src 'none'` : un manifeste ajouté sans toucher la
   politique serait refusé (même cas que `media-src`, `docs/web.md` 0.25).

## 3. Le langage

### 3.1 Voie A : aucune phrase nouvelle

Principe de `docs/web.md` § 1 : une description, plusieurs sorties. Le développeur n'écrit **rien** pour le téléphone,
et on refuse de lui en donner les moyens dans ce chantier :

- pas de `visible si l'écran est étroit` : sans script, le serveur ne connaît pas la largeur de l'écran, et une
  condition que le serveur ignore ne peut pas décider de ce qu'il rend (§ 2.3 de `docs/web.md` : sans JavaScript
  nécessaire) ;
- pas de second écran « pour téléphone » : deux descriptions divergeraient.

Ce que le développeur **doit** savoir, et que le guide dira :

| Sur 380 pixels | Ce que ça devient | Ce qu'il peut faire |
|---|---|---|
| `côte à côte :` | l'un sous l'autre (déjà) | rien |
| `en position libre :` | empilé dans l'ordre écrit (déjà) | écrire les éléments dans l'ordre de lecture, ce que l'atelier fait |
| les onglets | barre qui défile, un panneau à la fois (A3) | rien |
| une liste (tableau) | chaque ligne en fiche : « Colonne : valeur » (A3) | limiter les colonnes avec `avec …` |
| l'agenda | grille qui défile à l'horizontale, heures fixes (A2, A3) | offrir une vue « Jour », comme Praxis |
| un menu | barre qui passe à la ligne | rien |
| une zone `(son)` | le micro du téléphone | savoir que le navigateur ne transcrit pas (§ 8) |
| un graphique | SVG à `max-width:100%` (déjà) | rien |

### 3.2 Voie B : trois tournures, proposées pour plus tard

Rien de ceci n'entre dans la voie A. Exemple complet, tiré de Praxis :

```
Les données s'emportent sur un appareil.
Une écriture, conservée, hors des appareils, a :
    …
L'écran de la séance, « Séance », pour une séance, montre :
    …
    un bouton « Facture ou quittance », visible si le travail emporté est faux,
    …
L'écran des retours, « Changements à trancher », montre :
    la liste des changements en attente, avec le moment, l'appareil et la description,
    un bouton « Appliquer quand même »,
    un bouton « Écarter », destructif, à confirmer par « Écarter ce changement ? Il reste lisible dans l'historique. ».
Quand on clique sur « Appliquer quand même » dans l'écran des retours :
    Appliquer le changement en attente choisi de l'écran.
Quand on clique sur « Écarter » dans l'écran des retours :
    Écarter le changement en attente choisi de l'écran.
```

- `Les données s'emportent sur un appareil.` : au premier niveau du programme principal, une fois, comme
  `La base est chiffrée.`. Sans elle, `grym emporter` refuse : rien ne quitte le cabinet sans que le programme le dise.
  Refus : « … se déclare au premier niveau du programme. », « … se déclare une seule fois. ». Compacte : `_s_emportent`.
- `, hors des appareils,` sur une entité (après `conservé`, comme `, journalisé,`) : ses objets restent au cabinet.
  Une entité emportée ne peut pas désigner une entité hors des appareils : « La séance désigne une facture, qui reste
  au cabinet : écris aussi « , hors des appareils, » sur la séance, ou retire-le de la facture. » Compacte :
  `_hors_appareils`.
- `le travail emporté` : vrai ou faux, vrai quand le programme tourne sur une copie emportée ; le pendant de
  `le service à plusieurs postes` (3.18). Il sert à cacher ce qui n'a pas de sens hors ligne : une facture numérotée
  au téléphone entrerait en conflit d'unicité avec celles du cabinet. Compacte : `_travail_emporté`.
- `les changements en attente` : une liste en lecture seule, comme `les décodages WSJT` ; chacun a `le moment`,
  `l'appareil`, `l'auteur`, `la description` (une ligne par champ : « téléphone : poste 079 123 45 67, appareil 078 000
  00 00 »). `Appliquer le changement en attente c.` rejoue sa transaction en imposant les valeurs de l'appareil,
  journalisé et signé ; l'unicité et les règles (§ 16.14) restent vérifiées, et peuvent refuser. `Écarter …` le retire
  de la liste et l'inscrit au journal, entier. Hors d'une action : « Un calcul n'applique rien : … ».
- Sur un appareil, `Supprimer … définitivement` est refusé : « Effacer sans retour se fait au cabinet, pas sur un
  appareil emporté. » ; aucun effacement irréversible hors ligne.
- Aucun mot réservé : `emportent`, `appareils`, `emporté`, `attente` ne comptent qu'ainsi placés.
- Avertissement (comme ceux de la 3.20) : un programme qui déclare `s'emportent` sans jamais lire
  `les changements en attente` est averti : « Des changements rapportés peuvent attendre : aucun écran ne les montre. »

## 4. L'architecture

### 4.1 Voie A, fichier par fichier

- `src/aiguilleur.c`, `accueillir()` : un visiteur connu qui demande `/?jeton=` reçoit 303 vers `/` (jeton juste), sans
  passer à la session ; un jeton faux reste refusé et freiné. Quand les 32 places sont prises, un nouveau visiteur
  reprend la place d'une session arrêtée (`pid == 0`), la moins récemment active ; une place dont la session vit n'est
  jamais reprise. `veiller()` vide `visiteur` d'une session arrêtée par inactivité.
- `src/serveur.c`, `agenda()` et `zone()` : plus aucun attribut `style`. Les places de la grille passent dans la feuille
  de l'écran, comme la position libre : `feuille_des_places()` reçoit les règles `.agenda-K{grid-template-columns:…}` et
  une classe par case (`.c-q-t`), ou des classes génériques `col-2`… `col-43`, `rang-2`… `rang-58` écrites une fois dans
  `feuille_de_style()` (six semaines au plus, 7 h à 20 h élargies : bornes à calculer depuis `agenda()`). Préférence :
  la feuille de l'écran, déjà servie et déjà invalidée par sa série.
- `feuille_de_style()` : un bloc `@media (max-width:600px)` et un bloc `@media (pointer:coarse)` :
  - marges : `main` et `form.ecran` passent de 24 à 12 pixels ;
  - cibles tactiles : `button`, `input`, `select` à 44 pixels de haut sous `pointer:coarse` (WCAG 2.2, critère 2.5.5,
    niveau AAA : 44 × 44 ; le minimum AA, 2.5.8, est 24 × 24 ; W3C, « Understanding SC 2.5.8 »,
    https://www.w3.org/WAI/WCAG22/Understanding/target-size-minimum.html, consulté le 28 novembre 2026) ;
    les boutons radio de sélection d'une liste grandissent d'autant ;
  - champs : `input[type=text]` à `width:100%` ; police de 16 pixels dans les champs (Safari sur iPhone agrandit la page
    au toucher d'un champ plus petit : connu, non vérifié ici) ;
  - questions v1 : `p.champ>label` sans `min-width:12rem`, `.refus` sans `margin-left:12rem` ;
  - listes : `table.liste`, `tr`, `td` en `display:block` ; chaque `td` affiche son titre par
    `td::before{content:attr(data-colonne)}`. `liste()` ajoute `data-colonne="…"` (échappé) à chaque cellule ; c'est
    un attribut, pas un style : la politique ne s'y oppose pas ;
  - onglets : `.onglets>.barre{overflow-x:auto}` ; menus : `.menus{flex-wrap:wrap}` ; `.entete{flex-wrap:wrap}` ;
  - agenda : colonne des heures en `position:sticky;left:0`.
- `debut_page()`, `page_ecran()` : `<link rel="manifest" href="/manifeste" crossorigin="use-credentials">` (la session
  exige son cookie à chaque requête : sans `use-credentials`, le manifeste serait chargé sans cookie et refusé ; règle
  du manifeste citée de mémoire, à vérifier), `<link rel="apple-touch-icon" href="/logo">` quand un logo existe.
- `repondre_octets()` : `manifest-src 'self'` dans la politique.
- Nouvelle adresse `GET /manifeste` (`application/manifest+json`) : `name` (titre de l'application), `display:
  "standalone"`, `start_url` : l'adresse à jeton de l'aiguilleur, que la session ne connaît pas. L'aiguilleur la lui
  passe par une variable d'environnement au lancement (`lancer_session()`), comme `GRYM_SESSION`. Sans aiguilleur
  (`grym servir` seul, 127.0.0.1), pas de manifeste : rien à installer sur un téléphone.
- `docs/installation-multiposte.md` § 7 : « Depuis un téléphone » : installer `autorite.crt` (iPhone : profil, puis
  confiance totale dans les réglages ; Android : certificat d'autorité de l'utilisateur ; les deux parcours sont à
  éprouver sur un vrai appareil), le VPN, puis « Sur l'écran d'accueil ».

Aucune instruction de machine, aucune fonction d'interface, rien dans la base.

### 4.2 Voie B : le modèle de réconciliation

**L'idée.** Une période hors ligne est une très longue question. Le § 16.6 sait déjà ce qu'il faut faire quand
l'utilisateur a vu une valeur, que la base a changé pendant qu'il réfléchissait, et qu'il écrit : refuser, sorte
`conflit`, sans rien écraser. La voie B applique exactement cette règle, transaction par transaction de l'appareil.

**Emporter.** `grym emporter Praxis.grym --vers appareil.grymd` (puis, par le réseau, l'aiguilleur) :

1. dans une transaction de la base du cabinet : inscrire l'appareil dans `grym_appareil (id, nom, debut, fin,
   dernier_rapport, oublie)` et lui réserver un bloc d'identifiants en avançant la séquence de `grym_objet`
   (`UPDATE sqlite_sequence SET seq = seq + 100000 WHERE name = 'grym_objet'`). La documentation de SQLite
   (https://www.sqlite.org/autoinc.html, à relire) dit que cette table se modifie par un UPDATE ordinaire. Le cabinet ne
   distribuera jamais ces numéros ; ceux que l'appareil n'utilise pas sont perdus, comme un objet supprimé : la promesse
   « jamais réattribué » tient ;
2. copier la base (sans les entités `hors des appareils`, ni les lignes de `grym_fichier` qui ne servent qu'à elles),
   puis, dans la copie : séquence ramenée au début du bloc, `grym_emport (appareil, debut, fin, empreinte_schema,
   numero)` et `grym_carnet` vide, `PRAGMA user_version = 3` ;
3. base chiffrée : la copie reçoit **sa propre clé** (re-chiffrement de la copie par SQLite3MC), enveloppée sous un mot
   de passe d'appareil choisi à l'emport. Un téléphone volé ne livre pas la clé de la base du cabinet.

**Le format 3** sert de verrou (charte, art. 13.1) : un `grym` plus ancien refuse la copie avant toute écriture. Sans
cela, il y écrirait sans tenir le carnet, et ces écritures ne reviendraient jamais au cabinet. La base du cabinet,
elle, reste au format 2 : `grym_appareil` est une table de plus, qu'un `grym` ancien ignore sans danger.

**Travailler.** Sur la copie, chaque écriture de la machine (`base_conserver()`, `base_ecrire_champ()`, `base_gagner()`,
`base_supprimer()`, `base_retablir()`) ajoute une ligne à `grym_carnet (transaction, rang, sorte, entite, objet, champ,
vu, nouveau, fichier)` dans la même transaction SQLite. `vu` est la valeur lue avant la première écriture de ce champ
dans cette exécution, sous la forme qu'utilise `vu_pareil()` (un lien : son identifiant ; deux absents égaux) ; un
fichier part entier (`fichier`, ses octets), le journal ne gardant que son nom. Une transaction annulée n'en laisse
rien. `grym_carnet.transaction` est un numéro croissant : une exécution, ou un événement d'écran (charte, art. 7).

**Rapporter.** `grym rapporter appareil.grymd` (puis par le réseau). Dans un processus qui a chargé le programme
(il faut ses classes, ses règles, son journal), pour chaque transaction du carnet, dans l'ordre, une transaction de la
base du cabinet :

1. déjà appliquée (`numero ≤ dernier_rapport`) : sautée ; le rapport se rejoue sans doublon si la liaison tombe ;
2. pour chaque ligne : la valeur actuelle au cabinet est-elle `vu` ? Un objet créé l'est-il avec un identifiant du bloc
   encore libre ? Une suppression vise-t-elle un objet inchangé ? Toutes oui : les écritures passent par la machine
   (unicité, règles, journal signé « auteur (appareil nom) », moment de l'appareil gardé) ;
3. une seule non, ou un refus d'unicité ou de règle : **toute la transaction** va dans `grym_attente`, avec ses lignes,
   la valeur du cabinet et la raison ; rien d'elle n'est écrit ailleurs ;
4. une transaction qui touche un objet créé ou écrit par une transaction mise en attente va en attente aussi (sinon
   une note désignerait un patient qui n'existe pas encore au cabinet) ;
5. `dernier_rapport` avance dans la même transaction que ce qu'il compte.

Au bout : le carnet est vide côté appareil (tout est soit au cabinet, soit dans `grym_attente` du cabinet) ; alors
seulement l'appareil reçoit une copie fraîche, et garde le reste de son bloc. Rien n'est perdu : chaque changement de
l'appareil est écrit, ou attend, lisible, une décision humaine. Rien n'est fusionné en silence : deux valeurs
différentes du même champ ne se combinent jamais.

**Le téléphone lui-même** (après B1 à B3, hors de ce chantier, § 8) : `serveur.c` compilé en wasm dans un Worker, avec
un `Transport` dont `recevoir()` attend par `Atomics.wait` ce que la page lui envoie (formulaires de l'écran) ; la page
affiche le HTML rendu. Même HTML qu'à la voie A, aucun second rendu. Il faut l'isolation (COOP, COEP), qu'un Service
Worker peut poser sur ses réponses en cache ; et des fichiers WASI posés sur l'OPFS (accès synchrone dans un Worker)
pour que SQLite garde la copie. Rien de cela n'est vérifié sur Safari pour iPhone.

## 5. Sécurité et compatibilité

**Voie A.**

- Le 303 pour un visiteur connu ne donne rien de plus : il fallait déjà le cookie, et le jeton reste comparé en temps
  constant (`meme()`). La reprise d'une place ne touche que les sessions arrêtées : aucune session vivante n'est
  coupée, rien de validé ne se perd (§ 17).
- `manifest-src 'self'` n'ouvre que le manifeste du même hôte. Le manifeste porte le jeton dans `start_url` : il n'est
  servi qu'à un visiteur qui a déjà le cookie, donc qui avait déjà le jeton.
- Un téléphone perdu porte un cookie et, sur son écran d'accueil, le jeton : effacer le fichier `jeton` retire l'accès
  à tous les marque-pages (`docs/v2.md` § 12). Le guide le dira ; `Les utilisateurs se connectent.` (§ 16.20) reste la
  vraie défense, et Praxis a sa page de garde.
- Compatibilité : aucun programme ne change de sens ; seule l'apparence change sous 600 pixels. Une liste en fiches au
  téléphone n'est pas une rupture (art. 13.3 : même programme, mêmes réponses, même résultat).
- Refusé : écouter en clair pour un téléphone qui n'aurait pas l'autorité ; s'exposer sur internet sans VPN.

**Voie B.**

- Ce qui s'attaque : la copie volée (chiffrée sous sa propre clé, Argon2id) ; un carnet forgé (le rapport n'est accepté
  que d'un appareil inscrit, par un secret d'appairage, sous TLS, et `oublie` le révoque) ; un bloc d'identifiants usurpé
  (un objet créé hors du bloc de l'appareil va en attente).
- Ce qui casse : **restaurer une sauvegarde du cabinet** antérieure à l'emport remet la séquence en arrière et oublie
  l'appareil. Le cabinet pourrait redistribuer des numéros du bloc. Parade : un appareil inconnu voit tout son carnet
  mis en attente (rien de perdu), et une création dont l'identifiant existe déjà va en attente. Le cabinet doit réémettre
  un bloc au-delà du plus grand identifiant connu de l'appareil.
- Le schéma : un champ ajouté au cabinet depuis l'emport ne gêne rien (le carnet nomme ses champs) ; un champ retiré ou
  renommé met en attente les lignes qui le visent.
- Les données de santé quittent le cabinet sur un appareil : le client doit le savoir par écrit, comme pour la clé de
  secours (§ 16.18). Ce n'est pas un avis juridique.
- Charte : art. 7 (« versions parallèles des données ») et art. 11 (le réseau) demandent une révision numérotée avant
  le premier patch B.
- Refusé : fusionner deux valeurs ; « le dernier qui écrit gagne » ; renuméroter les objets de l'appareil au retour
  (un lien partagé changerait de sens) ; effacer définitivement hors ligne.

## 6. Les étapes

### Voie A : quelques patchs, quelques jours

*État au 1er décembre 2026 : A1 livré le 28 novembre 2026 (`tests/sessions-places`) ; A2, A3 et A4 livrés en grammaire 3.66
(§ 22.29), éprouvés dans Chrome sur 390 pixels de large, pas sur un vrai téléphone. Écarts : la grille de l'agenda et la
largeur passent par des classes génériques de `/style.css` plutôt que par la feuille de l'écran (plus simple, quelque
14 Ko de règles en plus) ; l'en-tête d'une liste en fiches est caché, chaque cellule disant sa colonne ;
`apple-touch-icon` et le manifeste n'existent que derrière l'aiguilleur. Le défaut 3 du § 2.3 est confirmé : dans Chrome,
l'agenda tombait en une colonne.*

**A1. Les deux défauts de l'aiguilleur.** Essais d'abord (dans `tests/sessions-concurrentes`, client Python) : un
visiteur avec cookie rouvre `/?jeton=…` et obtient 303 puis 200 ; 40 visiteurs successifs d'un programme qui se
termine aussitôt : le 33e entre. Correctifs dans `accueillir()` et `veiller()`. Ne fait pas : rien du téléphone.

**A2. Plus aucun style écrit dans la page.** Essai d'abord dans `tests/test_serveur.c` : aucune page servie (dont
l'agenda de Praxis, servi par `servir_projet()`, et une zone `large de 12 caractères`) ne contient ` style="`. Puis
l'agenda et la largeur passent par la feuille de l'écran. Éprouver dans un vrai navigateur que l'agenda est une grille
avant et après. Ne fait pas : la mise en page étroite.

**A3. Le petit écran et le doigt.** Essais dans `test_serveur.c` : la feuille contient la règle `@media (max-width:600px)`
et `pointer:coarse` ; chaque `td` d'une liste porte `data-colonne` échappé (un titre de colonne `<b>` reste du texte).
Puis la feuille et `liste()`. Éprouver sur un iPhone et un Android réels : Praxis, écrans séance, patients, agenda.
Ne fait pas : l'installation.

**A4. Sur l'écran d'accueil.** Essais : `/manifeste` refusé sans cookie, servi avec, `start_url` égale à l'adresse de
l'aiguilleur, politique avec `manifest-src 'self'` ; `apple-touch-icon` présent seulement avec un logo. Puis le guide,
§ 7 de `docs/installation-multiposte.md`. Ne fait pas : le hors-ligne, ni un Service Worker.

### Voie B : des semaines, après un mois d'usage de A

**B1. Emporter et rapporter, sur des fichiers, sans téléphone.** `grym emporter`, `grym rapporter`, format 3,
`grym_appareil`, `grym_emport`, `grym_carnet`, `grym_attente`, bloc d'identifiants. Essais d'abord, en script
`tests/emport` sur le modèle de `tests/conflits` : un champ changé des deux côtés va en attente et les deux valeurs sont
lisibles ; deux champs différents passent ; une création au téléphone garde son identifiant ; un rapport rejoué deux
fois n'écrit qu'une fois ; une base de format 3 refusée par l'ancien chemin ; une restauration du cabinet met tout en
attente. Ne fait pas : le langage, le réseau, le wasm. Estimation : deux semaines, non mesurée.

**B2. Le langage.** Les quatre tournures du § 3.2, leurs formes compactes, refus et avertissement ; `PROG(…)` dans
`tests/test_machine.c` pour `le travail emporté`, `les changements en attente`, `Appliquer`, `Écarter` ; imprimeur,
`compact.c`, `lsp.c`. Grammaire 3.5x, `docs/vm.md` § 8. Ne fait pas : le réseau.

**B3. Par le réseau.** Appairage par code QR (`qr.c` est là) affiché au cabinet : identifiant d'appareil, secret,
empreinte du certificat ; `POST /appareil/rapporter` et `GET /appareil/emporter` dans `aiguilleur.c`, sous TLS,
freinés comme le jeton. Essai : `tests/sessions-reseau` étendu, client Python. Ne fait pas : la page sur le téléphone.

## 7. Les questions qui changent la logique du langage

**Q1. Ce qui s'emporte.**
(a) toute la base ; (b) toute la base, sauf les entités `, hors des appareils,` ; (c) un sous-ensemble par `dont`
(« les séances de la semaine et ce qu'elles désignent »).
Recommandation : (b). (a) emporte la comptabilité dans la poche ; (c) oblige à calculer une fermeture des liens, à
refuser au téléphone les liens vers ce qui n'est pas venu, et rend la copie dépendante du jour de l'emport.

**Q2. L'unité de la mise en attente.**
(a) le champ ; (b) la transaction de l'appareil (un événement d'écran) ; (c) tout le carnet.
Recommandation : (b). (a) appliquerait la moitié d'un « Enregistrer », ce que l'art. 7 interdit ; (c) bloquerait une
journée de notes pour un numéro de téléphone.

**Q3. Où se tranchent les changements en attente.**
(a) dans le langage (`les changements en attente`, `Appliquer`, `Écarter`), l'écran écrit par le développeur ;
(b) une page intégrée à `grym`, comme la page de connexion du § 16.20 ; (c) seulement dans le terminal de
`grym rapporter`.
Recommandation : (a), avec l'avertissement du § 3.2. (b) demande deux interfaces intégrées de plus (Qt et HTML) ;
(c) les cache à qui n'ouvre pas le terminal, ce qui revient à les perdre.

## 8. Hors du chantier, et pourquoi

- **Le moteur sur le téléphone** (wasm, Worker, `Atomics.wait`, OPFS, Service Worker, installation hors ligne). Rien
  n'est vérifié sur Safari pour iPhone : ni `SharedArrayBuffer` sous isolation, ni l'accès synchrone à l'OPFS dans un
  Worker. Il faut d'abord une pointe d'une semaine, jetable, qui ouvre l'écran de la séance de Praxis dans un iPhone
  hors ligne. Repli si `Atomics.wait` manque : Asyncify (binaryen), un outil de construction de plus pour `apprendre/`,
  ou une machine qui rend la main à chaque attente (refonte de `vm.c`, à écarter). La taille de `grym.wasm` : je ne sais
  pas, il n'a pas été construit.
- **La garde des données sur l'appareil.** WebKit peut effacer les données d'une origine inutilisée ; une application
  posée sur l'écran d'accueil a de meilleures chances que `navigator.storage.persist()` soit accordé (WebKit, « Updates
  to Storage Policy », https://webkit.org/?p=14403, date non relevée, consulté le 28 novembre 2026). Un carnet effacé
  serait une perte : la voie B devra rapporter dès que le réseau revient, et le dire à l'écran tant qu'un carnet attend.
- **La transcription au téléphone.** Le navigateur n'a pas de transcripteur (`vm.c` : « Sans transcripteur (console,
  navigateur) ») ; whisper n'est pas dans le build wasm. Par la voie A, la dictée arrive en son, et `transcrit du` reste
  vide : le programme peut transcrire plus tard au cabinet par `la transcription de x` (§ 15.8), depuis l'application
  fabriquée, si elle ouvre la même base pendant le service. Ce dernier point n'est pas éprouvé
  (`docs/installation-multiposte.md`, « Ce qui n'est pas encore fait »). Le décodage du morse, lui, est dans le build
  wasm (`morse.c`).
- **Écoutille au téléphone.** Ports série et WSJT-X refusent sous `__wasi__` (`LISEZMOI.md`) ; un navigateur de
  téléphone n'a pas d'accès série. Hors de portée des deux voies.
- **Les notifications, la géolocalisation, l'appareil photo au-delà de `capture`** : aucun besoin écrit dans `projets/`.
- **Le guide du VPN** : il dépend du routeur du cabinet (`docs/installation-multiposte.md` § 7 le dit déjà).
