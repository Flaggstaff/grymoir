# Chantier 7, étape 3 : les libellés déduits et les valeurs permises, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development. Les étapes se cochent (`- [ ]`).

**But :** ce que GrymoiR déduit des noms (libellé d'une zone, d'une colonne, d'une fiche ; « Séances » ; « Nouvelle séance ») et ce qu'il écrit lui-même (« Total », « … : aucun », les boutons des écrans générés) s'affichent dans la langue de session ; une valeur permise (« à payer ») s'affiche traduite (« zu bezahlen ») et revient en français à la saisie, la base ne voyant jamais que le français.

**Architecture :** une seule fonction de rendu, `libelle_affiche(const Machine *m, const char *francais)` : le catalogue du développeur d'abord (étape 2), puis une table livrée avec GrymoiR (`src/libelles.c`, nouveau, pour les mots que GrymoiR écrit lui-même), puis le français. Elle s'applique **aux seuls sites d'affichage** des libellés (`capitale(…)` de `vm.c` qui vont à l'écran, à la fiche, aux listes) ; les sites qui produisent une clé, un export ou une question de console restent en français (l'export par langue est l'étape 6). Les valeurs permises sont traduites là où elles sortent vers l'interface (cellules, étiquettes, menus `choix`, fiche, `Afficher` par `texte_a_lire`) et **retraduites en français** là où elles reviennent (valeurs des zones reçues avec un événement) ; le compilateur refuse deux valeurs permises d'un même champ qui auraient la même traduction dans une langue (le retour serait ambigu).

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, § 2.2 (tableau), § 4.2, § 6 (étape 3), § 9.

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet (affichage, base, bytecode, essais) ; aucune sortie attendue existante ne change.
- Numéros (reste 3 dans la division par 5, plus grands que les derniers publiés : grammaire 3.136, machine 2.76, atelier 1.131) : grammaire **3.138**, machine **2.78**, atelier **1.133**. Renuméroter au rebase si GitHub a avancé.
- Clé d'un libellé déduit : **le libellé français tel qu'il s'affiche aujourd'hui** (après `capitale`, sigles compris : « Numéro RCC »). Clé d'un pluriel ou d'un bouton de création : **la phrase entière** (« Séances », « Nouvelle séance ») : le genre se lit dans la phrase du traducteur, jamais dans un calcul.
- Ordre de recherche : catalogue du développeur, puis table livrée, puis français. Le développeur peut donc remplacer un mot livré (« Total » → « Summe »).
- Table livrée (`src/libelles.c`, mots allemands, italiens, anglais avec le commentaire `/* non relu par un locuteur (conception 7, § 9.7) */`) : « Total » (Summe, Totale, Total) ; « Supprimer » (Löschen, Elimina, Delete) ; « Fermer » (Schließen, Chiudi, Close) ; « Nouveau » et « Nouvelle » seuls ne s'y mettent pas (phrase entière, voir plus haut) ; « Document » (Dokument, Documento, Document) ; « Affichage » (Anzeige, Visualizzazione, Display) ; le suffixe « : aucun » d'une liste vide de la fiche : `{1} : aucun` → `{1}: keine`, `{1}: nessuno`, `{1}: none` (le libellé `{1}` passe lui-même par `libelle_affiche`).
- La base, `Si`, `dont`, les clés, `suivi de`, les exports : **toujours en français**. Une valeur permise reçue d'une zone est retraduite avant toute écriture ou tout calcul.
- Refus (texte exact) : `« bar » traduit deux valeurs permises de « moyen » en allemand : « espèces » et « comptant ».`
- Une traduction s'affiche telle quelle (texte brut), aucun caractère de commande (étape 2).
- Gestes d'essai : une valeur permise se choisit par son nom **français** dans un scénario ou un crochet d'essai, quelle que soit la langue affichée.
- Commits : `git -c user.name=Claude -c user.email=noreply@anthropic.com commit`, messages terminés par `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` et `Claude-Session: https://claude.ai/code/session_01PjRCWWsZDUZyZQBySvmWhv`.

## Points d'attention pour la relecture

