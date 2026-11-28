# Chantier 8 : le catalogue, partager des bibliothèques et des applications

Conception du 28 novembre 2026. Rien n'a été modifié dans le dépôt. Ce qui n'a pas été vérifié est dit comme tel.

## 1. Thèse

Un langage qu'une seule personne alimente reste l'outil de cette personne. Le catalogue donne aux bibliothèques et aux applications d'un autre un endroit où se trouver, sans que le mainteneur entretienne un seul serveur : un dépôt Git public, un fichier d'index signé, des dossiers de bibliothèques figés, une empreinte SHA-256 par fichier. `grym` ne fait aucun accès réseau ; il lit un dossier, vérifie, copie. Pour qui : le mainteneur d'abord (il publie), puis ses cousins de métier qui bâtissent une application chez un client. Exemple du dépôt : la QR-facture de Praxis existe en quatre copies identiques (`projets/Praxis/{Praxis,Nicolas,Lorianne,Test de charge}/bibliothèques/Suisse santé`) que `outils/praxis-propager` et `tests/praxis-versions` gardent semblables à la main ; Écoutille écrit à la main le pays d'un indicatif, la bande ADIF et un sinus que personne d'autre ne peut reprendre.

## 2. Ce qui existe déjà et qu'on réutilise

Vérifié par lecture.

- **Bibliothèques** : `docs/grammaire.md`, § 21.9 (2.61, 2.62, 2.63). Dossier `bibliothèques/<Nom>/`, entrée `bibliothèque.grym` (ou `.grymc`), `Cette bibliothèque est « X », version N.`, version exacte, une seule version par application, ni entité ni règle, fichiers internes (`Ce fichier est interne à sa bibliothèque.`, `_interne`). Code : `declaration_bibliotheque`, `utiliser`, `bibliotheque_courante`, `bibliotheque_cachante` dans `src/analyseur.c`. Essais : `tests/bibliotheques` (script sh, fonctions `verifier` et `contient`, dossier temporaire).
- **Fonctions C** : § 21.10 (3.14). `src/natif.c`, `src/grym_natif.h`, instruction `NATIF` (`I_NATIF`). Point décisif pour la confiance : `natif_charger` (`src/vm.c`, vers la ligne 1170) charge **tout fichier** nommé `bibliothèques/<X>/natif.<dylib|so|dll>`, sans vérification autre que `grym_natif_version`. Essais : `tests/natif`.
- **Gabarit de projet** : `projets/` (Amis du Tilleul, Gestion de projet, Drogman, Écoutille, Praxis et ses quatre versions). `projet.grymatelier` : lignes `clé : valeur` (`programme principal : Praxis.grym`, `application, nom : …`, `application, version : …`). `creer_projet` et `installer_exemple` dans `src/atelier/projet.cpp`. `docs/atelier.md`, § 5 quater (Nouveau projet).
- **Gestes de l'atelier** : `struct Geste` (`avant`, `description`, `renommes`) et `annuler_geste` dans `src/atelier/reecriture.h` ; `forme_utiliser()` (expression régulière sur `Utiliser « … »` et `_utiliser « … »`) dans `reecriture.cpp` ; le commentaire de `fenetre.cpp:378` : « réanalysé, annulé s'il casse, défait par Annuler le dernier geste ». Un ajout de bibliothèque est un geste de plus.
- **Cryptographie déjà embarquée** : `sha256` (`src/empreinte.c`, exposée dans `empreinte.h`) ; Monocypher 4.0.2 dans `vendor/monocypher` avec `crypto_eddsa_key_pair`, `crypto_eddsa_sign`, `crypto_eddsa_check` (« EdDSA with curve25519 + BLAKE2b » dans `monocypher.h`) ; `aleatoire_systeme` ; dans `src/coffre.c`, le modèle d'un fichier de clé protégé : `secours_creer` (clé secrète chiffrée par Argon2id et XChaCha20-Poly1305, clé publique en clair authentifiée avec), `secours_hex_ecrire` et `secours_hex_lire` (clé publique en 64 chiffres hexadécimaux, comme `clé-de-secours.pub`). **Aucun appel à `crypto_eddsa_*` n'existe encore dans `src/`** (grep) : la signature serait son premier emploi.
- **Instructions et blocs** : `src/bytecode.h`. Chaque `Bloc` porte `fichier` (« fichier source d'une formule déclarée dans un fichier utilisé »), `code`, `taille_code`, `constantes` ; `instruction_a_operande` et `instruction_taille` permettent de parcourir le code. Les instructions à effet existent par nom : `I_ENVOI`, `I_COURRIEL`, `I_COMMANDE`, `I_NATIF`, `I_PORT_SERIE`, `I_PORTS`, `I_ENREGISTRER`, `I_EXPORTER`, `I_SAUVEGARDER`, `I_SAUVEGARDER_COFFRE`, `I_SAUVEGARDER_JOUR`, `I_RESTAURER`, `I_CONSERVER`, `I_SUPPRIMER`, `I_SUPPRIMER_DEFINITIVEMENT`.
- **Commandes** : `main` dans `src/grym.c` (dispatch par `argc` et `strcmp`) ; précédent d'un alias accentué : `desassembler` et `désassembler`. `grym verifier`, `grym exemples`, `grym scenarios`, `grym migration` existent.
- **Fabrication** : `a_ignorer` (`src/atelier/fabrication.cpp`) écarte les fichiers cachés, `.grymd`, `.grymb`, `projet.grymatelier`, `.clés`, `.coffre`. Précédent du dossier « Licences » avec `LISEZ-MOI.txt` (18 novembre 2026, pour Shine). Précédent d'un faux serveur local pour les essais d'envoi : `execution.cpp` (adresse remplacée par `http://127.0.0.1`, seule exception admise au HTTPS, § 22.18).
- **Ce qui manque** : `grym` n'a aucun client HTTPS (`src/tls.c` n'ouvre que `MBEDTLS_SSL_IS_SERVER`) ; le cœur n'a ni zip ni inflate (grep). L'atelier a Qt Network.

### Le premier contenu possible (vérifié dans `projets/`)

