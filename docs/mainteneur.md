# GrymoiR : manuel du mainteneur

Version 1.20, révisée le 1er décembre 2026 (rédigée le 24 septembre 2026).
Référence : Charte de GrymoiR v1.38, art. 14 ; grammaire 1.38 ; `docs/vm.md` 1.33.
Toute modification passe par une révision numérotée. Ce manuel se révise à chaque changement d'architecture : un fichier qui naît, disparaît ou change de rôle.

Il s'adresse à qui veut faire évoluer le langage seul, sans aide extérieure. Il suppose qu'on sait lire du C sans en être spécialiste. Le code est écrit en français, dans le vocabulaire de la grammaire : une fonction `utiliser()` traite la phrase `Utiliser`, un nœud `P_EFFACER` représente `Effacer l'écran.`.

---

## 1. Le trajet d'un programme

Un fichier `.grym` traverse sept étapes. Chacune a son fichier, et chacune ne connaît que la précédente.

```
texte ──► lexeur ──► analyseur ──► arbre ──► compilateur ──► bytecode ──► machine
          (jetons)   (phrases,     (nœuds)   (instructions)   (.grymb)     (exécution,
                      noms, accords)                                        base SQLite)
                         ▲                │
                         │                ├──► imprimeur (forme canonique, forme compacte)
          forme compacte ┘                └──► suites attendues (aide à la saisie)
```

| Étape | Fichiers | Rôle |
|---|---|---|
| Lecture | `src/lexeur.c`, `lexeur.h` | Découpe le texte en jetons : mots, nombres, textes, dates, opérateurs, remarques. Normalise en NFC, reconnaît les apostrophes et les guillemets (grammaire, § 1). |
| Forme compacte | `src/compact.c` | Réécrit chaque instruction compacte (`_si x > 3 _alors`) en jetons de phrase littéraire. Tout ce qui suit ne voit donc que la forme littéraire (grammaire, § 11.4). |
| Analyse | `src/analyseur.c`, `analyseur.h` | Le cœur du langage, environ 5 100 lignes. Lit les phrases, résout les noms (plus longue correspondance, § 2.2), vérifie `vaut` et `devient`, le genre et les accords, la pureté des calculs, le typage des entités à l'analyse. Calcule aussi les suites attendues (§ 8). |
| Arbre | `src/arbre.c`, `arbre.h` | Les nœuds : `N_…` pour les valeurs, `P_…` pour les phrases. `arbre.h` documente les champs de chaque sorte de nœud. |
| Impression | `src/imprimeur.c` | Réécrit un arbre en forme littéraire canonique ou en forme compacte (`grym formater`, `grym traduire`, grammaire § 12). |
| Compilation | `src/compilateur.c` | Transforme l'arbre en instructions de machine à pile, un bloc par formule. |
| Textes à traduire | `src/textes.c`, `textes.h` | Les textes que la machine cherche dans le catalogue des traductions (`grym textes`, les avertissements de `grym verifier`, grammaire § 26.1). Les deux prédicats qui décident ce qui se traduit servent aussi au compilateur ; `tests/test_machine.c` compare la liste à la machine. |
| Bytecode | `src/bytecode.c`, `bytecode.h` | Les instructions (`CodeInstruction`), leur vérification avant exécution, le format du fichier `.grymb` et le désassemblage. |
| Machine | `src/vm.c`, `vm.h`, `vm_interne.h` | Exécute le bytecode : pile, cadres d'appel, objets, ramasse-miettes, journal d'annulation. |
| Base | `src/base.c`, `base.h` | Tout ce qui parle à SQLite : tables des entités, recherches, migrations, corbeille. |
| Affichage | `src/interface.h`, `console.c`, `serveur.c` | L'interface entre la machine et l'utilisateur (questions, formulaires, images). La console, le navigateur (`grym servir`) et l'atelier l'implémentent chacun. |

Autour : `decimal.c` (nombres décimaux exacts), `date.c` (calendrier), `texte.c` (chaînes et allocation), `chemins.c` (fichiers utilisés, § 21), `natif.c` (le chargement des fonctions C par le système, § 21.10 ; leur contrat est `grym_natif.h`, promis par la charte, art. 13), `grym.c` (les commandes), `lsp.c` et `json.c` (aide à la saisie pour les éditeurs), `src/atelier/` (l'atelier en C++ et Qt).

## 2. Construire et essayer

Au quotidien, deux scripts suffisent, depuis le dossier du dépôt :

```
./atelier                        # construit le cœur et l'atelier, ferme l'atelier ouvert, lance le nouveau
./atelier exemples               # idem, sur un projet (un dossier) ou un fichier
./appliquer ~/Downloads/x.patch  # applique un patch, construit, fait tourner tous les essais, publie (git push), relance
./appliquer a.patch b.patch      # plusieurs, dans l'ordre : une seule construction, un seul essai, l'atelier une fois
```

`outils/banc-de-mesure [N]` mesure quatre programmes de `outils/banc/` (boucle décimale, appels récursifs, tri de textes,
base) contre leur équivalent Python 3 : médiane de N exécutions. Il ne vérifie rien et ne bloque rien ; il sert à voir
un ordre de grandeur, et à retrouver ce qu'un changement a coûté. Il a montré, le 7 novembre 2026, que les gains d'une
liste la recopiaient à chaque tour (`tests/listes-sur-place`).

`outils/essais-par-mutation [secondes] [graine]` abîme au hasard les programmes du dépôt (exemples, balayage, projets,
guide) et les fait lire par `grym formater`, `grym exemples` et `grym verifier` (qui fait aussi travailler le compilateur),
qui analysent sans exécuter : jamais `lancer`, un programme
abîmé pourrait écrire, envoyer ou lancer quelque chose. Un refus est normal ; un abandon, un plantage ou une analyse qui
dépasse dix secondes est un défaut, gardé dans `mutations/` puis réduit au plus petit programme qui le reproduit. Avec
`GRYM=` vers un `grym` construit avec `-fsanitize=address`, il voit aussi les erreurs de mémoire silencieuses. Lancé à la main, il ne bloque
rien ; l'intégration continue le joue 90 secondes après les essais sous sanitizers, avec `GRYM_MUTATIONS_STRICTES=1` :
une trouvaille y fait échouer le passage et s'affiche en entier (28 novembre 2026). Il a trouvé, le 10 novembre 2026, la double libération des parties (une partie qui s'utilise elle-même après un
premier usage), qui faisait tomber `grym`, `grym lsp` et l'éditeur de l'atelier ; AddressSanitizer a trouvé ensuite, sur
la correction, des parties imbriquées qui lisaient des jetons déjà libérés.

`outils/essais-du-serveur [secondes] [graine] [programme]` fait de même pour `grym servir` : il obtient un jeton valide,
puis envoie au hasard des formulaires abîmés (urlencoded, multipart, bornes et longueurs fausses, octets quelconques) à
`/evenement`, `/reponse` et aux autres adresses, avec l'hôte et l'origine attendus, sans quoi le serveur refuse tout dès
la première ligne. Un serveur qui s'arrête est un défaut, sa requête gardée. Le 10 novembre 2026, sous AddressSanitizer
et UndefinedBehaviorSanitizer : 608 000 requêtes, aucun arrêt, aucun signalement. La forme compacte et les programmes
compilés (`.grymb`, `grym desassembler` puis `grym lancer`) ont reçu le même jour 8 243 fichiers abîmés : rien non plus.