1. Une liste filtrée ou triée par une valeur permise (`dont le paiement est « à payer »`, tri par paiement) : même résultat en allemand qu'en français ; le tri reste celui du français (ordre de la base), pas l'ordre alphabétique allemand. Essai dans la tâche 2.
2. Un menu de valeurs permises en allemand : l'utilisateur choisit « zu bezahlen », l'objet enregistré vaut « à payer » ; la fiche relue montre « zu bezahlen ». Essai dans la tâche 2.
3. Une valeur permise sans traduction dans une langue : s'affiche en français et revient en français (repli lisible) ; deux valeurs dont l'une seulement est traduite et dont la traduction égale le français de l'autre (« fini » traduit « payée » quand « payée » est aussi une valeur) : refus, le retour serait ambigu. Essai dans la tâche 2.
4. Un libellé de zone traduit plus long que le français : l'interface l'affiche entier (pas de troncature nouvelle). À regarder à l'œil, non éprouvé automatiquement.
5. Un écran généré pour une entité (liste triée par la clé, boutons Nouveau / Supprimer / Fermer, § A4) en allemand : titres de colonnes, boutons et titre traduits, le double-clic ouvre toujours la fiche. Essai dans la tâche 1.

---

### Task 1 : les libellés déduits et les mots livrés

**Fichiers :** `src/libelles.c`, `src/libelles.h` (nouveaux : `const char *libelle_livre(Langue l, const char *francais)`, NULL si absent ; le gabarit `{1} : aucun`), `Makefile`, `CMakeLists.txt`, `apprendre/construire` (listes de sources écrites à la main), `src/vm.c` (`static const char *libelle_affiche(const Machine *m, const char *francais)` ; l'appliquer aux sites d'affichage des libellés : zones 4763, colonnes 4969 et 5018, indications de zones 5026 et 5045, titres de tableaux 5296 et 5308, fiche 6073, 6075 (pluriel, « Nouvelle … »), 6263, 6267, 6291, 6686, 6691, « Total » 5415 et 6158, « Document » 4484 ; chaque autre appel de `capitale` (4128, 4266, 4311, 4570, 11795) est classé dans le rapport : affichage ou non, avec sa raison), `docs/grammaire.md` (§ 26, journal 3.138), `docs/vm.md` (2.78).
**Essais :** `tests/test_langues.c` (table livrée), `tests/test_serveur.c` (écrans et fiche en allemand), `tests/test_machine.c`.

**Interfaces produites :** `libelle_affiche` (utilisée par la tâche 2 pour le libellé d'un champ à valeurs permises), `libelle_livre`.

- [ ] **Étape 1 : essais qui échouent**
  - `test_langues` : `libelle_livre(LANGUE_ALLEMAND, "Total")` = `"Summe"` ; `libelle_livre(LANGUE_FRANCAIS, "Total")` = NULL ; `libelle_livre(LANGUE_ALLEMAND, "Inconnu")` = NULL.
  - `test_serveur` : entité `Un patient, conservé, a : un nom (texte), unique, un numéro RCC (texte).` ; catalogue allemand `Nom` → `Name`, `Numéro RCC` → `ZSR-Nummer`, `Patients` → `Patienten`, `Nouveau patient` → `Neuer Patient` ; en allemand : l'écran généré montre les colonnes `Name`, `ZSR-Nummer`, les boutons `Neuer Patient`, `Löschen`, `Schließen` ; la fiche montre `Name`, `ZSR-Nummer` ; une liste liée vide montre `Patienten: keine` ; un tableau à total montre `Summe` ; `clic=Supprimer` et le double-clic jouent toujours (point 5).
  - Le même programme sans déclaration : sortie identique à celle d'avant (relevée avant le code, écrite en dur).
  - Un catalogue qui traduit `Total` en `Gesamt` : `Gesamt` l'emporte sur la table livrée.
- [ ] **Étape 2 : vérifier l'échec**, **Étape 3 : implémenter**, **Étape 4 : `make CC=clang test`** (et l'atelier : `cmake --build /tmp/constr -j16`, `cd /tmp/constr && QT_QPA_PLATFORM=offscreen ctest`), **Étape 5 : commit** `Langues : les libellés déduits et les mots de GrymoiR dans la langue de session`.

### Task 2 : les valeurs permises

