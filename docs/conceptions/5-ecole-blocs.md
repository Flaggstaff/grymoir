# Conception : l'école, l'éditeur par blocs

Rédigée le 28 novembre 2026, d'après le dépôt `le dépôt` lu ce jour. Rien n'a été construit ni lancé, sauf
`./grym-arbre` sur un fichier de `/tmp` pour voir la forme d'un arbre (signalé là où ça sert).

## 1. Thèse

Un élève de 12 à 15 ans ouvre une page, sans compte ni installation, et assemble des blocs. Chaque bloc est une phrase
GrymoiR, écrite en toutes lettres sur le bloc lui-même : le texte du programme est la seule vérité, les blocs en sont une
vue. Basculer blocs ↔ texte ne convertit rien, donc ne perd rien. Exemple : le calcul réel de Drogman
(`projets/Drogman/Drogman.grym`, lignes 146 à 148), `La paire de chiffres d'un nombre : Si le nombre < 10, rendre « 0 »
suivi du nombre. Rendre « » suivi du nombre.`, se construit en trois blocs, se vérifie par
`Exemple : la paire de chiffres de 7 vaut « 07 ».`, puis se lit tel quel le jour où l'élève passe au texte.

## 2. Ce qui existe déjà et qu'on réutilise

Vérifié dans le code, noms exacts.

**L'arbre.** `src/arbre.h` : `Noeud` garde `debut` et `fin` (« en points de code dans la source normalisée »), `ligne`,
`ligne_fin` (« dernière ligne occupée »), `forme`, `article`, `crochets`. `noeud_decrire` (`src/arbre.c`) donne la forme
parenthésée que `grym-arbre` (`src/grym-arbre.c`) imprime phrase par phrase. `ligne_fin` est posé pour chaque phrase dans
la boucle des phrases de `src/analyseur.c` (`p->ligne_fin = a->j[a->i - 1].ligne_fin`, vers la ligne 13282).
`src/analyseur.c` pose `->fin` en 217 endroits ; je n'ai pas vérifié que chaque type de nœud l'a.

Constat utile : certaines parties d'une phrase ne sont pas des nœuds. `P_CREATION` et `P_MODIFICATION` portent le nom en
`texte` et l'article en `article`, sans nœud enfant pour le nom ; seul `enfants[0]` (la valeur) a une étendue. De même le
compteur de `P_POUR_CHAQUE`, le nom et les paramètres de `P_CALCUL` et `P_ACTION`. Ces trous-là se retrouvent par le
lexeur, entre le début de la phrase et le début de son premier enfant. Autre constat : `Pour chaque n parmi les notes`
donne `(pour-chaque-ligne [n] [notes] …)` (vu avec `./grym-arbre`), c'est-à-dire `P_POUR_TABLEAU`, réutilisé par cinq
tournures (`noeud_creer(P_POUR_TABLEAU` aux lignes 7319 à 7490 de `analyseur.c`) : la projection les distingue par leur
premier enfant.

**Une forme de plus, deux leçons.** `src/compact.c` ne refait pas l'analyse : « Chaque instruction compacte est réécrite
en la phrase littéraire équivalente, jeton par jeton […]. L'analyseur littéraire fait ensuite le reste »
(`compact_vers_litteraire`). Leçon 1 : une forme nouvelle n'a pas d'analyseur à elle, elle hérite de toutes les
vérifications et de tous les messages. `src/imprimeur.c` (`imprimer_litteraire`, `imprimer_compact`, `imprimer_phrase`)
restitue les choix d'écriture que l'arbre retient ; mais la forme compacte en perd (articles, tournures en mots), et la
grammaire § 11.4 décrit tout ce qu'il faut deviner au retour (`article_a_deviner`, `genre_appel` dans `arbre.h`). Leçon 2 :
une forme qui jette de l'information oblige à deviner, et la garantie tombe à « le même programme, en forme canonique »
(§ 12, garantie 2). Une vue qui ne jette rien garde l'identité octet pour octet.

**La réécriture chirurgicale.** `docs/atelier.md` § 2 (« l'atelier n'écrit que du GrymoiR ») et § 3 : on modifie la seule
phrase concernée, imprimée par `imprimer_phrase` dans son contexte, et on réanalyse ; un geste qui casserait le fichier
est annulé. Code : `src/atelier/reecriture.cpp`. C'est exactement le régime des gestes sur les blocs.

