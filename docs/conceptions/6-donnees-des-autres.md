# Les données des autres : conception du chantier (28 novembre 2026)

Deux besoins, deux mécanismes. Reprendre (a) copie une fois les données d'un ancien système dans les entités de l'application. Brancher (b) lit, pendant que l'application tourne, des données qui restent ailleurs. Rien n'est ajouté à `vendor/` sauf, pour le classeur seul, un lecteur zip écrit à la main dans `src/`.

Ce que j'ai lu : CONSIGNES, charte (art. 3, 5, 7, 11, 13), grammaire §§ 15.2 à 15.10, 16.1 à 16.4, 16.6, 16.7, 21.9, 21.10, 22.18, `src/base.c` (ouverture, `base_chercher`, `base_charger`, `lire_condition`, `expression_champ`), `src/vm.c` (`lire_csv`, `I_TABLEAU`, `I_COLONNE`, `machine_objet_en_base`), `src/vm_interne.h` (`ClasseVM`, `Objet`), `src/natif.c`, `tests/natif`, `Makefile`, `src/grym.c` (options), `projets/Praxis`. Ce que je n'ai pas lu : `lsp.c`, `serveur.c`, le code des écrans, l'atelier. Les points non vérifiés sont signalés par « non vérifié ».

## 1. Thèse

Un client arrive toujours avec des données : un tableur de dix ans, la base de l'ancien logiciel, un fichier de fournisseur. Aujourd'hui GrymoiR ne sait lire que du CSV, du JSON, du XML et sa propre base, et le CSV s'arrête à la première ligne cassée. Le chantier donne d'abord une reprise qui ne perd rien en silence (ligne refusée, rapport, essai à blanc, rejouable), puis une entité `extérieure` en lecture seule, qui se cherche avec `dont`, le tri et les agrégats du § 16.4, d'abord sur un autre fichier SQLite (gratuit : le moteur est là), puis sur un instantané rempli depuis un CSV, un classeur ou la sortie d'une commande.

Exemple vrai, et ce qui manque : Praxis (`projets/Praxis/Praxis`) n'a aucun import de patients ni de virements par tableau. Je l'ai vérifié : il n'exporte que du CSV (`Praxis.grym:698`, `:1917`), lit l'avis bancaire camt.053 ou camt.054 en XML (`actions.grym`, « Pour lire l'avis d'un document ») et Calendly en HTTPS (« Pour importer une réservation », `actions.grym:350`). Un nouveau cabinet qui arrive avec ses patients dans un classeur de dix ans doit aujourd'hui tout ressaisir ou écrire sa boucle sans filet. L'entité `patient` (`données.grym:147`) a 27 champs : c'est le cas d'école de la reprise. L'ancien logiciel du cabinet est mon hypothèse d'illustration, pas un fait du dépôt.

## 2. Ce qui existe déjà et qu'on réutilise