**Fichiers :** `src/compilateur.c` (refus de l'ambiguïté, à la compilation, pour chaque champ à valeurs permises et chaque langue déclarée), `src/vm.c` (`static const char *valeur_affichee(const Machine *m, const char *francais)` et `static const char *valeur_recue(const Machine *m, const ClasseVM *c, size_t champ, const char *affichee)` ; sorties : cellules (`ecran_lignes`), étiquettes colorées, `choix` des menus (4130, 4803), fiche, `texte_a_lire` ; retour : là où les valeurs des zones arrivent avec un événement, avant toute écriture), `src/serveur.c` et `src/atelier/vue_ecran.cpp` seulement si le choix est renvoyé par son rang plutôt que par son texte (vérifier d'abord : si le texte revient, la machine seule suffit), les gestes d'essai (`I_GESTE`, `clic=`/`valeur=` de `serveur.c`, crochets de `execution.cpp`) qui choisissent une valeur par son français, docs § 26 / journal 3.138, vm 2.78.
**Essais :** `tests/test_machine.c`, `tests/test_serveur.c`, `tests/test_analyseur.c` ou le script `tests/langues-catalogue` (refus), `tests/test_atelier.cpp` si `vue_ecran.cpp` change.

**Interfaces consommées :** `libelle_affiche` (tâche 1).

- [ ] **Étape 1 : essais qui échouent**
  - Une entité `Une facture, conservée, a : un numéro (nombre entier), unique, un paiement (« à payer » ou « payée »), « à payer » au départ.` ; catalogue allemand `à payer` → `zu bezahlen`, `payée` → `bezahlt` ; en allemand : la liste montre `zu bezahlen` (et l'étiquette colorée aussi), le menu propose `zu bezahlen` / `bezahlt` ; choisir `bezahlt` enregistre `payée` (lu par `Afficher le paiement de f suivi de « »` : `payée`) ; `Si le paiement de f = « payée »` est vrai ; `Afficher le paiement de f.` (valeur nue) écrit `bezahlt`.
  - Point 1 : `les factures conservées dont le paiement est « à payer »` donne les mêmes objets en allemand ; l'ordre d'une liste triée par paiement est le même dans les deux langues.
  - Point 3 : valeur sans traduction : `fini` affiché `fini`, rendu `fini` ; refus exact du § Contraintes pour deux valeurs de même traduction ; refus aussi quand une traduction égale le français d'une autre valeur du même champ.
  - Un scénario qui choisit `payée` (français) dans l'écran allemand : l'événement se joue.
  - Sans déclaration : sorties identiques, bytecode identique.
- [ ] **Étapes 2 à 5** ; commit `Langues : les valeurs permises s'affichent traduites et reviennent en français`.

### Task 3 : les outils et l'atelier

**Fichiers :** `src/textes.c` (extraction : libellés déduits de chaque champ montré, avec `Où` = `libellé du champ « nom du soin »` ; phrases de fiche, `Où` = `titre de liste de « séance »`, `bouton de création de « séance »` ; valeurs permises, `Où` = `valeur permise de « moyen »`), `grym textes` / `grym verifier` (les comptent comme les autres), l'essai de comparaison `essai_textes_visibles` (`tests/test_machine.c`) étendu à ces trois familles, `src/atelier/onglet_ecrans.cpp` (« Traduire… » sur une zone traduit son libellé déduit quand elle n'a pas de texte écrit) et `src/atelier/schema.cpp` (éditeur de données : « Traduire… » au clic droit d'un champ, pour son libellé, et d'une valeur permise), docs (§ 26, journal 3.138, atelier 1.133 dans `docs/atelier.md`).
**Essais :** script `tests/langues-catalogue`, `tests/test_machine.c`, `tests/test_atelier.cpp`.

- [ ] **Étape 1 : essais qui échouent**
  - `grym textes` d'un programme à une entité `patient` (champs `nom`, `numéro RCC`, `genre (« femme » ou « homme »)`) et un écran généré : lignes `Nom;;libellé du champ « nom »`, `Numéro RCC;;libellé du champ « numéro RCC »`, `Patients;;titre de liste de « patient »`, `Nouveau patient;;bouton de création de « patient »`, `femme;;valeur permise de « genre »`, `homme;;valeur permise de « genre »`, dans l'ordre d'apparition, après les textes écrits.
  - `grym verifier` les compte dans « textes sans traduction ».
  - `essai_textes_visibles` : chaque libellé que la machine cherche en allemand est dans la liste extraite, et inversement.
  - Atelier : « Traduire… » sur une zone sans texte écrit propose son libellé (« Numéro RCC ») ; dans l'éditeur de données, sur la valeur « femme » : écrit `femme;Frau;valeur permise de « genre »`.
- [ ] **Étapes 2 à 5** (construire l'atelier sans avertissement, `ctest`, `make CC=clang test`) ; commit `Atelier 1.133 : traduire un libellé et une valeur permise ; grym textes les liste`.