**Les essais de formes.** `tests/balayer` : chaque programme du corpus (`tests/balayage/*.grym` et les littéraux des
`tests/*.c`) passe par la forme canonique (stable), puis compacte et retour, et l'arbre de `grym-arbre` doit être le
même. `tests/formes` : chaque projet de `projets/` est en forme canonique et fait l'aller-retour. Le corpus et la
comparaison d'arbres se réutilisent tels quels.

**L'analyse.** `analyser()`, `suites_valides()` (les suites exactes, charte art. 9), `erreurs_suivantes()` (reprise
après la première erreur, par déclaration de premier niveau), `analyse_avertissements()` (`src/analyseur.h`).
`Diagnostic` : `message`, `ligne`, `colonne`, sans proposition de correction structurée. « voulais-tu » n'existe qu'en
texte, en trois endroits de `analyseur.c` ; `src/lsp.c` n'a pas d'actions de correction.

**La page.** `apprendre/moteur.c` exporte `grym_web_lancer`, `grym_web_formater`, `grym_web_colorer`, et rend
« OK » ou « ERREUR\tligne\tcolonne\tmessage ». `apprendre/moteur.js` (`creerMoteur`) est une couche WASI sans fichiers
(`path_open` rend `NOTCAPABLE`) ni réseau. `apprendre/page.html` : un seul fichier, deux Workers (exécuter, colorer),
arrêt après `DELAI_MS = 5000`, `garder`/`relire` dans `localStorage` sous `grymoir-apprendre:`, `juger` et `manquante`
pour le verdict. `apprendre/construire` compile `src/json.c` dans le moteur : l'écriture JSON (`json_ecrire_texte`) y est
déjà. `apprendre/assembler.mjs` exécute chaque solution et refuse une page dont un départ réussit déjà ;
`apprendre/essayer.mjs`, joué par `tests/apprendre`, rejoue tout dans Node.

**La vérification.** `apprendre/exercices.md` : blocs `depart`, `solution`, `attendu`, `reponses`. Grammaire § 9.6 :
`Exemple : expression vaut résultat.` ; `exemples()` dans `src/grym.c` = `compilateur_mode_exemples(1)` puis
`machine_exemples(m, &rates)` (`src/vm.h`), base en mémoire. § 9.7, les scénarios et `Vérifier que`.

**Le ton.** `docs/guide.md` tutoie ; charte art. 8 (1.51) : « les messages tutoient, comme le guide ». Les chapitres 1 à 3
du guide (afficher, nommer, modifier, remarques, calculer, décider, calcul, action, répéter) couvrent le sous-ensemble de
départ.

## 3. Le langage

**Aucune tournure nouvelle.** C'est le cœur de la proposition : un bloc est une phrase qui existe déjà. Les mots fixes
d'un bloc sont le texte de la phrase entre ses trous ; il n'y a pas de table d'étiquettes à traduire ni à tenir à jour.
Rien ne change dans `docs/grammaire.md`, ni dans la forme compacte, ni dans le bytecode.

**Un bloc, c'est une phrase découpée en mots fixes et en trous.** Le programme de Drogman, vu en blocs (crochets = trous) :

```
┌ La paire de chiffres d'un [nombre] :
│ ┌ Si [le nombre] [<] [10], rendre [« 0 » suivi du nombre].
│ └
│ ┌ Rendre [« »] suivi du [nombre].
└
  Exemple : [la paire de chiffres de 7] vaut [« 07 »].
```

Et le texte, identique octet pour octet à ce que les blocs montrent :

```
La paire de chiffres d'un nombre :
    Si le nombre < 10, rendre « 0 » suivi du nombre.
    Rendre « » suivi du nombre.

Exemple : la paire de chiffres de 7 vaut « 07 ».
```

Trois sortes de trous :

- **valeur** : un champ de saisie, coloré par le vrai lexeur (`grym_web_colorer`) et complété par `suites_valides` ;
  un trou de texte montre les guillemets sur le bloc, l'élève ne tape que le contenu ;