| Candidat | Où | Ce qui reste à faire |
|---|---|---|
| QR-facture, référence RF (ISO 11649), formats ASPSMS | `bibliothèques/Suisse santé` v2, 110 lignes, déjà bibliothèque | Séparer en deux (QR-facture, SMS) : à décider. `Le nombre à deux chiffres d'un nombre` est dans l'entrée, donc exporté, sous un nom très courant |
| Pays ISO, numéro de pièce, mois en lettres, jour et montant bancaires | `Praxis/actions.grym` (981, 433, 895, 1084, 1093) | À extraire. Le code ISO d'un pays existe déjà en double (outils de la bibliothèque, `Le code pays d'un pays`) |
| Lecture camt.053 et camt.054, pain.001 | `Praxis/actions.grym` (1210 à 1235, 996) | Dépendent des entités du cabinet : réécrire autour d'aptitudes, comme `chose tarifée` |
| Indicatif, pays d'un indicatif (série UIT), bande ADIF, mode ADIF, champ ADIF, locator Maidenhead, portée, azimut, sinus et arc tangente en séries | `Écoutille.grym` (603 à 1075) | `L'enregistrement ADIF d'un passage` lit une entité : aptitude. Les sinus écrits à la main sont le cas d'école d'une fonction C, donc d'un niveau que le catalogue n'ouvre pas encore |
| RTF d'un texte | `Drogman.grym` (495 à 525) | Appelle `l'anonyme du texte`, propre à l'application : à détacher |
| Traduction DeepL puis Google | `Drogman.grym` (361), et « comme Écoutille » : dupliquée | Lit `le réglage conservé` : les clés deviennent des paramètres. C'est le meilleur cas d'essai pour les effets (internet) |
| Modèles d'application | Amis du Tilleul (158 + 64 + 106 lignes), Gestion de projet (148 + 41 + 36), Praxis neutre (3228 + 1241 + 466) | Retirer les noms de personnes des remarques (voir § 5) |

Je n'ai trouvé dans `projets/` ni calcul de TVA ni jours fériés par canton. Les fériés fribourgeois de `Test de charge/charge.grym` sont « cités de mémoire » (son propre mot) : ils n'entrent pas au catalogue tels quels. Ni TVA ni IBAN complet (seule la longueur est contrôlée, `données.grym:346`) : à écrire, sources citées.

## 3. Le langage et les commandes

### 3.1 Le modèle, pesé contre un vrai registre

| | Dépôt Git + index signé | Registre (serveur, comptes) |
|---|---|---|
| Entretien | aucun serveur ; `git push` | hébergement, sauvegardes, mises à jour de sécurité, mots de passe, abus |
| Comptes | aucun (contribution par demande de fusion GitHub, ou par courriel) | à créer, à protéger, à modérer |
| Recherche | locale, dans l'index (quelques dizaines de lignes) | côté serveur |
| Retrait d'une version | à la prochaine lecture de l'index | immédiat |
| Confiance | une clé, un relecteur | à construire |
| Limite d'échelle | une centaine de bibliothèques, un relecteur | au-delà |
| Hors ligne | oui, après un premier `git pull` | non |
| Catalogue privé (cabinet, entreprise) | même format, un dossier local | un second serveur |

Choix : le dépôt. Un registre est un second produit à tenir, pour un mainteneur seul qui en tient déjà trois systèmes et un langage. Le goulot est la relecture, pas la technique ; à quelques dizaines de bibliothèques il n'en est pas un.

### 3.2 La disposition du dépôt (nom proposé : `grymoir-catalogue`, non créé)

```
index.txt                      l'index, texte, écrit par « publier », jamais à la main
index.txt.signature            64 octets en hexadécimal : signature EdDSA des octets exacts de index.txt
LISEZ-MOI.txt                  comment relire, comment proposer une bibliothèque
bibliothèques/Suisse santé/2/  une version : ses fichiers, tels qu'ils iront dans le projet
    bibliothèque.grym
    outils.grym
    LICENCE.txt                obligatoire
    empreintes.txt             « sha256  chemin », une ligne par fichier, triée
modèles/Praxis/2026.11.06/     un modèle : un projet sans ses données
```

Une version publiée ne change jamais d'octet ; un correctif est une nouvelle version. L'index :

```
Remarque : index du catalogue GrymoiR, écrit par « grym bibliotheque publier ».
format : 1
catalogue : GrymoiR
numéro : 14
valable jusqu'au : 2027-02-28
bibliothèque : Suisse santé
    version : 2
    empreinte : <SHA-256 de empreintes.txt, 64 chiffres>
    résumé : QR-facture suisse (SIX IG 2.4), référence RF (ISO 11649), formats d'ASPSMS
    auteur : Alain Thiémard
    licence : <identifiant>
    sources : SIX, Implementation Guidelines QR-bill 2.4, § 4.2.2
    effets : calcule seulement
    utilise : (rien)
    changements : la référence du créancier (RF), version 2
    retirée : non
```

