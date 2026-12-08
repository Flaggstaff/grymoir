# Chantier 7, étape 8 : les gabarits et le bloc, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development. Les étapes se cochent (`- [ ]`).

**But :** le développeur fait traduire une phrase dont des morceaux sont calculés, sans dépendre de l'ordre des mots du français : `la traduction de « , en {1}. » avec le moyen de la pièce` ; le texte suivant d'un courriel devient un gabarit à traduire d'un seul tenant ; un bloc `Dans la langue de x :` rend une suite de phrases dans la langue de x.

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, § 3.2 (lignes 99-103), § 3.5 (forme compacte, ligne 175), § 3.6 (refus, ligne 184), § 4.2, § 6 (étape 7 de l'ancienne numérotation, ligne 282).

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet.
- Numéros (reste 3 dans la division par 5) : grammaire **3.163**, machine **2.103**. Renuméroter au rebase.
- `la traduction de « … »` (expression, rend un texte) : n'accepte qu'un texte écrit entre guillemets ; refus exact `« la traduction de » attend un texte écrit entre guillemets : un texte calculé ne se donne pas au traducteur.` ; `{1}`, `{2}`… sont des trous, remplis dans l'ordre par `avec a et b` (`avec a, b et c`), chaque valeur écrite comme `suivi de` l'écrirait ; un nombre de trous différent du nombre de valeurs `avec` : refus à l'analyse (`« , en {1}. » a 1 trou : 2 valeurs sont données.`). La clé du catalogue est le texte entre guillemets, trous compris. La traduction peut déplacer et répéter les trous ; une traduction qui oublie un trou, en invente un, ou en écrit un plus grand que le nombre de trous : refus à la compilation, texte exact `« , en {1}. » a 1 trou : la traduction allemande en a 2.` (adapter « en a 0 », « écrit {3} »… dans le même moule, à fixer et à écrire en dur dans les essais). Sans traduction : le français, trous remplis. Une valeur insérée n'est jamais relue (un `{1}` dans une valeur reste tel quel). Forme compacte : `_traduction « … » _avec a ; b`.
- **Langue de rendu** : `la traduction de` suit `langue_rendu` (étape 7) ; c'est une valeur sensible à la langue, comme `en toutes lettres` : le développeur la demande explicitement.
- Le texte suivant d'un courriel (§ 4.7, § 22.27) : si l'application déclare ses langues, il devient **un** gabarit : chaque `{expression}` devient `{n}` dans la clé, numéroté dans l'ordre ; la colonne `Où` de `grym textes` dit `1 = prénom du patient, 2 = …`. Sa traduction suit la langue de rendu du courriel (étape 7).
- `Dans la langue de x :` (bloc, fin par retrait comme les autres blocs ; forme compacte `_langue_de x … _fin`) : `LANGUE` à l'entrée, `LANGUE_FIN` à chaque sortie (fin, `Fermer`/sortie anticipée, échec rattrapé ou non : la remise à zéro de l'étape 7 couvre l'échec). Un bloc dans un bloc : la pile de l'étape 7. `Dans la langue de x :` ne change **jamais** la langue de session ni l'écran ouvert.
- `grym textes` liste les gabarits avec leurs trous ; `grym verifier` les compte ; l'essai de comparaison de l'étape 3 les couvre ; le volet « Traduire… » de l'atelier n'est pas concerné (les gabarits sont dans le code, pas dans un écran), sauf s'il lit déjà la liste de `textes_extraire` : alors il les montre aussi, sans rien de plus.
- Commits : `git -c user.name=Claude -c user.email=noreply@anthropic.com commit`, messages terminés par `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` et `Claude-Session: https://claude.ai/code/session_01PjRCWWsZDUZyZQBySvmWhv`.

## Points d'attention

1. Le gabarit allemand `, Zahlung: {1}.` pour `« , en {1}. » avec « espèces »` (valeur permise) : la valeur insérée est-elle traduite ? Non : une valeur insérée est écrite comme `suivi de` l'écrirait (règle de sûreté). Le développeur qui veut la valeur traduite écrit `avec la traduction de …` ou passe par l'affichage. À écrire dans la grammaire.
2. Un trou répété (`{1} … {1}`) dans une traduction : accepté.
3. Un bloc `Dans la langue de x` où x est absent ou non parlé : échec de sorte `langue` à l'entrée, rien de rendu, la langue de rendu reste celle d'avant.
4. Une échéance (`grym veiller`) qui envoie un courriel dans un bloc `Dans la langue du patient` : la langue du patient, pas celle de départ.

---

### Task 1 : `la traduction de … avec …` et le texte suivant en gabarit

**Fichiers :** `src/arbre.h`, `src/analyseur.c`, `src/imprimeur.c`, `src/compact.c`, `src/compilateur.c` (gabarit : clé, contrôle des trous de chaque traduction, émission), `src/bytecode.h/.c` (une instruction `GABARIT` : opérande = nombre de trous ; dépile la clé et les valeurs, empile le texte rendu dans `langue_rendu`), `src/vm.c`, `src/textes.c` (extraction des gabarits et du texte suivant d'un courriel, `Où` avec la légende des trous), docs (grammaire § 26, journal 3.163 ; vm 2.103).
**Essais :** `test_analyseur` (refus exacts ; aller-retour compact), `test_machine` (traduction allemande qui déplace le trou ; trou répété, point 2 ; sans traduction : le français rempli ; valeur `{1}` non relue ; point 1), script `tests/langues-catalogue` (refus à la compilation pour trou oublié, inventé, trop grand ; `grym textes` liste la clé et la légende), courriel en allemand avec texte suivant traduit (faux SMTP de `tests/`).
- [ ] **Étapes 1 à 5** ; commit `Grammaire 3.163 : les gabarits à trous, la traduction de « … » avec … (vm 2.103)`.

### Task 2 : le bloc `Dans la langue de x :`

**Fichiers :** `src/analyseur.c`, `src/imprimeur.c`, `src/compact.c`, `src/compilateur.c` (`LANGUE` / `LANGUE_FIN` de l'étape 7 autour du bloc, et sur chaque sortie anticipée), `src/vm.c` si besoin, docs (grammaire § 26, même entrée 3.163).
**Essais :** `test_analyseur`, `test_imprimeur`, `test_compact`, `test_machine` (bloc imbriqué ; sortie anticipée ; échec rattrapé dans le bloc ; écran ouvert et langue de session inchangés, point 3), `tests/` échéance qui envoie un courriel allemand (point 4).
- [ ] **Étapes 1 à 5** ; commit `Grammaire 3.163 : le bloc « Dans la langue de x : »`.