Lecture de tableaux (§ 15.5, `src/vm.c`) :
- `lire_csv` (ligne 4336) : lit le fichier entier en mémoire, ignore la marque d'ordre, devine le séparateur (`;`, `,`, tabulation), refuse les octets nuls. Une ligne qui n'a pas autant de cellules que de titres **arrête toute la lecture** (« ligne 3 : 2 cellules pour 3 colonnes »). Je n'y ai vu aucun contrôle UTF-8 ni conversion d'encodage (lu jusqu'à la boucle des cellules ; la suite non vérifiée) : un export de l'ancien logiciel en Windows-1252 passe donc des octets invalides dans les textes.
- `I_TABLEAU` (8976) rend un `V_LIGNE` : une chaîne dont les lignes sont séparées par `\x1e` et les cellules par `\x1f`. `I_COLONNE` (8991) cherche le titre sans accents ni casse et rend absent pour une cellule vide. Tout lecteur de classeur qui rend cette même chaîne branche sur `Pour chaque ligne du tableau` et `la colonne « … » de la ligne` sans rien changer d'autre.
- `Exporter` (§ 15.4, `I_EXPORTER`) : le CSV produit relit ce que la reprise lit.

Reprise (déjà dit avec les tournures actuelles) :
- `S'il n'existe aucun patient conservé dont le nom est …` (§ 16.4, 3.27) rend la reprise **rejouable** sans nouveau mot : on saute ce qui existe.
- `Essayer : … En cas d'échec :` (§ 18) annule tout ce que le bloc a fait depuis son début. Un `Essayer` par ligne donne « refuser la ligne, garder les autres », et `le motif de l'échec` le dit. La charte (art. 7) l'affirme ; je ne l'ai pas éprouvé sur 5 000 lignes.
- `, unique`, `, facultatif`, `(date)`, `(nombre)`, les valeurs permises (§ 16.15) et les règles (§ 16.14) contrôlent à la conservation : une ligne qui les viole échoue, sans écrire.
- `Enregistrer … dans « f »` (§ 15.2) : fichier du rapport, écrit à la fin d'une exécution **réussie** seulement, jamais par-dessus un fichier existant.

Recherche (b), `src/base.c` :
- `base_chercher` (3528) reçoit un descripteur « entité ␟ mode ␟ tri ␟ décroissant ␟ condition » et construit le SQL : `FROM "e <entité>" AS t0 [JOIN lignée] JOIN grym_objet AS g … WHERE g.supprime IS NULL AND <condition>`, `ORDER BY` avec `COLLATE GRYM_NOMBRE` ou `GRYM_TEXTE`, `NULLS LAST`. Modes : liste d'identifiants (0), nombre, existence (`LIMIT 1`), agrégats (mode 6 : somme, moyenne, plus grand, plus petit), objet au plus grand champ (`e`, `f`).
- `lire_condition` (3150) et `expression_champ` (3097) traduisent `dont` (comparaisons, deux champs, chemins par liens) ; `lier_parametre` (3473) lie les valeurs selon le type du champ.
- Les agrégats **ne passent pas par le SQL `SUM`** : ils lisent chaque colonne en texte et additionnent en décimal exact (`dec_depuis_canonique`, `dec_addition`, vers la ligne 3710). Une source qui rend un texte non canonique (« 1'234,50 ») les ferait échouer : la conversion se fait à la lecture.
- `base_charger` (2967) lit les champs d'un objet retrouvé au premier accès, par `SELECT id, "c champ"… FROM "e entité" WHERE id = ?`.
- `base_collations` (2947) enregistre `GRYM_NOMBRE` et `GRYM_TEXTE` sur une connexion : appelable sur toute autre connexion.
- `ouvrir` (955) montre comment on ouvre : `sqlite3_open_v2`, clé, `busy_timeout` de 2 s, collations. Le Makefile compile SQLite avec `SQLITE_OMIT_LOAD_EXTENSION` (ligne 13) : aucune extension ne se charge, donc un fichier étranger ne peut pas en appeler.

Machine, `src/vm_interne.h` et `src/vm.c` :
- `Objet` porte `long id`, `a_charger`, `classe`. `machine_objet_en_base` (2288) retrouve par `carte_trouver(m, id)` : la carte est indexée par l'identifiant seul.
- `ClasseVM` a `conserve`, `proprietaires`, `uniques` (bits unique, facultatif). Il n'y a ni source ni colonne.

Commande et HTTPS : § 15.10 (sans shell, 30 secondes, 16 Mo, UTF-8, sortes `commande`) et § 22.18 (`la lecture de « https://… » avec :`, `le champ « a.b » de r`, `Pour chaque x du champ « collection » de r`).

Ce qui n'existe pas : zlib ou inflate. J'ai cherché dans `vendor/` (sqlite, mbedtls, monocypher, qrcodegen, shine, atkinson, lucide) et `src/*.c` : `src/qr.c:9` écrit un PNG en zlib « stocké », sans compresser, et c'est tout. Mbed TLS 3.6 n'a plus de support zlib (seule `check_config.h` en parle). `src/grym.c` : `lancer` n'accepte que `grym lancer fichier` (ligne 992, `argc == 3`) ; `--base` n'existe que pour `servir` et la boucle.

## 3. Les voies, pesées

| Voie | Coût dans `grym` | Verdict |
|---|---|---|
| CSV (existant) | 0 dépendance ; à durcir (ligne cassée, encodage) | Premier patch. Couvre 80 % des reprises (exports de tout logiciel, tableur « enregistrer sous »). |
| Autre fichier SQLite | 0 dépendance, le moteur est là ; une seconde connexion en lecture seule ; un champ « colonne » dans `ClasseVM` | Deuxième patch. Seule voie de branchement vivant sans rien embarquer. |
| Classeur `.xlsx` | Un lecteur zip (fin de répertoire central, en-têtes, CRC 32), un `inflate` (RFC 1951, environ 250 lignes en C99), puis l'OOXML : feuilles, chaînes partagées, cellules clairsemées (`r="B12"`), types (`s`, `str`, `inlineStr`, `b`, `n`), dates = nombres + format (styles.xml, système 1900 avec son faux 29.02.1900, ou 1904). Mon estimation : 700 à 900 lignes avec essais, non mesurée. Le lecteur XML existe déjà (`json_suivre` avec le drapeau xml, vm.c:2033) mais lit un texte entier. | Quatrième patch. Faisable sans dépendance, mais ce n'est pas gratuit. Garde-fous : taille décompressée plafonnée (bombe zip), `.xls` (signature `D0CF11E0`, aussi un classeur chiffré) refusé avec « enregistre-le en .xlsx ou en .csv ». Les essais demandent des vrais `.xlsx` : on les fabrique avec `zip` du système dans le script, ou on commite de petits fichiers. |
| Fonctions C (§ 21.10) | Chargement par `dlopen` déjà fait (`src/natif.c`) | **Écartée pour les bases.** Voir ci-dessous. |
| Commande extérieure (§ 15.10) | 0 : existe | Voie de repli pour PostgreSQL, MySQL, ODBC : `psql --csv` rend du CSV (de mémoire, non vérifié ici), `mysql --batch` de la tabulation. Elle remplit l'instantané. |
| Passerelle HTTPS (§ 22.18) | 0 : existe | Voie des fournisseurs qui ont une API : Praxis le fait déjà pour Calendly. Les listes JSON se parcourent, mais pas encore comme une entité : l'instantané le permettra. |
| Client PostgreSQL ou MySQL embarqué | Lourd | Non. Un client du protocole PostgreSQL (v3, authentification SCRAM-SHA-256, TLS par Mbed TLS qui est déjà là) serait possible en théorie, mais je n'ai rien mesuré, c'est un chantier de maintenance à lui seul, et MySQL (`caching_sha2_password`) est pire. Hors chantier. |

**Pourquoi le § 21.10 ne convient pas.** Le contrat (`src/grym_natif.h`, version 1) est un calcul pur : mêmes arguments, mêmes résultats, ni fichier, ni réseau, ni état gardé d'un appel à l'autre. Une connexion à une base est un état, et un réseau. Les valeurs passent en texte, un seul rappel rend un nombre, un texte, vrai ou faux ou absent : aucune liste de lignes ne revient. Il n'y a pas d'action native (« Pourquoi pas plus »). Le faire malgré cela veut un contrat 2 (actions, listes) et une bibliothèque cliente (libpq, libmysqlclient) que le client Mac ou Windows doit avoir installée à un chemin connu, et ODBC dépend en plus du système. Un plantage dans le client est un plantage du programme. La commande extérieure fait mieux : processus séparé, échec rattrapable, rien à charger.

**Ordre recommandé** : CSV tolérant et reprise, SQLite extérieur, instantané, classeur, outils. Les deux voies qui ne coûtent rien d'abord ; la seule qui coûte du code (le classeur) après que la forme du langage est éprouvée sur du CSV.

## 4. Le langage

### 4.1 Reprendre (a) : le tableau tolérant

```
Pour reprendre les patients :
    Le lus vaut 0.
    Le repris vaut 0.
    Pour chaque ligne du tableau « Reprise/anciens.csv » en Windows-1252, lignes mal formées comprises :
        Le lus devient le lus + 1.
        Essayer :
            Si la ligne est mal formée, refuser « Cellules en trop ou en moins. ».
            Le libellé vaut la colonne « Nom » de la ligne.
            S'il n'existe aucun patient conservé dont le nom est le libellé :
                Le p vaut un nouveau patient :
                    Le nom vaut le libellé.
                    La date de naissance vaut la colonne « Naissance » de la ligne en date.
                    Le courriel vaut la colonne « Courriel » de la ligne.
                Conserver p.
                Le repris devient le repris + 1.
        En cas d'échec :
            Afficher « Ligne » suivi du numéro de la ligne suivi de « refusée : » suivi du motif de l'échec.
    Afficher le repris suivi de « repris sur » suivi du lus suivi de « lus ».
```

(`suivi de`, `le motif de l'échec`, `S'il n'existe aucun`, `refuser` : tournures vérifiées dans la grammaire. Le nom du libellé n'est pas `nom` : une variable qui porte le nom d'un champ est refusée dans `dont`, § 16.4.)

Trois ajouts, chacun optionnel, donc sans changer un programme accepté (art. 13, point 3) :
- **`en Windows-1252`** (ou `en ISO 8859-1`, `en UTF-8`) après le chemin : la machine convertit les octets du fichier avant de lire. Sans mention, comme aujourd'hui. Un octet invalide dans un fichier déclaré UTF-8 : refus à la lecture, avec la ligne (« « anciens.csv », ligne 41 : octet illisible en UTF-8. Si le fichier vient de Windows, écris « en Windows-1252 ». »). Table Windows-1252 : 128 entrées à écrire à la main dans `src/texte.c` (non vérifié : je n'ai pas lu ce fichier).
- **`, lignes mal formées comprises`** : une ligne dont le nombre de cellules ne colle pas ne coupe plus la lecture ; elle arrive avec le drapeau « mal formée ». Un guillemet jamais refermé reste fatal (on ne sait plus où finissent les lignes). `la ligne est mal formée` ne compte qu'ainsi placé, sur le nom d'une boucle de tableau ; un nom déclaré l'emporte.
- **`le numéro de la ligne`** (numéro dans le fichier, titres = 1) et **`le texte de la ligne`** (brut, pour le rapport). Même règle : ne comptent qu'ainsi placés.

Forme compacte : `_pour_chaque ligne _tableau « f.csv » _en « Windows-1252 » _mal_formées`, `_mal_formée(ligne)`, `_numéro(ligne)`, `_texte_ligne(ligne)`.

Refus (en français, avec la forme juste) :
- « « mal formées comprises » se lit après « Pour chaque ligne du tableau » : écris « Pour chaque ligne du tableau « f.csv », lignes mal formées comprises : ». »
- « Un encodage de tableau est « UTF-8 », « Windows-1252 » ou « ISO 8859-1 ». » 
- « « la colonne » ne se lit pas dans une ligne mal formée : teste « la ligne est mal formée » d'abord. » (échec de sorte `lecture`, rattrapable.)

**Rapport des refus** : l'affichage ci-dessus sort à l'écran ; pour un fichier, on accumule un texte (`suivi de`) puis `Enregistrer (le rapport en fichier) dans (« Reprise/refus-» suivi d'aujourd'hui suivi de « .csv »)`. Rien de nouveau. Mais voir 4.2.

### 4.2 Reprendre : l'essai à blanc, la base choisie

Deux manques de la ligne de commande, vérifiés dans `src/grym.c` :
- `grym lancer fichier.grym` n'accepte aucune option : la base est `fichier.grymd` à côté du programme. Un programme de reprise séparé de l'application ne verrait pas sa base. On ajoute `grym lancer fichier [--base f.grymd]`, comme `servir`.
- **`--a-blanc`** : `grym lancer reprise.grym --base Praxis.grymd --a-blanc` travaille sur une copie jetable de la base (`base_copie`, déjà utilisée par `Sauvegarder`) et l'efface ensuite. Les écritures de fichiers, dont le rapport, ont lieu. C'est la seule façon de voir le rapport sans rien reprendre : un `Refuser` final annulerait aussi le rapport (§ 15.2 : les fichiers ne s'écrivent qu'à la fin d'une exécution réussie). Une base chiffrée (§ 16.18) demande son mot de passe comme à l'ordinaire (non vérifié sur ce chemin).

La reprise vit dans un fichier à part, `Utiliser « données »` (Praxis a déjà `données.grym`), jamais dans l'application livrée : l'atelier ne la fabrique pas dans l'application.

### 4.3 Brancher (b) : l'entité extérieure

```
Une source, « Ancien cabinet », est le fichier SQLite « ~/Cabinet/ancien.db ».

Un ancien patient, extérieur, de la source « Ancien cabinet », table « PATIENTS », a :
    un nom (texte), colonne « NOM »,
    une date de naissance (date), facultative, colonne « NAISSANCE »,
    un solde (nombre), colonne « SOLDE »,
    une ville (texte), facultative, colonne « LOCALITE ».

Pour relancer les débiteurs :
    Pour chaque ancien patient extérieur dont le solde est positif, par nom :
        Afficher le nom de l'ancien patient.
    Afficher la somme des soldes des anciens patients extérieurs.
    Afficher le nombre d'anciens patients extérieurs dont la ville est « Bulle ».
    S'il existe un ancien patient extérieur dont le nom est « Rochat » :
        Afficher « Rochat est dans l'ancien cabinet. ».
```

Lecture : `extérieur` (ou `extérieure`) prend la place de `conservé` partout dans la recherche, sinon le programme dirait « conservé » pour une entité qui ne l'est pas. `dont`, `par`, `décroissant`, deux champs (3.26), `contient`, `commence par`, `le nombre de`, `la somme des`, `la moyenne des`, `le plus grand`, `au plus grand`, l'existence (3.27) se compilent comme pour une entité conservée. Un champ se lit comme un autre : `le solde de l'ancien patient`. `table « … »` peut nommer une vue. `colonne « … »` est obligatoire pour un nom différent ; sans elle, la colonne s'appelle comme le champ. La clé est le `rowid` de SQLite, ou `, clé « NUMERO »` pour une colonne entière unique (sinon « La table « PATIENTS » n'a pas de clé entière : donne « clé » ou prends une table avec rowid. »).

Forme compacte : `_source « Ancien cabinet » _fichier_sqlite « ~/Cabinet/ancien.db »`, `_classe un ancien_patient _extérieur _source « Ancien cabinet » _table « PATIENTS »`, un champ par ligne `nom (texte) _colonne « NOM »`, `_pour_chaque ancien_patient _extérieur _dont solde _positif`.

Mots : `source`, `extérieur`, `table`, `colonne`, `clé` ne comptent qu'à leur place (dans la phrase qui commence par `Une source,` ou après `, extérieur,`) ; un nom déclaré l'emporte, comme `colonne` au § 15.5. Aucun mot réservé nouveau. Je n'ai pas vérifié l'analyseur : le risque est un programme qui nomme déjà une classe « source ».

**Ce que la source sait faire, et ce qu'on ne promet pas.**
- Chercher, trier, compter, additionner : SQLite le fait sur la source, avec les mêmes collations (`GRYM_TEXTE`, tri sans accents ni casse) que pour la base de l'application.
- Les nombres : un champ `(nombre)` lit la colonne en texte décimal. Une colonne `REAL` de la source est un flottant, que la charte (art. 7) bannit : la machine l'écrit avec 15 chiffres significatifs (ce que SQLite imprime lui-même), le refuse si la valeur n'est pas finie, et le dit dans le message d'un écart. À signaler dans la documentation ; non mesuré sur de vraies bases.
- Les dates : seules les dates ISO 8601 (`2014-03-05`) se lisent (comme `date_lire_iso` pour la base). Autre forme : l'objet ne se charge pas, avec le numéro de ligne et la colonne. Ce cas se traite par la reprise, ou en demandant une vue à la source.
- Un champ obligatoire dont la cellule est NULL, un texte dans une colonne `(nombre)`, un mauvais type : échec de sorte nouvelle `extérieur` (§ 18.2, art. 13 point 4 autorise d'ajouter une sorte), rattrapable : « La source « Ancien cabinet » : la colonne « SOLDE » de la ligne 14 vaut « abc », qui n'est pas un nombre. » Aucune valeur n'est devinée.
- Une exécution lit un seul état : la lecture ouvre une transaction de lecture sur la source au premier accès et la ferme à la fin de l'exécution (un événement d'écran, § 22.3, est aussi une exécution). L'état de la source entre deux événements peut changer : c'est dit, pas caché.

**Ce qui est refusé** (à l'analyse, en français) :
- Écrire : `Conserver`, `Supprimer`, `devient`, `gagne`, `perd` sur un objet extérieur : « « ancien patient » est une entité extérieure : on la lit, on ne l'écrit pas. Pour reprendre ses données, crée un patient conservé avec ses valeurs. »
- Tout ce qui range ou migre : `, unique`, `, journalisé`, `, anciennement`, `, abandonné`, valeur de départ, `, transcrite`, règles (§ 16.14), valeurs permises (§ 16.15), types `(fichier)`, `(image)`, `(son)`, `(mot de passe)`, champ multiple (§ 16.13), relation inverse (§ 16.10), héritage, aptitude : « Une entité extérieure ne déclare que des champs simples : la source garde ses règles et son schéma. »
- Un lien d'une entité vers une extérieure ou l'inverse : `un parrain (ancien patient)` dans un `patient` conservé. Voir la question 1. Le champ de la source qui sert de clé étrangère se déclare `(nombre entier)` et se compare avec `dont`.
- `parmi` et les chemins par liens dans `dont` sur une extérieure ; les adjectifs définis (§ 16.21) ; `la corbeille` (il n'y en a pas) ; `Sauvegarder la base` ne copie pas la source (elle dit « n'est pas dans la base »).
- Les écrans : une fiche d'extérieur, qui s'édite, est refusée. Une liste en lecture seule serait naturelle ; je ne l'ai pas vérifié dans le code des écrans, donc hors du chantier, voir § 8.
- Une `source` introuvable ou illisible : « La source « Ancien cabinet » : le fichier « ~/Cabinet/ancien.db » est introuvable. » (sorte `fichier`) ; « … n'est pas une base SQLite. » ; « … est chiffrée : GrymoiR ne lit que des bases en clair. »

### 4.4 L'instantané : CSV, classeur, commande, HTTPS

La base de l'application filtre ce que la source ne filtre pas : la commande, le CSV et le classeur ne savent ni `dont` ni tri. On ne le promet pas : on les **copie** dans une base de mémoire privée, et SQLite y fait ce que la source ne sait pas faire.

```
Un article, extérieur, instantané, a :
    un code (texte), colonne « Code »,
    un prix (nombre), colonne « Prix ».

Pour actualiser le catalogue :
    Charger les articles extérieurs depuis la sortie de la commande « psql » avec les arguments.
    Charger les articles extérieurs depuis le tableau « catalogue.csv ».
    Charger les articles extérieurs depuis la feuille « Prix » du classeur « tarifs.xlsx ».
```

- `Charger les <entité> extérieurs depuis x` est une **action** (jamais un calcul : une commande est un effet, § 15.10 ; et sa lecture serait invisible). x est un texte ou un fichier au format CSV (§ 15.5), ou une feuille de classeur (4.5). Il remplace tout l'instantané, en une fois : si une ligne est refusée, rien n'est chargé, avec la ligne dans le message. Les types se vérifient comme pour la source.
- Avant le premier `Charger`, une recherche échoue : « Les articles extérieurs n'ont pas été chargés : écris « Charger les articles extérieurs depuis … » avant. » (sorte `extérieur`).
- L'instantané vit en mémoire pour la durée du programme ou de la session ; il n'entre pas dans la base ni dans la sauvegarde. Il ne s'annule pas avec la transaction (comme une commande, charte art. 7).
- Forme compacte : `_charger article _extérieur _depuis x`.
- Avec un JSON de § 22.18, on convertit d'abord les éléments en lignes : hors du premier jet, voir § 8.

### 4.5 Lire un classeur

```
Pour chaque ligne de la feuille « Patients » du classeur « anciens.xlsx » :
    Le libellé vaut la colonne « Nom » de la ligne.
```

Même ligne que `du tableau` : la première ligne non vide porte les titres, `la colonne « Nom » de la ligne` comme au § 15.5. En plus : `la feuille 2 du classeur …`. Les cellules sont lues telles que le classeur les stocke : une cellule de date devient `JJ.MM.AAAA` si son format est un format de date (styles.xml), sinon le nombre brut ; une formule rend sa dernière valeur calculée, jamais recalculée ; une cellule fusionnée n'a sa valeur que dans la case en haut à gauche. Refus : « « anciens.xls » est un classeur d'avant 2007 : enregistre-le en .xlsx ou en .csv. », « « x.xlsx » est protégé par un mot de passe. », « Aucune feuille « Patient » : Patients, Archives. », « Ce classeur décompresse en plus de 200 Mo : refusé. » Forme compacte : `_pour_chaque ligne _feuille « P » _classeur « a.xlsx »`.

## 5. L'architecture

`src/analyseur.c` : lire `Une source, « N », est le fichier SQLite « c ».`, `, extérieur[e],` (+ `de la source`, `table`, `, clé`, `colonne`, `instantané`) dans la déclaration d'une classe ; refuser ce que 4.3 refuse (aux endroits qui lisent `conserve`, 75 occurrences dans l'analyseur, 26 dans `vm.c`, 13 dans `base.c`, 2 dans `compilateur.c` : à passer en revue une par une) ; `Charger … depuis` ; `en Windows-1252`, `lignes mal formées comprises`, `est mal formée`, `le numéro de la ligne`, `le texte de la ligne`. Les formes sont aussi dans `src/imprimeur.c` et `src/compact.c` (aller-retour littéraire/compact, vérifié par `test_imprimeur`, `test_compact`).

`src/vm_interne.h` : `ClasseVM` gagne `int exterieur` (0 conservée, 1 source, 2 instantané), `char *source`, `char *table`, `char *cle`, `char **colonnes` (une par champ). On garde `conserve` à 0 pour une extérieure : toute la partie migrations, tables, journal, corbeille (`base_preparer`, `base_schema_change`, `base_supprimer`…) l'ignore sans toucher une ligne ; la recherche et le chargement testent `exterieur`. `Objet` gagne `int source` (0 = la base). La carte de `machine_objet_en_base` devient une carte par source, car `carte_trouver(m, id)` n'a que l'identifiant ; on évite de coder la source dans le `long`, qui n'a que 32 bits sous Windows (non vérifié sur le compilateur de MSYS2 ; c'est la règle LLP64, donc probable). Même limite pour un `rowid` de plus de 2 milliards : refusé avec un message.

`src/base.h` et `src/base.c` :
- `typedef struct Source`, avec `sqlite3 *db`, `chemin`, `lecture_ouverte`, ouverte par `source_ouvrir(chemin, erreur)` : `sqlite3_open_v2(…, SQLITE_OPEN_READONLY, NULL)`, `sqlite3_db_config(SQLITE_DBCONFIG_DEFENSIVE, 1)`, `SQLITE_DBCONFIG_TRUSTED_SCHEMA` à 0, `PRAGMA query_only = ON`, `sqlite3_busy_timeout` de 2 s, `base_collations(db)`. Pas de clé : pas d'`ATTACH` (je ne sais pas comment SQLite3MC traite l'`ATTACH` d'un fichier en clair quand la base principale est chiffrée : non vérifié, donc la voie sûre est une connexion à part). Une base d'application chiffrée n'est donc pas gênée.
- `Recherche` gagne `const ClasseVM *e` déjà là, plus `Source *s` ; `colonne()` et `expression_champ()` (qui écrivent `ajouter_nom(&sql, "c ", champ)`) passent par une petite fonction `nom_colonne(r, k)` qui rend `"NOM"` pour une extérieure, `"c nom"` sinon. Pour une extérieure `base_chercher` omet le `JOIN grym_objet` et le filtre `supprime IS NULL`, prend la table `"PATIENTS"` à la place de `"e ancien patient"`, rend `rowid` à la place de `g.id`, et prépare sur `s->db`. Le descripteur, `lire_condition`, `lier_parametre`, les modes 0 à 6, le tri, l'existence restent inchangés. Ce sont ces fonctions que 38 appels `ajouter_nom("c ")` du fichier touchent : seuls ceux de la zone de recherche (lignes 3081 à 3700) changent.
- `base_charger` appelle `source_charger` pour une extérieure : `SELECT "NOM", "SOLDE"… FROM "PATIENTS" WHERE rowid = ?`, avec la conversion du 4.3 (texte canonique d'un nombre, ISO d'une date, 15 chiffres d'un `REAL`) et la sorte `extérieur` pour les écarts.
- `source_commencer` / `source_fermer_lecture` : la transaction de lecture de la source, ouverte au premier accès de l'exécution et fermée par `base_valider` ou `base_annuler`.
- Instantané : `instantane_charger(Source *, const ClasseVM *, texte csv, erreur)` crée `CREATE TABLE` en mémoire d'après les champs, y verse les lignes (types vérifiés), `instantane_vider` à chaque `Charger`.

`src/vm.c` : `lire_csv` reçoit un mode (encodage, mal formées) ; `I_TABLEAU` un opérande (bits : encodage, mal formées) ; `I_LIGNE_NUMERO`, `I_LIGNE_TEXTE`, `I_LIGNE_MALFORMEE` ; `I_CLASSEUR` (feuille, classeur) qui rend un `V_LIGNE` ; `I_CHARGER_EXTERIEUR` (opérande : entité ; dépile x). `I_CHERCHER` ne change pas : le descripteur nomme l'entité, `base_chercher` voit qu'elle est extérieure. `vm.md` § 8 et le tableau des instructions sont à mettre à jour ; `bytecode.c` (noms, opérandes, comme `I_NATIF`).

`src/classeur.c` (nouveau, C99, sans dépendance) : `zip_ouvrir`, `inflate_octets`, `classeur_lire_feuille` ; `src/crc32` dans le même fichier. Plafonds : 200 Mo décompressés, 1 048 576 lignes (limite d'Excel), 16 384 colonnes.

`src/grym.c` : `grym lancer f [--base b] [--a-blanc]` ; `grym explorer fichier.db` (outil, patch 5) : liste tables, colonnes, types, et imprime la déclaration `Un … extérieur …` à copier.

`src/natif.c` : inchangé. `docs/` : grammaire (nouveau § 15.11 « Les données des autres », § 16.22 « Les entités extérieures », journal 3.50 et suivants), `vm.md`, `guide.md` (un chapitre « Reprendre un ancien logiciel »), `mainteneur.md` (procédure de reprise), charte (art. 7 : la source extérieure n'est pas dans la base ; art. 11 : rien de nouveau hors périmètre).

Ce que la base range : rien de nouveau pour la source (elle n'entre pas dans `grym_schema`). Pour la reprise, ce que le programme conserve, comme d'habitude. Pas de changement de format de base : pas de migration, pas de risque pour l'art. 13 point 1.

## 6. Sécurité et compatibilité (art. 13)

Peut casser :
- Un programme existant qui nomme une classe « source » ou une variable « extérieur » : les mots ne comptent qu'à leur place, un nom déclaré l'emporte. Vérifié dans les dépôts : aucun programme de `projets/` ni `exemples/` ne déclare de classe `, extérieur,` ; une action « Pour brancher une prise » existe (Écoutille), sans rapport avec `Charger`. À contrôler par `tests/avertissements-types` (il garde que les vrais programmes n'avertissent pas).
- La sorte `extérieur` s'ajoute : permis (art. 13 point 4, comme `natif`, `conflit`). À inscrire dans `SORTES` (`analyseur.c:5981`) et au § 18.2.
- Le comportement de `lire_csv` ne change sans option que par un seul point que je propose : un octet invalide en UTF-8 dans un tableau passe aujourd'hui, et deviendrait un refus. C'est une correction d'écart avec la spécification (§ 15.5 : « UTF-8 »), mais elle peut casser une lecture qui marche. Décision à écrire au journal ; sinon, ne refuser que sous `en UTF-8` écrit.

Attaques, et ce qu'on fait :
- Un fichier SQLite étranger est une entrée non fiable : il peut porter des vues, déclencheurs, schémas piégés, un fichier qui plante l'analyseur. Réponses : ouverture en lecture seule, `DEFENSIVE`, `TRUSTED_SCHEMA = 0` (les vues et déclencheurs du fichier ne peuvent pas appeler de fonctions sensibles ; je cite SQLite de mémoire, non relu ici), aucune extension chargeable (`SQLITE_OMIT_LOAD_EXTENSION`, vérifié), jamais d'`ATTACH`, jamais d'écriture. Le chemin vient du texte du programme, jamais d'une saisie : une valeur d'écran ne désigne pas de source.
- Un `.xlsx` est une archive : bombe de décompression (plafond), chemins `../` (on ne lit jamais un nom d'entrée comme chemin de disque : on cherche des noms fixes), zip64 et chiffrement refusés, XML énorme (le lecteur lit en flux ou plafonne).
- Une commande reste sans shell (§ 15.10) ; ses arguments viennent du programme. Un mot de passe de base va dans un secret (§ 22.17) ou l'environnement, jamais dans le texte d'une reprise commité.
- Les données de santé : le rapport de refus contient des lignes brutes du patient. Il s'écrit à côté du programme de reprise, en clair. Dire dans `mainteneur.md` de le supprimer après usage et de ne jamais l envoyer par courriel. Aucun envoi réseau n'est fait par la reprise.

Ce qu'on refuse de faire : écrire dans une source, la synchroniser, la garder en cache entre deux lancements, deviner un type, deviner une date, recalculer des formules de classeur, lire un `.xls`.

## 7. Les étapes (un patch chacune, essais avant le code)

**Patch 1 : la reprise sans filet.** `grym lancer f --base b`, `--a-blanc`, `en Windows-1252` / `ISO 8859-1` / `en UTF-8`, `lignes mal formées comprises`, `est mal formée`, `le numéro de la ligne`, `le texte de la ligne`.
Essais (`tests/test_machine.c`, `PROG`) : une ligne courte ne coupe pas la lecture sous l'option, la coupe sans (message actuel, inchangé) ; `la colonne` d'une ligne mal formée échoue, sorte `lecture` ; `Essayer` par ligne garde les bonnes lignes, les mauvaises n'écrivent rien ; Windows-1252 : « é », « € » (octet 0x80), « œ » ; UTF-8 invalide refusé sous `en UTF-8` ; une deuxième exécution ne reprend rien (rejouable). Script `tests/reprise` : `--a-blanc` n'écrit rien dans la base et écrit le rapport ; `--base` ; forme compacte et imprimeur (aller-retour).
Ne fait pas encore : classeur, extérieur.

**Patch 2 : l'entité extérieure sur un fichier SQLite.** `Une source`, `, extérieur,`, recherche, tri, agrégats, existence, chargement, transaction de lecture, refus de 4.3, sorte `extérieur`.
Essais : `tests/exterieur` (script sh qui fabrique la source avec un `sqlite3` de l'essai, ou mieux : un programme de test C qui utilise le SQLite embarqué, car l'outil `sqlite3` n'est pas garanti sous Windows, non vérifié) : `dont`, `par … décroissant`, `la somme des`, `le plus grand`, `au plus grand`, `S'il existe`, deux champs, accents (`Élodie` avant `Zoé`), NULL sur champ facultatif et obligatoire, texte dans un nombre, `REAL` à 15 chiffres, date non ISO refusée avec sa ligne, fichier absent, fichier qui n'est pas SQLite, base chiffrée de l'application avec source en clair, tentative d'écriture (chaque verbe refusé, avec son message), la source n'est pas modifiée (comparer les octets avant et après), `test_base.c` pour `source_ouvrir`.
Ne fait pas encore : instantané, classeur, écrans, `grym explorer`.

**Patch 3 : l'instantané.** `, instantané,`, `Charger les … extérieurs depuis x` (CSV, texte), message avant chargement, tout ou rien.
Essais : une commande d'essai (un petit script sans shell, § 15.10) qui rend du CSV ; rechargement qui remplace ; ligne refusée = rien chargé ; `dont`, tri, somme sur l'instantané ; un calcul qui lit l'instantané (permis) et un calcul qui voudrait `Charger` (refusé : « Un calcul ne charge pas : charge dans une action. »).
Ne fait pas encore : classeur, JSON.

**Patch 4 : le classeur `.xlsx`.** `src/classeur.c`, `I_CLASSEUR`, `Pour chaque ligne de la feuille … du classeur …`, `Charger … depuis la feuille …`.
Essais : `tests/test_classeur.c` (inflate contre des blocs stockés, fixes et dynamiques ; CRC 32 ; zip tronqué) ; trois classeurs d'essai (écrits par un tableur du mainteneur, commités : petits) : chaînes partagées, dates (système 1900 et 1904, le 29.02.1900), cellules vides au milieu, formule, feuille masquée ; refus `.xls`, mot de passe, bombe de 200 Mo (un zip fabriqué qui annonce une taille énorme).
Ne fait pas encore : formats exotiques (`.xlsb`, `.ods`).

**Patch 5 : les outils.** `grym explorer f.db` (liste, déclaration à copier), l'aperçu dans `grym migration` d'une source qui change de schéma sous le programme (colonne disparue : message avant l'exécution), indications dans le LSP et l'atelier (non lus ici), chapitre du guide, procédure de reprise dans `mainteneur.md`.
Essais : sortie de `grym explorer` sur une source d'essai, relue par l'analyseur (le texte généré se compile).

Estimation honnête : les patchs 1 et 3 sont petits (quelques centaines de lignes avec essais) ; 2 touche le cœur de `base.c` et `vm_interne.h` (le plus délicat, lecture du code de chaque `conserve`) ; 4 est le plus long à écrire mais isolé dans un fichier. Non mesuré.

## 8. Les questions qui changent la logique du langage

**1. Un objet conservé peut-il désigner un objet extérieur (un lien) ?**
- A. Non, jamais : on copie les valeurs (reprise) ou on garde la clé dans un champ ordinaire `(nombre entier)` et on cherche avec `dont`. Recommandé. Pas de clé étrangère vers un fichier qui peut disparaître, pas de risque pour la base ni pour l'art. 13 (une base conservée ne doit jamais dépendre d'un fichier extérieur).
- B. Oui, lien stocké sous forme de clé, résolu à la lecture : « La source ne répond pas, l'objet est absent » devient un cas de partout (affichage, règles, sauvegarde, restauration sur une autre machine). Je ne le recommande pas avant d'avoir un client qui le demande.
- C. Oui, mais seulement vers un instantané : ce que l'instantané perd entre deux chargements casse le lien. Non.

**2. L'instantané se remplit-il tout seul, ou seulement par une action écrite ?**
- A. Par une action, `Charger … depuis`. Recommandé : une commande lancée est un effet (§ 15.10 refuse déjà les commandes dans les calculs) ; le programme voit quand il dépend du monde extérieur, et peut `Essayer`.
- B. Au premier usage, à la déclaration `, instantané, depuis la commande « psql » …` : plus court, mais cache une commande dans une recherche, lance un processus depuis un calcul, et ne dit pas où est l'échec.

**3. Une valeur de la source qui ne tient pas dans le type déclaré : échec, ou « absent » ?**
- A. Échec rattrapable de sorte `extérieur`, avec la ligne et la colonne. Recommandé : art. 5 et principe 1 (aucun mensonge silencieux) ; la reprise a son `Essayer` par ligne pour tolérer.
- B. Absent pour les champs facultatifs, échec pour les obligatoires : plus doux, mais une date mal écrite devient « pas de date » sans que personne ne le sache.
- C. Option `, tolérant` par champ : possible plus tard, jamais par défaut.

## 9. Ce qui reste hors du chantier, et pourquoi

- Écrire dans une source, ou synchroniser : un mauvais geste détruit les données d'un autre ; la charte (principe 1) ne le permet pas sans une conception propre.
- Un client PostgreSQL, MySQL ou ODBC natif, et le § 21.10 pour les bases : voir 3 ; la commande extérieure fait le travail sans dépendance.
- Les listes d'écran sur une entité extérieure (`un tableau des anciens patients`) : naturel en lecture seule, mais je n'ai pas lu le code des écrans (`docs/ecrans.md`, `src/vm.c`, `serveur.c`) ; à concevoir après le patch 2.
- JSON et réponses HTTPS comme instantané : le tableau de lignes est à définir (colonnes d'une liste d'objets). § 22.18 couvre déjà la lecture à la main, comme Praxis le fait pour Calendly.
- Les formats `.xls`, `.xlsb`, `.ods`, PDF, DBF : chacun coûte un lecteur. Le client enregistre en `.xlsx` ou `.csv`.
- La fusion de doublons (deux « Rochat Anne » écrits différemment) : c'est un métier, pas un moteur. Praxis a déjà sa fusion (`tests/praxis-fusion`) ; la reprise y renvoie.
- Un assistant graphique de reprise dans l'atelier : après que le texte du langage a prouvé sa forme.