- **choix** : opérateurs et comparaisons (`+ − × ÷ ^`, `= ≠ < > ≤ ≥`), dans une liste ; aucun caractère hors du clavier
  suisse romand n'est à taper, `×`, `÷`, `≤` viennent de la liste (le texte accepte toujours `*`, `/`, `<=`, § 1.4) ;
- **nom** : le nom et son article (`Le score`, `La note`, `L'effectif`), retrouvés par le lexeur (voir § 2).

Un trou dont le nœud a une forme connue s'affiche à son tour en blocs emboîtés (une opération, une comparaison, un
`et`/`ou`, un appel, `un nombre au hasard de [1] à [6]`, `le [3e] élément des [notes]`, `le nombre de [notes]`,
`la réponse en nombre à [« … »]`, `[a] suivi de [b]`). Les autres restent des champs de saisie.

**Sous-ensemble de départ** (chapitres 1 à 3 du guide, et les listes) : `P_CREATION`, `P_MODIFICATION`, `P_AFFICHAGE`,
`P_REMARQUE`, `P_SI` (avec `Sinon si`, `Sinon`), `P_TANT_QUE`, `P_REPETER`, `P_POUR_CHAQUE`, `P_POUR_TABLEAU` dans sa
forme `parmi`, `P_SORTIR`, `P_PASSER`, `P_SELON` et `N_CAS`, `P_CALCUL`, `P_ACTION`, `P_RENDRE`, `P_APPEL`, `P_EXEMPLE`,
`P_EFFACER` ; les listes par `N_ENSEMBLE` forme 1, `N_RANG`, `N_TAILLE`, `N_MATH`, et `Les notes gagnent …` (phrase
d'ajout, dont je n'ai pas vérifié le type de nœud). Ensuite : les entités (`P_CLASSE` conservée, `P_CONSERVER`,
`P_POUR_CONSERVE`, `N_CHERCHER`).

**Une phrase sans bloc.** Elle devient un **bloc libre** : gris, qui montre sa phrase entière dans un seul champ coloré,
qu'on déplace et supprime comme les autres. Si elle ouvre un bloc (elle finit par « : »), le bloc libre a la forme d'une
pince, en-tête libre, et ses phrases intérieures se projettent normalement. Ainsi tout programme valide a une vue en
blocs, à 100 %, dès le premier patch : la couverture grandit, la vue ne casse jamais.

**Une phrase qui ne s'analyse pas.** L'analyse s'arrête à la première erreur. La vue a donc deux couches :

1. le **squelette**, toujours disponible, tiré du lexeur seul : phrases, retrait, « : » de fin de ligne (comme
   `compact.c` calcule les blocs par le retrait, § 11.4) ;
2. les **trous**, tirés de l'arbre quand l'analyse réussit. En échec, la déclaration de premier niveau fautive (le
   découpage de `erreurs_suivantes`) devient un bloc libre rouge, avec le message ; les autres phrases gardent la forme
   de leur dernière analyse réussie, retrouvée par leur texte exact (même texte, mêmes trous relatifs), ou restent
   libres.

**Forme courte.** `Si le nombre < 10, rendre …` s'affiche comme une pince d'une phrase. Poser une deuxième phrase dedans
la déplie d'abord : la phrase est réimprimée en bloc par `imprimer_phrase` (bit 0 de `forme` de `P_SI`), seule. Je n'ai
pas vérifié que l'imprimeur honore ce bit sur un nœud modifié ; l'essai du patch 2 le dira.

**Gestes refusés** (par la page, avant toute écriture ; messages proposés) :

- une phrase posée dans un trou de valeur : « Ici, il faut une valeur, pas une phrase. » ;
- une valeur posée entre deux phrases : « Une valeur seule ne fait rien : pose-la dans un trou, par exemple après
  « Afficher ». » ;
- un bloc libre qu'on voudrait ouvrir en trous : « Cette phrase n'a pas encore de bloc : modifie-la comme du texte. ».

Tout le reste passe, même ce que l'analyse refusera ensuite (poser deux fois `Le score vaut 0.`) : l'élève lit alors
le vrai message du langage, sur le bloc (§ 7 de la grammaire : « `score` existe déjà (ligne 3). Pour le modifier,
écris : Le score devient … »). Le bloc enseigne la grammaire, il ne la contourne pas.

