# Chantier 7, étape 4 : le choix de langue, sa mémoire, la bascule, le chrome, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development. Les étapes se cochent (`- [ ]`).

**But :** l'utilisateur d'une application choisit sa langue par un élément d'écran, `un choix de langue` ; l'écran ouvert (et ceux empilés dessous) se redessine sur-le-champ dans la nouvelle langue, sans perdre ce qui est tapé ; le choix se retrouve au lancement suivant ; les textes propres aux interfaces (navigateur, console, Qt : « Envoyer », « Obligatoire », « Aucune valeur », le calendrier…) suivent la langue.

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, §§ 9.2, 9.3, 4.5 (le chrome), 2.2 (liste du chrome repéré).

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet ; aucune sortie attendue existante ne change.
- Numéros (reste 3 dans la division par 5, au-dessus de ceux publiés : grammaire 3.138, machine 2.78, atelier 1.133 sont ceux de l'étape 3, pas encore publiés) : grammaire **3.143**, machine **2.83**, atelier **1.138**. Renuméroter au rebase si GitHub a avancé.
- `un choix de langue` (forme compacte `_choix_langue`) : élément d'écran sans texte entre guillemets ; refus exacts : sans déclaration `« un choix de langue » demande « L'application parle … » en tête du programme.` ; une seule langue déclarée `« un choix de langue » n'a rien à choisir : l'application ne parle qu'une langue.` Il propose les langues de `L'application parle …` dans l'ordre déclaré, chacune **écrite dans sa propre langue** : « Français », « Deutsch », « Italiano », « English ». Il se place, se positionne et se range comme un bouton (aussi dans un menu, § 22.12).
- Le geste : change la langue de session et redessine **tous** les écrans ouverts sur-le-champ ; l'identité d'un élément reste son rang ; les valeurs tapées et la ligne choisie d'une liste restent. Il ne passe par aucune transaction du programme, ne s'annule pas par Ctrl+Z, n'appelle aucun événement du programme.
- Mémoire : table `grym_reglage (cle TEXT PRIMARY KEY, valeur TEXT NOT NULL)`, clé `langue`, dans la base de l'application (ajoutée aux tables internes hors schéma, `base.c` 1520). Au lancement : langue rangée si l'application la parle encore, sinon langue de départ ; `GRYM_LANGUE` reste prioritaire pour un essai. `Passer l'application en …` range aussi son choix. Une application sans base : le choix vaut pour la session seulement. `grym servir --sessions` (plusieurs postes, une base) : le choix vaut pour la session seulement, ne se range pas. La langue du système n'est jamais lue.
- Le chrome : `src/chrome.c` / `chrome.h` (nouveaux), table à identifiants `chrome(Langue, ChromeId)` (pas à clés françaises), mots allemands, italiens, anglais avec `/* non relu par un locuteur (conception 7, § 9.7) */`. En français : octet pour octet les textes d'aujourd'hui. Appelée par `serveur.c`, `aiguilleur.c`, `console.c` et le C++ de l'atelier (`vue_ecran.cpp` : « Aucune valeur », « Tape pour chercher… », « Obligatoire », « Choisir un dossier », « Choisir dans le calendrier », « Écrire à », « Ouvrir » ; `QCollator` et le calendrier en `QLocale` de la langue : fr_CH, de_CH, it_CH, en_GB).
- Les fichiers de scénarios séparés (« Ces scénarios éprouvent … ») reçoivent `LANGUES` et `CATALOGUE` du programme éprouvé (manque relevé à l'étape 2) et un geste `On choisit l'allemand dans le choix de langue de l'écran X.`.
- Qt 6.11 chez Flaggstaff, 6.4 ici : aucune API dont la signature a changé (pas de `QString::arg` avec `char16_t`).
- Commits : `git -c user.name=Claude -c user.email=noreply@anthropic.com commit`, messages terminés par `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` et `Claude-Session: https://claude.ai/code/session_01PjRCWWsZDUZyZQBySvmWhv`.

## Points d'attention

1. Basculer pendant qu'une zone est à moitié remplie : la saisie reste, la zone garde le focus si l'interface le permet.
2. Deux écrans empilés : celui de dessous est redessiné aussi ; le fermer montre l'autre dans la nouvelle langue.
3. Une base chiffrée : le réglage se lit après le mot de passe, jamais avant (la question du mot de passe reste dans la langue de départ).
4. Un réglage rangé d'une langue que l'application ne parle plus : langue de départ, sans message.
5. Choisir la langue déjà en cours : rien ne se redessine, rien ne s'écrit.

---

### Task 1 : l'élément, la bascule et la mémoire (cœur, navigateur, console, scénarios)

**Fichiers :** `src/arbre.h`, `src/analyseur.c`, `src/imprimeur.c`, `src/compact.c`, `src/compilateur.c` (l'élément dans la description d'écran ; un type d'élément `ELEMENT_LANGUE` dans `interface.h`), `src/vm.c` (l'événement de choix : langue de session, réglage rangé, nouvelle traduction de tous les `EcranVM` ouverts depuis leurs sources et envoi à l'interface ; lecture du réglage à `LANGUES` après l'ouverture de la base), `src/base.c` (`grym_reglage`), `src/interface.h` (une entrée pour redessiner un écran ouvert avec ses nouveaux textes, ou réutiliser `ecran_texte` si elle couvre titre, indications, unités, colonnes, cellules : à vérifier et à dire), `src/serveur.c` (le `<select>` du choix, la page redessinée), `src/console.c` (un choix numéroté), les scénarios (geste, fichiers séparés), docs (grammaire § 26, journal 3.143 ; vm 2.83).
**Essais :** `test_analyseur`, `test_imprimeur`, `test_compact`, `test_machine`, `test_serveur`, `tests/langues` (script), scénarios.

- [ ] **Étape 1 : essais qui échouent** : refus exacts ; aller-retour compact ; en navigateur : un écran avec un bouton « Enregistrer » traduit et un choix de langue ; choisir « Deutsch » rend la page avec « Speichern » et une zone gardant sa valeur tapée (point 1) ; un second écran empilé redessiné (point 2) ; relancer le programme sur la même base : la page s'ouvre en allemand ; `GRYM_LANGUE=français` l'emporte ; réglage d'une langue retirée : départ (point 4) ; choisir la langue courante : aucune écriture (point 5, compte des écritures de la base ou `grym_reglage` inchangé) ; base chiffrée : la question du mot de passe en langue de départ (point 3) ; `grym servir --sessions` : rien n'est rangé ; scénario séparé qui passe en allemand et clique « Enregistrer » ; sans déclaration : bytecode et sorties identiques.
- [ ] **Étapes 2 à 5** ; commit `Grammaire 3.143 : « un choix de langue », la langue retenue, la bascule sur-le-champ (vm 2.83)`.

### Task 2 : le choix de langue dans l'atelier et l'application fabriquée (Qt)

**Fichiers :** `src/atelier/vue_ecran.cpp` (le choix en `QComboBox`, la bascule qui redessine l'écran ouvert et ceux dessous en gardant saisies et sélections), `src/atelier/execution.cpp` (l'événement), `src/atelier/onglet_ecrans.cpp` (ajouter « Choix de langue » parmi les éléments qu'on pose ; l'aperçu de l'onglet Écrans a son propre choix de langue, § 9.4, pour voir l'écran traduit avant de fabriquer), docs (`docs/atelier.md`, 1.138).
**Essais :** `tests/test_atelier.cpp` (hors écran).

- [ ] **Étape 1 : essais qui échouent** : l'application en Qt : choisir « Deutsch » montre « Speichern », la zone garde son texte ; relancer : allemand ; l'aperçu de l'atelier en allemand montre le bouton traduit sans rien écrire sur disque ; poser « Choix de langue » écrit `un choix de langue` dans le programme.
- [ ] **Étapes 2 à 5** (construire l'atelier sans avertissement, `ctest`, `make CC=clang test`) ; commit `Atelier 1.138 : le choix de langue dans les écrans Qt et l'aperçu en langue`.

### Task 3 : le chrome

**Fichiers :** `src/chrome.c`, `src/chrome.h` (nouveaux) et les listes de sources écrites à la main (Makefile, CMakeLists.txt, apprendre/construire, README Windows), `src/serveur.c` (« Envoyer », « Annuler », « Valider », « Valider les zones », « Fermer l'écran », « Obligatoire », « Déplacer », « Sélectionner la ligne », « (choisir) », « Ce qui suit ne se rattrape pas. Pour confirmer, tape … », « Le mot tapé ne correspond pas. », « Rien pour l'instant. », « Aucune ligne. », « Aucune donnée. », « Application terminée. », « Image introuvable. »), `src/aiguilleur.c` (« Trop de sessions ouvertes »), `src/console.c` (ses mots fixes à l'utilisateur), `src/atelier/vue_ecran.cpp` (la liste des Contraintes ; `QCollator` et calendrier par langue). Laisser en français ce qui concerne la connexion (étape 6) et les PDF (étape 7).
**Essais :** `tests/test_langues.c` (table : chaque identifiant a ses quatre colonnes ; le français égal au texte d'aujourd'hui), `test_serveur` (page en allemand : « Senden », « Abbrechen », « Pflichtfeld »… ; page française identique octet pour octet), `test_atelier` (« Keine Angabe » en allemand ; tri `QCollator` allemand ; calendrier `de_CH`).

- [ ] **Étapes 1 à 5** ; commit `Langues : le chrome des interfaces suit la langue`.
