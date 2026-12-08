# Chantier 7, étape 6 : la langue de l'utilisateur connecté, plan d'implémentation

> **Pour les agents :** sous-compétence requise : superpowers:subagent-driven-development. Les étapes se cochent (`- [ ]`).

**But :** dans une application à connexion (`Les utilisateurs se connectent.`, 3.17), chaque personne retrouve sa langue : un champ `une langue` de l'utilisateur, reconnu par son nom, donne la langue de session après la connexion ; le choix de langue de l'écran écrit ce champ ; la connexion elle-même parle la langue de départ.

**Conception :** `docs/conceptions/7-plusieurs-langues.md`, § 3.3 (2), § 9.3 (« la langue suit la personne, pas le poste »).

## Contraintes globales

- Anti-but : un programme sans `L'application parle …` ne change pas d'un octet ; une application à connexion sans champ `langue` sur l'utilisateur garde le comportement de l'étape 4 (réglage `grym_reglage` ou session seule avec `--sessions`).
- Numéros (reste 3 dans la division par 5) : grammaire **3.153**, machine **2.93**. Renuméroter au rebase.
- Le champ est reconnu **par son nom**, `langue`, sur l'entité qui sert à la connexion, comme les champs de la messagerie (§ 22.27) ; son type est des valeurs permises (« français », « allemand », « italien », « anglais ») ou un texte ; sa valeur nomme une langue par son nom français ou son code (`langue_par_nom`).
- Après `CONNEXION` réussie : langue de session = celle de l'utilisateur si l'application la parle ; sinon (absente, inconnue, non parlée) la langue de départ, **sans refuser la connexion**. `GRYM_LANGUE` reste prioritaire pour un essai.
- Le choix de langue (`un choix de langue`, `Passer l'application en …`) d'un utilisateur connecté dont l'entité a le champ `langue` **écrit ce champ**, hors de la transaction du programme comme le réglage de l'étape 4. Valeur écrite : pour un champ texte, le nom français de la langue (« allemand ») ; pour un champ à valeurs permises, celle qui nomme la langue (par son nom ou son code) ; si aucune ne la nomme, le choix vaut pour la session seulement; il n'écrit plus `grym_reglage`.
- La connexion (« Nom d'utilisateur ? », « Premier compte : ton nom d'utilisateur ? », « Mot de passe ? », « Nom ou mot de passe faux. », « Cinq essais sans connexion : le programme s'arrête. », « Au moins huit caractères. ») et les pages « Accès refusé » du serveur parlent la **langue de départ** (on ne connaît pas encore l'utilisateur) ; elles passent par `grym_dire` / le chrome, donc se traduisent si la langue de départ n'est pas le français.
- Déconnexion puis connexion d'un autre utilisateur dans la même session : la langue du second.
- Commits : `git -c user.name=Claude -c user.email=noreply@anthropic.com commit`, messages terminés par les deux lignes `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` et `Claude-Session: https://claude.ai/code/session_01PjRCWWsZDUZyZQBySvmWhv`.

## Points d'attention

1. Deux utilisateurs connectés en même temps à `grym servir --sessions` (deux processus), l'un allemand, l'autre italien : chacun voit sa langue, aucun ne change celle de l'autre.
2. Un utilisateur dont la langue n'est plus parlée par l'application : langue de départ, connexion acceptée.
3. Le choix de langue d'un utilisateur dont le champ est à valeurs permises sans « italien » : session seulement, aucune écriture refusée qui casserait l'événement.
4. La langue de l'utilisateur se lit **après** le mot de passe vérifié, jamais avant.

---

### Task 1 : la langue de la personne

**Fichiers :** `src/vm.c` (reconnaissance du champ ; `CONNEXION` ; le choix de langue écrit le champ de l'utilisateur ; questions de connexion par `grym_dire` dans la langue de départ), `src/messages.c` (les phrases de connexion), `src/serveur.c` (pages de connexion et « Accès refusé » par le chrome dans la langue de départ), `src/chrome.c`, docs (grammaire § 26 et § 16.20 ou 3.17 selon l'endroit qui décrit les utilisateurs, journal 3.153 ; vm 2.93).
**Essais :** `tests/connexion` étendu (deux utilisateurs, deux langues, une même session : déconnexion, connexion de l'autre ; points 1 à 4), `test_machine`, `test_serveur`, inventaire.

- [ ] **Étape 1 : essais qui échouent** (dont : sans champ `langue`, comportement de l'étape 4 inchangé ; sans déclaration, sorties et bytecode identiques) ; **Étapes 2 à 5** ; commit `Grammaire 3.153 : la langue de l'utilisateur connecté (vm 2.93)`.
