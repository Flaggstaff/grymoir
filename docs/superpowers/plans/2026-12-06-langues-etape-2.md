# Chantier 7, étape 2 : le catalogue et les textes du développeur, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development. Les étapes se cochent (`- [ ]`).

**But :** les textes que le développeur écrit entre guillemets à une place qui s'affiche (titre d'écran, bouton, texte fixe, indication, unité, confirmation, onglet, groupe, menu, `Refuser`, `Signaler`, `Afficher` d'un texte écrit) s'affichent dans la langue de session, d'après un catalogue rangé dans le bytecode ; l'atelier traduit un élément par un clic droit.

**Architecture :** le compilateur lit les traductions (phrases `En allemand, « X » se dit « Y ».` et fichier `traductions.csv`) et les range dans une constante, émise par une instruction `CATALOGUE` sur le modèle de `SIGLES`. La machine traduit les textes d'un écran en un seul point, juste après `ecran_lire` (`src/vm.c` 4568, appelé par `I_ECRAN_OUVRIR` 8062), en gardant le texte français d'origine à côté pour les gestes d'essai ; pour `Refuser`, `Signaler`, `Afficher` d'un texte écrit, le compilateur émet `TRADUIRE` après la constante. `grym textes` écrit le tableau à traduire ; `grym verifier` compte ce qui manque. L'atelier ajoute « Traduire… » au clic droit d'un élément de l'aperçu (`src/atelier/onglet_ecrans.cpp`, à côté de « Supprimer », ligne 851).

**Pile :** C99 (`grym`), C++/Qt 6 (`grym-atelier`, construit ici : `cmake -S . -B /tmp/constr -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_C_COMPILER=clang -DGRYMOIR_VOIX=OFF -DFETCHCONTENT_SOURCE_DIR_WHISPER=/tmp/whisper.cpp && cmake --build /tmp/constr -j16`, essais `cd /tmp/constr && QT_QPA_PLATFORM=offscreen ctest`).

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, §§ 3.2, 3.6, 4.2, 4.3, 6 (étape 2) et § 9.4 (amendement du 6 décembre 2026, qui l'emporte).

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet (affichage, base, bytecode, essais) ; aucune sortie attendue existante ne change.
- Numéros (reste 3 dans la division par 5, plus grand que le dernier publié) : grammaire **3.133**, machine **2.73**, atelier **1.128**. Renuméroter au rebase si GitHub a avancé.
- La clé du catalogue est le **texte français tel qu'écrit entre les guillemets** (NFC). Une traduction s'affiche **telle quelle** : ni capitale, ni sigles, ni élision.
- Une cellule vide ou une clé absente : le français s'affiche (repli toujours lisible).
- Un caractère de commande (U+0000 à U+001F) dans une traduction est refusé.
- Le fichier se lit **à la compilation**, chemin résolu comme `Utiliser` (§ 21.3) : dans le dossier du programme, jamais ailleurs.
- L'identité d'un élément reste son **rang** ; les gestes d'essai (`I_GESTE`, `clic=Enregistrer` de `serveur.c` 2247, `execution.cpp`) trouvent un bouton par son texte **français**, quelle que soit la langue affichée.
- Aucun mot réservé nouveau ; noms de langue : `français`, `allemand`, `italien`, `anglais`.
- Commits : `git -c user.name=Claude -c user.email=noreply@anthropic.com commit`, messages terminés par les deux lignes `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` et `Claude-Session: https://claude.ai/code/session_01PjRCWWsZDUZyZQBySvmWhv`.

## Points d'attention pour la relecture

1. Une traduction qui contient `<script>` ou `&` : échappée dans la page servie et dans l'atelier (texte brut, pas de HTML). Essai dans la tâche 2.
2. Un bouton cliqué par `clic=Enregistrer` pendant que l'écran est en allemand (« Speichern ») : l'événement se joue. Essai dans la tâche 2.
3. `traductions.csv` enregistré par Excel : marque d'ordre UTF-8 en tête, fins de ligne CRLF, cellules entre guillemets avec `;` dedans. Accepté (comme la lecture d'un tableau, § 15.5, `vm.c` 8265). Essai dans la tâche 1.
4. Un texte traduit identique pour deux boutons différents du même écran (« OK » / « OK ») : accepté à l'affichage ; les gestes restent sûrs puisqu'ils visent le français. Essai dans la tâche 2.
5. Le volet de l'atelier sur un projet sans `L'application parle …` : « Traduire… » est grisé, avec l'infobulle « Déclare d'abord les langues : « L'application parle français et … » ». Essai dans la tâche 4.

---

### Task 1 : le catalogue à la compilation

**Fichiers :** `src/arbre.h` (nœuds `P_TRADUCTION` : langue, clé, traduction, ligne ; `P_CATALOGUE` : chemin), `src/analyseur.c`, `src/imprimeur.c`, `src/compact.c`, `src/compilateur.c` (lecture du CSV, contrôles, émission), `src/bytecode.h/.c` (`I_CATALOGUE`, après `I_PASSER_LANGUE`, modèle `I_SIGLES`), `docs/grammaire.md` (§ 26, journal 3.133), `docs/vm.md` (2.73). Essais : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`, script `tests/langues-catalogue` (ajouté à `make test`).