Règles : une clé inconnue est ignorée (avenir) ; un `format` plus grand que celui de `grym` est refusé avec « Mets `grym` à jour » (même esprit que l'art. 13, point 1, pour les bases). Une bibliothèque qui contient du code natif n'a pas sa place dans l'index (§ 5).

### 3.3 Les commandes

Noms en toutes lettres. Sans accent d'abord, l'accent en alias, comme `desassembler` et `désassembler`. `grym bibliothèque mettre à jour` (trois mots) est aussi accepté, `mettre-a-jour` est la forme écrite dans la doc (le trait d'union existe sur un clavier suisse romand). Les arguments à espaces se citent pour le shell : `"Suisse santé"`.

```
grym bibliotheque chercher [mot…]            liste ; sans mot, tout le catalogue
grym bibliotheque montrer "Nom"              fiche : résumé, auteur, licence, sources, effets, dépendances, changements
grym bibliotheque ajouter "Nom" [--version N] [--dans fichier.grym] [--accepter-les-effets]
grym bibliotheque mettre-a-jour ["Nom"] [--appliquer] [--accepter-les-effets]
grym bibliotheque verifier                   les copies du projet contre leur origine
grym modele chercher [mot…]
grym modele nouveau "Modèle" "Mon projet" [--dans dossier]
```

Options communes : `--catalogue dossier` (sinon la variable d'environnement `GRYMOIR_CATALOGUE`, sinon le dossier de cache de l'atelier : emplacement à fixer, non vérifié) et `--projet dossier` (sinon le dossier courant s'il porte un `projet.grymatelier` ou un seul `.grym`).

Commandes du mainteneur, dans le même `grym` : `grym bibliotheque creer-cle` (écrit `catalogue.cle`, protégée par mot de passe, et `catalogue.pub`) et `grym bibliotheque publier "dossier" --catalogue dépôt` (copie, calcule les empreintes, constate les effets, signe, écrit l'index).

### 3.4 Ce que fait `ajouter`, étape par étape

1. Lit et vérifie l'index (signature, `valable jusqu'au`, numéro jamais inférieur à celui déjà vu).
2. Choisit la version (la dernière non retirée, ou `--version`). Une version retirée : « La version 2 de « X » a été retirée : <motif>. Choisis la version 3. »
3. Vérifie chaque fichier contre `empreintes.txt`, et `empreintes.txt` contre l'index.
4. Ajoute les dépendances (`utilise :`), chacune avec sa version exacte et son propre contrôle. Pas de résolveur : les versions sont exactes, un conflit est refusé comme au § 21.9.
5. Constate les effets sur les fichiers copiés (§ 5.2), pas sur ceux que l'index annonce. Un écart avec l'index est un refus.
6. Écrit, analyse, défait en cas de refus (le modèle de `fenetre.cpp:378`) : copie dans `bibliothèques/<Nom>/`, insère `Utiliser la bibliothèque « Nom », version N.` en tête du programme principal (ou de `--dans`), ouvre l'analyse du projet. Si l'analyse refuse (doublon de nom, § 21.5), tout est rendu à l'état d'avant, octet pour octet, et le message de l'analyseur est montré.
7. Écrit `bibliothèques/origines.txt`.

Le projet principal est celui de `projet.grymatelier` (`programme principal :`). Praxis range la phrase dans `données.grym` (ligne 2), d'où `--dans`. Si le programme est en forme compacte (`.grymc`), la phrase insérée est `_utiliser _bibliothèque « Nom » N` (forme existante du § 21.9) : aucune forme compacte nouvelle.

Exemple complet (les valeurs sont un exemple) :

```
$ grym bibliotheque chercher QR
QR-facture      version 1   calcule seulement   QR-facture suisse (SIX IG 2.4), référence RF
$ grym bibliotheque ajouter "QR-facture"
« QR-facture » version 1 : 4 fichiers vérifiés. Effets : calcule seulement.
Ajoutée dans bibliothèques/QR-facture. Phrase écrite dans Praxis.grym, ligne 4.
```

et dans `Praxis.grym` :

```
Remarque : Praxis, le programme.
Utiliser « actions ».
Utiliser la bibliothèque « QR-facture », version 1.
```

`bibliothèques/origines.txt` (lu par `grym bibliotheque` seul ; l'analyseur l'ignore, à prouver par un essai écrit d'abord) :

```
Remarque : d'où vient chaque copie ; écrit par « grym bibliotheque ».
bibliothèque : QR-facture
    version : 1
    empreinte : <64 chiffres>
    catalogue : GrymoiR
    index : 14
    ajoutée le : 2026-12-02
    effets : calcule seulement
```

### 3.5 Refus et messages (français, avec la forme juste)

- « La bibliothèque « X » n'est pas dans le catalogue. Cherche avec : grym bibliotheque chercher X »
- « L'index du catalogue n'est pas signé par la clé de GrymoiR : refusé, rien n'est copié. »
- « L'index numéro 12 est plus ancien que le numéro 14 déjà lu : refusé. Actualise le catalogue. »
- « L'index du catalogue n'est plus valable depuis le 2027-02-28 : actualise-le (git pull, ou le menu Catalogue de l'atelier). »
- « « outils.grym » ne correspond pas à son empreinte : refusé, rien n'est copié. »
- « La bibliothèque « X » contient « natif.so » : le catalogue ne distribue pas de code natif. »
- « « Traduction » parle à internet (https://api.deepl.com, https://translation.googleapis.com) et lit des fichiers : relis-la, puis relance avec --accepter-les-effets. » (code de sortie non nul ; pas d'invite interactive, pour que l'essai soit scriptable)
- « « Le code ISO d'un pays » existe déjà : déclaré dans « Praxis.grym », ligne 981. La bibliothèque « Radio » le déclare aussi. Rien n'est copié. » (message du § 21.5, repris)
- « La bibliothèque « Monnaie » est déjà utilisée en version 2 : une application n'en utilise qu'une version. » (§ 21.9)
- « « X » est déjà là en version 2. Pour la version 3 : grym bibliotheque mettre-a-jour "X" ».
- « La copie de « X » a été modifiée à la main (« outils.grym ») : la mise à jour la remplacerait. Garde ta copie, ou range tes changements ailleurs. »
- « Le chemin « ../x » sort du dossier de la bibliothèque : refusé. » (manifeste piégé)

### 3.6 `mettre-a-jour`

Sans `--appliquer`, rien ne s'écrit (comme `grym migration`). Elle montre, par bibliothèque installée qui a une version plus récente :

- les fichiers ajoutés, retirés, changés, et le champ `changements` de l'index ;
- **les formules exportées dont l'en-tête a changé ou disparu** (lues dans les blocs compilés : `nom`, `nb_parametres`) : c'est un signe de rupture pour le programme, la version étant un simple entier sans règle de compatibilité ;
- **la différence d'effets** : un effet nouveau (« la version 3 parle maintenant à internet ») est le signal le plus important, affiché en tête ;
- ce que `grym migration` dirait de la base voisine, si elle existe : une aptitude qui gagne un champ ajoute une colonne (charte, art. 7, migration automatique pour tout ajout) ; un champ retiré se voit avant, pas après ;
- le refus si la copie du projet diffère de l'empreinte de `origines.txt` (modifiée à la main).

Avec `--appliquer` : même écriture transactionnelle que `ajouter`, qui remplace le dossier, réécrit la phrase `version N` dans **tous** les fichiers qui la portent (forme littérale et compacte), analyse, et défait si l'analyse refuse. L'ancienne copie reste dans `bibliothèques/.avant/<Nom>-<N>/` (dossier caché : `a_ignorer` l'écarte de la fabrication ; `tests/praxis-versions` ignore déjà les fichiers cachés avec `-x '.*'`). Changer de version reste une décision écrite dans le programme (§ 21.9) : la commande l'écrit à la demande de la personne, jamais seule.

### 3.7 Le geste équivalent dans l'atelier

- **Fichier > Catalogue…** : une fenêtre à trois onglets, « Bibliothèques », « Modèles », « Dans ce projet ». Champ de recherche, liste, panneau de détail (résumé, auteur, licence, sources, effets en phrases, dépendances, changements). Bouton « Ajouter au projet » (fichier d'accueil : le programme principal, modifiable) ; sur « Dans ce projet », bouton « Mettre à jour », actif quand l'index porte une version plus récente.
- **Actualiser** : l'atelier télécharge `index.txt`, `index.txt.signature` puis, à la demande seulement, les fichiers d'une version, par Qt Network, dans son dossier de cache (réglage du poste, pas du projet : § 6.1 d'`atelier.md`). Il appelle ensuite **les mêmes fonctions C** que `grym` pour vérifier. Une seule vérification, deux transports.
- **Un geste** : `ajouter_bibliotheque` et `mettre_a_jour_bibliotheque` dans `reecriture.cpp`, qui rendent un message d'erreur vide s'ils réussissent et remplissent un `Geste`. « Annuler le dernier geste » rend les octets d'avant. Non vérifié : si `annuler_geste` retire un dossier devenu vide.
- **Nouveau projet…** gagne un second choix : « Vide » ou « D'après un modèle… » (§ 6).

## 4. L'architecture

### 4.1 Nouveaux fichiers

- `src/catalogue.h`, `src/catalogue.c` (C99, aucune dépendance nouvelle) :
  - `catalogue_index_lire(dossier, Index *, char **erreur)` et `catalogue_index_liberer`.
  - `catalogue_signature_verifier(octets, n, signature[64], cle[32])` (appelle `crypto_eddsa_check`).
  - `catalogue_empreintes_verifier(dossier_version, empreintes_attendue[32], char **erreur)` : lit `empreintes.txt`, compare le SHA-256 du fichier à celui de l'index, puis chaque fichier à sa ligne ; refuse tout fichier absent du manifeste et tout manifeste qui nomme un fichier absent.
  - `catalogue_chemin_permis(const char *)` : relatif, sans `..`, sans `/` initial, sans `\`, sans lettre de lecteur, sans octet nul, sans nom commençant par un point, sans lien symbolique ; extension parmi `.grym`, `.grymc`, `.txt`, `.md` ; noms normalisés NFC avant comparaison (macOS rend du NFD) ; au plus 200 fichiers et 2 Mio par fichier (chiffres proposés, à décider). Refus absolu de `natif.*`, `*.dylib`, `*.so`, `*.dll`, `*.exe`, `*.grymb`.
  - `catalogue_phrase_inserer(source, n, nom, version, compact, &erreur)` et `catalogue_phrase_changer(...)`, qui rendent le nouveau texte. Elles s'appuient sur une fonction exportée par `analyseur.c`, `analyseur_fin_de_tete`, tirée de `tete_de_fichier` (aujourd'hui `static`, boucle de lexeur : remarques et phrases `Utiliser` de tête).
  - `catalogue_effets(const Module *, const char *dossier_biblio, Effets *)` : voir § 5.2.
  - `catalogue_ajouter`, `catalogue_mettre_a_jour`, `catalogue_verifier_projet` : l'écriture transactionnelle.
  - Toute lecture et écriture passe par `grym_fopen` et `grym_supprimer` (`src/chemins.c`), règle de `docs/mainteneur.md` pour tout code nouveau (chemins accentués sous Windows ; `bibliothèques/Suisse santé` en est un).
- `src/coffre.c` / `coffre.h` : `signature_creer`, `signature_ouvrir`, sur le modèle de `secours_creer` et `secours_ouvrir` (magie `GRYMSIGNATURE1`, Argon2id, XChaCha20-Poly1305), pour la clé secrète d'EdDSA ; la clé publique s'écrit par `secours_hex_ecrire`. Un mot de passe d'au moins douze caractères, comme le secours.
- `tests/test_catalogue.c` (cible `test_catalogue` du Makefile, comme `test_serie`) et `tests/catalogue` (script sh, comme `tests/bibliotheques`). À ajouter à la liste de `make test` après `sh tests/bibliotheques`.
- `src/atelier/catalogue.cpp/.h` : transport Qt Network, cache, fenêtre.
- `docs/catalogue.md` : le format, la disposition, la procédure de relecture. `docs/grammaire.md` : § 21.11 « Le catalogue » (journal 3.50), qui renvoie à `docs/catalogue.md` et dit ce que le langage garantit (rien de neuf) ; charte, art. 13 : une ligne, le format de l'index est numéroté et une clé inconnue s'ignore.

### 4.2 Fichiers modifiés

- `src/grym.c` : `main` reçoit `bibliotheque` (et `bibliothèque`), `modele` (et `modèle`) ; ces commandes ont des options, donc un petit analyseur d'arguments au lieu des `argc ==` actuels ; deux lignes d'usage par commande dans le texte d'aide.
- `src/analyseur.c` : `analyseur_fin_de_tete` exportée (patch 3) ; les noms internes qualifiés (patch 7).
- `Makefile` : `src/catalogue.c` dans `EXECUTION`, `src/catalogue.h` dans `ENTETES`. `CMakeLists.txt` : dans `grym_coeur`.
- `src/atelier/reecriture.cpp`, `projet.cpp` (`creer_projet_depuis_modele`, sur le modèle de `installer_exemple`), `fenetre.cpp`, `fabrication.cpp` (§ 7).
- `vendor/monocypher/PROVENANCE.md` : la ligne « Usage » ajoute les signatures. Le schéma est « EdDSA + BLAKE2b » de Monocypher, **pas** l'Ed25519 normalisé (RFC 8032, qui emploie SHA-512) : aucun outil du commerce ne vérifie ces signatures. C'est acceptable puisque seul `grym` vérifie ; à écrire dans `docs/catalogue.md`.

### 4.3 Machine et base

Aucune instruction nouvelle, aucune interface nouvelle, rien dans la base : une bibliothèque n'a pas d'entité, le catalogue n'a donc rien à ranger. Le seul état est `bibliothèques/origines.txt`, dans le projet, versionnable.

## 5. Sécurité et compatibilité (art. 13)

### 5.1 Le niveau de risque

Une bibliothèque est du code qui tourne chez un client et touche ses données. Trois niveaux :

| Niveau | Contenu | Risque | Catalogue |
|---|---|---|---|
| 0, « calcule seulement » | calculs, classes, aptitudes, XML à valeurs, aucune instruction à effet | un calcul faux ; un calcul lit la base en lecture (§ 9.4) mais n'a aucun moyen d'en rien faire sortir | oui, ajout sans question |
| 1, « agit » | actions, ou calculs, qui ont une instruction à effet | exfiltrer des données (envoi, courriel), écrire ou restaurer des fichiers, lancer une commande, modifier la base par un objet reçu | oui, effets listés, `--accepter-les-effets` |
| 2, « natif » | `vaut la fonction C « f »` | tout ce que fait un processus : lire le disque, ouvrir le réseau, planter l'application, aucune barrière | **exclu de la v1** |

Raisons d'exclure le natif : le code est chargé dans le processus de l'application (`dlopen`, `natif_charger`) ; la machine ne peut vérifier ni la pureté promise (§ 21.10 le dit) ni l'innocuité ; un binaire n'est ni relisible ni portable (trois fichiers, un par système) ; la signature de la `dylib` sous macOS avec *hardened runtime* est « non éprouvée » selon § 21.10 ; et `grym` ne compile pas (art. 3). Un niveau 2 ultérieur ne distribuerait que la **source** (`natif.c`, `grym_natif.h`), refusée par défaut, compilée par le mainteneur lui-même, jamais un binaire. Aucun auteur tiers n'en écrit aujourd'hui.

### 5.2 Les effets constatés, pas annoncés

`catalogue_effets` parcourt les `Bloc` du module compilé dont `fichier` commence par `bibliothèques/<Nom>/`, instruction par instruction (`instruction_taille`), et classe :

- **internet** : `I_ENVOI` (avec les constantes texte qui commencent par `https://`, ou la mention « adresse calculée »), `I_COURRIEL` ;
- **fichiers** : `I_ENREGISTRER`, `I_EXPORTER`, `I_SAUVEGARDER`, `I_SAUVEGARDER_COFFRE`, `I_SAUVEGARDER_JOUR`, `I_RESTAURER` ;
- **commandes** : `I_COMMANDE` (avec le nom du programme si c'est une constante) ;
- **série** : `I_PORT_SERIE`, `I_PORTS` ;
- **base** : `I_CONSERVER`, `I_SUPPRIMER`, `I_SUPPRIMER_DEFINITIVEMENT` (sur un objet reçu en paramètre) ;
- **natif** : `I_NATIF`.

Principe : **liste blanche**. Une instruction connue comme pure passe ; toute autre est classée « à relire ». Un essai unitaire échoue si une instruction de l'énumération `CodeInstruction` n'est classée nulle part : un opcode ajouté demain force sa classification dans le patch qui l'ajoute. Je n'ai pas relu la table complète des instructions de `docs/vm.md` : la classification du patch 2 part de cette lecture, pas de la liste ci-dessus.

Limites dites : une adresse construite à l'exécution se voit comme « calculée », pas comme une adresse ; je n'ai pas vérifié si une action de bibliothèque peut supprimer un objet reçu (`I_SUPPRIMER`), ni si un `(secret)` passé en paramètre se lit dans un envoi de bibliothèque (§ 22.17 dit qu'il « se lit dans les valeurs d'un envoi, et nulle part ailleurs ») : deux essais à écrire avant le patch 2.

Ce n'est **pas** une barrière à l'exécution. `lancer`, `servir` et l'application fabriquée n'imposent rien : le contrôle a lieu à l'ajout, à la mise à jour, et par `verifier`. Un développeur qui édite sa copie en prend la responsabilité, comme aujourd'hui.

### 5.3 Menaces et parades

| Menace | Parade | Reste |
|---|---|---|
| Hébergeur ou réseau qui falsifie index ou fichiers | signature EdDSA de l'index ; empreinte de `empreintes.txt` dans l'index ; empreinte de chaque fichier. La clé publique est dans `src/catalogue.c` (et sa forme hexadécimale dans `docs/catalogue.md`, pour recoupement) | l'hébergeur est sans pouvoir sur l'intégrité, pas sur la disponibilité |
| Retour à un index ancien (version vulnérable) ou index figé | `numéro` croissant, mémorisé dans le cache ; `valable jusqu'au` | il faut republier l'index avant l'échéance (une commande) |
| Clé du catalogue volée | clé protégée par Argon2id ; clé suivante annoncée dans l'index (`clé suivante :`, signée par l'actuelle) | pas de révocation : l'ancienne clé reste crue jusqu'à la sortie d'un `grym` neuf. Dit tel quel |
| Bibliothèque piégée relue trop vite | liste de relecture (§ 5.4) ; effets constatés ; `retirée : oui` à la lecture suivante | la signature prouve « le mainteneur a publié », pas « c'est sans danger » |
| Mise à jour piégée d'une bonne bibliothèque | versions exactes : rien ne change dans un projet sans `mettre-a-jour --appliquer` ; différence d'effets en tête | l'utilisateur doit lire |
| Nom trompeur (une bibliothèque presque homonyme) | pas d'installation approchante ; nom exact ; auteur et résumé affichés avant ; noms réservés par le dépôt | attention humaine |
| Manifeste piégé (chemin hors dossier, fichier caché, lien) | `catalogue_chemin_permis`, § 4.1 | |
| Fichier `natif.so` glissé dans une bibliothèque « de calculs » | refus par nom, **avant** toute écriture ; `natif_charger` charge ce nom sans condition, donc cette règle est la défense | à tester d'abord (patch 1) |
| Données personnelles | aucune donnée envoyée : l'atelier ne fait que des GET de fichiers statiques ; pas de statistiques | GitHub voit les adresses IP de ceux qui actualisent ; à écrire dans `docs/catalogue.md` |

**Signature de l'auteur.** Un seul signataire en v1 : la clé du catalogue (mainteneur). Une bibliothèque d'un tiers entre par fusion relue puis signée. Le format réserve `auteur-clé :` (optionnelle) pour une seconde signature, de l'auteur, vérifiable hors du dépôt : utile le jour où un tiers publie vraiment, inutile avant. Non faite maintenant : la clé de l'auteur ne prouve rien sans quelqu'un pour dire à qui elle est.

### 5.4 Relecture avant publication

`publier` refuse si l'une des portes échoue, et `docs/catalogue.md` donne la liste humaine :

1. `grym verifier` sans avertissement sur l'entrée ouverte seule (§ 21.9 : ouverte seule, elle cherche ses voisines) ;
2. `grym exemples` réussit (§ 9.6) ; des exemples sont exigés pour tout calcul exporté ;
3. effets constatés égaux aux effets annoncés dans `LISEZ-MOI.txt` de la bibliothèque ;
4. `sources :` renseigné, avec la version de la norme ou du texte légal (c'est la règle des remarques de Suisse santé : « SIX, Implementation Guidelines QR-bill 2.4, § 4.2.2 ») ;
5. **essai d'assemblage** : la bibliothèque est analysée avec chaque autre bibliothèque du catalogue, deux à deux ; un doublon de nom est un refus. À 30 bibliothèques, 435 analyses : quelques secondes ;
6. `LICENCE.txt` présent (§ 6) ; aucun nom de personne ni donnée de client dans les fichiers (les remarques de `Praxis`, `Écoutille`, `Drogman` en contiennent : 14, 6 et 7 occurrences de noms propres, comptées par grep) ;
7. un humain a lu **chaque** fichier.

### 5.5 Compatibilité (art. 13)

- Aucun mot réservé nouveau, aucune phrase nouvelle, aucune forme compacte nouvelle dans les patches 1 à 6. Un programme accepté reste accepté et garde son sens : tout est dans des commandes et des fichiers que l'analyseur ignore.
- `origines.txt` n'est lu que par `grym bibliotheque`. Une copie qui s'en écarte est un **avertissement** de `verifier` de la commande, jamais un refus de `lancer` : § 21.9 permet qu'un projet garde sa copie à lui.
- La seule modification du langage (patch 7) relâche un refus (« nom déjà déclaré ») ; elle n'en ajoute pas. Aucun programme accepté ne change de sens (un nom interne est déjà invisible hors de sa bibliothèque, § 21.9, 2.62).
- Le format du catalogue est numéroté (`format : 1`) : un `format` inconnu est refusé, une clé inconnue est ignorée.
- Refusé de faire : exécuter du code du catalogue pendant l'ajout ; mettre à jour sans que la personne l'ait demandé ; écrire la version d'une bibliothèque ailleurs que dans le programme ; distribuer des binaires ; collecter quoi que ce soit.

## 6. Les modèles d'application

Un modèle est un projet sans ses données, publié sous `modèles/<Nom>/<version>/`. Il en existe déjà trois à l'état brut : Amis du Tilleul et Gestion de projet (livrés dans les paquets, `installer_exemple`), et la version neutre de Praxis (où `départ.grym` dit lui-même ce qui est propre au cabinet).

`grym modele nouveau "Praxis" "Cabinet Dupont"` :

- copie les fichiers du modèle, **sans** `.grymd`, `.grymb`, `.coffre`, `.clés`, `.grymsecours`, fichiers cachés (la liste de `a_ignorer`, reprise telle quelle) ;
- vérifie chaque fichier comme pour une bibliothèque (index, empreintes, chemins) ;
- écrit un `projet.grymatelier` **neuf** : `programme principal :`, `application, nom : Cabinet Dupont`, version `1.0`. Il ne copie jamais celui du modèle : `docs/mise-a-jour-cabinet.md` explique pourquoi (le nom désigne le dossier de la base ; deux projets de même nom partageraient une base) ;
- copie `bibliothèques/` du modèle et en inscrit les origines (`origines.txt`), avec une ligne `modèle : Praxis 2026.11.06` ;
- affiche `LISEZ-MOI.txt` du modèle, qui dit ce qui est à personnaliser (pour Praxis : `départ.grym`, les images, la phrase « Les écrans ont … ») et les services appelés (effets constatés sur tout le modèle, même scan) ;
- ne se branche à rien : **un modèle est un départ, pas une dépendance**. Il n'y a pas de mise à jour du modèle vers le projet. C'est honnête avec § 21.9 (« chaque projet garde sa copie ») et avec ce que fait `praxis-propager` : la propagation d'une correction reste un travail du projet. `modele comparer` (diff d'un projet à son modèle) : hors chantier.

Dans l'atelier, « Nouveau projet… » devient : nom, emplacement, puis « Vide » ou un modèle de la liste (les deux exemples livrés d'abord, puis le catalogue). `creer_projet_depuis_modele(parent, nom, modele, &erreur)` rend le dossier, jamais par-dessus un dossier existant (règle de `creer_projet`).

Un modèle porte les mêmes obligations qu'une bibliothèque : `LICENCE.txt`, sources citées, aucune donnée de client (la version `Nicolas` de Praxis contient un lien de paiement réel dans `départ.grym` : seule la version neutre est publiable).

## 7. La licence

Lu : `LICENCE-fr.md`. GrymoiR est sous EUPL 1.2 seule, avec une exception : une application écrite en GrymoiR appartient à son auteur, « sources, forme compilée et application fabriquée », et « une bibliothèque GrymoiR (§ 21.9) et le code natif d'une fonction C (§ 21.10) sont des programmes au sens de cette exception : leur auteur choisit leur licence ».

Ce que cela implique, sans jouer au juriste :

- **L'auteur d'une bibliothèque choisit sa licence.** Le catalogue ne peut donc pas en imposer une, mais il peut en exiger la déclaration (`licence :` dans l'index, `LICENCE.txt` dans le dossier) et en limiter la liste.
- **Une bibliothèque entre dans l'application d'un tiers**, qui la distribue sous la licence de son choix, ouverte ou non (c'est le but de l'exception). Une bibliothèque sous licence à réciprocité forte ferait peser cette réciprocité sur l'application qui l'embarque, et l'exception de GrymoiR n'y change rien (elle ne couvre que les parties de GrymoiR). Recommandation de politique : n'accepter au catalogue que des licences permissives. Précédent dans le dépôt : Monocypher, « BSD 2 clauses ou CC0 » (`vendor/monocypher/PROVENANCE.md`).
- **La notice voyage avec l'application.** Aujourd'hui `fabrication.cpp` écrit un dossier « Licences » pour Shine. Il devrait y ajouter la `LICENCE.txt` de chaque bibliothèque et modèle d'origine catalogue (patch 6).
- **Les contributions de tiers** : l'auteur affirme détenir les droits sur ce qu'il propose ; la demande de fusion ou le courriel le dit explicitement. Le mainteneur ne republie rien dont l'auteur n'a pas accepté la licence par écrit.
- **Aucune garantie** : l'EUPL et les licences permissives excluent la garantie ; pour une QR-facture (argent) ou une bibliothèque qui touche des données personnelles, la responsabilité du développeur qui l'intègre est réelle.

**À faire vérifier par quelqu'un de compétent (je ne sais pas) :**

1. Une bibliothèque sous EUPL embarquée dans une application propriétaire : l'EUPL parle d'« œuvre dérivée » et d'une liste de licences compatibles ; l'exception de `LICENCE-fr.md` ne couvre pas les bibliothèques d'autrui.
2. Le contenu des normes dans le code : les remarques citent les « Implementation Guidelines QR-bill 2.4 » de SIX ; le droit de reprendre ces règles dans une bibliothèque publique et l'usage de la croix suisse et de l'appellation sont à vérifier.
3. Les tables reprises ailleurs : `Écoutille.grym` dit tirer ses bornes de bande « de la table de PyQSO, ADIF 3.0.4 » et recouper avec une liste DXCC de `k0swe/dxcc-json`, et reprend les séries de l'UIT. La licence de PyQSO et celle de ces tables ne sont **pas vérifiées** : à lever avant toute publication.
4. Le modèle de transcription COREL (Université de Fribourg) reproduit par Drogman : le droit d'en publier la mise en forme.
5. La loi suisse sur la protection des données (nLPD) pour les bibliothèques qui traitent des données de santé (Praxis) : ce que doit dire la notice.
6. Si GitHub (un tiers, hors UE) est acceptable comme hébergeur du catalogue, et ce qu'il faut dire de ses journaux.

## 8. Les limites actuelles des bibliothèques : lesquelles bloquent le partage

Précision : dans `docs/`, je n'ai pas trouvé le mot « différé » pour ces trois points. § 21.9 dit « Pas encore » pour les écrans et les documents ; il fonde l'absence d'entité sur la charte (art. 7 et 13) ; les noms sont uniques « dans tout le projet » (§ 21.5, § 21.9, « Les noms »).

| Limite | Préalable ? | Pourquoi |
|---|---|---|
| **Sans entités** | Non, peut attendre | Le premier contenu est de la logique (QR-facture, ADIF, RTF, traduction) et l'aptitude porte déjà ce qui touche aux entités, comme `chose tarifée`. La réutilisation de **données** passe par les modèles d'application, qui ont leurs entités. Faire entrer des tables dans une bibliothèque oblige à régler la propriété du schéma et la migration entre deux versions d'une bibliothèque (art. 7 et 13) : un chantier à lui seul |
| **Pas d'écrans en bibliothèque** | Non, peut attendre | Les modèles portent les écrans. Une bibliothèque de traduction expose une action ; l'écran de réglage des clés est celui de l'application. Perte réelle : on réécrit un écran de configuration par application |
| **Pas d'espaces de noms** | **Oui, avant d'ouvrir à des auteurs tiers** ; pas pour la v1 | Deux auteurs écrivent « la ligne », « le s », « l'arrondi » : leurs noms **internes** se heurtent, car § 21.9 dit qu'un nom interne « reste réservé dans tout le projet ». Les noms exportés doivent rester uniques : c'est l'interface publique, et le refus avec le nom du fichier est une bonne réponse. Pour la v1, un seul auteur et l'essai d'assemblage (§ 5.4, point 5) suffisent |

Autres frictions vues en lisant, à noter sans les traiter :

- une bibliothèque ne peut pas avoir de réglage : les clés (DeepL, Google) deviennent des paramètres de chaque appel ;
- la version est un entier sans règle de compatibilité : `mettre-a-jour` compense par la liste des en-têtes exportés qui changent ;
- le § 21.9 n'a pas de champ de dépendance lisible hors du code : le catalogue le lit dans les phrases `Utiliser la bibliothèque` de l'entrée (analyse), pas dans un champ saisi à la main.

## 9. Les étapes (7 patchs, chacun avec ses essais écrits avant le code)

1. **Format et vérification.** `src/catalogue.c` : lecture de l'index, signature (`crypto_eddsa_check`), empreintes, `catalogue_chemin_permis`. Un dépôt de jouet bâti à la main dans les essais, avec des vecteurs fixes pour SHA-256 (déjà exposé « pour les essais ») et un vecteur EdDSA calculé une fois, figé. Essais : index altéré d'un octet ; signature fausse ; fichier modifié ; manifeste avec `..`, chemin absolu, `\`, `natif.so`, `natif.dylib`, `natif.dll`, nom caché ; fichier hors manifeste ; index périmé ; numéro plus ancien. *Ne fait pas encore* : aucune commande, aucune écriture dans un projet, pas de clé du mainteneur.
2. **Clé, effets, `publier`.** `signature_creer` et `signature_ouvrir` dans `coffre.c` ; `grym bibliotheque creer-cle` et `publier` ; `catalogue_effets` (classification de toutes les instructions, essai qui échoue sur une instruction non classée) ; les portes de § 5.4 (1, 2, 3, 5). Essais : bibliothèque sans effet → « calcule seulement » ; avec `l'envoi à « https://… »` → l'adresse est listée ; avec une commande, un courriel, un fichier ; avec `natif.so` → refus de publier ; deux bibliothèques qui déclarent le même calcul → refus d'assemblage. *Ne fait pas encore* : rien ne lit le catalogue côté projet.
3. **`chercher`, `montrer`, `ajouter`.** Écriture transactionnelle, `analyseur_fin_de_tete`, phrase insérée (forme littérale et compacte), `origines.txt`, dépendances, `--dans`, `--version`, `--accepter-les-effets`, `--catalogue`. Essais : ajout puis `grym lancer` donne le résultat attendu ; ajout dans un `.grymc` ; doublon de nom : refus et arbre inchangé (empreinte de tout le projet avant et après) ; deux versions de la même dépendance : refus ; effets sans le drapeau : refus ; version retirée ; `origines.txt` ignoré par l'analyseur ; chemin accentué (`Suisse santé`). *Ne fait pas encore* : mise à jour, vérification des copies, modèles, atelier.
4. **`mettre-a-jour` et `verifier`.** Aperçu sans écriture (fichiers, en-têtes exportés changés, différence d'effets, `grym migration`), `--appliquer`, réécriture de `version N` dans tous les fichiers, `.avant/`. Essais : copie modifiée à la main refusée ; effet nouveau montré en tête ; formule exportée retirée signalée ; analyse qui échoue après remplacement : état d'avant rendu ; deux fichiers portant la phrase ; version retirée signalée par `verifier`. *Ne fait pas encore* : atelier, modèles.
5. **Les modèles.** `grym modele chercher` et `nouveau`, la copie filtrée, le `projet.grymatelier` neuf. Essais : aucun `.grymd` ni `.coffre` copié ; `application, nom` jamais celui du modèle ; refus par-dessus un dossier existant ; les bibliothèques du modèle inscrites dans `origines.txt` ; `tests/praxis-versions` toujours vert. *Ne fait pas encore* : l'atelier, `modele comparer`.
6. **L'atelier.** `src/atelier/catalogue.cpp` (Qt Network, cache, fenêtre à trois onglets), gestes `ajouter_bibliotheque` et `mettre_a_jour_bibliotheque` dans `reecriture.cpp` (annulation testée octet pour octet, comme le renommage), « Nouveau projet » d'après un modèle, `LICENCE.txt` des bibliothèques dans « Licences » de l'application fabriquée. Essais (`test_atelier`) : geste et annulation ; transport contre un faux serveur local (adresse remplacée par `http://127.0.0.1`, comme `execution.cpp`) ; index falsifié refusé par la fenêtre. Les menus eux-mêmes ne seront pas cliqués par un essai (c'est déjà dit pour A5). *Ne fait pas encore* : `Catalogue privé` configurable depuis l'interface.
7. **Les noms internes qualifiés (langage).** Le compilateur nomme `Suisse santé␟centime suisse` une formule interne ; l'analyseur résout un nom interne d'abord dans sa bibliothèque ; deux bibliothèques peuvent avoir chacune un `centime suisse` interne. Le § 21.9 perd la dernière phrase de la puce « fichiers internes » (« reste réservé dans tout le projet »). Essais : deux bibliothèques, même nom interne, les deux s'utilisent ; un programme qui déclare ce nom reste accepté ; un nom exporté en double reste refusé ; `.grymb` : la table des formules par nom (`docs/vm.md`) change de format, donc une révision de la table du format (le bytecode est hors promesse, art. 13, point 5). À livrer avant d'ouvrir à des auteurs tiers. *Ne fait pas* : de noms qualifiés pour les noms exportés.

## 10. Les questions qui changent la logique du langage

1. **Qui touche au réseau ?**
   a. `grym` jamais : Git et l'atelier transportent, `grym` lit un dossier. **Recommandé.** Cohérent avec « zéro dépendance » et sans client TLS à porter.
   b. `grym` appelle `git` ou `curl` comme commande externe (comme `open` à `grym.c:460`). Commode, mais ajoute une dépendance d'exécution que les clients Windows n'ont peut-être pas (non vérifié).
   c. Un client HTTPS dans `grym` (Mbed TLS côté client + certificats racines à embarquer). Contredit la règle `vendor/` sans gain tant que le seul utilisateur est le mainteneur.
2. **Les effets sont-ils imposés par l'analyseur ?**
   a. Constatés et montrés seulement, au moment d'ajouter ou de mettre à jour. **Recommandé pour la v1.**
   b. Déclarés par la bibliothèque (`Cette bibliothèque ne fait que calculer.`) et **refusés** par l'analyseur si elle fait plus : une vraie barrière, mais une phrase nouvelle, facultative pour que les bibliothèques existantes restent acceptées (art. 13, point 2). À reprendre quand un auteur tiers publie.
   c. Rien du tout, la relecture suffit. Le plus simple, et le plus fragile le jour d'une mise à jour piégée.
3. **Un seul signataire ou la clé de chaque auteur ?**
   a. Une clé, celle du catalogue : « le mainteneur a relu et publié ». **Recommandé** tant que le mainteneur est seul.
   b. En plus, la clé de l'auteur, vérifiable hors dépôt : prouve l'origine, exige que l'on sache à qui est la clé.
   c. Les deux dès la v1 : double entretien de clés pour aucun auteur tiers aujourd'hui.

## 11. Hors du chantier, et pourquoi

- **Entités et écrans en bibliothèque** : § 8. Chantiers propres, pas des préalables.
- **Fonctions C au catalogue** : § 5.1. Niveau 2 à ouvrir, en source seulement, si un auteur tiers en écrit.
- **Registre avec comptes, statistiques, notes** : contraire à la thèse (aucun serveur).
- **Intervalles de versions** : § 21.9 les exclut (la version exacte est une décision écrite dans le programme).
- **Mise à jour d'un modèle vers un projet déjà bâti** (`modele comparer`) : après un an d'usage.
- **Catalogues privés configurables** : le format le permet (`--catalogue dossier`) ; la liste des clés de confiance est à concevoir.
- **Extraction du premier contenu** (séparer Suisse santé, écrire TVA, fériés, IBAN complet, détacher Écoutille et Drogman) : travail de contenu après le patch 3, sources citées, rien publié tant que le § 7 n'est pas levé.
- **`outils/praxis-propager` et `tests/praxis-versions`** : inchangés ; ils se réduiront à une vérification d'empreintes.