**La forme compacte** n'est jamais montrée à l'école. Elle reste disponible par `grym traduire` sur le texte produit,
avec la garantie de § 12.

## 4. L'architecture

**Principe.** Toute la logique de projection et de geste est en C, dans le cœur, testée par `make test` sans navigateur,
et compilée telle quelle dans le moteur WebAssembly. La page ne fait que dessiner et capter les gestes. L'atelier Qt
pourra un jour dessiner la même projection.

**Nouveau : `src/blocs.c`, `src/blocs.h`** (révision de `docs/mainteneur.md` exigée par la charte, art. 14).

- `char *blocs_projeter(const char *source, size_t taille)` : le JSON de la vue. Pour chaque phrase : `sorte`
  (`creation`, `si`, `libre`…), `debut`, `fin` (points de code), `ligne`, `ligne_fin`, `niveau`, `forme`, `trous` (chacun
  `role`, `sorte` valeur/choix/nom, `debut`, `fin`, et ses propres trous s'il est emboîté), `phrases` (le bloc intérieur),
  `erreur` éventuelle. Écrit avec `json_ecrire_texte`. Le squelette passe par `lexeur_creer` et `lexeur_suivant`, l'arbre
  par `analyser`.
- `static void trous_de(const Noeud *n, …)` : une table par `TypeNoeud` du sous-ensemble ; les trous qui ne sont pas des
  nœuds (nom, compteur, paramètres) par relecture des jetons entre `n->debut` et `n->enfants[0]->debut`.
- Les gestes, chacun une fonction pure `source → nouvelle source`, qui ne touche que les lignes concernées :
  `blocs_deplacer(source, ligne_debut, ligne_fin, ligne_cible, niveau_cible)` (les lignes bougent, le retrait change
  d'un même écart, donc le retrait relatif d'un `le texte suivant :` intérieur est gardé) ;
  `blocs_inserer(source, ligne_cible, niveau, texte)` ; `blocs_supprimer(source, ligne_debut, ligne_fin)` ;
  `blocs_remplacer(source, debut, fin, texte)` (un trou) ; `blocs_deplier(source, ligne)` (forme courte vers bloc, par
  `imprimer_phrase`).
- Après chaque geste, comme l'atelier : réanalyse. Pour les gestes de structure (déplacer, insérer, déplier), l'arbre
  obtenu doit être l'arbre attendu (`noeud_decrire` des phrases, positions mises à part), sinon le geste est annulé et
  signalé (« Geste annulé : il changerait le sens d'une autre phrase. »). Pour un trou, l'erreur est permise : c'est le
  travail de l'élève.

**`src/grym-arbre.c`** : une option `--blocs` imprime le JSON de `blocs_projeter` (outil de mise au point, pas une
commande de `grym`).

**`apprendre/moteur.c`** : nouvelles exportations `grym_web_blocs(source)`, `grym_web_geste(source, geste)` (le geste en
JSON, décodé par `json_lire`), `grym_web_exemples(source)` (calqué sur `exemples()` de `src/grym.c` : `compilateur_mode_
exemples(1)`, base en mémoire, rend la sortie ✓/✗ et le bilan). Et une issue de plus pour `grym_web_lancer` :
`QUESTION\t<la question>` quand `lire_reponse` n'a plus de réponse (patch 5). `apprendre/construire` ajoute
`src/blocs.c` à `SOURCES`.

**`apprendre/moteur.js`** : `blocs`, `geste`, `exemples` à côté de `lancer`, `formater`, `colorer`. Pour le rejeu des
questions (patch 5) : `random_get` et `clock_time_get` enregistrent leurs valeurs au premier passage et les rejouent aux
suivants, dans une même partie.

**`apprendre/page.html`** : une vue « Blocs » dans l'établi, à côté de l'éditeur actuel.

- Dessin en **HTML et CSS**, pas en SVG : chaque bloc est un élément focalisable, chaque trou un vrai `<input>` ; la
  taille du texte, le lecteur d'écran, le correcteur de saisie du système marchent d'office. Les pinces (Si, boucles,
  formules) sont des bordures. Couleurs : les jetons existants (`--s-construction`, `--s-nombre`, `--s-texte`…), et
  jamais la couleur seule : la forme et le mot de tête distinguent les sortes.
- **Glisser-déposer** par les Pointer Events (souris, doigt et stylet par le même code), `setPointerCapture`, une poignée
  par bloc avec `touch-action: none` pour que le reste de la page défile au doigt. De mémoire, l'API HTML de
  glisser-déposer marche mal au toucher sur plusieurs navigateurs mobiles : je ne la retiens pas (à vérifier).
- **Clavier** : la vue est un arbre (`role="tree"`, `aria-level`), flèches pour aller de bloc en bloc ; Espace prend un
  bloc, les flèches le déplacent (haut et bas entre phrases, droite pour entrer dans une pince, gauche pour en sortir),
  Espace le pose, Échap annule ; Entrée ouvre le premier trou, Tab passe au suivant ; Suppr supprime ; Ctrl+Z ou Cmd+Z
  défait (une pile de sources, puisque la source est la vérité). Dans la palette, Entrée insère le bloc après celui qui
  a le focus. Chaque geste s'annonce dans une région `aria-live` : « « Afficher » posé dans « Si », 2e phrase. »
- `prefers-reduced-motion` : pas d'animation de chute.
- **La palette** est un fichier GrymoiR, `apprendre/palette.grym` (« Le score vaut 0. », « Afficher « Bonjour ». »,
  « Si le score > 10 : … »), projeté par le même moteur : un bloc de la palette est garanti analysable, et son texte est
  ce qui s'insère.
- **Basculer** : quatre vues, que l'enseignant ou l'élève choisit : blocs seuls ; blocs et texte en lecture ; texte et
  blocs en lecture ; texte seul. Aucune conversion : la même source, deux dessins. Le passage au texte se fait par
  paliers.

**Écrire son éditeur ou embarquer une bibliothèque.** Pesée honnête.

| | Écrire le sien | Embarquer une bibliothèque libre |
|---|---|---|
| Aller-retour texte ↔ blocs | naturel : les blocs sont une vue du texte | à écrire quand même |
| Licence | EUPL 1.2, rien à vérifier | à vérifier, compatibilité et avis à reproduire |
| Poids | estimé à 1500 à 2500 lignes de JS et CSS (estimation, pas une mesure) | plusieurs centaines de Ko, de mémoire |
| Pérennité | le mainteneur lit tout, en français | dépend d'un projet tiers, en anglais |
| Coût initial | élevé : glisser, clavier, accessibilité, tablettes | plus faible pour le dessin |

Je cite **Blockly** de mémoire : une bibliothèque de blocs en JavaScript, sous licence Apache 2.0 ; sa licence, son
poids, sa compatibilité avec l'EUPL 1.2 et sa gouvernance actuelle sont **à vérifier**. Son modèle, toujours de mémoire,
va des blocs vers le code par des générateurs, avec son propre format de blocs : il ne lit pas un texte pour en faire
des blocs. Il faudrait donc écrire la projection en plus, et tenir deux vérités (son format, le `.grym`), ce que
`docs/atelier.md` § 2 exclut. Avec la charte, art. 14 (« évoluer par une seule personne, sans aide extérieure ») et le
mainteneur qui ne lit pas l'anglais, la recommandation est d'**écrire le sien**, sur un dessin HTML volontairement
simple (une pile verticale, pas de toile libre).

**La base** : rien de neuf. La page garde sa base en mémoire, vidée à chaque lancement (`apprendre/LISEZMOI.md`,
« Limites »).

**Mode classe.**

- **Le fichier d'exercices** reprend le format de `apprendre/exercices.md` (titre, énoncé, `depart`, `solution`,
  `attendu`, `reponses`), avec deux blocs facultatifs : `verifier` (des phrases `Exemple : … vaut ….`, ajoutées au
  programme de l'élève puis passées à `grym_web_exemples`) et `palette` (les blocs permis, en GrymoiR, comme
  `palette.grym`). Une première ligne `Format 1.` permet de le faire évoluer sans casser les fichiers des enseignants. La
  `solution` devient facultative : un fichier pour la classe peut ne pas la contenir.
- **Distribution** : l'enseignant donne le fichier (ouvert par un `<input type="file">`, lu par `FileReader`, rien
  n'est envoyé) ou un lien vers la page dont le fragment (`#exercices=…`, le fichier compressé puis en base64) porte les
  exercices. Le fragment d'une adresse n'est pas transmis au serveur par le navigateur. La longueur permise d'un fragment
  varie selon les navigateurs : à vérifier, le fichier reste la voie principale. La page marche aussi depuis une clé USB
  ou un partage de l'école (`file://`).
- **Verdict** : `attendu` comme aujourd'hui (`juger`, lignes dans l'ordre) ; `verifier` exemple par exemple, à hauteur
  d'élève : « Pour 7, on attend « 07 » ; ton calcul donne « 7 ». » au lieu de `✗ ligne 3 : … ; obtenu : …`, et le bloc
  fautif s'allume.
