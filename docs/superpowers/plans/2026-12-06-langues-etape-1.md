# Chantier 7, étape 1 : les langues et les dates, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development (recommandée) ou superpowers:executing-plans, tâche par tâche. Les étapes se cochent (`- [ ]`).

**But :** une application déclare les langues qu'elle parle, passe d'une langue à l'autre, et écrit ses dates en toutes lettres et ses `vrai`/`faux`/`absent` dans la langue choisie, sans rien changer à un programme qui ne le déclare pas.

**Architecture :** un module neuf, `src/langues.c`, porte les tables des quatre langues (mois, jours, forme de la date en toutes lettres, mots de vérité). L'analyseur reconnaît deux phrases et une expression ; le compilateur émet deux instructions neuves (`LANGUES`, `PASSER_LANGUE`) sur le modèle de `SIGLES` ; la machine garde la langue de session dans `Machine` et la passe en paramètre aux fonctions de formatage.

**Pile technique :** C99 (`grym`, sans dépendance), essais `tests/test_machine.c` (`PROG`), `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`, scripts sh dans `tests/`. Construire avec `make CC=clang test`.

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, §§ 3.1, 3.5, 3.6, 4.1, 6 (étape 1), et § 9 (amendement du 6 décembre 2026).

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet (affichage, base, bytecode, essais). Toute la suite existante doit passer sans modification d'un seul résultat attendu.
- Numéros de cette session : reste **3** dans la division par 5 (`claude/numerotation.md`). Grammaire **3.123**, machine **2.68**, atelier **1.113** (si l'atelier est touché). Si le dépôt a avancé au moment du patch, prendre le prochain numéro de reste 3.
- Noms de langue acceptés : `français`, `allemand`, `italien`, `anglais` ; codes `fr`, `de`, `it`, `en`. Pas de romanche.
- Aucun mot réservé nouveau (art. 13.2) : tout se reconnaît par position.
- Instructions et commandes en toutes lettres, sans abréviation.
- Une sorte d'échec nouvelle : `langue`, ajoutée à `SORTES` (`src/analyseur.c` 6293) avant `autre`.
- Les mots allemands, italiens, anglais de `langues.c` portent le commentaire `/* non relu par un locuteur (conception 7, § 9.7) */`.
- Patch livré par `git format-patch`, vérifié par `git am` sur un clone frais, un seul fichier ; commande donnée : `cd ~/Downloads/grymoir && ./appliquer ~/Downloads/<fichier>.patch`.

## Points d'attention pour la relecture

1. `GRYM_LANGUE=allemand` posé pour un programme **qui ne déclare rien** : sortie identique à sans la variable (attendu : aucun effet, aucun message).
2. `GRYM_LANGUE` qui nomme une langue que l'application ne parle pas, ou une valeur bidon (`klingon`) : langue de départ, sans refus ni message (attendu : l'application démarre comme d'habitude).
3. `Passer l'application en allemand.` dans un `Essayer` dont le bloc échoue ensuite : la langue reste passée (le passage n'est pas une écriture en base ; il n'est pas défait). Essai dans la tâche 3.
4. `suivi de` d'une date ou d'un booléen après passage en allemand : **inchangé** (`21.09.2026`, `vrai`), règle de sûreté du § 4.2 ; seuls `Afficher` d'une valeur nue et `en toutes lettres` changent. Essai dans la tâche 4.
5. Le premier du mois dans chaque langue (« 1er », « 1. », « 1º », « 1 ») : essai dans la tâche 1.

---

### Tâche 1 : le noyau des langues, `src/langues.c`

**Fichiers :**
- Créer : `src/langues.h`, `src/langues.c`
- Modifier : `Makefile` (ajouter `src/langues.c` à `LEXEUR`, ligne 7, puisque `date.c` en dépend), `src/date.c` 49 (utiliser la table française), `src/vm.c` 5671 (`JOURS_SEMAINE`), 5834 et 9262 (les deux `MOIS`), `src/analyseur.c` 11962 (`JOURS_SEMAINE` de l'analyse : il lit le source français, il prend la table française)
- Essai : `tests/test_machine.c` (les sorties françaises existantes ne bougent pas) ; essais unitaires neufs dans `tests/test_langues.c` + cible `test_langues` du `Makefile`, jouée par `make test`

**Interfaces produites :**
```c
typedef enum { LANGUE_FRANCAIS = 0, LANGUE_ALLEMAND = 1, LANGUE_ITALIEN = 2, LANGUE_ANGLAIS = 3, LANGUE_AUCUNE = -1 } Langue;
Langue langue_par_nom(const char *nom);           /* « allemand » ou « de », insensible à la casse ; LANGUE_AUCUNE sinon */
const char *langue_nom(Langue l);                 /* « allemand » */
const char *langue_code(Langue l);                /* « de » */
const char *langue_mois(Langue l, int mois);      /* 1 à 12 */
const char *langue_jour(Langue l, int jour);      /* 0 = lundi … 6 = dimanche, comme jour_semaine() */
char *langue_date_en_lettres(Langue l, int jour_sem, int jour, int mois, int annee);   /* alloué, à libérer */
const char *langue_vrai(Langue l), *langue_faux(Langue l), *langue_absent(Langue l);
```

- [ ] **Étape 1 : écrire les essais qui échouent** (`tests/test_langues.c`, même harnais minimal que les autres `test_*.c`)

```c
EGAL(langue_par_nom("Allemand"), LANGUE_ALLEMAND);  EGAL(langue_par_nom("it"), LANGUE_ITALIEN);
EGAL(langue_par_nom("romanche"), LANGUE_AUCUNE);
/* 16.10.2026 est un vendredi (jour_sem 4) ; 1.10.2026 un jeudi (3) */
TEXTE(langue_date_en_lettres(LANGUE_FRANCAIS, 4, 16, 10, 2026), "vendredi 16 octobre 2026");
TEXTE(langue_date_en_lettres(LANGUE_FRANCAIS, 3, 1, 10, 2026),  "jeudi 1er octobre 2026");
TEXTE(langue_date_en_lettres(LANGUE_ALLEMAND, 4, 16, 10, 2026), "Freitag, 16. Oktober 2026");
TEXTE(langue_date_en_lettres(LANGUE_ALLEMAND, 3, 1, 10, 2026),  "Donnerstag, 1. Oktober 2026");
TEXTE(langue_date_en_lettres(LANGUE_ITALIEN, 4, 16, 10, 2026),  "venerdì 16 ottobre 2026");
TEXTE(langue_date_en_lettres(LANGUE_ITALIEN, 3, 1, 10, 2026),   "giovedì 1º ottobre 2026");
TEXTE(langue_date_en_lettres(LANGUE_ANGLAIS, 4, 16, 10, 2026),  "Friday 16 October 2026");
TEXTE(langue_date_en_lettres(LANGUE_ANGLAIS, 3, 1, 10, 2026),   "Thursday 1 October 2026");
TEXTE(langue_mois(LANGUE_ALLEMAND, 3), "März");  TEXTE(langue_jour(LANGUE_ITALIEN, 0), "lunedì");
TEXTE(langue_vrai(LANGUE_ALLEMAND), "wahr");  TEXTE(langue_faux(LANGUE_ITALIEN), "falso");
TEXTE(langue_absent(LANGUE_ANGLAIS), "absent");  TEXTE(langue_absent(LANGUE_ALLEMAND), "fehlt");
TEXTE(langue_absent(LANGUE_ITALIEN), "assente");  TEXTE(langue_vrai(LANGUE_FRANCAIS), "vrai");
```

- [ ] **Étape 2 : vérifier l'échec** : `make CC=clang test_langues` : échec à l'édition des liens (`langue_par_nom` inconnue).
- [ ] **Étape 3 : écrire `src/langues.c`**, tables statiques ; remplacer les quatre tables recopiées (date.c, vm.c ×3, analyseur.c) par `langue_mois(LANGUE_FRANCAIS, …)` / `langue_jour(LANGUE_FRANCAIS, …)` ; `en toutes lettres` (vm.c 9253) appelle `langue_date_en_lettres(LANGUE_FRANCAIS, …)` pour l'instant (la tâche 3 y met la langue de session).
- [ ] **Étape 4 : `make CC=clang test`** : tout passe, y compris `test_langues` et l'ensemble existant, sans résultat attendu modifié.
- [ ] **Étape 5 : commit** : `Langues : src/langues.c, une table des mois et des jours pour quatre langues`.

### Tâche 2 : la phrase `L'application parle …` (analyse, imprimeur, forme compacte)

**Fichiers :**
- Modifier : `src/arbre.h` (nœud `P_LANGUES`, liste de `Langue` dans le nœud, sur le modèle de `P_APPARENCE` forme 1, ligne 385), `src/analyseur.c` (reconnaissance près de `ecrans_sombres`, 9293 ; drapeau `langues_declarees` dans `Analyse` près de `sombres_declares`, 640), `src/imprimeur.c`, `src/compact.c`, et la coloration de l'atelier (`src/atelier/coloration.cpp`) et de VS Code **seulement si** elles listent déjà `Les écrans sont sombres` (même traitement).
- Essai : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`

**Interfaces produites :** `P_LANGUES`, avec `Langue langues[4]` et `int nb_langues` (ordre écrit ; la première est la langue de départ). Drapeau `int langues_declarees` dans `Analyse`, lu par la tâche 3 pour refuser `Passer l'application …` sans déclaration.

- [ ] **Étape 1 : essais qui échouent**
  - acceptés (`test_analyseur`) : `L'application parle français.` ; `L'application parle français et allemand.` ; `L'application parle anglais, français et allemand.` ; la phrase avant ou après un écran, au premier niveau.
  - refus, textes exacts :
    - `L'application parle français et roumain.` → `« L'application parle » attend des langues connues : « roumain » n'en est pas une (français, allemand, italien ou anglais).`
    - deux fois la phrase → `« L'application parle … » se dit une seule fois.`
    - `L'application parle français et français.` → `« français » est nommé deux fois.`
    - dans un bloc en retrait → `« L'application parle … » s'écrit au premier niveau.`
  - imprimeur, forme canonique : `L'application parle Anglais, français et allemand.` → `L'application parle anglais, français et allemand.`
  - forme compacte (aller-retour) : `_langues anglais français allemand`.
- [ ] **Étape 2 : vérifier l'échec** : `make CC=clang test_analyseur test_imprimeur test_compact`.
- [ ] **Étape 3 : implémenter.** La reconnaissance se fait par position (première phrase du nœud commençant par `L'application parle`), noms comparés par `langue_par_nom` ; le compilateur ne fait encore rien du nœud.
- [ ] **Étape 4 : `make CC=clang test`** : tout passe.
- [ ] **Étape 5 : commit.**

### Tâche 3 : la langue de session dans la machine

**Fichiers :**
- Modifier : `src/bytecode.h` (après `I_FICHIER_EXISTE`, ligne 217 : `I_LANGUES`, `I_PASSER_LANGUE` ; `I_DERNIER` devient `I_PASSER_LANGUE`), `src/bytecode.c` (nom, vérification de l'opérande comme `I_SIGLES` aux lignes 222, 302, 374, 553, 1236), `src/compilateur.c` (émettre `LANGUES` en tête comme `SIGLES`, 2577 ; compiler `Passer l'application …` et `la langue de l'application`), `src/analyseur.c` (phrase `Passer l'application en <langue>.`, expression `la langue de l'application`, sorte `langue` dans `SORTES`), `src/vm.c` (champs `Langue langue_session`, `Langue langues[4]`, `int nb_langues` dans `Machine` ; exécution des deux instructions près de `case I_SIGLES`, 8100 ; `GRYM_LANGUE` lu à l'exécution de `LANGUES` ; `en toutes lettres` avec `m->langue_session`), `src/grym.c` (option `--langue <nom>` de `grym servir`, qui pose `GRYM_LANGUE` pour la machine), `docs/grammaire.md` (§ nouveau « Les langues de l'application », journal 3.123), `docs/vm.md` (2.68, les deux instructions, refus par un grym plus ancien), `docs/notes-de-version.md`.
- Essai : `tests/test_machine.c` (`PROG`), `tests/test_analyseur.c`, `tests/sortes`, script neuf `tests/langues` (ajouté à la cible `test` du `Makefile`, à côté de `sh tests/ecrans-sombres`, ligne 153)

**Interfaces consommées :** tâche 1 (`Langue`, `langue_par_nom`, `langue_nom`, `langue_date_en_lettres`), tâche 2 (`P_LANGUES`, `langues_declarees`).
**Interfaces produites :** `Machine.langue_session` (`LANGUE_FRANCAIS` sans déclaration), lu par la tâche 4. `I_LANGUES` : opérande = constante texte, codes séparés par une espace (`"fr de"`). `I_PASSER_LANGUE` : dépile un texte (nom de langue).

- [ ] **Étape 1 : essais qui échouent**

```c
PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher 16.10.2026 en toutes lettres.",
     "Freitag, 16. Oktober 2026");
PROG("Afficher 16.10.2026 en toutes lettres.", "vendredi 16 octobre 2026");
PROG("L'application parle allemand et français.\nAfficher 16.10.2026 en toutes lettres.", "Freitag, 16. Oktober 2026");   /* langue de départ */
PROG("L'application parle français et allemand.\nAfficher la langue de l'application.\nPasser l'application en allemand.\nAfficher la langue de l'application.",
     "français\nallemand");
PROG("L'application parle français et allemand.\nPasser l'application en italien.",
     /* échec à l'exécution, sorte langue ; le préfixe d'erreur est celui que PROG donne déjà aux échecs non rattrapés */
     "L'application ne parle pas italien : elle parle français et allemand.");
PROG("L'application parle français et allemand.\nEssayer :\n    Passer l'application en italien.\nEn cas d'échec de langue :\n    Afficher « rattrapé ».",
     "rattrapé");
PROG("L'application parle français et allemand.\nEssayer :\n    Passer l'application en allemand.\n    Afficher 1 / 0.\nEn cas d'échec :\n    Afficher 16.10.2026 en toutes lettres.",
     "Freitag, 16. Oktober 2026");   /* point d'attention 3 : le passage n'est pas défait */
```
  Refus d'analyse (`test_analyseur`) : `Passer l'application en allemand.` sans déclaration → `« Passer l'application » demande « L'application parle … » en tête du programme.` ; `Passer l'application en klingon.` → `« klingon » n'est pas une langue connue (français, allemand, italien ou anglais).`
  Script `tests/langues` : `GRYM_LANGUE=allemand grym lancer a.grym` affiche l'allemand avec la déclaration ; **identique à sans la variable** sans déclaration (point 1) ; `GRYM_LANGUE=klingon` et `GRYM_LANGUE=italien` (non parlée) : langue de départ, aucun message (point 2) ; `grym desassembler` montre `LANGUES "fr de"` ; un programme sans la phrase n'émet aucune des deux instructions.
- [ ] **Étape 2 : vérifier l'échec** : `make CC=clang test`.
- [ ] **Étape 3 : implémenter.** Sans `LANGUES` exécuté, `langue_session` vaut `LANGUE_FRANCAIS` et rien d'autre ne change. `PASSER_LANGUE` n'est jamais défait par `restaurer_photo` (vm.c, point d'échec rattrapé) : la langue n'est pas un état de la base. La mémoire en base (`grym_reglage`) n'est **pas** de cette étape (étape 4 du § 9.6).
- [ ] **Étape 4 : `make CC=clang test`** : tout passe.
- [ ] **Étape 5 : commit** : `Grammaire 3.123 : « L'application parle … », « Passer l'application en … », la langue de l'application (vm 2.68)`.

### Tâche 4 : l'affichage des valeurs nues et la langue des pages

**Fichiers :**
- Modifier : `src/vm.c` (fonction neuve `static char *texte_a_lire(const Machine *m, const Valeur *v)` à côté de `texte_valeur`, 1908 : booléen et absent par `langue_vrai/faux/absent(m->langue_session)`, tout le reste délégué à `texte_valeur` ; l'employer **seulement** dans `Afficher` d'une valeur, pas dans `suivi de`, `{…}`, `vaut`, `devient`, clés), `src/serveur.c` (788, 823, 1650) et `src/aiguilleur.c` (741) : `lang="…"` lu de la langue de session transmise par la machine (le code de `langue_code`), `fr` sans déclaration ; `src/vm.c` 4403 et 5195 (`document_html`, export) : `lang` de la langue de session.
- Essai : `tests/test_machine.c`, `tests/test_serveur.c` (attribut `lang`), script `tests/langues`.

**Interfaces consommées :** tâche 1 (`langue_vrai`, `langue_faux`, `langue_absent`, `langue_code`), tâche 3 (`Machine.langue_session`).
**Interfaces produites :** `texte_a_lire`, que les étapes 2 et 3 du chantier étendront aux cellules et aux zones.

- [ ] **Étape 1 : essais qui échouent**

```c
PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher vrai.\nAfficher 2 > 3.", "wahr\nfalsch");
PROG("Afficher vrai.", "vrai");
/* point d'attention 4 : suivi de ne bouge pas ; attendu = la sortie actuelle de la même ligne sans les deux premières phrases */
PROG("L'application parle français et allemand.\nPasser l'application en allemand.\nAfficher « x » suivi de vrai suivi de 21.09.2026.",
     SORTIE_ACTUELLE_DE("Afficher « x » suivi de vrai suivi de 21.09.2026."));   /* l'implémenteur relève cette sortie avant de coder et l'écrit en dur */
```
  `test_serveur` : page d'un programme sans déclaration : `<html lang="fr">` ; après `Passer l'application en allemand.` : `<html lang="de">`.
- [ ] **Étape 2 : vérifier l'échec.**
- [ ] **Étape 3 : implémenter.**
- [ ] **Étape 4 : `make CC=clang test`**, puis le balayage complet (`tests/balayage`) : aucun programme existant ne change de sortie.
- [ ] **Étape 5 : commit**, puis un seul patch cumulé des quatre commits, vérifié par `git am` sur un clone frais.