**Interfaces produites :** constante du catalogue = lignes séparées par U+001E, champs par U+001F : `clé␟fr␟de␟it␟en` (quatre traductions dans l'ordre de l'enum `Langue`, vides si absentes). `I_CATALOGUE` (opérande : cette constante), émise juste après `I_LANGUES`, seulement s'il y a au moins une traduction.

- [ ] **Étape 1 : essais qui échouent**
  - Acceptés : `En allemand, « Facture » se dit « Rechnung ».` ; `Les traductions se lisent dans « traductions.csv ».` ; forme compacte `_en_allemand « Facture » « Rechnung »`, `_traductions « traductions.csv »` (aller-retour).
  - Refus (textes exacts) :
    - sans déclaration : `« En allemand, … se dit … » demande « L'application parle … » en tête du programme.`
    - langue non parlée : `L'application ne parle pas italien : elle parle français et allemand.`
    - fichier absent : `Le catalogue « traductions.csv » est introuvable dans le dossier du programme.`
    - pas de colonne Français : `Le catalogue « traductions.csv » n'a pas de colonne « Français » : la clé de chaque ligne est le texte français.`
    - cellules : `« traductions.csv » ligne 14 : 3 cellules pour 4 colonnes.`
    - commande : `« traductions.csv » ligne 9 : un caractère de commande (U+001E) ne se met pas dans un texte affiché.`
    - doublon : `« Facture » est traduite deux fois en allemand : ligne 12 du programme, ligne 40 de traductions.csv.` (et `ligne 12 du programme, ligne 15 du programme.` pour deux phrases)
  - Script : en-tête `Français;Allemand;Italien;Où` (colonne `Où` ignorée ; colonne d'une langue non déclarée ignorée ; titres sans égard à la casse) ; marque d'ordre, CRLF, cellule `"a;b"` acceptés (point 3) ; `grym desassembler` montre `CATALOGUE` ; sans traduction, aucune instruction `CATALOGUE`.
- [ ] **Étape 2 : vérifier l'échec**, **Étape 3 : implémenter**, **Étape 4 : `make CC=clang test`**, **Étape 5 : commit** `Langues : le catalogue des traductions, lu à la compilation`.

### Task 2 : la machine traduit les textes du développeur

**Fichiers :** `src/vm.c` (chargement de `I_CATALOGUE` dans `Machine` ; `static const char *traduire(const Machine *m, const char *francais)` ; `static void ecran_traduire(const Machine *m, EcranVM *e)` appelée juste après `ecran_lire` dans `I_ECRAN_OUVRIR`, qui remplace `titre`, `texte` (bouton, texte fixe, onglet, groupe, menu), `indication`, `unite`, `confirmation`, `confirmation_mot` et garde les originaux dans `EcranVM.textes_source` ; `I_TRADUIRE` : dépile un texte, empile sa traduction), `src/compilateur.c` (émettre `TRADUIRE` après la constante littérale de `Refuser`, `Signaler`, `Afficher` quand le programme a un catalogue, et après chaque morceau littéral d'un texte calculé d'écran ou de document compilé pour `I_ECRAN_TEXTE`), `src/bytecode.h/.c` (`I_TRADUIRE`), les points de recherche d'un bouton par son libellé (`I_GESTE` ; `serveur.c` 2247 ; `src/atelier/execution.cpp` crochets d'essai) qui lisent `textes_source`. `confirmation_mot` : le mot à taper est celui **affiché** (traduit). Docs : § 26 et journal 3.133, vm 2.73.
**Essais :** `tests/test_machine.c`, `tests/test_serveur.c`, script `tests/langues-catalogue`.

- [ ] **Étape 1 : essais qui échouent**
  - `PROG("L'application parle français et allemand.\nEn allemand, « Bonjour » se dit « Guten Tag ».\nPasser l'application en allemand.\nAfficher « Bonjour ».", "Guten Tag")`
  - même programme sans `Passer` : `Bonjour` ; avec une clé absente du catalogue : le français.
  - `Refuser « Montant négatif. »` traduit, rattrapé : `le motif de l'échec` vaut la traduction ; la **sorte** reste `refus`.
  - `Afficher « Bon » suivi de « jour ».` : **non** traduit (assemblage hors écran : règle de sûreté du § 4.2).
  - `test_serveur` : un écran à trois boutons (`Enregistrer`, `Supprimer`, `Fermer`) rendu en allemand (`Speichern`, `Löschen`, `Schließen`) ; `clic=Enregistrer` joue l'événement du bouton affiché « Speichern » (point 2) ; traduction `<script>x</script>` rendue échappée (point 1) ; deux boutons traduits « OK » : chacun garde son événement (point 4) ; confirmation `à confirmer par « Tout effacer ? » en tapant « effacer »` en allemand demande et attend le mot allemand.
  - Programme sans catalogue : `grym desassembler` sans `TRADUIRE` ; sortie identique.