- **Sans compte** : le travail reste dans `localStorage` (déjà fait par `garder`) ; un bouton « Télécharger mon
  programme » écrit un `.grym` que l'élève rend par le canal habituel de l'école ; « Effacer mon travail sur cet
  ordinateur » pour les postes partagés. L'enseignant peut relire un `.grym` rendu dans la même page, ou avec
  `grym exemples` sur son poste.
- **Questions en direct** (le jeu « devine le nombre ») : la page ne peut pas suspendre le moteur sans COOP et COEP
  (`apprendre/LISEZMOI.md`). Proposition : le rejeu. Quand le programme pose une question sans réponse prête, le moteur
  rend `QUESTION` ; la page demande la réponse, l'ajoute, et relance tout depuis le début, avec le hasard et l'horloge
  rejoués à l'identique par `moteur.js` ; elle ne montre que la nouvelle sortie. Le langage est déterministe (charte,
  art. 4), le hasard et l'heure passent par WASI : le rejeu donne le même programme. Coût : n questions, n exécutions,
  sans gêne pour des programmes d'élève.

**Messages à hauteur d'élève.**

1. **Où** : l'erreur se pose sur le bloc et le trou qui contiennent sa ligne et sa colonne (le nœud le plus profond dont
   l'étendue les contient), plus jamais « ligne 7, colonne 18 » seule.