Le guide « Premiers pas » (`docs/guide.md`) est vérifié comme le code : `test_guide` exécute le programme de chaque chapitre (`docs/guide/chapitre-NN.grym`), exige qu'il soit en forme canonique, que chaque bloc ```` ```grymoir ```` du chapitre en soit un extrait et que chaque bloc ```` ```sortie ```` apparaisse dans ce qu'il affiche, dans l'ordre. Un chapitre en plusieurs fichiers vit dans un dossier (`docs/guide/chapitre-12/association.grym` et les fichiers qu'il utilise) ; ses extraits peuvent venir de n'importe lequel. `test_guide` ne fait que compiler un programme à écrans, que la console n'ouvre pas : les chapitres 11 et 12 s'exécutent vraiment dans `test_atelier`, qui clique à la place du lecteur. Un changement du langage qui casse un exemple du guide casse donc les essais : corrigez le programme du chapitre, puis le texte.

L'icône de l'atelier : sa source est `outils/icone/grymoir-atelier.svg` ; après l'avoir modifiée, `outils/icone/fabriquer` (Python, avec `pip install cairosvg pillow`) refait `GrymoiR.icns` (macOS) et `grymoir-atelier.png` (fenêtre, sous Linux et Windows), tous deux versionnés.

Pour installer GrymoiR sur un Mac comme un logiciel ordinaire : `./paquet-mac` fabrique `GrymoiR.dmg` (atelier, bibliothèques Qt par `macdeployqt`, outil `grym`, exemple « Amis du Tilleul »). Au premier lancement sans projet retenu, l'atelier recopie l'exemple dans `Documents/GrymoiR` (jamais d'écrasement) et l'ouvre ; à tout moment, Fichier > Ouvrir l'exemple « Amis du Tilleul » fait de même, même si un projet est déjà retenu ; ses données se créent au premier « Lancer ». Signature ad hoc seulement : l'application tourne sur le Mac qui l'a construite ; la distribuer sans avertissement de macOS demande une signature et une notarisation Apple.

Pour publier une version (les trois paquets et leurs empreintes dans une publication GitHub) : `git tag v3.4.0 && git push origin v3.4.0` (`.github/workflows/publication.yml`). **Republier sous le même numéro**, quand les liens du site doivent tenir : `git tag -f v3.3.0 && git push -f origin v3.3.0` ; les fichiers de la publication sont remplacés (mêmes noms), les empreintes changent, et `docs/notes-de-version.md` le dit sous le titre de la version (« Republiée le … »). `VERSION` de `src/grym.c` ne bouge pas.

Pour Windows : `./paquet-windows`, dans MSYS2 (UCRT64), fabrique `paquet/GrymoiR-installation.exe` avec Inno Setup ; GitHub le fait à chaque changement du code (Actions > installateur-windows > Artifacts). L'installation se fait pour l'utilisateur seul, sans droits d'administrateur, dans `%LOCALAPPDATA%\Programs\GrymoiR` : `bin\grym-atelier.exe` et ses bibliothèques, `bin\grym.exe`, et deux exemples dans `Resources\Exemples` (« Amis du Tilleul », « Gestion de projet »), là où l'atelier les cherche. La désinstallation ne touche pas `Documents\GrymoiR`. Sous Windows, `fopen` lit un chemin dans le codage du système, pas en UTF-8 : un chemin accentué (`C:\Users\Noé\données.grym`) ne s'ouvrirait pas. Le cœur n'appelle donc jamais `fopen` ni `remove` directement, mais `grym_fopen` et `grym_supprimer` (`src/chemins.c`), qui passent par l'API « large » de Windows (`_wfopen`) ; c'est une règle pour tout code nouveau. Chaque exécutable porte aussi un manifeste (`outils/windows/grymoir.manifest`) qui met le processus en UTF-8, pour les arguments de la ligne de commande. Le script vérifie le tout en lançant un programme, un fichier utilisé et une base dans un dossier « Essai à Noé ». Constaté le 10 octobre 2026 : l'essai « Gestion de projet » échouait sous Windows (« « données » introuvable ») ; sous Wine, l'ancien code échoue et le nouveau passe, dans le même environnement. Windows 10 1903 au moins. Pas de signature : au premier lancement, Windows SmartScreen avertit (« Informations complémentaires », puis « Exécuter quand même »).

Les applications des projets de `projets/` : GitHub les fabrique pour les trois systèmes (Actions > applications) ; à la main, sur un des trois systèmes : `outils/fabriquer-ci "projets/Amis du Tilleul" sortie`. « Amis du Tilleul » y est une copie du chapitre 12 du guide (`docs/guide/chapitre-12`) : changer l'un demande de changer l'autre.

`./appliquer` ne publie rien si un patch ne s'applique pas, ni si la construction ou un essai échoue : les patchs de cette fois sont alors retirés, et le dépôt reste tel qu'il était. Depuis le 27 octobre 2026 : un patch déjà appliqué est reconnu par son sujet (décodé par `git mailinfo` : celui du fichier est encodé dès qu'il porte un accent) et passé ; des commits restés ici après un envoi refusé partent avec les suivants, et un envoi refusé le dit, avec la commande à relancer (`git push`) ; le script tourne depuis une copie de lui-même, pour qu'un patch qui le modifie ne le réécrive pas pendant qu'il s'exécute. Sous macOS, `./atelier` ferme d'abord l'atelier ouvert (qui demande d'enregistrer ce qui ne l'est pas) : sans cela, `open` remettrait l'ancienne version au premier plan au lieu de lancer la nouvelle.

Le détail, pour qui veut faire à la main :

```
make                 # grym, les outils de mise au point, les programmes d'essai
make test            # tous les essais du cœur ; chaque programme affiche « n/n tests réussis »
cmake -B construction && cmake --build construction    # l'atelier (Qt 6)
ctest --test-dir construction                           # ses essais, sans fenêtre
```

Sous sanitizers, qui détectent les fuites de mémoire et les comportements indéfinis du C :

```
make clean && make test CFLAGS="-std=c99 -Wall -Wextra -pedantic -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all"
```

L'intégration continue (`.github/workflows/tests.yml`) fait tout cela à chaque `git push`, sous Linux, macOS et Windows. Un job rouge n'est jamais à ignorer.

## 3. Voir ce que le compilateur comprend

Quatre outils montrent chaque étape. On s'en sert avant d'écrire la moindre ligne de C, pour savoir où se situe un problème.

```
./grym-lexeur essai.grym         # les jetons :      1:1  MOT  le
./grym-arbre essai.grym          # l'arbre :         (créer [x] (+ 1 2))
./grym-suites essai.grym         # ce qui peut suivre la fin du fichier (§ 8)
./grym desassembler essai.grym   # les instructions : 0006  ADDITION
```

Si `grym-lexeur` découpe mal, le problème est dans `lexeur.c`. S'il découpe bien et que `grym-arbre` se trompe, il est dans `analyseur.c`. Si l'arbre est juste et que l'exécution se trompe, il est dans `compilateur.c` ou `vm.c` : `grym desassembler` tranche.

## 4. La recette : ajouter une phrase

Exemple déroulé : `Effacer l'écran.` (grammaire, § 4.3), une phrase simple qui ajoute aussi une instruction à la machine. Pour la voir en entier : `git log -S "P_EFFACER"`, puis `git show` sur le commit trouvé.

Un exemple plus riche, qui touche aussi les fichiers, les chemins et les messages : la phrase `Utiliser` (grammaire, § 21), dans le commit « Fichiers utilisés : Utiliser « données ». ».

### 4.1 D'abord la grammaire, jamais le code

La charte l'exige (art. 4) : une construction se conçoit d'abord en français courant. Avant toute ligne de C, on écrit dans `docs/grammaire.md` :

- la phrase, avec des exemples ;
- ses règles : où elle se place, ce qu'elle accepte, ce qu'elle refuse ;
- les messages d'erreur, mot pour mot ;
- sa forme compacte ;
- une ligne au journal des révisions, avec un numéro de version nouveau.

Un mot qui devient réservé, ou qui commence désormais une construction, casse les programmes qui l'utilisaient comme nom. La charte (art. 13.2) exige alors de l'inscrire au journal de la grammaire.

### 4.2 Le nœud : `src/arbre.h` et `src/arbre.c`

Ajouter une sorte de nœud à l'énumération `TypeNoeud`, avec un commentaire qui dit ce que portent ses champs :

```c
P_EFFACER,       /* « Effacer l'écran. » (§ 4.3) */
```

Puis sa description dans `decrire()` (`arbre.c`), qui sert à `grym-arbre` et aux essais :

```c
case P_EFFACER:
    chaine_ajouter(c, "(effacer-écran)");
    return;
```

### 4.3 L'analyse : `src/analyseur.c`

La fonction `phrase()` reconnaît chaque phrase par son premier mot. On y ajoute un cas :

```c
if (est_mot(t, "effacer") && voir(a, 1)->type == J_ELISION && est_mot(voir(a, 2), "écran")) {
    if (a->formule == 1)   /* un calcul ne produit aucun effet (§ 9.4) */
        return erreur(a, t, grym_dupliquer("Un calcul n'affiche rien : …"));
    a->i += 3;
    Noeud *n = noeud_creer(P_EFFACER, t->ligne, t->colonne, t->debut);
    if (!fin_phrase(a, 0)) { noeud_liberer(n); return NULL; }
    n->fin = fin_jeton(&a->j[a->i - 1]);
    return n;
}
```

Les outils de l'analyse :

- `cour(a)` est le jeton courant, `voir(a, k)` le k-ième suivant, `avancer(a)` passe au suivant ;
- `est_mot(t, "…")` compare un mot, sans tenir compte de la casse ;
- `erreur(a, jeton, message)` enregistre la première erreur, à la position du jeton, et renvoie `NULL` ;
- `fin_phrase()` exige le point final ;
- `valeur(a)` et `expression(a)` lisent une valeur ou un calcul.

L'analyse d'un fichier (`analyser`, `analyser_compact`) peut lire le programme jusqu'à trois fois (grammaire 3.35) : la première relève des indices de types (`noter_indice`), la suivante les applique (`indice`). Seuls les avertissements en dépendent ; une phrase nouvelle ne doit donc rien décider d'autre à partir de `type_deduit` ou des indices, sinon les lectures ne feraient plus le même programme. L'état propre à une lecture vit dans `Analyse` (remis à zéro à chaque lecture), jamais dans une variable globale.

Si le premier mot commence désormais une construction, l'ajouter à `mot_de_construction()` : il ne pourra plus commencer le nom d'une action. Pour qu'il soit proposé par l'aide à la saisie, l'ajouter aussi aux propositions de `suites_valides_fichier()` (le bloc `if (m & A_DEBUT)`).

### 4.4 L'impression : `src/imprimeur.c`

Chaque sorte de phrase s'imprime dans les deux formes. La variable `c` vaut vrai pour la forme compacte :

```c
case P_EFFACER:
    aj(im, c ? "_effacer\n" : "Effacer l'écran.\n");
    return;
```

Oublier cette étape casse `grym formater` et `grym traduire` : l'essai d'aller-retour le signalera.

### 4.5 La forme compacte : `src/compact.c`

La fonction de réécriture traite chaque mot-clé à souligné, et émet les jetons de la phrase littéraire équivalente :

```c
} else if (!strcmp(c, "effacer")) {   /* _effacer → Effacer l'écran. */
    if (d + 1 != f) { echouer(r, t, grym_dupliquer("« _effacer » s'écrit seul.")); return; }
    mot(r, "effacer", t);
    emettre(r, J_ELISION, "l", t, 1);
    mot(r, "écran", t);
    point(r, f);
```

### 4.6 La compilation : `src/compilateur.c`

La fonction `phrase()` du compilateur traduit chaque nœud en instructions :

```c
case P_EFFACER:
    emettre(c, I_EFFACER, 0, ph->ligne, ph->colonne);
    return;
```

Une phrase qui ne fait que déclarer (une classe, une remarque) n'émet rien.

### 4.7 L'instruction : `src/bytecode.h`, `src/bytecode.c`, `src/vm.c`

Seulement si la phrase demande à la machine un geste nouveau. Quatre endroits :

1. `bytecode.h` : ajouter `I_EFFACER` **à la fin** de `CodeInstruction`. Les numéros existants ne changent jamais : les anciens fichiers `.grymb` doivent rester lisibles.
2. `bytecode.c`, `instruction_nom()` : son nom en toutes lettres, pour le désassemblage (`"EFFACER"`).
3. `bytecode.c`, la vérification avant exécution : combien de valeurs l'instruction prend sur la pile (`besoin`) et combien elle en laisse (`effet`). Une erreur ici fait refuser des programmes justes, ou accepter des fichiers dangereux.
4. `vm.c`, la grande boucle de `machine_executer()` : ce que fait l'instruction.

```c
case I_EFFACER:
    m->iface.effacer(m->iface.contexte, sortie);
    break;
```

Puis augmenter `VERSION_FORMAT` dans `bytecode.c`, et décrire le changement dans `docs/vm.md` (§ 3 pour la table des instructions, § 11 pour le format, plus une ligne au journal).

### 4.8 Les essais : `tests/`

| Fichier | Ce qu'il éprouve | Forme d'un essai |
|---|---|---|
| `test_lexeur.c` | les jetons | voir le fichier |
| `test_analyseur.c` | l'arbre, les erreurs d'analyse, les suites | `V(source, "(effacer-écran)")`, `VS(source, "Le \| La …")` |
| `test_machine.c` | l'exécution, de bout en bout | `PROG(source, "sortie attendue")` ; `"ERREUR l:c message"` ; un attendu qui commence par `~` est un fragment |
| `test_imprimeur.c` | la forme canonique | `LITT(source, attendu)`, `COMP(source, attendu)`, `FIXE(source)` |
| `test_compact.c` | la forme compacte, l'aller-retour | voir le fichier |
| `test_base.c` | la base SQLite | voir le fichier |
| `test_lsp.c` | l'aide à la saisie des éditeurs | messages JSON échangés |
| `test_serveur.c` | le navigateur | pages HTML produites |
| `test_echeances.c` | le calendrier des échéances (`src/echeances.c`, grammaire § 23.5) : dernière et prochaine occurrence, en heure murale puis sous `TZ=Europe/Zurich` aux changements d'heure (sauté, et dit, si la zone manque ou sous Windows) ; une propriété sur des milliers d'instants tirés à graine fixe | `murale(ligne, échéance, moment, "dernière", "prochaine")`, `systeme(…)` |
| `test_mime.c` | le décodage des courriels reçus (`src/mime.c`, grammaire § 25.3) : en-têtes encodés, jeux de caractères, multipart, pièces jointes, date | voir le fichier |
| `test_atelier.cpp` | l'atelier | fenêtres sans écran |
| `test_releve.cpp` | le client IMAP de la relève (`src/atelier/releve.cpp`), lancé par `tests/releve` contre `tests/faux_imap.py` | voir le fichier |

Pour une phrase nouvelle, au minimum : un essai d'arbre, un essai d'exécution, un essai de chaque message d'erreur, un essai d'impression dans les deux formes. Un essai qui échoue affiche sa ligne dans le fichier de test, la source, l'attendu et l'obtenu :

```
ÉCHEC (test ligne 383)
  source  : Pour utiliser un x : …
  attendu : ERREUR 1:6 « utiliser » commence une construction …
  obtenu  : …
```

### 4.9 Les éditeurs

- Coloration : `editeurs/vscode/syntaxes/grymoir.tmLanguage.json` (VS Code) et `src/atelier/coloration.cpp` (l'atelier), qui partagent la même liste de mots.
- L'aide de l'atelier se met à jour seule : elle embarque `docs/grammaire.md` à la construction.

### 4.10 La liste de contrôle

Pour chaque phrase nouvelle, cocher :

1. `docs/grammaire.md` : section, messages, forme compacte, journal.
2. `arbre.h` et `arbre.c` : le nœud et sa description.
3. `analyseur.c` : `phrase()`, et si besoin `mot_de_construction()` et les suites attendues.
4. `imprimeur.c` : les deux formes.
5. `compact.c` : la réécriture du mot-clé à souligné.
6. `compilateur.c` : les instructions émises.
7. Si instruction nouvelle : `bytecode.h`, `bytecode.c` (nom, vérification, `VERSION_FORMAT`), `vm.c`, `docs/vm.md`.
8. Les essais, dont chaque message d'erreur.
   Un échec à l'exécution qu'un programme peut rattraper s'écrit avec sa sorte : `grym_echec("lecture", "« %s » n'est pas …", t)`, ou `grym_echec(ABSENCE(v.type), …)` s'il nomme une valeur qui peut être absente (grammaire, § 18.2). Sans sorte, il est `autre`. `tests/sortes` refuse une sorte qui n'est pas promise.
9. La coloration des deux éditeurs.
10. `make test`, les sanitizers, `ctest`, puis la charte si un jalon change.

## 5. Les règles qu'on ne transgresse pas

Elles viennent de la charte. Chacune a une raison, qu'un changement pressé oublie facilement.

- **Aucune donnée perdue en silence** (principe 1). Une exécution qui échoue n'écrit rien : le journal d'annulation (`vm.c`) et la transaction SQLite (`base.c`) y veillent. Toute écriture nouvelle passe par eux.
- **Même texte, même programme** (art. 4). Aucune heuristique, aucun hasard dans l'analyse.
- **Les deux formes produisent le même arbre** (art. 4). Tout ce qui s'écrit en forme littéraire s'écrit en forme compacte, et l'aller-retour ne perd rien.
- **Aucune erreur avalée** (art. 8). Chaque refus a son message, en français, à sa position.
- **Compatibilité** (art. 13). Un programme accepté hier l'est demain ; une base créée hier s'ouvre demain.

## 6. Ce qui ne demande pas de C

Certaines évolutions ne touchent que les documents ou des listes de mots :

- corriger ou préciser un message d'erreur : chercher son texte dans `src/` avec `grep`, le modifier, puis l'essai qui l'attend. Depuis la grammaire 3.24, reformuler un motif ne change jamais sa sorte : elle ne se lit plus dans ses mots ;
- corriger la grammaire, l'aide ou ce manuel : du texte seulement.

Le reste du vocabulaire (mots de construction, synonymes) est encore dans le code C. Le déplacer dans des tables de données est prévu (`docs/atelier.md`, § 6.6).

---

## Journal des révisions

| Version | Date | Changement |
|---------|------|------------|
| 1.0 | 2026-09-24 | Manuel initial : trajet d'un programme, construction et essais, outils de mise au point, recette d'une phrase nouvelle (`Effacer l'écran.`), liste de contrôle, règles de la charte |
| 1.1 | 2026-09-26 | § 2 : `./atelier` et `./appliquer` |
| 1.2 | 2026-09-27 | § 2 : le guide et `test_guide` |
| 1.3 | 2026-09-28 | § 2 : chapitres en plusieurs fichiers ; programmes à écrans du guide vérifiés par `test_atelier` |
| 1.4 | 2026-09-28 | § 2 : `./paquet-mac`, l'installateur macOS |
| 1.5 | 2026-09-28 | § 2 : `projets/`, `outils/fabriquer-ci`, les applications fabriquées par GitHub |
| 1.6 | 2026-09-29 | § 2 : l'icône de l'atelier et `outils/icone/fabriquer` |
| 1.7 | 2026-10-10 | § 2 : `./paquet-windows`, l'installateur Windows (Inno Setup), et le manifeste UTF-8 des exécutables |
| 1.8 | 2026-10-10 | § 2 : `grym_fopen` et `grym_supprimer`, les chemins UTF-8 sous Windows ; le manifeste sur tous les exécutables, essais compris |
| 1.9 | 2026-10-27 | § 2 : `./appliquer` à plusieurs patchs ; le patch déjà appliqué reconnu ; l'envoi refusé dit quoi relancer ; le script tourne depuis une copie |
| 1.10 | 2026-11-07 | § 1 : `natif.c` et `grym_natif.h`, les fonctions C (grammaire 3.14) |
| 1.11 | 2026-11-07 | § 2 : `outils/banc-de-mesure` |
| 1.12 | 2026-11-10 | § 2 : `outils/essais-par-mutation` |
| 1.13 | 2026-11-10 | § 2 : `outils/essais-du-serveur` |
| 1.14 | 2026-11-12 | § 4.10 et § 6 : la sorte d'un échec se pose avec son motif (`grym_echec`, grammaire 3.24) ; `tests/sortes` |
| 1.15 | 2026-11-15 | § 4.3 : l'analyse lit jusqu'à trois fois ; seuls les avertissements dépendent des types déduits (grammaire 3.35) |
| 1.16 | 2026-11-18 | § 2 : publier une version ; la republier sous le même numéro |
| 1.17 | 2026-11-28 | § des outils d'essai : `grym verifier` ; les essais par mutation dans l'intégration continue (`GRYM_MUTATIONS_STRICTES`) |
| 1.18 | 2026-12-01 | SQLite se compile avec `SQLITE_ENABLE_SESSION` et `SQLITE_ENABLE_PREUPDATE_HOOK` (Makefile, CMakeLists.txt, README) : l'annulation d'un geste (grammaire 3.67) s'appuie sur son relevé des changements. `vendor/sqlite/sqlite3.o` dépend désormais du Makefile : un réglage qui change refait l'objet. `vendor/sqlite/PROVENANCE.md` ne cite pas encore ces deux réglages. La page pour apprendre (`apprendre/construire`) garde SQLite sans eux : `src/base.c` s'en passe sous WebAssembly. Essais : `tests/annulation` |
| 1.19 | 2026-12-01 | `src/video.c` (grammaire 3.68) entre dans le cœur : Makefile, CMakeLists.txt, `apprendre/construire`. Il va au-delà de 2 Go dans un fichier par `fseeko` (macOS, Linux) et `_fseeki64` (Windows) ; la variante Windows n'a été ni compilée ni jouée avant la publication, l'intégration continue le dira. Les vidéos des essais (`tests/videos/`, 20 Ko en tout) sont des fichiers binaires : `tests/videos/LISEZMOI.md` donne la commande ffmpeg de chacun |
| 1.20 | 2026-12-01 | `docs/clap-2.md` : le format « .clap » version 2. `projets/Montage` (un programme de console pour l'instant) le produit à partir de la version 1 ; `tests/clap-conversion` l'éprouve, `tests/clap/` porte l'exemple et le résultat attendu. Aucun changement du langage ni du cœur |
| 1.21 | 2026-12-02 | `projets/Montage` devient une application GrymoiR (`Montage.grym`, `règles.grym`, `scenarios.grym`) ; son convertisseur de console devient `convertir.grym`. `tests/montage` joue ses scénarios ; `tests/montage-reference.js` (Node) rejoue les mêmes montages avec le code de Le Clap, lu dans son fichier à l'exécution, si `GRYM_LE_CLAP` le désigne. Aucun changement du langage ni du cœur |
| 1.22 | 2026-12-02 | `projets/Montage/import.grym` : l'import d'un `.clap` dans les entités de l'application ; `tests/montage` éprouve ses refus sur des fichiers fabriqués à la volée, et copie `tests/clap/` pour que les scénarios lisent les exemples par `../../tests/clap/`. Dans `clap.grym`, trois calculs prennent le suffixe de leurs voisins (`la retouche convertie`, `le placement converti`, `l'incrustation convertie`), leur nom étant devenu celui d'un champ. Aucun changement du langage ni du cœur |
| 1.23 | 2026-12-02 | `projets/Montage/export.grym` : l'export d'un `.clap` version 2 depuis les entités, et le bouton « Exporter » de l'écran du montage. `tests/montage` l'éprouve dans son dossier temporaire (un scénario écrit vraiment le fichier) et relit le fichier écrit. Aucun changement du langage ni du cœur |
| 1.24 | 2026-12-02 | Grammaire 3.70 : `x en table`, `x en liste` (`src/vm.c`, `json_en_valeur`) ; essais dans `tests/test_machine.c`. `projets/Montage` s'en sert : un « surplus » par objet garde ses propriétés inconnues, et l'export réécrit les groupes du rendu tels qu'ils sont entrés ; `tests/montage` le vérifie sur un `.clap` fabriqué (« rien ne se perd »). |
| 1.25 | 2026-12-02 | `projets/Montage` : couper, dupliquer, enlever un plan, détacher le son (`règles.grym`, quatre boutons dans `Montage.grym`), 8 scénarios de plus. `tests/montage-reference.js` lit aussi `couper()`, `supprimer()`, `dupliquer()` et `detacherSon()` de Le Clap (cette dernière est `async` : la lecture garde le mot) et les joue avec une sélection et une tête de lecture fabriquées. |
| 1.26 | 2026-12-02 | `projets/Montage` : le fondu enchaîné, le fondu au noir, les repères (`règles.grym`, cinq boutons dans `Montage.grym`), 4 scénarios de plus. `tests/montage-reference.js` lit aussi `fonduEnchaine()`, `fonduNoir()` et trois commandes du menu de Le Clap, écrites chacune sur une ligne de l'objet `CMD` (`commandeMenu`) ; le carton du banc reçoit les fondus à 0 que Le Clap lui donne à sa création. |
| 1.27 | 2026-12-02 | `projets/Montage` : la médiathèque (l'écran, `Retirer`, un son ajouté au montage sur la piste Musique, l'image animée), 3 scénarios de plus ; `tests/montage` éprouve le refus d'un son par `Poser` sur V2 au lieu de `Ajouter au montage`, qui accepte un son comme Le Clap. `tests/montage-reference.js` lit `extrait`, `planV2()`, `ajouterAuMontage()` et `retirerMedia()` (la confirmation répond oui). |
| 1.28 | 2026-12-03 | L'intégration continue, rouge depuis des semaines, éprouvée ici : la compilation croisée pour Windows (MinGW-w64, `make OS=Windows_NT CC=x86_64-w64-mingw32-gcc …`) refusait `src/veilleur.c` (un paramètre nommé `interface`, une macro des en-têtes Windows ; une comparaison `>= WAIT_OBJECT_0`, toujours vraie) et `tests/test_echeances.c` (deux fonctions inutilisées sous Windows) : corrigés. Sous sanitizers, `x en table` (3.70) perdait une valeur absente à chaque lecture : corrigé. Chaque étape de `tests.yml` montre désormais l'extrait de son échec sur la page de l'exécution (`outils/signaler-echec`), lisible sans compte. Non éprouvés ici : les essais sous Windows et tout ce qui tourne sous macOS. |
| 1.29 | 2026-12-03 | L'éprouvette du montage (chantier 9, H1) : `outils/eprouvette-montage/` (`eprouvette.c`, `construire`, `LISEZMOI.md`), un programme C seul sur GES ; `tests/eprouvette`, dans `make test`, sauté sans GES (le cas de l'intégration continue) : il fabrique ses médias par GStreamer, vérifie les places, le plan manquant, le refus d'une version 2, le rendu relu et la lecture. |
| 1.30 | 2026-12-03 | L'aperçu (chantier 9, H5) : `projets/Montage` le montre sous sa ligne de temps ; `tests/apercu` (15 essais : les refus, les deux formes, l'aller-retour compact, deux scénarios) entre dans `make test`. L'atelier se construit avec GES s'il le trouve (`libges-1.0-dev`, `libgstreamer-plugins-base1.0-dev`), sans lui sinon ; l'intégration continue n'installe pas GES, son essai de l'aperçu vérifie alors que l'élément le dit |
| 1.31 | 2026-12-03 | Le film (chantier 9) : `projets/Montage/film.grym` (un fichier mesuré entre dans la médiathèque, relier les médias d'un montage importé, les réglages d'une sortie), l'écran du film, 6 scénarios de plus (66) ; `tests/film` dans `make test` (sauté sans `construction/grym-film`). Windows : les deux flux d'intégration continue installent GStreamer (`gst-editing-services`, `gst-plugins-base`, `-good`, `-bad`, `-ugly`, `gst-libav`, `pkgconf`), `./paquet-windows` et `outils/fabriquer-ci` l'embarquent ; `./paquet-windows` vérifie que `grym-film sorties` répond depuis le seul dossier installé. Défaut trouvé, non corrigé : dans l'écran d'un objet (« pour un projet »), une zone du nom d'un champ de l'objet (« format ») prend sa valeur ; si elle n'y est pas permise, l'ouverture échoue et chaque événement suivant de cet écran échoue par « Un écran du film n'a pas de champ « plan choisi ». ». Contourné en nommant la zone « format de film » |
| 1.32 | 2026-12-03 | `projets/Montage` : l'aperçu au-dessus de la ligne de temps (grammaire 3.82), les deux groupes de commandes côte à côte, les raccourcis de Le Clap sur les boutons (Ctrl+K couper, Ctrl+D dupliquer, Ctrl+B repère, Ctrl+S le « .clap », Ctrl+E le film) |
| 1.33 | 2026-12-03 | `projets/Montage` : « Les écrans ont la couleur violette. » et « Les écrans sont sombres. » (grammaire 3.85) ; `tests/ecrans-sombres` dans `make test` |
| 1.34 | 2026-12-03 | `projets/Montage` : l'accent passe au jaune de Le Clap, « Les écrans ont la couleur « #E5B12E ». » (grammaire 3.88) |
| 1.35 | 2026-12-03 | `projets/Montage` : la ligne de temps du montage nomme ses pistes (« V1 Vidéo », « A1 Musique »…), `les pistes nommées par le nom de la piste` (grammaire 3.91) |
| 1.36 | 2026-12-03 | `projets/Montage` : Suppr enlève le plan choisi, la virgule et le point-virgule mènent au repère précédent et au suivant, comme dans Le Clap (grammaire 3.94) |
| 1.37 | 2026-12-03 | `projets/Montage` : un plan a une nature (vidéo, image, carton, titre, musique, voix), que « Disposer » tient à jour et qui lui donne sa couleur, comme dans Le Clap (grammaire 3.97) ; 67 scénarios |
| 1.38 | 2026-12-04 | `projets/Montage` : l'écran « Réglages du plan » (Ctrl+R sur le plan choisi), le panneau de droite de Le Clap en zones de nombre : vitesse, volume, coupure du son ; lumière, contraste, saturation, flou ; zoom, glissements, rotation ; fond vert. `réglages.grym` borne chaque valeur comme les curseurs de Le Clap et recompose les groupes du « .clap » ; 69 scénarios. `CMakeLists.txt` : un téléchargement des voix raté ou d'empreinte changée n'arrête plus la construction (le flux « applications » échouait sous macOS et Linux) |
| 1.39 | 2026-12-04 | `projets/Montage` : écrire un titre (à la tête de lecture, Ctrl+T) ou un carton depuis le banc ; l'écran « Texte du plan » (texte, seconde ligne, taille, position, encre, fond, fondu) ; « Incruster » dans la médiathèque, et l'échelle et la place d'une incrustation dans les réglages ; 71 scénarios |
| 1.40 | 2026-12-04 | `projets/Montage` : les effets du son dans les réglages du plan (gain, hauteur, écho, effet radio) ; le bandeau dans le texte d'un titre ; 72 scénarios |
| 1.41 | 2026-12-04 | `projets/Montage` : le banc montre l'aperçu du film (`l'aperçu du film, d'après le montage écrit du projet de l'écran et d'aujourd'hui`, grammaire 3.100) ; « numéroter » passe dans `règles.grym` et les clés se donnent dès qu'un objet naît, l'aperçu lisant le montage entier à chaque geste. `CMakeLists.txt` : la nouvelle empreinte du modèle d'empreinte vocale de sherpa-onnx, acceptée le 4 décembre 2026 |
| 1.42 | 2026-12-04 | Le flux « tests », rouge depuis le 1er décembre au moins : son travail « atelier, ubuntu » installe `gstreamer1.0-plugins-good` et `gstreamer1.0-libav` (sans décodeur AAC, les sept essais du son d'une vidéo échouaient : reproduit en retirant le décodeur par `GST_PLUGIN_FEATURE_RANK=avdec_aac:NONE,…`). `tests/courriel` et `tests/releve` : `MSYS2_ARG_CONV_EXCL='/CN'` au lieu de `'*'` (hypothèse, non vérifiée sous Windows : les chemins du certificat n'étaient plus convertis pour un openssl de Windows) et, en cas d'échec, le chemin d'openssl et son message. `tests/listes-sur-place` : en cas d'échec, les octets obtenus (`od -c`) |
| 1.43 | 2026-12-04 | `moteur_film.cpp` : les titres dessinés vont dans un dossier commun à tous les rendus du programme, sous un nom tiré de leur contenu (SHA-1 du JSON du titre et de la taille) ; `Film::titres_dessines()` les compte, `tests/test_atelier.cpp` vérifie qu'un montage remonté n'en redessine aucun (5 essais, sans mesure de temps) |
| 1.44 | 2026-12-04 | `tests/touches-lettres` (14 essais, dans `make test`) et un bloc de `tests/test_atelier.cpp` éprouvent `à la touche` ; `projets/Montage` : l'action « Basculer le son » (`règles.grym`), le bouton « Couper le son », un scénario de plus (73). Windows, d'après l'exécution #389 du flux « tests » : `tests/faux_smtp.py` écrit ses fins de ligne en LF (le mode texte de Windows écrivait CRLF, deux essais du courriel ne retrouvaient pas leur texte) ; `tests/listes-sur-place` ôte les retours chariot de ce que `grym` affiche (les octets montrés par l'essai l'ont prouvé). `MSYS2_ARG_CONV_EXCL='/CN'` a suffi : le certificat se crée, la relève passe |
| 1.45 | 2026-12-04 | `tests/coupe-a-la-tete` (17 essais, dans `make test`) ; l'essai du banc de `tests/test_atelier.cpp` clique l'onglet de la tête et voit un plan de plus ; `projets/Montage` : l'action « Trancher » (`règles.grym`), 74 scénarios |
| 1.46 | 2026-12-04 | `tests/pistes-completes` (14 essais, dans `make test`) ; l'essai du banc de `tests/test_atelier.cpp` compte cinq pistes nommées avec un seul plan. `projets/Montage/import.grym` : un fichier qui n'est pas un montage (une vidéo déposée dans « Fichier clap », vu le 4 décembre 2026) est refusé par une phrase qui dit où vont les vidéos. Le chemin court (4 décembre 2026, « faut rendre ça plus facile ») : l'accueil et le banc portent un dépôt de fichiers ; « Monter ces fichiers » crée le montage (nommé « Montage », « Montage-2 »… sans nom donné : action « Trouver le nom libre »), mesure, range et pose chaque fichier (action « Monter le lot », `film.grym`) et ouvre le banc ; « Ajouter ces fichiers » fait de même sur le banc. Deux essais de plus dans `tests/test_atelier.cpp` ; 76 scénarios |
| 1.47 | 2026-12-04 | `projets/Montage` : le bouton « Lier », à la touche « L », lie le plan choisi au plan de V1 sous son début ou le délie, comme Le Clap (les actions « Lier » et « Délier » existaient) ; 78 scénarios. Aucun changement du langage ni du cœur |
| 1.48 | 2026-12-04 | `LigneDeTemps::wheelEvent` : le grossissement à la molette, ancré sous la souris ; `echelle()` pour les essais ; l'essai du banc de `tests/test_atelier.cpp` le vérifie (grossir, l'ancrage à 3 pixels près, Maj, réduire) |
| 1.49 | 2026-12-04 | `tests/film-arret` (10 essais, dans `make test`, sauté sans GES) : `grym-film figer` sur un film de deux couleurs rendu sur place, puis l'action « Figer l'image » de `projets/Montage/film.grym` de bout en bout, par un scénario écrit dans le dossier de l'essai. `règles.grym` : l'action « Poser l'arrêt » ; 79 scénarios. La sortie d'une commande garde son retour à la ligne (grammaire, § 15) : `film.grym` lit le chemin par `les lignes de` |
| 1.50 | 2026-12-05 | `./atelier` : si `grym-film` manque et que GStreamer (GES) est installé, il refait la préparation pour que la construction le voie ; sinon il dit quoi installer (macOS : `brew install gstreamer pkg-config`). `projets/Montage/film.grym` : sans `grym-film`, « Mesurer » le dit en clair. `tests/publier-refus` ôte les retours chariot de ce que `grym` affiche (rouge sous Windows, exécution #393 du flux « tests »). `tests/test_atelier.cpp` : `outil_livre` dans un faux paquet macOS, et la bordure d'une zone longue |
| 1.51 | 2026-12-05 | `tests/bouton-choisit` (12 essais, dans `make test`) et un bloc de `tests/test_atelier.cpp` (les chemins dans la zone, la zone partie avant le clic, rien de choisi) éprouvent `qui choisit des fichiers pour` ; le nom de la zone voyage dans `Noeud.coupe`, écrit avec son article, comme la tête de l'aperçu dans `indication` |
| 1.52 | 2026-12-05 | `tests/test_atelier.cpp` : un geste de 2 secondes (`sleep`, sauté sous Windows) montre l'indicateur puis l'ôte, un geste bref ne le montre pas. `ElementEcran.choisit` marque le bouton qui choisit des fichiers : sans lui, un bouton d'un écran construit ailleurs (`tete` à 0) perdait son clic |
| 1.53 | 2026-12-05 | `./atelier` s'arrêtait net sous macOS depuis 1.50 : `ls` d'un `grym-film.exe` absent, dans une affectation, sous `set -e` ; la ligne n'avait été vérifiée que par `sh -n`. Corrigé (`|| true`) et joué pour de bon, moteur présent puis absent. `tests/test_atelier.cpp` : le plein écran de l'aperçu (F, l'image au quart de l'écran, Échap qui laisse le banc ouvert) |
| 1.54 | 2026-12-05 | `tests/film`, joué pour la première fois sur un Mac avec GStreamer : la durée du MP4 se vérifie à trois images près (l'amorce de l'encodeur AAC : 760 pour 758) ; le rendu par feuille, qui n'aboutit pas sous macOS, y devient un avertissement affiché avec le journal de la fenêtre, à régler. `tests/film-arret` : cinq essais de la capture (15) |
| 1.55 | 2026-12-05 | `tests/film` : des réglages aux accents décomposés (deux essais, 65). `tests/film-arret` : `refus_dit`, une fonction, remplace quatre « case » écrits dans « $( ) », que le bash 3.2 de macOS ne lit pas (la règle était connue : pas vérifié avant de livrer) |
| 1.56 | 2026-12-05 | Le projet du montage s'appelle « HyperClap » : `projets/Montage` devient `projets/HyperClap`, son programme `HyperClap.grym` ; l'application fabriquée et son installateur portent ce nom (`HyperClap-installation.exe`), l'accueil s'intitule « L'HyperClap ». Son icône, `hyperclap.png` (512 pixels, dessinée dans `hyperclap.svg`), est aussi son logo. Les essais et les documents suivent ; les journaux gardent l'ancien nom là où ils racontent le passé. Une base de montage restée dans l'ancien dossier d'une copie de travail n'est pas déplacée |
| 1.57 | 2026-12-05 | L'HyperClap : le fondu du son du plan choisi, à l'entrée et à la sortie (« Lever le son », « Éteindre le son », une seconde, le même geste le retire), deux boutons du banc ; « Fondu au noir » dit ce qu'il vient de faire. Les boutons des groupes du banc passent à la ligne (atelier 1.106), l'essai vérifie que le banc ne défile plus de côté. Les essais de l'atelier copient aussi les images du projet, puisque l'accueil a un logo. Un montage sans nom s'appelle toujours « Montage ». |
| 1.58 | 2026-12-05 | L'HyperClap : la voix off, écrite en GrymoiR sans rien ajouter au langage. Le groupe « Voix off » du banc porte une zone `(son)` (« ● Dicter » enregistre au micro) et deux boutons : « Garder la prise » écrit la voix dans « ~/HyperClap/Voix » (`Garder la voix`, film.grym), « Poser la voix » la mesure, la range et la pose sur A2 Voix à la tête de lecture (`Placer la voix gardée`, `Poser la voix`). Deux temps, parce qu'un fichier ne s'écrit qu'à la fin de l'événement (grammaire § 15.2). Écart avec Le Clap : le film ne défile pas pendant la prise. |
| 1.59 | 2026-12-05 | L'HyperClap : changer un plan de V1 de place sans la souris, « ◀ Placer avant » et « Placer après ▶ » (`Avancer`, `Reculer`, règles.grym) : d'un cran, autant de fois qu'on veut, dans un sens ou dans l'autre. |
| 1.60 | 2026-12-05 | Grammaire 3.115, vm 2.61, atelier 1.109 : les cinq ajouts de la voix off (écriture sur-le-champ, « le fichier existe », durée d'un son, geste de scénario pour une zone de fichier, aperçu qui enregistre la voix). L'HyperClap : la voix off en un geste. Le micro de la barre de lecture enregistre pendant que le film défile sans son ; `Quand on change la prise de voix` l'écrit sur-le-champ, la mesure et la pose sur A2 Voix. Les boutons « Garder la prise » et « Poser la voix » disparaissent. Essais : `tests/voix-langage`, `tests/film-arret` (16), `test_atelier`. |
| 1.61 | 2026-12-05 | Grammaire 3.118, vm 2.64, atelier 1.112 : « Les boutons se déplacent. » et le mode « Arranger ». L'HyperClap le dit : Jérémy range le banc à sa main, et « Version d'origine » le remet. Essais : `tests/boutons-mobiles`, `essai_des_boutons_mobiles` dans `test_atelier` (GRYM_ESSAI_SEUL=boutons). |
| 1.62 | 2026-12-06 | Grammaire 3.121, atelier 1.115, film 0.10 : les défauts connus du chantier 9. Le mode « Arranger » s'annonce (bouton « Arranger » sur la ligne du titre), se ferme par Échap, et les touches n'y jouent plus les boutons. `tests/film-image` n'échoue plus une fois sur trois : la cause était dans l'essai, pas dans le film (`docs/film.md`, 0.10). `la taille du fichier « x »` revient intacte de la forme compacte. L'HyperClap : « Tout voir » dans la barre de lecture ; les boutons du plan choisi grisés tant que rien n'est choisi. Le flux « installateur-windows » était rouge depuis plusieurs jours pour une cause étrangère au chantier : `tests/publier` attendait dans deux messages le chemin absolu tel que l'essai le connaît (« /tmp/… »), que `grym.exe` écrit à la façon de Windows (lu le 6 décembre 2026 sur la page de l'exécution 283) ; `tests/publier` et `tests/publier-republier` comparent désormais à partir du nom du dossier. Non vérifié sous Windows. |
| 1.63 | 2026-12-06 | Grammaire 3.124, vm 2.67, atelier 1.118 : les poignées de fondu de la ligne de temps. Une clause de plus sur la liste (`, les fondus par … et …, ou par … et …`), un événement (`Quand on fond un plan dans l'écran …`), un geste de scénario (`On fond …`). Les champs voyagent comme la couleur, en colonnes de fin de la liste : qui compte les colonnes de fin d'une ligne de temps passe par `nombre_de_colonnes_de_fin` (`src/imprimeur.c`) ou retire dans l'ordre les fondus, la couleur, le nom (`src/atelier/ligne_temps.cpp`). L'HyperClap : la règle « Fondre » de `règles.grym` et quatre scénarios. Essais nouveaux : `tests/fondus-ligne-de-temps` (dans `make test`, après `tests/couleurs-ligne-de-temps`), `essai_des_fondus` dans `test_atelier` (GRYM_ESSAI_SEUL=fondus). |
| 1.64 | 2026-12-06 | Grammaire 3.136, vm 2.76, atelier 1.131, film 0.11 : le dessin des plans de la ligne de temps. Un fichier naît : `src/atelier/dessins.{h,cpp}`, le cache des vignettes et des crêtes, calculées par une commande nouvelle, `grym-film dessiner`. L'HyperClap le dit : ses plans montrent leurs vignettes et leur forme d'onde. Essais : `tests/film-dessin`, `essai_du_dessin` dans `test_atelier`. |
| 1.65 | 2026-12-06 | Film 0.12 : les transitions de Le Clap dans L'HyperClap, sans rien ajouter au langage. Le moteur (`moteur_film.cpp`) rend les neuf genres ; l'écran des réglages d'un plan porte le groupe « La transition avec le plan d'avant (V1) », un menu aux noms de Le Clap et une durée de 0,1 à 5 secondes (`Transitionner`, `réglages.grym`, trois scénarios). Essais : `tests/film-transitions` (dans `make test`, après `tests/film-dessin`) ; l'essai du film de `test_atelier` choisit « Glissement » sur le premier plan de V1 et lit le refus. Un menu d'écran ne parle à la machine que sur `activated` : un essai qui choisit par `setCurrentIndex` doit émettre ce signal, puis attendre que le bouton revienne actif. |
| 1.66 | 2026-12-06 | Film 0.13 : les animations de titre de Le Clap dans L'HyperClap, sans rien ajouter au langage. Le moteur les rend (`moteur_film.cpp`) ; le titre gagne une durée d'animation, que le `.clap` version 2 garde (`duree_animation`, `docs/clap-2.md`) et que la conversion lit (`animD`). L'écran du texte remplace le fondu par l'entrée, la sortie et leur durée (`Animer`, `réglages.grym`, deux scénarios). Essais : `tests/film-titres-animes` (dans `make test`, après `tests/film-transitions`) ; l'essai du film de `test_atelier` règle les animations d'un titre, lit le refus d'une durée de 4 secondes, puis relit l'écran. Une durée arrondie « à 0,05 » s'écrit « 0,80 » : le langage garde l'échelle du pas ; `(l'arrondi de x × 20 à 1) ÷ 20` l'écrit « 0,8 ». |
| 1.67 | 2026-12-06 | L'essai de l'atelier se bloque parfois sous ctest : deux fois sur le Mac du mainteneur (coupé à 10, puis à 20 minutes), une fois sur quatre sous Linux, alors que lancé à la main il réussit tout (1998/1998 sur le Mac). Cause probable, trouvée ensuite : le patch était construit sur une base périmée (`321c5f4`, quand `main` était à `f66452f`), et `appliquer` le posait sur le `main` récent, que les essais du patch n'avaient pas vu ; rejoué sur la bonne base, l'essai passe sous ctest après `make test` (110 s). Non prouvé : le blocage n'a pas été reproduit sur la base mélangée. Pour le cas où il reviendrait, un guetteur : chaque vérification note sa ligne, et si rien n'avance pendant quatre minutes, l'essai écrit « BLOQUÉ : … ligne N » et s'arrête. ctest lui laisse vingt minutes (dix jusqu'ici) ; `test_atelier` dit sa durée sur sa dernière ligne. |
| 1.68 | 2026-12-06 | Grammaire 3.141, vm 2.81, atelier 1.136, film 0.14 : ce qui restait à L'HyperClap pour Jérémy. Le curseur (`, en curseur, par 0,05`) : analyseur, imprimeur, forme compacte, machine, atelier (`QSlider` devant le champ, qui reste la zone), navigateur (`type=range` lié par `grym.js`), onglet Écrans ; les réglages de L'HyperClap en curseurs, aux bornes et pas de Le Clap. L'aperçu du film seul, sur un écran « pour un … » ; les réglages le montrent, avec « Essayer ». Le moteur : `grymvoile`, les zooms, les cartons dessinés, `grym-film son`. Les sous-titres : « Sous-titrer » (`réglages.grym`, piste « ST Sous-titres »). J et K dans l'aperçu. Le guetteur a trouvé où l'essai de l'atelier se bloquait : dans GES, au changement d'état d'un tuyau (la capture) ; elle passe désormais par grym-film, bornée. Essais : `tests/film-effets` (dans `make test`), `tests/apercu`, `tests/film-son`, les scénarios, `test_atelier`. L'aide `cliquer` de l'essai du film attend un bouton actif : un clic sur un écran grisé se perdait. |
| 1.69 | 2026-12-07 | Grammaire 3.146, vm 2.86, atelier 1.141 : les rognages et le moniteur source de L'HyperClap, premier pas de l'ordre convenu le 7 décembre 2026 (annuler, rognages et montage trois points, images clés, son, échanges). La touche d'arrivée : analyseur, compilateur, imprimeur, forme compacte, machine, ligne de temps de l'atelier. Les rognages (`règles.grym`) : roll (`Rouler`), slip (`Glisser le contenu`), slide (`Coulisser`), par la touche tenue (Alt sur un bord, Alt ou Maj en glissant) ou par l'outil choisi (V sélection, N roll, Y slip, U slide, comme Premiere). L'écran de la source (`HyperClap.grym`), ouvert depuis la médiathèque : l'aperçu du film, seul, lit un montage d'un plan (`Le montage source d'un média`, `export.grym`) ; I et O marquent l'extrait ; Insérer ouvre V1 à la tête de lecture, Écraser recouvre ; la tête du montage est retenue à l'ouverture de la médiathèque. Ranger un fichier mesuré le numérote : sans clé, le montage source échouait. La machine referme un écran qui échoue à s'ouvrir (`tests/ecran-rate`, dans `make test`). Hypothèse posée sans réponse : le moniteur source réutilise l'aperçu du film seul, sur un écran pour un média, sans rien ajouter au langage. Essais : les scénarios (neuf nouveaux), `test_compact`, `test_atelier` (ligne de temps, film). |
| 1.70 | 2026-12-07 | L'essai du Calepin attendait une seconde fixe que son faux DeepL écrive son port : sur le Mac du mainteneur, chargé par la construction, le serveur n'était pas prêt (« cat: …/port: No such file or directory », deux échecs, le patch retiré). Il attend désormais le fichier, vingt secondes au plus, et le serveur l'écrit d'un coup (fichier provisoire renommé). Éprouvé avec un serveur retardé de trois secondes : l'ancien essai échoue de la même façon, le nouveau passe. Sur un clone neuf, l'essai du film de l'atelier a une fois trouvé « Source » grisé : le choix du média s'était perdu. Il le refait, une fois par seconde au plus, tant que le bouton reste grisé et que l'écran attend ; éprouvé sous charge (deux cœurs occupés), sans avoir pu reproduire la perte elle-même. |
| 1.71 | 2026-12-07 | Grammaire 3.151, vm 2.91, atelier 1.146, film 0.15, `.clap` 0.6 : les images clés, deuxième pas de l'ordre convenu pour Jérémy. Le moteur les rend (la place et l'échelle de l'incrustation, l'opacité, le volume ; en ligne droite ou adoucies). Le langage les montre en losanges sur la ligne de temps (`, les images clés par le relevé des clés`), et le losange tiré déclenche `Quand on déplace une image clé d'un plan`. L'HyperClap : l'entité `image clé` (`règles.grym`), les actions Fixer, Gommer, Reporter et Relever ; les clés suivent la copie, se partagent à la coupe, partent avec le plan ; l'export et l'import les écrivent et les relisent ; dans les réglages du plan, le groupe « Les images clés » (la grandeur animée, l'opacité, la courbe, « Poser une clé », « Enlever la clé », la liste des clés). Choix posés sans question : les clés suivent le début de leur plan (le déplacer, le retailler ou le rogner ne les bouge pas) ; un losange tiré emporte toutes les clés de son image ; l'opacité n'est un réglage que par ses clés. Le cœur relit un pluriel de plusieurs mots (« images clés »), que la forme canonique écrivait déjà. Essais : `tests/film-images-cles`, `tests/cles-ligne-de-temps` (dans `make test`), les scénarios (huit nouveaux), `test_analyseur`, `test_atelier`. |
| 1.72 | 2026-12-07 | Atelier 1.151, film 0.16 : le son, troisième pas de l'ordre convenu pour Jérémy, sans rien ajouter au langage. Les vumètres de l'aperçu (`apercu.cpp`). La sonie : `grym-film sonie`, et `sonie -14` dans les réglages d'un rendu (`moteur_film.cpp`, `grym-film.cpp`) ; dans L'HyperClap, le choix « Sonie » de l'écran du film (−14 LUFS pour YouTube et Spotify, −16 pour un podcast, −23 pour la télévision, EBU R128). La musique sous la voix (le « ducking ») : `Baisser la musique` et `Remonter la musique` (`règles.grym`), des clés de volume sur les plans de A1 Musique autour de chaque passage de A2 Voix, et l'écran « Musique sous la voix » (−6, −12 ou −18 dB, la montée en secondes). Choix posés sans question : une seule mesure de sonie, avant le rendu, et pas de limiteur (le gain s'arrête à −1 dBFS de crête) ; baisser la musique efface les clés de volume qu'elle avait, et deux voix plus proches que deux montées font un seul passage. Essais : `tests/film-sonie` (dans `make test`), les scénarios (quatre nouveaux), `essai_des_vumetres` dans `test_atelier`. |