- [ ] **Étape 2 à 5** comme la tâche 1 ; commit `Langues : les textes du développeur s'affichent dans la langue de session`.

### Task 3 : `grym textes` et `grym verifier`

**Fichiers :** `src/grym.c` (commande `grym textes app.grym`, écrit sur la sortie standard, jamais dans un fichier), une fonction partagée d'extraction des textes visibles par l'arbre (`src/textes.c`, `src/textes.h` : `int textes_extraire(const Noeud *programme, TexteVisible **sortie, size_t *n)` avec `TexteVisible { char *francais; char *ou; }`, `ou` = `fichier.grym:ligne`, ordre d'apparition, sans doublon de clé — le premier `Où` gagne) ; `grym verifier` : avertissement `« a.grym » : 37 textes sans traduction en allemand.` suivi de la liste (un texte par ligne, avec son `Où`), une ligne par langue déclarée hors français ; option `grym verifier --langues-completes a.grym` qui sort en erreur s'il en manque. Docs : grammaire (outils), `docs/mainteneur.md` si les commandes y sont listées.
**Essais :** script `tests/langues-catalogue`.

- [ ] **Étape 1 : essais qui échouent**
  - `grym textes` d'un programme à un écran (titre « Facture », bouton « Enregistrer ») et `traductions.csv` traduisant « Facture » : sortie exacte
    ```
    Français;Allemand;Où
    Facture;Rechnung;a.grym:3
    Enregistrer;;a.grym:4
    ```
  - une clé du CSV qui n'est plus dans le programme : écrite **en dernier**, colonne `Où` = `périmé`.
  - une cellule contenant `;` ou `"` : écrite entre guillemets, `"` doublé (comme l'écriture d'un tableau, § 15.4).
  - `grym verifier` : le compte et la liste ; sortie 0 ; avec `--langues-completes` : sortie 1 ; sans `L'application parle` : aucun avertissement de traduction.
- [ ] **Étape 2 à 5** ; commit `Langues : grym textes, et les textes sans traduction dans grym verifier`.

### Task 4 : « Traduire… » dans l'atelier

**Fichiers :** `src/atelier/onglet_ecrans.cpp` (action « Traduire… » dans le menu d'un élément, ligne ~851, et dans `menu_du_titre`, ligne 820), nouveau `src/atelier/traduction.cpp/.h` (le volet : `class VoletTraduction : public QDialog`, construit avec le texte français, le chemin du programme principal, les langues déclarées ; une ligne de saisie par langue hors français, pré-remplie depuis le catalogue ; « Enregistrer » écrit `traductions.csv`), `CMakeLists.txt`, `tests/test_atelier.cpp` (essai `essai_de_la_traduction`). L'atelier lit le CSV et l'écrit lui-même (UTF-8 sans marque d'ordre, `;`, fin de ligne `\n`, en-tête `Français;<langues déclarées>;Où`), en gardant toutes les lignes et colonnes existantes, colonnes inconnues comprises. S'il n'existe pas, il le crée et ajoute `Les traductions se lisent dans « traductions.csv ».` sur la ligne qui suit `L'application parle …` dans le programme principal (« l'atelier n'écrit que du GrymoiR », et un CSV de données).
**Interfaces consommées :** `langue_par_nom`, `langue_nom` (C, déjà liés dans l'atelier) ; la liste des langues déclarées, lue de l'arbre analysé que l'onglet Écrans tient déjà.

- [ ] **Étape 1 : essais qui échouent** (`tests/test_atelier.cpp`, hors écran, `QT_QPA_PLATFORM=offscreen`)
  - projet temporaire `L'application parle français et allemand.` + un écran au bouton « Enregistrer » : le volet sur ce bouton montre « Enregistrer » en lecture seule et une ligne « Allemand » vide ; on y tape « Speichern », « Enregistrer » : `traductions.csv` vaut exactement `Français;Allemand;Où\nEnregistrer;Speichern;a.grym:<ligne>\n` et le programme contient la phrase `Les traductions se lisent dans « traductions.csv ».` juste après la déclaration.
  - second passage avec un CSV existant contenant une colonne `Italien` et une ligne étrangère : tout est conservé, seule la cellule visée change.
  - projet sans déclaration : l'action est grisée, infobulle exacte du point 5.
- [ ] **Étape 2 : vérifier l'échec** (`cmake --build /tmp/constr -j16 && cd /tmp/constr && QT_QPA_PLATFORM=offscreen ctest -R atelier --output-on-failure`).
- [ ] **Étape 3 : implémenter**, **Étape 4 : construire sans avertissement et faire passer `ctest` et `make CC=clang test`**, **Étape 5 : commit** `Atelier 1.128 : « Traduire… » au clic droit d'un élément`.