2. **Moins d'erreurs possibles** : les blocs rendent impossibles l'indentation fausse, le point final oublié, le `Sinon`
   mal aligné, la tabulation, les guillemets mal fermés. Les messages restants portent sur le sens.
3. **Un seul registre** : on relit les messages que rencontrent les chapitres 1 à 3 et on les réécrit dans le code, pour
   tous, quand un mot passe mal à 12 ans (« « 2 » inattendu, attendu : un opérateur ou un point final. » : « opérateur »
   devient « un signe de calcul (+, −, ×, ÷) »). Le libellé est hors promesse (charte, art. 13.5) ; les essais qui
   citent ces messages changent dans le même patch.
4. **Corriger d'un clic** : `Diagnostic` gagne une proposition structurée, `char *remplacement` et son étendue
   (`remplacement_debut`, `remplacement_fin`), posée là où le message propose déjà la forme juste : « voulais-tu »
   (trois endroits de `analyseur.c`), `vaut` sur un nom existant et `devient` sur un nom inconnu, la contraction
   (« « à le » s'écrit « au ». »), l'accord. La page montre un bouton « Corriger ». Le LSP pourra s'en servir plus tard.
5. Un petit glossaire dans la page (valeur, calcul, action, boucle), au survol des mots des messages, sans changer les
   messages.

## 5. La sécurité et la compatibilité (art. 13)

**Compatibilité.** Aucune tournure, aucun mot réservé, aucun changement de bytecode ni de base : rien ne peut rompre un
programme ou une base (art. 13, points 1 à 4). `Diagnostic` est dans `src/`, hors promesse (point 5). Les libellés
réécrits sont hors promesse. Ce qui devient promis, à mon avis : le format des fichiers d'exercices (`Format 1.`), parce
que des enseignants y mettront des heures ; et la projection n'écrit jamais dans un `.grym` autre chose que ce que
l'élève a voulu (garanties ci-dessous).

**Garanties, prouvées par les essais.**

- G0, projection fidèle : pour tout programme du corpus, la concaténation des étendues des blocs (lignes vides et
  remarques comprises) redonne la source, octet pour octet.
- G1, trous fidèles : remplacer chaque trou par son propre texte redonne le même arbre (`noeud_decrire`) ; et remplacer
  un trou de valeur par `(` + son texte + `)` donne le même arbre aux `groupe` près (la comparaison de `tests/balayer`
  les retire déjà). Un trou mal borné échoue ici.
- G2, gestes : chaque geste écrit est un triplet (source, geste, source attendue), et l'arbre obtenu est l'arbre attendu.
- G3, palette : chaque bloc de `palette.grym` s'analyse seul, et `imprimer_phrase` de son nœud redonne son texte (point
  fixe de la forme canonique).
