# Chantier 7, étape 5 : les messages de la machine, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development. Les étapes se cochent (`- [ ]`).

**But :** les messages que la machine adresse à l'utilisateur final (saisie d'une zone, zones obligatoires, enregistrement refusé, fichier introuvable) s'écrivent dans la langue de session ; les erreurs de programmation qui atteignent quand même l'utilisateur restent en français, enveloppées pour qu'on sache que le texte est pour le développeur ; la **sorte** d'échec ne change jamais d'une langue à l'autre.

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, § 4.4 (les familles, le mécanisme `grym_dire`), § 6 (étape 4 de l'ancienne numérotation), § 9.

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet ; **en français, `grym_dire` et `grym_echec_dire` rendent exactement ce que rendaient `grym_formater` et `grym_echec`** (aucun essai existant ne bouge).
- Numéros (reste 3 dans la division par 5) : grammaire **3.148**, machine **2.88**. Renuméroter au rebase si GitHub a avancé.
- Mécanisme (`src/texte.c` / `texte.h`, et la table `src/messages.c` / `messages.h`, nouveaux) : `grym_dire(Langue, const char *fmt, ...)` et `grym_echec_dire(Langue, const char *sorte, const char *fmt, ...)`. Hors français : la table est cherchée **par le `fmt` français exact** ; chaque argument est d'abord formaté selon sa conversion dans le `fmt` français (`%s %d %ld %lu %c %.*s`, à vérifier par grep sur les sites avant de figer la liste), puis la traduction est remplie, où `{1}`, `{2}` désignent les arguments dans l'ordre du français ; un `{n}` peut manquer ou se répéter (les arguments d'accord, comme « e » ou « une autre », s'ignorent). Un `fmt` absent de la table : le français tel quel, **enveloppé** (voir plus bas). La sorte est posée par le même chemin que `grym_echec_poser` et ne dépend jamais de la langue.
- `grym_nom(const Machine *, const char *francais)` : le nom d'une entité ou d'un champ cité dans un message passe par `libelle_affiche` (catalogue, table livrée, français), tel quel, jamais décliné. Cette étape lève la décision de l'étape 3 : « Remplis « Name » : … » cite désormais le libellé traduit, sur **tous** ses chemins à la fois.
- Familles traduites (une par une, vérifiées dans le code ; lignes indicatives) : saisie d'une zone (`lire_reponse`, `verifier_type_champ` 3323, `hors_bornes` 6139 : nombre entier, date, heure, année, oui/non, valeur permise, bornes de caractères) ; zones obligatoires (8651, 8664, 12156) ; enregistrement (`base.c` : champ sans valeur, unicité, suppression refusée par un lien, objet déjà conservé ; `vm.c` : champ vide) ; échec d'entrée-sortie montré (`Fichier « %s » introuvable ou illisible.`, 1830 et 11911). Les messages de migration, de l'analyse, du compilateur, de `grym` et des avertissements restent en français (ils sont pour le développeur).
- Enveloppe : quand la langue de session n'est pas le français, un motif qui n'est pas passé par la table (erreur de programmation : « Division par zéro. ») s'affiche à l'utilisateur sous la forme `Fehler im Programm (Meldung für den Entwickler): Division par zéro.` (it : `Errore nel programma (messaggio per lo sviluppatore): …`, en : `Program error (message for the developer): …`) : **à l'affichage seulement** (page servie, fenêtre Qt, console) ; `le motif de l'échec` rend le motif sans enveloppe.
- `le motif de l'échec` d'un message traduit rend le texte traduit (il est fait pour être montré) ; un programme décide par la **sorte**, pas par le texte (art. 13.4).
- Table : allemand, italien, anglais avec `/* non relu par un locuteur (conception 7, § 9.7) */`.
- Commits : `git -c user.name=Claude -c user.email=noreply@anthropic.com commit`, messages terminés par les deux lignes `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` et `Claude-Session: https://claude.ai/code/session_01PjRCWWsZDUZyZQBySvmWhv`.

## Points d'attention

1. Un `Essayer … En cas d'échec de lecture :` rattrape la même saisie ratée en français et en allemand (même sorte).
2. Un argument qui contient `{1}` ou `%` (une valeur tapée par l'utilisateur) ne se remplit pas deux fois : le remplissage ne relit jamais ce qu'il a inséré.
3. Une traduction qui manque pour un `fmt` : le français s'affiche, enveloppé, jamais un texte vide.
4. Le message d'unicité cite la valeur en double telle que tapée, et le libellé du champ traduit.

---

### Task 1 : le mécanisme et la table

**Fichiers :** `src/texte.c`, `src/texte.h` (`grym_dire`, `grym_echec_dire`), `src/messages.c`, `src/messages.h` (nouveaux ; la table des familles, `fmt` français exact → de, it, en), les listes de sources (Makefile, CMakeLists.txt, apprendre/construire, README Windows), `tests/test_langues.c`, un script `tests/langues-inventaire` (ajouté à `make test`) qui échoue si un appel `grym_dire(`/`grym_echec_dire(` du code a un `fmt` absent de la table ou une ligne sans ses trois traductions, ou si un `{n}` d'une traduction dépasse le nombre d'arguments du `fmt`.
- [ ] **Étape 1 : essais qui échouent** : remplissage : `grym_dire(LANGUE_ALLEMAND, "Remplis « %s » : cette zone est obligatoire.", "Name")` = `Füllen Sie „Name“ aus: Dieses Feld ist obligatorisch.` (texte de la table, à fixer par l'implémenteur et à écrire en dur dans l'essai) ; en français : identique à `grym_formater` ; un argument `"{1}%"` inséré tel quel (point 2) ; `fmt` absent : français enveloppé (point 3) ; arguments `%ld`, `%c`, `%.*s` ; `{2}` avant `{1}` dans une traduction.
- [ ] **Étapes 2 à 5** ; commit `Langues : grym_dire et la table des messages de la machine`.

### Task 2 : les sites, l'enveloppe, `grym_nom`

**Fichiers :** `src/vm.c`, `src/base.c` (les familles de la liste ; `grym_nom`), `src/serveur.c`, `src/console.c`, `src/atelier/execution.cpp` ou `vue_ecran.cpp` (l'enveloppe à l'affichage d'un échec non traduit), docs (grammaire § 26, journal 3.148 ; vm 2.88).
**Essais :** `test_machine` (sorte identique en français et en allemand, point 1 ; motif traduit ; enveloppe absente du motif), `test_serveur` (« Remplis „Name“ » en allemand sur la page ; unicité en allemand avec la valeur tapée et le libellé traduit, point 4 ; « Division par zéro. » enveloppée en allemand, sans enveloppe en français), `test_atelier` (l'enveloppe dans la fenêtre Qt), `tests/langues-inventaire` vert.
- [ ] **Étapes 1 à 5** ; commit `Grammaire 3.148 : les messages de la machine dans la langue de session (vm 2.88)`.