- G4, les deux autres formes : les blocs écrivant du littéral, l'aller-retour compact reste celui de `tests/balayer`.

**Ce qui s'attaque.**

- Un fichier ou un lien d'exercices piégé. L'énoncé s'affiche comme texte échappé (`echapper` existe dans la page),
  jamais comme HTML : pas d'injection de script. Son programme tourne dans le moteur WebAssembly, sans fichiers
  (`path_open` refusé par `moteur.js`), arrêté à 5 secondes, dans un Worker qu'on tue. Les envois web et courriels
  n'ont pas de voie réseau dans la couche WASI de `moteur.js` ; je n'ai pas vérifié le message que le moteur donne
  alors (`apprendre/construire` ne compile ni `src/tls.c` ni `src/serveur.c`).
- La mémoire : un programme qui remplit une liste sans fin fait tomber le Worker ; la page le relance déjà.
- Les postes partagés : `localStorage` est lu par l'élève suivant sur le même profil du navigateur. D'où le bouton
  d'effacement, et un avertissement à la première visite. Le comportement de `localStorage` en `file://` varie selon les
  navigateurs, de mémoire : à vérifier.
- La triche : un élève peut lire le fragment ou le fichier, `verifier` compris. Ce n'est pas un examen surveillé ; on ne
  promet rien là-dessus.

**Ce qu'on refuse de faire.** Aucun envoi de données, aucune mesure d'audience, aucun compte, aucun serveur de classe.
Aucune bibliothèque chargée depuis un autre site : la page reste un seul fichier. Aucun format de blocs à côté du `.grym`.
Je n'affirme rien sur la conformité à une loi sur la protection des données : la page ne traite rien hors du navigateur,
le reste est à juger par l'école.

## 6. Les étapes

Chaque patch passe `make test`, ses essais écrits avant le code.

**Patch 1. La projection en C.** `src/blocs.c`, `blocs.h`, `grym-arbre --blocs`, `tests/test_blocs.c` (une macro
`BLOCS(source, description attendue)`, à la manière de `PROG` dans `tests/test_machine.c`) et `tests/blocs` (G0 et G1
sur le corpus de `tests/balayer`, les programmes du guide `docs/guide/*.grym` et les solutions d'`exercices.md`).
Premier essai écrit : celui qui révèle les nœuds du sous-ensemble sans `fin`. Toute phrase hors du sous-ensemble sort en
bloc libre. `docs/mainteneur.md` révisé. Ne fait pas encore : gestes, page.

**Patch 2. Les gestes en C.** `blocs_deplacer`, `blocs_inserer`, `blocs_supprimer`, `blocs_remplacer`,
`blocs_deplier`, et la comparaison d'arbre qui annule ; essais G2 (déplacer une phrase dans un `Si`, sortir d'une
boucle, déplier une forme courte, déplacer un bloc qui contient un `le texte suivant :`), G3 sur `apprendre/palette.grym`.
Ne fait pas encore : dessin.

**Patch 3. La vue « Blocs » dans la page.** `grym_web_blocs`, `grym_web_geste` dans `moteur.c` et `moteur.js` ; le
dessin HTML, la palette, le glisser au pointeur, le clavier, `aria-live`, les quatre vues. `essayer.mjs` : G0 sur chaque
leçon, dans le moteur WebAssembly lui-même, et un geste rejoué. Ne fait pas encore : trous emboîtés (un trou = un
champ), exercices de classe.

**Patch 4. Les trous emboîtés et les listes.** Opérations, comparaisons, `et`/`ou`, appels, hasard, rangs, nombre de,
réponse, `suivi de` ; les choix d'opérateurs. Essais G1 étendus. Ne fait pas encore : entités.

**Patch 5. Le mode classe.** Le fichier d'exercices (`Format 1.`, `verifier`, `palette`), l'ouverture par fichier et par
fragment, `grym_web_exemples`, les verdicts à hauteur d'élève, « Télécharger mon programme », « Effacer mon travail », et
le rejeu des questions (`QUESTION`, hasard et horloge rejoués). Un fichier d'exercices d'école à part
(`apprendre/ecole.md`), avec des thèmes pour 12 à 15 ans, vérifié par `assembler.mjs` comme `exercices.md`. Ne fait pas
encore : corrections d'un clic.

**Patch 6. Les messages.** `remplacement` dans `Diagnostic`, posé aux quatre familles citées ; relecture des messages des
chapitres 1 à 3 ; bouton « Corriger » ; glossaire. Essais dans `tests/test_analyseur.c` (le remplacement proposé, puis
appliqué, donne un programme qui s'analyse). Ne fait pas encore : les entités en blocs, qui viennent après, chacune en
patch, sur le même modèle.

## 7. Les questions qui changent la logique du langage

**Q1. Qu'est-ce que la « troisième forme » de la charte (art. 11) ?**
(a) Une vue sur la forme littéraire : pas de fichier, pas de convertisseur, l'aller-retour est l'identité. (b) Un format
de fichier propre (des blocs en JSON) avec ses convertisseurs vers les deux autres. (c) La vue, plus un export en format
propre pour d'autres outils.
Recommandation : (a). C'est la seule où « sans perte » est vrai par construction et pas par essai ; elle suit
`docs/atelier.md` § 2 ; elle n'ajoute aucune promesse de compatibilité. La charte, art. 4 et 11, se révise : « l'éditeur
par blocs est une troisième présentation de l'arbre, une vue de la forme littéraire, sans fichier à lui ».

**Q2. Le sous-ensemble de l'école restreint-il le langage ?**
(a) Non : la palette ne fait que proposer ; le texte accepte tout GrymoiR, et une phrase sans bloc devient un bloc libre.
(b) Oui, par une phrase en tête de programme (« Ce programme est écrit au niveau 1. ») qui refuse le reste : une
tournure de plus et deux langages à tenir.
Recommandation : (a). Un programme d'élève est un programme GrymoiR, sans dialecte.

**Q3. Les messages d'école : un registre ou deux ?**
(a) Un seul, réécrit pour être compris à 12 ans, pour tous. (b) Deux registres, choisis par un drapeau dans l'analyse.
Recommandation : (a). Un message compris par un élève l'est par le secrétaire d'une société de tir ; deux registres
doubleraient chaque message, et le travail du mainteneur.

## 8. Ce qui reste hors du chantier, et pourquoi

- **Les entités, la base, les écrans en blocs** : après le patch 6. Les écrans ne marchent pas dans la page (chapitre 11
  exclu, `apprendre/LISEZMOI.md`).
- **La forme compacte en blocs** : elle ne sert pas à l'école.
- **Plusieurs fichiers** (`Utiliser`, § 21) : la page n'en a qu'un.
- **Une toile libre** où les blocs flottent n'importe où : un programme GrymoiR est une suite de phrases ; une pile
  verticale suffit et garde G0 trivial.
- **Comptes, serveur de classe, collecte des rendus, intégration à une plateforme d'école** : contraire à « rien n'est
  envoyé nulle part ».
- **Les blocs dans l'atelier Qt** : possibles plus tard, la projection étant en C ; pas avant que la page ait servi.
- **Les outils équivalents en français** : je ne peux pas vérifier ici s'il en existe ou non, et n'affirme rien à ce
  sujet.
- **La vérification sur tablette** : le mainteneur développe sur macOS ; l'essai réel au doigt (iPad, tablettes
  Android, Chromebook) est à faire sur le matériel des écoles visées, que je ne connais pas.

Le plus gros risque : un trou mal borné (un `fin` absent ou faux sur un nœud, ou un nom retrouvé de travers par le
lexeur) qui ferait réécrire à un geste un autre morceau que celui que l'élève voit. Parade : G1 sur tout le corpus avant
toute page, et la réanalyse après chaque geste de structure, qui annule si l'arbre n'est pas celui attendu.
