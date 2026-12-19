# Grammaire littéraire de GrymoiR

Version 3.173 de la spécification, révisée le 19 décembre 2026. Tout ce qui suit est implémenté (le chrome des interfaces suit la langue de session : § 26.3) ; l'application ouverte joue ses échéances (§ 23.9) ; le site se publie (`grym publier`, § 24.5), avec ses images et ses fichiers (§ 24.9), et se republie dans le dossier qu'il occupe déjà (§ 24.10). `grym servir --public` prépare le service derrière un frontal, sans ouvrir de port (§ 24.11) ; ses écrans se lisent sur un téléphone, et se posent sur son écran d'accueil (§ 22.29) ; rien n'est exposé à internet, et rien ne le sera : le site public est le site publié (§ 24.12). Recevoir du monde (§ 25) commence : un calendrier se lit (§ 25.1) et s'écrit (§ 25.2), un courriel se relève (§ 25.3). L'application dit les langues qu'elle parle et passe de l'une à l'autre (§ 26) : pour l'instant, les dates en toutes lettres des textes montrés (§ 26.6), `vrai`, `faux` et `absent` affichés seuls, et l'attribut `lang` des pages suivent ; les textes du développeur s'affichent dans la langue de session, d'après le catalogue des traductions (§ 26.1), comme les libellés que GrymoiR déduit des noms, les mots qu'il écrit lui-même et les valeurs permises, qui reviennent en français (§ 26.2) ; l'utilisateur choisit sa langue par `un choix de langue`, l'écran se redessine sur-le-champ, et le choix se retrouve au lancement suivant (§ 26.3) ; les messages que la machine adresse à la personne (une saisie refusée, une zone obligatoire, un enregistrement refusé, un fichier introuvable) sont dans la langue de session, et une erreur de programmation qui l'atteint quand même s'affiche en français, enveloppée (§ 26.4) ; dans une application à connexion, chaque personne retrouve sa langue, et la connexion parle la langue de départ (§ 26.5) ; un document, un courriel ou un export s'écrit dans la langue de son destinataire, `, en allemand` ou `, dans la langue du patient` (§ 26.6) ; une phrase dont des morceaux sont calculés se traduit d'un tenant, ses trous déplacés au besoin par le traducteur, `la traduction de « , en {1}. » avec le moyen de la pièce`, comme le texte suivant d'un courriel (§ 26.7) ; un bloc `Dans la langue du patient :` rend une suite de phrases dans sa langue (§ 26.8).
Référence : Charte de GrymoiR v1.36, art. 4, 5, 7, 8, 9 et 12.
Toute modification passe par une révision numérotée.

Périmètre : nommer (§ 2), calculer (§ 3), afficher et mettre en forme (§ 4), décider (§ 5), le calcul des suites attendues (§ 8), les formules (§ 9), répéter (§ 10), la forme compacte (§ 11), la forme canonique (§ 12), les objets (§ 13), les dates et les années (§ 14), les fichiers et les images (§ 15), les entités conservées (§ 16) les questions à l'utilisateur (§ 17), la reprise après erreur (§ 18) et le formulaire (§ 19). Ce que le langage ne sait pas encore faire est listé dans la charte, art. 11 et 12.

---

## 1. Règles de lecture (lexer)

### 1.1 Phrases

- Une instruction correspond à une phrase, terminée par un point.
- Pas de point-virgule, pas d'accolade.
- Casse ignorée (charte, art. 4) : `Le` et `le` sont équivalents.

### 1.2 Nombres

- Séparateur décimal : la virgule (`3,5`).
- Règle de désambiguïsation : chiffre, virgule, chiffre collé forment un nombre. `3,5` est un nombre ; `3, 5` en fait deux.
- Séparateur de milliers accepté en entrée : apostrophe suisse (`1'000`) et espace insécable (U+00A0, U+202F : `1 000`). Grouper ou non est un choix d'écriture, conservé dans l'arbre (§ 12) : `1747` reste `1747`.
- L'apostrophe de milliers suit toujours un chiffre ; l'apostrophe d'élision suit toujours une lettre. Aucune ambiguïté.
- Les séparateurs de milliers ne sont admis que dans la partie entière, par groupes de trois chiffres (`1'000`, `12'345`) ; `1'00` est une erreur.
- Le point décimal à l'anglaise est une erreur avec correction : `3.5` produit « Écris « 3,5 » ».
- Un nombre collé à un mot (`3kg`) et une seconde virgule décimale (`1,2,3`) sont des erreurs.

### 1.3 Apostrophes

- `'` (U+0027) et `’` (U+2019) sont équivalentes.
- La normalisation NFC ne les unifie pas : le lexer s'en charge.

### 1.4 Opérateurs

| Opération | Forme de référence | Équivalent ASCII |
|-----------|-------------------|------------------|
| Addition | `+` | `+` |
| Soustraction, négation | `−` (U+2212) | `-`, et `–` (U+2013) |
| Multiplication | `×` | `*` |
| Division | `÷` | `/` |
| Puissance | `^` | `^` |
| Groupement | `( )` | `( )` |

- Le tiret demi-cadratin `–` est accepté comme moins : la correction automatique de Word le substitue à `-`.
- Le tiret cadratin `—` est refusé, avec un message qui propose `-`, `−` ou `–`.
- Le trait d'union `-` est toujours un opérateur. Les noms à trait d'union sont interdits : `prix-remise` reste une soustraction. Là où un trait d'union collé entre deux mots ne peut pas être une soustraction (`Un rendez-vous a :`), le message le dit et propose les deux mots : « « rendez-vous » : un nom ne prend pas de trait d'union, « - » est une soustraction (§ 1.4). Écris « rendez vous », en deux mots. » Un nom de plusieurs mots est permis (§ 2).

### 1.5 Texte

- Délimité par `« »`, par `“ ”` (guillemets anglais, insérés par Word) ou par `" "`.
- Les espaces placées à l'intérieur des guillemets français ne font pas partie du texte : `« Bonjour »` vaut `Bonjour`. Les autres guillemets conservent leurs espaces.
- Collé par `suivi de` (§ 4.4), un texte entre guillemets français qui commence par `:`, `;`, `!` ou `?` perd l'espace qui devait précéder ce signe : `"Il manque l'IBAN" suivi de « : Configuration. »` donne `Il manque l'IBAN: Configuration.` Rien n'est refusé, mais `grym` (`lancer`, `compiler`, `exemples`, `scenarios`), l'atelier et l'aide à la saisie l'avertissent, avec la forme qui garde l'espace : `" : Configuration."`. Ne sont pas avertis : un signe seul (`« : »`, `« ; »`), souvent une donnée (le `<CALL:6>` d'un champ ADIF, un séparateur), à écrire `" : "` quand c'est de la prose ; un texte après `puis`, qui met lui-même une espace ; un texte qui ne suit rien.
- Le guillemet `„` est refusé.
- Un texte tient sur une ligne. Plusieurs lignes : le texte suivant (§ 4.7).

### 1.6 Comparaisons, crochets, indentation

| Comparaison | Forme de référence | Équivalent ASCII |
|-------------|-------------------|------------------|
| égal | `=` | `=` |
| différent | `≠` | `<>` |
| inférieur | `<` | `<` |
| supérieur | `>` | `>` |
| inférieur ou égal | `≤` | `<=` |
| supérieur ou égal | `≥` | `>=` |

- `[` … `]` délimite un nom écrit entre crochets (§ 2.2). Le contenu tient sur une ligne et ne contient que des mots et des élisions ; la casse et les espaces multiples ne comptent pas.
- L'indentation délimite les blocs (§ 5.4). Une tabulation en début de ligne est une erreur : « Tabulation en début de ligne : indente avec des espaces. » Une ligne vide peut contenir des tabulations.

### 1.7 Commentaire

- Une ligne qui commence par `Remarque :` est un commentaire jusqu'à la fin de la ligne.
- Une remarque commence toujours une ligne. Elle ne peut pas couper une phrase écrite sur plusieurs lignes.
- Le commentaire est conservé dans l'arbre (charte, art. 4 : traduction sans perte).

---

## 2. Nommer

### 2.1 Deux verbes distincts

```
Le prix unitaire vaut 12,50.
La quantité vaut 3.
Le total vaut prix unitaire × quantité.
Le total devient total + 5.
```

- **`vaut` crée** un nom. Erreur si le nom existe déjà.
- **`devient` modifie** un nom. Erreur si le nom n'existe pas.

Justification : une faute de frappe dans une affectation ne crée jamais de variable en silence (charte, art. 8).

Correspondance prévue en forme compacte (v0.2) : `_soit total << 5` pour créer, `total << 5` pour modifier.

### 2.2 Noms composés

- Un nom peut compter plusieurs mots (`prix unitaire`, `date de création`).
- Dans une expression, le parser retient la plus longue correspondance parmi les noms déjà déclarés. Si `prix` et `prix unitaire` coexistent, `prix unitaire × 2` désigne `prix unitaire`.
- Les mots réservés ne peuvent pas faire partie d'un nom écrit sans crochets : `vaut`, `devient`, `puis`, `est`, `et`, `ou`, `si`, `sinon`, `vrai`, `faux`, `rendre`, `dont`, `définitivement`, `sur`, `suivi`, ainsi que l'élision `n'` devant `est`.
- La suite `d'un` ou `d'une` annonce un paramètre (§ 9.3) : elle ne fait jamais partie d'un nom.
- Un nom qui contient un mot réservé s'écrit entre crochets, à sa création comme à chaque usage : `Le [frais de port et d'emballage] vaut 12.` Tout nom peut s'écrire entre crochets : `[total]` et `total` désignent le même nom. L'aide à la saisie propose ces noms avec leurs crochets.
- Un nom entre crochets s'écrit seul entre l'article et le verbe, et ne commence pas par un article.
- Un nom ne commence ni par un article ni par une élision. Articles et élisions sont permis à l'intérieur : `la date de la vente`, `le prix de l'article`.
- Un nom n'existe qu'après la phrase qui le crée : `Le total vaut total + 1.` est une erreur.

### 2.3 Articles et genre

- Article obligatoire en début de phrase : `Le`, `La`, `L'`.
- Article facultatif dans une expression : `Le total vaut le prix × la quantité.` est valide.
- Le premier article employé fixe le genre du nom. Devant une voyelle, `L'` ne fixe pas le genre ; le genre reste alors libre jusqu'au premier `le` ou `la`.
- Un article qui contredit le genre fixé produit une erreur : « `total` est masculin (déclaré ligne 3) ».

---


### 2.4 Sigles *(2.21)*

```
Un cabinet, conservé, a :
    un nom (texte), unique,
    un numéro RCC (texte), facultatif.
```

- Un **sigle** est un mot d'au moins deux capitales, sans minuscule, écrit ainsi **partout** dans le programme et ses fichiers utilisés : `RCC`, `GLN`, `ASCA`. Les noms restent insensibles à la casse (charte, art. 4) : `le numéro rcc du c` désigne le même champ que `le numéro RCC du c`.
- Le sigle garde ses capitales là où un nom s'affiche : le libellé d'une zone, d'une fiche, d'un formulaire, le titre d'une colonne (« Numéro RCC »), dans le navigateur, l'atelier et l'application fabriquée.
- La forme canonique les garde aussi (§ 12), dans les deux formes : `numéro RCC`, `_le numéro_RCC`. Écrire un sigle tout en capitales est un choix d'écriture, comme grouper les chiffres d'un nombre.
- Écrit une seule fois autrement (`numéro Rcc`, `numéro rcc`), le mot n'est plus un sigle, nulle part : la forme canonique l'écrit alors en minuscules partout. Une capitale isolée (`A`) n'en fait pas un. `Le TOTAL vaut 1. Afficher total.` se formate donc en `Le total vaut 1. Afficher total.`
- Le compilateur range les sigles dans le module (instruction `SIGLES`, docs/vm.md) : un bytecode relu sans sa source les retrouve.
- Le message d'une erreur nomme encore le champ en minuscules (« « numéro rcc » … ») : seuls les libellés et la forme canonique changent.
## 3. Calculer

### 3.1 Priorités

De la plus forte à la plus faible :

1. Parenthèses
2. Puissance `^` (associative à droite : `2 ^ 3 ^ 2` = `2 ^ 9`)
3. Négation `−`
4. `×` et `÷` (associatives à gauche)
5. `+` et `−` (associatives à gauche)

La puissance passe avant la négation, comme en mathématiques : `−2 ^ 2` vaut `−4`, et `(−2) ^ 2` vaut `4`. L'exposant peut être négatif : `2 ^ −1` vaut `0,5`.

**Limites** *(3.13)*. Une expression ne s'imbrique pas sans fin : au-delà de 500 parenthèses, négations ou puissances emboîtées, « Expression trop imbriquée. » ; au-delà de 1000 opérations enchaînées (`+`, `−`, `×`, `÷`, `et`, `ou`, `suivi de`), « Expression trop longue : plus de 1000 opérations enchaînées. Découpe-la en plusieurs phrases, avec des valeurs intermédiaires. », signalée à l'opérateur qui dépasse. Le compilateur, l'imprimeur et la forme compacte parcourent l'arbre d'une expression récursivement : sans la seconde limite, `Afficher x + x + … .` avec quelques milliers de termes épuisait la pile, qui ne fait qu'un mégaoctet sous Windows (mesuré le 7 novembre 2026 : 1000 opérations passent avec une pile de 1 Mo, 4000 plantaient les trois commandes `lancer`, `formater` et `traduire`). Aucun programme écrit à la main n'approche ces limites ; un programme fabriqué par un outil, si.

### 3.2 Arithmétique

- Tous les nombres sont décimaux exacts, dès la v0.1 (charte, principe 1). `1,1 + 2,2` donne `3,3`.
- Addition, soustraction et multiplication sont exactes.
- Une division dont le quotient est fini en décimal reste exacte, quelle que soit sa longueur : `1 ÷ 8` donne `0,125`.
- Une division au quotient non fini (`1 ÷ 3`) est arrondie à 28 chiffres significatifs, au plus proche, avec arrondi au pair en cas d'égalité (arrondi bancaire). Un quotient non fini ne tombe jamais exactement sur une moitié : la règle d'égalité n'y sert pas. Arrondir un montant au centime ou aux cinq centimes est une autre opération (§ 3.4).
- La multiplication reste exacte même après une division arrondie : `1 ÷ 7 × 7` donne `1,0000000000000000000000000003`.
- Division par zéro : erreur, jamais de valeur spéciale (infini, NaN).
- Référence : spécification General Decimal Arithmetic, Mike Cowlishaw (IBM), adoptée par le module `decimal` de Python, citée de mémoire. Le comportement de GrymoiR a été comparé à ce module sur 6'672 opérations tirées au hasard, sans différence (21 septembre 2026).

#### Zéros de fin

Les décimales écrites se conservent, comme en comptabilité.

- Addition et soustraction : autant de décimales que l'opérande qui en a le plus. `100 − 100,00` donne `0,00`.
- Multiplication : la somme des décimales. `12,50 × 3` donne `37,50`.
- Division exacte : la différence des décimales, sans zéro superflu au-delà. `12,50 ÷ 5` donne `2,50` ; `1,0 ÷ 2` donne `0,5`.

#### Puissance

- L'exposant doit avoir une valeur entière : `2 ^ 3`, `2 ^ −1`, `2 ^ 2,0`. `2 ^ 0,5` est une erreur.
- Un exposant négatif calcule `1 ÷ x ^ n`, selon les règles de la division.
- `x ^ 0` vaut `1`, y compris `0 ^ 0`. `0` élevé à un exposant négatif est une division par zéro.

#### Limite

- Un résultat compte au plus 1'000 chiffres dans sa partie entière comme dans sa partie décimale. Au-delà : erreur « Nombre trop grand ».

### 3.3 Boucle interactive

- Une expression seule, sans point final, s'évalue et s'affiche.

```
> 1,1 + 2,2
3,3
```

- Une phrase complète, avec point, s'exécute normalement. Le point final de la dernière phrase saisie est facultatif.
- Une saisie ratée n'a aucun effet : aucun nom créé, aucun genre fixé, aucune valeur modifiée, même par une phrase réussie de la même saisie. Cela vaut aussi pour les erreurs de calcul (division par zéro).
- Ce qu'une exécution ratée a affiché avant l'erreur reste affiché : afficher n'est pas écrire. Après le message d'erreur, une phrase dit ce qui a été annulé, pour qu'aucun affichage ne laisse croire le contraire. Dans la boucle interactive : « Saisie annulée : aucun nom n'a changé », complété de « rien n'a été conservé dans la base » ou « aucun fichier n'a été écrit » s'il y a lieu. Avec `grym lancer`, sur la sortie d'erreur, seulement si une base ou des fichiers étaient en jeu : « Exécution annulée : rien n'a été conservé, ni dans la base ni sur le disque. » Après une question (§ 17) : « Exécution annulée : rien n'a été conservé depuis la dernière question. »
- `quitter`, ou la fin de l'entrée (Ctrl+D, Ctrl+Z sous Windows), termine la boucle.

### 3.4 Arrondir

```
Le montant vaut l'arrondi de brut × 1,081 à 0,05.          →  13,35 (si brut vaut 12,35)
La part vaut l'arrondi de total ÷ 3 à 0,01 vers le bas.
Afficher l'arrondi de 2,5 à 1 puis l'arrondi de 2,5 à 1 au pair.   →  3 2
```

- `l'arrondi de x à p` rend le multiple de `p` le plus proche de `x`. Le pas `p` est un nombre positif : `0,05`, `0,01`, `1`, `100`. Sinon, erreur à l'exécution : « Un arrondi se fait à un pas positif (0,05, 1, 10…), pas à 0. »
- **Moitié.** Par défaut, une valeur à égale distance de deux multiples s'éloigne de zéro : `2,5` donne `3`, `−2,5` donne `−3`. C'est l'arrondi d'une caisse, et celui de la fonction `ARRONDI` des tableurs (citée de mémoire). Le module `decimal` de Python l'appelle `ROUND_HALF_UP` ; la fonction `round()` de Python arrondit au pair, ce qui surprend.
- **Sens.** Après le pas : `vers le bas` (le multiple inférieur ou égal : `−2,1` donne `−3`), `vers le haut` (le multiple supérieur ou égal : `−2,1` donne `−2`), `au pair` (une moitié va au multiple pair : `2,5` donne `2`, `3,5` donne `4` ; l'arrondi bancaire).
- **Exact.** Le calcul se fait sur les chiffres, sans division arrondie : `l'arrondi de 1 ÷ 3 à 0,01` donne `0,33`, `l'arrondi de 7,024 à 0,05` donne `7,00`.
- **Décimales.** Le résultat porte les décimales du pas : `l'arrondi de 0,001 à 0,01` donne `0,00`, `l'arrondi de 1234 à 100` donne `1200`.
- **Liaison.** La valeur s'étend jusqu'à `à` : `l'arrondi de brut × 1,081 à 0,05` arrondit le produit. Le pas se lie comme un argument de calcul (§ 9.1) : `l'arrondi de x à 0,05 + 1` ajoute 1 au résultat ; un pas calculé se parenthèse, `à (p × 2)`. `du`, `au` se contractent comme ailleurs : `l'arrondi du prix au pas`.
- `l'arrondi de x à` sans pas : « L'arrondi se fait à un pas : « l'arrondi de x à 0,05 », « l'arrondi de x à 1 ». » Une valeur qui n'est pas un nombre : « On n'arrondit qu'un nombre, pas un texte. »
- Un calcul l'emploie librement : arrondir ne dépend que de ses arguments (§ 9.4).
- **Aucun mot réservé.** Un nom, un calcul ou un champ `arrondi` déclaré l'emporte : `L'arrondi d'un nombre vaut …` reste un calcul ordinaire (charte, art. 13.2). `vers`, `bas`, `haut`, `pair` ne comptent qu'après le pas.
- Vérification (12 octobre 2026) : 3 000 arrondis tirés au hasard, dans les quatre sens et sur dix pas (de `0,001` à `100`, dont `0,07` et `3`), donnent les mêmes résultats, décimales comprises, que `quantize` du module `decimal` de Python (`ROUND_HALF_UP`, `ROUND_FLOOR`, `ROUND_CEILING`, `ROUND_HALF_EVEN`).
- En forme compacte : `_arrondi(x ; 0,05)`, `_arrondi_bas(x ; 0,05)`, `_arrondi_haut(x ; 1)`, `_arrondi_pair(x ; 1)`.

### 3.5 Reste, partie entière, valeur absolue

```
Si le reste de n par 2 est nul, afficher « pair ».
Afficher la partie entière de 7,8 puis la valeur absolue de −3,50.     →  7 3,50
```

- `le reste de a par b` est ce qui reste de la division entière : `le reste de 17 par 5` vaut 2. **Il prend le signe du dividende** : `le reste de −7 par 3` vaut −1, `le reste de 7 par −3` vaut 1, comme le module `decimal` de Python (§ 3.2) et l'opérateur `%` de Java ; Python, sur ses entiers, suit au contraire le diviseur (`-7 % 3` vaut 2). Avec des décimales, exact : `le reste de 7,5 par 2` vaut 1,5. Par zéro : « Division par zéro. »
- Le dividende s'étend jusqu'à `par` : `le reste de n × 2 + 1 par 4`. Le diviseur se lie comme un argument de calcul (§ 9.1) : `le reste de 17 par 5 + 1` vaut 3 ; un diviseur calculé se parenthèse.
- `la partie entière de x` garde les chiffres avant la virgule : `la partie entière de −2,7` vaut −2, pas −3. C'est le sens courant (charte, principe 2), celui de `int()` en Python et de la conversion en `int` de Java ; les mathématiques françaises, elles, notent E(−2,7) = −3, comme la fonction `ENT` des tableurs en français (citée de mémoire). Ainsi `a = b × la partie entière de (a ÷ b) + le reste de a par b`.
- `la valeur absolue de x` enlève le signe : `la valeur absolue de −3,50` vaut 3,50.
- Ces deux-là se lisent comme le champ d'un nombre (§ 13.3) et se lient comme lui : `la valeur absolue de n − 20` soustrait 20 après ; `la valeur absolue de (n − 20)`, avant. Un nombre négatif s'écrit directement : `de −2,7`.
- Aucun mot réservé : un nom, un calcul ou un champ `reste`, `valeur absolue`, `partie entière` déclaré l'emporte (`Le reste vaut total − payé.` reste un nom).
- Vérification (12 octobre 2026) : 3 000 cas tirés au hasard, comparés au module `decimal` de Python (`%`, `to_integral_value(ROUND_DOWN)`, `abs`) : aucune différence.
- En forme compacte : `_reste(17 ; 5)`, `x.valeur_absolue`, `x.partie_entière`.

### 3.6 Hasard

```
Le dé vaut un nombre au hasard de 1 à 6.
Le gagnant vaut un élément au hasard parmi les inscrits.
```

- `un nombre au hasard de a à b` : un nombre entier, bornes comprises, dans un ordre quelconque, chacun avec la même chance. Les bornes sont des nombres entiers (au plus un milliard en valeur absolue).
- `un élément au hasard parmi les inscrits` : l'un des éléments d'un ensemble (§ 13.9), chacun avec la même chance ; un ensemble vide est une erreur.
- Seulement dans une action ou le programme : « Un calcul ne dépend pas du hasard : tire au hasard dans une action. » Un calcul rend toujours la même valeur pour les mêmes arguments (§ 9.4), et un exemple (§ 9.6) ne peut donc pas tirer au hasard.
- Le tirage est semé par l'horloge. Pour rejouer exactement une exécution, la variable d'environnement `GRYM_HASARD` fixe la graine : `GRYM_HASARD=42 grym lancer loto.grym`. Le générateur (xorshift64*, Sebastiano Vigna, 2014, cité de mémoire) convient à un tirage au sort d'association, pas à la cryptographie.
- Aucun mot réservé : `un nombre au hasard` et `un élément au hasard` ne valent qu'ainsi écrits.
- En forme compacte : `_hasard(1 ; 6)`, `_hasard_parmi(inscrits)`.

---

### 3.7 Racine carrée, plus grand, plus petit, et les nombres d'une liste *(2.95)*

```
Afficher la racine carrée de 2,25 puis la racine carrée de 2.            →  1,5 1,414213562373095048801688724
Afficher le plus grand de 3 et de 7 puis le plus petit de 3, de 7 et de 2.     →  7 2
Les notes valent la liste 4,5, 5 et 6.
Afficher la somme des notes puis la moyenne des notes.                  →  15,5 5,166666666666666666666666667
Afficher le plus grand élément des notes puis le plus petit élément des notes.   →  6 4,5
```

- **`la racine carrée de x`** suit la règle de la division (§ 3.2) : une racine finie reste exacte (`2,25` donne `1,5`, `100` donne `10`) ; une racine non finie est arrondie à 28 chiffres significatifs, au plus proche. D'un nombre négatif : « La racine carrée de −4 n'existe pas : un nombre négatif n'a pas de racine carrée réelle. » (sorte `nombre`, § 18.2). Vérification (6 novembre 2026) : 5 000 racines tirées au hasard, un quart de carrés parfaits, des entiers jusqu'à 10²⁰ et des décimaux de 10⁻⁴⁰ à 10³⁰, comparées à `Decimal.sqrt` du module `decimal` de Python en précision 28 : mêmes valeurs et mêmes exposants, zéros de queue compris (`√1,00` donne `1,0`, comme Python).
- **`le plus grand de a et de b`**, **`le plus petit de a et de b`** : deux valeurs ou plus (`de a, de b et de c`) : des nombres, des dates ou des heures, toutes de la même sorte, comparées comme par `<` (§ 5.1), qui n'ordonne pas les textes. Chaque argument se lit comme celui d'un calcul (§ 9), au plus court : un calcul dans un argument se parenthèse, `le plus grand de (x + 1) et de y` ; sans parenthèses, `le plus grand de x + 1 et de y` est refusé (« « et de » attendu »), comme un calcul déclaré refuse `la moyenne de x + 1 et de y`. Des sortes différentes : « Comparaison impossible entre un nombre et une date. »
- **Les nombres d'une liste ou d'un ensemble** (§ 13.9, § 13.10) : `la somme des notes`, `la moyenne des notes`, `le plus grand élément des notes`, `le plus petit élément des notes`. La somme d'une liste vide vaut 0 ; sa moyenne, son plus grand et son plus petit élément sont des erreurs de sorte `absence` (« La moyenne d'une liste vide n'existe pas. »), jamais 0, comme les agrégats de la base (§ 16.4). La somme et la moyenne veulent des nombres (« La somme d'une liste : « abc » est un texte, pas un nombre. ») ; le plus grand et le plus petit élément, des nombres, des dates ou des heures d'une même sorte, comme ci-dessus. La moyenne divise selon la règle de la division.
- Ces tournures ne se confondent pas avec celles de la base : `la somme des montants des factures conservées` (§ 16.4) reste un agrégat de la base, puisqu'après le nom vient `des` ; `le plus grand solde des clients conservés` n'a pas le mot `élément`.
- Elles se comportent comme des calculs que le langage déclare d'avance (§ 9) : un calcul de l'utilisateur nommé `racine carrée`, `plus grand` ou `plus petit` l'emporte. Aucun mot réservé.
- *(3.44)* Un nombre négatif s'écrit directement après `de`, comme pour un calcul déclaré (§ 9.6) et pour la valeur absolue (§ 3.5) : `le plus grand de −1 et de 2`, `le plus petit de 3, de −7 et de 2`. Avant la 3.44, ces formes étaient refusées (« « − » inattendu ») et demandaient des parenthèses.
- *(3.46)* **L'argument est celui d'un calcul déclaré** (§ 9.1) : la puissance et une conversion (`en nombre`) en font partie, les autres opérations non. `le plus grand de 2 ^ 2 et de 3` vaut 4, comme `le double de 2 ^ 3` vaut 16 ; `la racine carrée de x ^ 2` est la racine de x², et `la racine carrée de « 2,25 » en nombre` vaut 1,5. Avant la 3.46, la puissance restait hors de l'argument : `le plus grand de 2 ^ 2 et de 3` était refusé, et `la racine carrée de x ^ 2` valait (√x)², soit la même valeur pour x positif, à l'arrondi du 28e chiffre près, et une erreur pour x négatif là où la 3.46 rend la valeur absolue de x. Pour l'ancienne lecture : `(la racine carrée de x) ^ 2`.
- Un calcul les emploie librement.
- En forme compacte : `_racine(x)`, `_plus_grand(a ; b ; c)`, `_plus_petit(a ; b)`, `_somme(notes)`, `_moyenne(notes)`, `_plus_grand_élément(notes)`, `_plus_petit_élément(notes)`.

## 4. Afficher

```
Afficher le total.
Afficher « Total à payer : » puis le total.
```

- `Afficher` suivi d'un ou plusieurs éléments reliés par `puis`.
- Un élément est un texte ou une expression. Un texte est une valeur comme une autre : il se range dans un nom ou un champ (`Le nom vaut « Dupont ».`), se compare par égalité, mais ne se calcule pas.
- Les éléments s'affichent séparés par une espace, suivis d'un saut de ligne : `Afficher « Total : » puis 3.` produit `Total : 3`.
- *(3.44)* Un texte entre guillemets suivi d'une comparaison en est le membre gauche, comme partout ailleurs : `Afficher « a » = « a ».` écrit `vrai`, de même avec `≠`, `est égal à`, `n'est pas égal à`. Avant la 3.44, `Afficher` le refusait (« « = » inattendu »), alors que `Afficher n = « a ».` et `Si « a » = « a »` passaient.

### 4.1 Style des nombres affichés

- Défaut : style suisse, apostrophe pour les milliers et virgule décimale (`1'234,50`). Un nombre négatif porte le signe `−` (U+2212) : `−12'000`.
- Un nombre entier de quatre chiffres ou moins ne se groupe pas : `2026`, `1020`, `−1500`. En français, un nombre qui numérote (une année, un numéro de compte ou de page) ne se sépare jamais, et le séparateur reste facultatif pour une quantité de quatre chiffres (Académie française, « Nombres », Questions de langue ; OQLF, Vitrine linguistique, « Espacements dans les nombres ») ; le langage ne sachant pas distinguer un numéro d'une quantité, il ne groupe aucun des deux. Avec des décimales, ou à partir de cinq chiffres, les milliers se groupent : `1'234,50`, `12'000`.
- Une phrase change le style pour tout le programme : `Les nombres s'affichent à la française.` (espace insécable U+202F, `1 234,50`), `à la suisse.`, ou `sans séparateur.` (`1234,50`).
- Elle se déclare au premier niveau, hors de toute formule et de tout bloc, une seule fois, avant le premier affichage. Sinon, erreur d'analyse.
- Le style ne concerne que l'affichage : la source (§ 12), la base (§ 16.1) et les comparaisons gardent la forme canonique. Une année s'affiche sans séparateur quel que soit le style (§ 14.5), une date garde sa forme (§ 14.4).
- En forme compacte : `_style _suisse`, `_style _française`, `_style _sans_séparateur`.

### 4.2 Largeur et saut de ligne

```
Afficher « Nom » sur 20 puis « Téléphone » sur 15, sans passer à la ligne.
Afficher nom du client sur 20 puis solde du client sur 10 à droite.
```

- `sur <largeur>` colle une largeur à une valeur et rend un texte : il se range dans un nom, se compare, s'affiche. La largeur se calcule (`sur l + 1`) ; elle vaut un nombre entier de 1 à 1000, sinon erreur d'exécution.
- Trop long, le texte est coupé à la largeur : une colonne qui déborde ruine l'alignement.
- *(3.45)* **Un nombre ne se coupe pas.** Un nombre ou une année qui ne tient pas dans la largeur s'écrit en croisillons, comme dans un tableur : `12345 sur 3` donne `###`, `12345 sur 6` donne `12'345`. Coupé, il donnait `12'`, qui passait pour un nombre : une colonne de montants montrait un chiffre faux sans rien dire. Les croisillons occupent toute la largeur ; le séparateur de milliers et le signe comptent dans la place nécessaire. Avant la 3.45, le nombre était coupé comme un texte.
- Sens par défaut : à gauche pour un texte, une date, un booléen ou un fichier, à droite pour un nombre et une année. `à gauche` et `à droite`, après la largeur, forcent l'un ou l'autre. Seuls, ils sont une erreur d'analyse.
- La largeur compte des caractères, pas des octets : `« été » sur 4` occupe quatre colonnes.
- `sur` devient un mot réservé (§ 2.2) : un nom qui le contient s'écrit entre crochets.
- `, sans passer à la ligne` termine une phrase `Afficher` : la sortie s'arrête où elle s'arrête, sans saut de ligne ni espace ajoutée. La phrase suivante reprend au même endroit.
- Une ligne vide ne demande rien : `Afficher « ».` écrit un texte vide et son saut de ligne.
- En forme compacte : `nom _sur 20`, `solde _sur 10 _droite`, `_afficher x _sans_ligne`.

### 4.3 Effacer l'écran

```
Effacer l'écran.
```

- Efface l'écran et ramène le curseur en haut à gauche.
- Hors d'un terminal, la phrase n'écrit rien : une sortie redirigée dans un fichier ou dans un tube reste propre.
- Effet de bord, donc réservé aux actions. `effacer` ne peut pas commencer le nom d'une action.
- En forme compacte : `_effacer`.

### 4.4 Assembler des textes

```
Afficher « ( » suivi de l'année de l'œuvre suivi de « ) ».        →  (1747)
Le libellé vaut catalogue de l'œuvre suivi de « : » suivi du titre.
Afficher n puis « œuvre(s) » puis de nom du compositeur.         →  3 œuvre(s) d'Anton Webern
Afficher « plus ancien » puis que nom du compositeur.            →  plus ancien qu'Anton Webern
```

- `a suivi de b` colle deux valeurs en un texte, sans espace. Un nombre s'y écrit comme `Afficher` l'écrit (§ 4.1) : `« P- » suivi de 49999` donne `P-49'999`, `« P- » suivi de 2026` donne `P-2026`. Le texte obtenu est celui qu'un lecteur voit, aussi dans une clé rangée en base ; le chercher demande la même écriture (`dont la pièce est « P-49'999 »`). Le résultat se range, se compare, s'affiche, comme celui de `sur` (§ 4.2). `suivi du`, `suivi de la`, `suivi d'` suivent les contractions et élisions ordinaires (§ 5.2).
- Chaque valeur s'écrit comme `Afficher` l'écrirait : un nombre au style du programme (§ 4.1), une date au format suisse, une année sans séparateur, `vrai` ou `faux`. Une valeur absente est une erreur (§ 16.9).
- `suivi de` lie moins fort que les opérations et que `sur` : `« x » suivi de a + 1`, `« x » suivi de nom sur 10`. Il ne rend jamais une condition : `Si « a » suivi de « b », …` est une erreur d'analyse.
- **Élision.** En tête d'un élément d'`Afficher`, ou juste après `suivi de`, `de x` et `que x` écrivent `de`/`d'` et `que`/`qu'` selon la première lettre du texte de `x` : élision devant une voyelle, accentuée ou non, `œ`, `æ` ou `y`, jamais devant un `h`. Le h muet (« d'Hélène ») et le h aspiré (« de Haendel ») ne se distinguent pas par l'orthographe : deviner romprait le déterminisme (charte, art. 4). `de 1` s'écrit `de 1`.
- `suivi` devient un mot réservé (§ 2.2), sauf après `de`, `du`, `des` ou `d'`, où il est un mot de nom *(2.12)* : `un tarif de suivi (nombre)`, `Afficher le tarif de suivi du soin suivi de « CHF ».` Aucune expression ne finit par `de` : l'opérateur n'y est jamais possible, et la lecture reste sans ambiguïté. Le formatage n'y met pas de crochets, la coloration de l'atelier ne le colore pas.
- Joindre les éléments d'un ensemble : `les couleurs jointes par « , »` (§ 13.9).
- En forme compacte : `a _suivi b`, `_de x`, `_que x`.

### 4.5 Travailler un texte

```
Afficher la longueur du nom.                                  →  13 (« Élodie Müller »)
Afficher le nom en majuscules.                                →  ÉLODIE MÜLLER
Pour chaque membre conservé dont le nom contient « mül », par nom :
Si le code commence par « CH », …
Le prix vaut le texte saisi en nombre.
```

- `la longueur de t` compte les caractères d'un texte, pas ses octets : `la longueur de « été »` vaut 3. C'est le seul champ d'un texte, comme `année` pour une date (§ 14.5) ; il ne réserve rien : un champ ou un calcul `longueur` déclaré l'emporte.
- `t en majuscules`, `t en minuscules` rendent un texte. Les lettres accentuées du français et des langues voisines changent avec les autres : `« Müller » en majuscules` donne `MÜLLER`, `« ŒUVRE » en minuscules` donne `œuvre`.
- `t en nombre`, `en nombre entier`, `en date`, `en année`, `en vrai ou faux` lisent un texte comme une réponse de l'utilisateur (§ 17) : virgule décimale et séparateurs de milliers (§ 1.2), `jour.mois.année` (§ 14.1), `oui`, `non`, `vrai`, `faux`. Les espaces de début et de fin tombent. Un texte qui ne convient pas est une erreur à l'exécution, avec le message de la relance : « « abc » n'est pas un nombre. » ; un texte vide : « Un texte vide n'est pas un nombre. »
- `en …` suit une valeur et se lie comme elle : `code en nombre + 1` ajoute 1 au nombre lu ; `« a » suivi de b en majuscules` ne met que `b` en majuscules ; `(« a » suivi de b) en majuscules`, les deux. Seul un texte se convertit : « « en majuscules » s'applique à un texte, pas à un nombre. »
- **Retirer** *(2.64)*. `t sans « . »` rend le texte `t` sans aucune occurrence de `« . »`, de gauche à droite : `« 756.1234.5678.97 » sans « . »` donne `7561234567897`. Il se lie comme `en …`, à la valeur qui le précède, et se répète : `le numéro sans « . » sans " "`. Il est suivi d'un texte, d'un nom entre crochets ou d'un nom avec son article ; un « sans » suivi d'autre chose reste un mot de nom (« un repas sans gluten »). Les refus : « « sans » s'applique à un texte, pas à un nombre. » ; « « sans » retire un texte vide : rien à retirer. » En forme compacte : `t _sans « . »`.
- **Contenir.** `t contient p`, `t commence par p`, `t finit par p`, et leurs négations `ne contient pas`, `ne commence pas par`, `ne finit pas par`, sont des conditions. Elles ne tiennent compte **ni des accents ni de la casse**, comme le tri des recherches (§ 16.4) : `« Élodie Müller » contient « MUL »` est vrai. Un texte contient le texte vide. L'égalité, elle, reste exacte (`=`). *(3.49)* **Les ligatures comptent pour leurs deux lettres**, dans les deux sens : `« œuvre » contient « OE »`, `« Oeuvre » contient « œ »`, `« ex æquo » finit par « aequo »`, `« Straße » contient « strasse »` sont vrais (`œ` : `oe`, `æ` : `ae`, `ß` : `ss`). Avant la 3.49, une ligature ne correspondait qu'à elle-même. Les conditions `dont` suivent, dans la base. Le tri (§ 13.12, § 16.4) et l'égalité ne changent pas : les index des bases conservées en dépendent (charte, art. 13). Deux textes sont attendus : « « contient » compare deux textes, pas un nombre. »
- Dans une condition `dont` (§ 16.4), elles s'appliquent à un champ `(texte)` : `dont le nom contient « mül »`, `dont la ville ne commence pas par « b »`. Un champ absent n'est jamais retenu (§ 16.9). Un autre type : « « âge » : contient, commence par et finit par s'appliquent à un texte. »
- Aucun mot réservé : `contient`, `commence`, `finit` et `en` ne comptent qu'après une valeur, et seulement suivis de ce qu'ils annoncent (`par`, `pas`, un texte, une cible de conversion). L'aide à la saisie (§ 8) propose `contient`, `commence par`, `finit par` après une valeur dont le type texte est connu à l'analyse.
- **Remplacer** *(2.81)*. `t en remplaçant « a » par « b »` rend le texte `t` où chaque occurrence de `« a »` devient `« b »`, de gauche à droite, sans revenir sur ce qui vient d'être remplacé : `« CQ CQ de HB9 » en remplaçant « CQ » par « appel »` donne `appel appel de HB9`. Il se lie comme `sans`, à la valeur qui le précède, et se répète : `t en remplaçant « - » par « » en remplaçant « a » par « x »`. Un remplaçant vide retire, comme `sans`. Les refus : « « en remplaçant » s'applique à un texte, pas à un nombre. » ; « « en remplaçant » cherche un texte vide : rien à remplacer. » ; « « par » attendu : « t en remplaçant « a » par « b » ». » En forme compacte : `t _remplaçant « a » _par « b »`.
- **Les mots d'un texte** *(2.81)*. `Pour chaque mot parmi les mots de t :` parcourt les mots de `t` dans l'ordre, **doublons compris** (« CQ CQ » fait deux tours, ce qu'un ensemble aurait fusionné, § 13.9) ; le texte est lu une fois, au début. Les mots sont séparés par les espaces, tabulations, retours à la ligne et espaces insécables (U+00A0, U+202F) ; la ponctuation reste collée au mot (« Neuf, ») et `sans « , »` l'ôte ; les marques invisibles de la relecture d'une transcription (U+2062 à U+2064, § 15.8) sont retirées des mots. `le nombre de mots de t` les compte. `de`, `d'` et `du` s'écrivent comme ailleurs : `les mots du texte`. Un texte vide n'a aucun mot. `les mots de t` est une liste (§ 13.10) : `Les morceaux valent les mots de t.` En forme compacte : `_pour_chaque m _parmi _mots t`, `_nombre_mots t`.
- Extraire un morceau d'un texte, le couper : § 4.6.
- En forme compacte : `t.longueur`, `t _en_majuscules`, `t _en_minuscules`, `t _en_nombre`, `t _en_nombre_entier`, `t _en_date`, `t _en_année`, `t _en_vrai_ou_faux` ; `t _inclut p`, `t _commence p`, `t _finit p`, et `_non (t _inclut p)`. `_contient` reste réservé au champ multiple (§ 16.13).

### 4.6 Découper un texte *(2.90)*

```
La réponse vaut « FA014074000; ».
Afficher (la réponse après « FA » avant « ; ») en nombre.                 →  14'074'000
Afficher les caractères 3 à 11 de la réponse.                             →  014074000
Afficher les 2 premiers caractères de la réponse puis le dernier caractère de la réponse.   →  FA ;
Afficher le 3e caractère de « été » puis la position de « 4 » dans la réponse.               →  é 5
Les cellules valent les morceaux de « Ana;Bob;;Zoé » séparés par « ; ».
Afficher le nombre de cellules puis le 4e élément des cellules.           →  4 Zoé
```

- Un **caractère** est une lettre, un chiffre, un signe, une espace : `« été »` en compte 3, comme `la longueur de` (§ 4.5). Le premier a le rang 1.
- **Un caractère.** `le 3e caractère de t`, `le 1er caractère de t`, `le premier caractère de t`, `le dernier caractère de t`, `le caractère de rang k de t`, comme les éléments d'une liste (§ 13.10). Le rang suit les règles du § 13.10 : un entier d'au moins 1. Au-delà : « Pas de 20e caractère : le texte n'en a que 12. » ; dans un texte vide : « Pas de premier caractère : le texte est vide. »
- **Un début, une fin.** `les 5 premiers caractères de t`, `les 3 derniers caractères de t`. Le nombre se calcule (`les n premiers caractères de t`, l'expression finit avant `premiers` ou `derniers`) ; c'est un entier positif ou nul, sinon : « Un nombre de caractères est un nombre entier positif ou nul, pas 2,5. » Un texte plus court se rend entier : `les 5 premiers caractères de « abc »` vaut `abc`, comme la fonction `GAUCHE` d'un tableur (citée de mémoire). C'est la règle de `sur` (§ 4.2), qui coupe sans se plaindre.
- **Un morceau.** `les caractères 3 à 7 de t` : du 3e au 7e, bornes comprises. Les bornes se calculent (`les caractères a à a + 3 de t` ; la première finit avant `à`, la seconde avant `de`, un calcul dans la seconde se parenthèse). Il faut 1 ≤ a ≤ b ≤ la longueur : « Les caractères 7 à 3 : la première borne dépasse la seconde. », « Pas de 20e caractère : le texte n'en a que 12. »
- **Avant, après.** `t après « FA »` rend ce qui suit la **première** occurrence de `« FA »` ; `t avant « ; »`, ce qui précède sa première occurrence. Ils se lient comme `sans` (§ 4.5), à la valeur qui précède, et s'enchaînent de gauche à droite : `r après « FA » avant « ; »` vaut `(r après « FA ») avant « ; »`. Ils sont suivis d'un texte, d'un nom entre crochets ou d'un nom avec son article. Absent du texte, le repère est une erreur, rattrapable par `Essayer` : « « ; » n'est pas dans « FA0140 » : vérifie-le d'abord avec « contient ». » Un programme qui découpe une réponse mal formée s'arrête au lieu de calculer sur un morceau faux (charte, art. 8). Un repère vide : « « après » cherche un texte vide : rien à trouver. »
- **Trouver.** `la position de « 4 » dans t` : le rang du premier caractère de la première occurrence, ou 0 si elle n'y est pas. 0 n'est pas une erreur : c'est la réponse à « où ? », et `Si la position de « x » dans t est nulle` se lit bien.
- **Couper.** `les morceaux de t séparés par « ; »` est une liste (§ 13.10) : les textes entre les séparateurs, dans l'ordre, **vides compris** (`« a;;b »` en donne trois, le deuxième vide), comme une ligne de tableur. Un texte vide donne un morceau vide ; un texte sans séparateur, un morceau, lui-même. Elle se range dans une liste : `Les cellules valent les morceaux de ligne séparés par « ; ».` Un séparateur vide : « « séparés par » attend un séparateur, pas un texte vide. »
- **Comparaison exacte.** `après`, `avant`, `la position de` et `séparés par` cherchent le texte tel qu'il est écrit, casse et accents compris, comme `=` et `en remplaçant`. Seuls `contient`, `commence par` et `finit par` les ignorent (§ 4.5).
- Sur autre chose qu'un texte : « « le 3e caractère de » s'applique à un texte, pas à un nombre. », de même pour chaque tournure ; une valeur absente est l'erreur habituelle (§ 16.9).
- Un calcul les emploie librement.
- Aucun mot réservé : `caractère`, `caractères`, `premiers`, `derniers`, `après`, `avant`, `position`, `morceaux`, `séparés` ne comptent qu'ainsi placés ; un nom, un calcul ou un champ déclaré l'emporte.
- En forme compacte : `_caractère(t ; 3)`, `_premier_caractère(t)`, `_dernier_caractère(t)`, `_premiers_caractères(t ; 5)`, `_derniers_caractères(t ; 3)`, `_caractères(t ; 3 ; 7)`, `t _après « FA »`, `t _avant « ; »`, `_position(« x » ; t)`, `_les c << _morceaux(t ; « ; »)`. Un rang constant revient en chiffres (`le 3e caractère`), un rang calculé en `le caractère de rang … de …`.

### 4.7 Le texte suivant *(2.93)*

```
Le rappel vaut le texte suivant :
    Bonjour {prénom du patient},

    Votre séance du {date de la séance en toutes lettres} à {heure de la séance}
    est confirmée. Le tarif reste de {tarif de la séance} CHF.

    Les {{accolades}} s'écrivent doublées.
Afficher le rappel.
```

- `le texte suivant :` en fin de ligne ouvre un **texte sur plusieurs lignes** : les lignes qui suivent, plus indentées, en sont le contenu, tel qu'écrit. Apostrophes, deux-points, guillemets, ponctuation : rien n'y est un mot du langage. Le texte finit à la première ligne non vide qui n'est plus indentée ; il remplace le point final de la phrase.
- Le retrait de la **première** ligne est celui du texte : il est retiré de chaque ligne, et un retrait plus grand reste (`      Merci.` sous des lignes à quatre espaces garde deux espaces). Les lignes vides du milieu restent ; celles de la fin tombent. Les lignes se séparent par un retour à la ligne, la dernière n'en a pas.
- **Les accolades.** `{expression}` insère une valeur, écrite comme `suivi de` l'écrit (§ 4.4) : un nombre au style du programme, une date au format suisse, une valeur absente est une erreur. L'expression tient sur une ligne : « Une expression entre accolades tient sur une ligne : « } » manque. ». Une seule expression : « « } » attendu : une seule expression entre accolades, « {prénom du patient} ». ». `{{` et `}}` écrivent une accolade ; une accolade fermante seule est une erreur.
- C'est une valeur comme une autre : elle se range (`vaut`, `devient`), s'affiche, se passe en argument. Elle finit toujours sa phrase : `Afficher le texte suivant :` puis le bloc.
- Sans lignes plus indentées : « « le texte suivant : » attend ses lignes à la suite, plus indentées. »
- `suivant`, après `le texte` et avant `:` en fin de ligne, ne compte qu'ainsi : une variable `texte` garde son sens (`Selon le texte :`). Aucun mot réservé.
- Le texte se compile comme une suite de `suivi de` : rien de nouveau dans la machine.
- Un texte entre guillemets tient toujours sur une ligne (§ 1.5) : le texte suivant est la seule manière d'écrire plusieurs lignes.
- En forme compacte : `_le rappel << _texte_suivant`, puis le même bloc, plus indenté, les accolades en forme compacte (`{patient.prénom}`) ; pas de `_fin`.

## 5. Décider

### 5.1 Comparaisons

Une comparaison s'écrit avec des mots ou avec un symbole (§ 1.6). L'arbre retient la forme écrite.

```
Si le total est supérieur à 100, …
Si le total > 100, …
```

| Tournure | Sens |
|----------|------|
| `est égal à` | = |
| `est différent de` | ≠ |
| `est inférieur à`, `est supérieur à` | <, > |
| `est inférieur ou égal à`, `est supérieur ou égal à` | ≤, ≥ |
| `est positif` | > 0 |
| `est négatif` | < 0 |
| `est nul` | = 0 |
| `est vrai`, `est faux` | valeur d'un booléen |

- **Sens courant, pas sens mathématique.** En mathématiques françaises, « positif » inclut zéro. GrymoiR suit la langue courante (charte, principe 2) : un solde nul n'est ni positif ni négatif.
- **Négation** : `n'est pas` devant toute tournure. `Si le solde n'est pas nul, …`
- **Accord** : l'adjectif s'accorde avec un nom de genre connu (`la quantité est positive`, `supérieure ou égale à`). Un désaccord produit une erreur qui donne la forme juste. Un adjectif accordé fixe le genre d'un nom encore libre, comme un article (§ 2.3). Avec un sujet qui n'est pas un nom seul (`3 est positif`, `x + 1 est supérieur à 2`), les deux formes sont admises.
- Une comparaison porte sur les valeurs : `1,0 = 1` est vrai. Seuls deux nombres se comparent par ordre (`<`, `≤`, `>`, `≥`) ; l'égalité compare aussi deux booléens.
- `vrai` et `faux` ne suivent pas `=` ni `≠` : la tournure est `est vrai`, `n'est pas faux`. *(3.44)* Le message la donne : « « = vrai » s'écrit « est vrai » : « Si le paiement est vrai, … » (§ 5.1). »
- Une comparaison ne s'enchaîne pas : `1 < x < 3` est une erreur. Écrivez `1 < x et x < 3`.

### 5.2 Contractions

- `à le` s'écrit `au`, `de le` s'écrit `du` : `est inférieur au prix`, `est différent du total`. L'article contenu dans la contraction se vérifie comme un article écrit (§ 2.3).
- `à le` et `de le` sont des erreurs avec correction : « « à le » s'écrit « au ». »
- `à la`, `à l'`, `de la`, `de l'`, `d'` s'écrivent normalement.

### 5.3 Et, ou

- `et`, `ou` relient deux conditions. `ou` est inclusif.
- Évaluation en court-circuit : si le premier membre suffit, le second n'est pas calculé. `Si x ≠ 0 et 1 ÷ x > 1` ne divise jamais par zéro.
- **Mélanger `et` et `ou` sans parenthèses est une erreur.** Écrivez `(A et B) ou C` ou `A et (B ou C)`.
- Un calcul seul n'est ni vrai ni faux : `x et 3` est une erreur.

### 5.4 Si

Forme courte, une phrase simple après la virgule :

```
Si le solde est négatif, afficher « Relance ».
Si le total > 100, afficher « grand ». Sinon, afficher « petit ».
```

Forme en bloc, ouverte par deux-points :

```
Si le total est supérieur à 100 :
    Le rabais devient 10.
    Le total devient total − rabais.
Sinon si le total est supérieur à 50 :
    Le rabais devient 5.
Sinon :
    Le rabais devient 0.
```

- La condition doit pouvoir être vraie ou fausse : une comparaison, `et`, `ou`, `vrai`, `faux`, ou un nom qui contient un booléen. `Si 3 + 4, …` est une erreur d'analyse ; un nom qui contient un nombre produit une erreur à l'exécution.
- La forme courte n'accepte qu'une phrase simple (`Le`, `La`, `L'`, `Afficher`).
- Un bloc commence à la ligne suivant les deux-points, plus indenté que la ligne du `Si`. Ses phrases s'alignent sur la même colonne ; une ligne moins indentée termine le bloc. Une ligne plus indentée sans bloc ouvert est une erreur. Les remarques échappent à la règle.
- `Sinon` s'aligne sur son `Si`, ou suit une forme courte sur la même ligne. `Sinon si` enchaîne une nouvelle condition.
- La première phrase du programme fixe la colonne de référence.
- **Portée** : un nom créé dans un bloc disparaît à la fin du bloc. Pour l'utiliser ensuite, créez-le avant le `Si`, puis modifiez-le dans les branches.
- Dans la boucle interactive, une ligne terminée par `:` ouvre un bloc ; une ligne vide le termine.

### 5.5 Booléens

- `vrai` et `faux` sont des valeurs : `Le test vaut le total > 100.` Elles s'affichent `vrai` et `faux`.
- Un booléen ne se calcule pas : `vrai + 1` est une erreur d'exécution.

## 6. Grammaire formelle (EBNF)

```
programme    = bloc ;
bloc         = { phrase } ;                      (* alignées sur une même colonne, § 5.4 *)
phrase       = création | modification | affichage | si | remarque
             | calcul | action | rendre | appel-action
             | tant-que | répéter | pour-chaque | sortir | passer | selon
             | classe | modif-champ | essayer | utiliser ;
utiliser     = "Utiliser" texte "." ;          (* § 21 : en tête du fichier, après les remarques *)
essayer      = "Essayer" ":" bloc-indenté "En" "cas" "d'" "échec" branche ;   (* § 18 *)
classe       = un nom "a" ":" un nom { "," un nom } "."
             | un nom "est" un ( nom | "chose" ) [ adjectifs ] "."
               [ un nom "a" ":" un nom { "," un nom } "." ] ;                  (* même classe *)
aptitude     = "une" "chose" adjectif [ "(" adjectif ")" ] "a" ":" un nom { "," un nom } "." ;
adjectifs    = adjectif { ( "," | "et" ) adjectif } ;
modif-champ  = article nom de base "devient" valeur ( "." | ":" initialisation ) ;
initialisation = { article nom "vaut" valeur "." } ;      (* indentée, après « un nouveau … : » *)
tant-que     = "Tant" "que" valeur branche ;
répéter      = "Répéter" expression "fois" branche ;
pour-chaque  = "Pour" "chaque" nom ( de | "du" ) expression à expression
               [ "par" "pas" de expression ] branche ;
sortir       = "Sortir" "de" "la" "boucle" "." ;
passer       = "Passer" "au" "tour" "suivant" "." ;
selon        = "Selon" valeur ":" { cas } [ autrement ] ;   (* cas et autrement indentés, alignés *)
cas          = "Cas" condition-de-cas { "ou" condition-de-cas } branche ;
autrement    = "Autrement" branche ;
condition-de-cas = de expression à expression | relation | expression ;
calcul       = article nom paramètres-de ( "vaut" valeur "." | ":" bloc-indenté ) ;
paramètres-de = "d'" un nom { "et" "d'" un nom } ;
action       = "Pour" nom [ un nom { "et" un nom } ] ":" bloc-indenté ;
un           = "un" | "une" ;
rendre       = "Rendre" valeur "." ;
appel-action = nom-d-action [ comparaison { "et" comparaison } ] "." ;
création     = article nom "vaut" valeur "." ;
modification = article nom "devient" valeur "." ;
affichage    = "Afficher" élément { "puis" élément } "." ;
si           = "Si" valeur branche [ "Sinon" ( si | branche ) ] ;
branche      = "," phrase-simple | ":" bloc-indenté ;
remarque     = "Remarque" ":" texte-libre fin-de-ligne ;
élément      = texte | valeur ;
valeur       = logique { "et" logique } | logique { "ou" logique } ;
logique      = "vrai" | "faux" | "(" valeur ")" | comparaison ;
comparaison  = expression [ comparateur expression | [ "n'" ] "est" [ "pas" ] relation ] ;
comparateur  = "=" | "≠" | "<" | ">" | "≤" | "≥" ;
relation     = ( "égal" | "égale" ) à expression
             | ( "différent" | "différente" ) de expression
             | ( "inférieur" | "inférieure" | "supérieur" | "supérieure" )
               [ "ou" ( "égal" | "égale" ) ] à expression
             | "positif" | "positive" | "négatif" | "négative" | "nul" | "nulle"
             | "vrai" | "vraie" | "faux" | "fausse" ;
à            = "à" | "au" ;
de           = "de" | "d'" | "du" ;
expression   = morceau { "suivi" ( "de" | "d'" | "du" ) morceau } ;   (* § 4.4 *)
morceau      = [ "de" | "que" ] somme [ "sur" somme [ "à" ( "gauche" | "droite" ) ] ] ;
somme        = terme { ( "+" | "−" ) terme [ unité ] } ;             (* unité : § 14.2 *)
unité        = "jour" | "jours" | "semaine" | "semaines" | "mois" | "an" | "ans" | "année" | "années" ;
terme        = unaire { ( "×" | "÷" ) unaire } ;
unaire       = "−" unaire | puissance ;
puissance    = base [ "^" unaire ] ;
base         = nombre | texte | date | heure | "aujourd'hui" | "maintenant" | fichier | nouveau | champ
             | liste | [ article ] ( nom | "[" nom "]" ) [ arguments ] | "(" expression ")" ;
fichier      = "le" "fichier" ( texte | "(" expression ")" ) ;
enregistrer  = "Enregistrer" expression "dans" valeur "." ;
gagner       = "Les" nom de base ( "gagnent" | "perdent" ) expression "." ;   (* nom : un champ multiple, § 16.13 *)
multiple     = "des" nom [ "(" nom ")" ] "(" nom ")" ;                          (* dans une entité : singulier, type *)
nouveau      = ( "un" ( "nouveau" | "nouvel" ) | "une" "nouvelle" ) nom [ "saisi" | "saisie" ] ;   (* § 19 *)
champ        = [ article ] nom de base ;          (* nom : un champ déclaré dans une classe *)
arguments    = de unaire { "et" de unaire } ;   (* seulement après le nom d'un calcul *)
article      = "le" | "la" | "l'" ;

(* Ajouts de la 3.22 : un résumé des phrases venues depuis la 1.0 ; le détail fait foi, au paragraphe cité. *)
phrase       = … | entité | écran | quand | ouvrir | fermer | exemple | scénario | geste | vérifier
             | gagner | enregistrer | conserver | supprimer | refuser ;
entité       = un nom "," ( "conservé" | "conservée" ) "," "a" ":" champ-décl { "," champ-décl } "." ;   (* § 16.1 *)
champ-décl   = un nom "(" type ")" { "," option-champ } | multiple ;
option-champ = "unique" | "facultatif" | "facultative" | valeur "au" "départ" | … ;          (* § 16.2 à § 16.20 *)
conserver    = "Conserver" expression "." ;                                                     (* § 16.3 *)
supprimer    = "Supprimer" expression [ "définitivement" ] "." ;                                (* § 16.9 *)
refuser      = "Refuser" texte "." | "Si" valeur "," "refuser" texte "." ;                     (* § 18.3 *)
liste        = "la" "liste" élément-liste { "et" élément-liste } ;                              (* § 13.10 *)
écran        = "L'écran" nom [ "," option-écran ] "montre" ":" élément-écran { "," élément-écran } "." ;   (* § 22.1 *)
élément-écran = un nom "(" type ")" { "," option-zone }
             | "un" "bouton" texte { "," option-bouton }
             | "le" "texte" texte | "la" "liste" "des" nom "conservés" [ "dont" valeur ] [ "," "avec" … ]
             | "la" "partie" texte | … ;                                                         (* § 22.1 à § 22.27 *)
option-bouton = "principal" | "destructif" | "en" "tuile" | "actif" "si" valeur | "visible" "si" valeur
             | "à" "confirmer" "par" texte [ "si" "l'écran" "est" "modifié" | "en" "tapant" texte ]
             | "au" "clavier" texte | "qui" "ferme" "l'écran" | … ;                             (* § 22.23 : 3.22 *)
quand        = "Quand" "on" ( "clique" "sur" texte | "choisit" un nom | "ouvre" | "ferme" | … )
               "dans" "l'écran" nom ":" bloc-indenté ;                                           (* § 22.2 *)
ouvrir       = "Ouvrir" ( "l'écran" nom | "la" "fiche" de expression | "le" "document" de nom ) "." ;   (* § 22.3 *)
fermer       = "Fermer" "l'écran" "." ;
annulable    = "L'écran" nom "permet" "d'annuler" "." ;                                         (* § 22.30, 3.67 *)
exemple      = "Exemple" ":" expression "donne" expression "." ;                                (* § 9.6 *)
scénario     = "Scénario" texte ":" bloc-indenté ;                                              (* § 9.7 *)
geste        = "On" ( "écrit" | "choisit" ) expression "dans" … "l'écran" nom "."
             | "On" "clique" "sur" texte "dans" "l'écran" nom "." | "On" "ferme" "l'écran" nom "."
             | "On" ( "confirme" | "renonce" ) "." | "On" "voit" "l'erreur" texte "dans" "l'écran" nom "."
             | "On" ( "annule" | "refait" ) "dans" "l'écran" nom "."                             (* § 22.30, 3.67 *)
             | "On" "déplace" expression "à" "l'image" expression "de" "la" "piste" expression "dans" "l'écran" nom "."    (* § 22.31, 3.69 *)
             | "On" "retaille" expression "à" "l'image" expression "pour" expression "images" "dans" "l'écran" nom "."  (* § 22.31, 3.69 *)
             | "On" "fond" expression "de" expression [ "images" ] "en" "entrée" "et" "de" expression [ "images" ] "en" "sortie" "dans" "l'écran" nom "."  (* § 22.31, 3.124 *)
             | "On" "est" "le" ( date | "(" expression ")" ) "." | … ;                          (* § 9.7 : 3.08 à 3.21 *)
vérifier     = "Vérifier" "que" valeur "." ;                                                     (* § 9.7 *)
```

Limites de cette notation :

- Les ajouts de la 3.22 résument : `…` marque les formes laissées au paragraphe cité, qui fait foi.

- `nom` se résout par plus longue correspondance parmi les noms déclarés (§ 2.2), ce que l'EBNF n'exprime pas.
- `"n'" "est" "pas"` : l'élision et `pas` vont ensemble ; `n'est` sans `pas` est une erreur.
- Une parenthèse ouvre un groupe logique si elle contient, à son premier niveau, une comparaison, `et`, `ou`, `vrai` ou `faux` ; sinon elle groupe un calcul.
- L'alignement des blocs et la règle « pas de mélange de `et` et `ou` » ne s'expriment pas en EBNF (§ 5.3, § 5.4).
- Qu'un nom désigne une variable, un calcul ou une action dépend des déclarations qui précèdent (§ 9.5).
- Les équivalents ASCII des opérateurs (§ 1.4) sont traités au lexer.

---

## 7. Messages d'erreur de référence

| Situation | Message |
|-----------|---------|
| Nom inconnu proche d'un nom connu | « `totl` inconnu, voulais-tu `total` ? » |
| `vaut` sur un nom existant | « `total` existe déjà (ligne 3). Pour le modifier, écris : Le total devient … » |
| `devient` sur un nom inconnu | « `total` n'existe pas. Pour le créer, écris : Le total vaut … » |
| Genre contradictoire | « `total` est masculin (déclaré ligne 3) » |
| Division par zéro | « Division par zéro. » (position de l'opérateur `÷`) |
| Résultat démesuré | « Nombre trop grand : un résultat est limité à 1000 chiffres. » |
| Exposant non entier | « Exposant non entier : la puissance n'accepte qu'un exposant entier (2 ^ 3, 2 ^ −1). » |
| Phrase sans point final hors boucle interactive | « Point final manquant (ligne 5) » |
| Jeton inattendu | « « 2 » inattendu, attendu : un opérateur ou un point final. » |
| Article sans nom | « Nom attendu après « le ». » |
| Remarque mal placée | « Une remarque doit commencer une ligne : passe à la ligne avant « Remarque : ». » |
| Parenthèse non refermée | « Parenthèse fermante manquante : la parenthèse ouverte ligne 2, colonne 11 n'est pas refermée. » |
| Mot réservé dans un nom | « « et » est un mot réservé : pour l'utiliser dans un nom, écris [frais de port et emballage]. » |
| Accord | « « quantité » est féminin (déclaré ligne 1) : écris « positive ». » |
| Contraction | « « à le » s'écrit « au ». » |
| Mélange de `et` et `ou` | « « et » et « ou » mélangés sans parenthèses : écris « (A et B) ou C » ou « A et (B ou C) » selon le sens voulu. » |
| Condition arithmétique | « Condition attendue après « Si » : une comparaison, par exemple « Si le total est supérieur à 100 ». Un calcul seul n'est ni vrai ni faux. » |
| Condition non booléenne (exécution) | « Condition ni vraie ni fausse : la valeur est un nombre. » |
| Indentation | « Indentation inattendue : seul un bloc ouvert par « : » s'indente. » |
| `Sinon` mal placé | « « Sinon » doit être aligné sur son « Si ». » |
| Variable lue dans un calcul | « « taux » n'est pas visible dans un calcul : un calcul ne voit que ses paramètres. Passe la valeur en paramètre. » |
| Nombre d'arguments | « « carré » attend 1 paramètre, 2 donnés. » |
| Calcul sans `Rendre` final | « Le calcul « valeur » doit se terminer par « Rendre … ». » |
| Affichage dans un calcul | « Un calcul n'affiche rien : il rend une valeur. Pour afficher, écris une action. » |
| Compteur modifié | « « mois » est le compteur de la boucle : il avance tout seul et ne se modifie pas. » |
| Nombre de tours (exécution) | « Nombre de tours invalide : un entier positif ou nul est attendu, pas 2,5. » |
| Pas nul (exécution) | « Pas nul : la boucle ne finirait jamais. » |
| Hors d'une boucle | « « Sortir de la boucle » hors d'une boucle. » |
| Cas après Autrement | « « Autrement » vient après tous les cas. » |
| Interruption (exécution) | « Interrompu (Ctrl+C). » |
| Année hors du champ (analyse ou exécution) | « Le champ « composition » attend une année (de 1 à 9999), pas 2,5. » |
| Calcul sur une année (exécution) | « On n'additionne pas deux années. » |
| Entité nommée comme un type | « « année » est un type : une entité ne peut pas porter ce nom. » |
| Date impossible | « Le 31 février 2026 n'existe pas. » |
| Date mal écrite | « Date mal formée « 21.9.26 » : écris jour.mois.année, l'année sur quatre chiffres (21.09.2026). » |
| Deux dates additionnées (exécution) | « On n'additionne pas deux dates. » |
| Décalage non entier (exécution) | « Une date se décale d'un nombre entier de jours. » (de semaines, de mois, d'années) |
| Durée seule | « Une durée ne se range pas seule : elle s'ajoute à une date ou s'en retire, « d + 3 mois », « d − 1 an ». » |
| Accord d'une unité | « Accord : « 2 ans ». » |
| Durée sur autre chose qu'une date (exécution) | « Des mois s'ajoutent à une date, pas à un nombre. » ; « Une année se décale d'années, pas de mois. » |
| Hors du calendrier (exécution) | « Date hors du calendrier : du 01.01.0001 au 31.12.9999. » |
| `aujourd'hui` dans un calcul | « Un calcul ne dépend pas du jour : passe la date en paramètre. » |
| Fichier absent (exécution) | « Fichier « photos/ana.jpg » introuvable ou illisible. » |
| Écrasement (exécution) | « « copie.jpg » existe déjà : il n'est jamais écrasé. » |
| Fichier lu dans un calcul | « Un calcul ne lit pas le disque : lis le fichier dans une action. » |
| Champ d'entité sans type | « Type attendu entre parenthèses : « un nom (texte) ». » |
| Type d'une valeur (analyse ou exécution) | « Le champ « solde » attend un nombre, pas un texte. » |
| Lien vers une classe ordinaire | « « personne » n'est pas une entité : un lien pointe vers une entité conservée. » |
| Objet incomplet (exécution) | « Le champ « nom » n'a pas de valeur : un client incomplet ne se conserve pas. » |
| Lien vers un objet non conservé | « Le champ « parrain » désigne un client qui n'est pas conservé : conserve-le d'abord. » |
| Unicité | « « licence » est unique : un autre client conservé a déjà « A-1 ». » |
| Suppression refusée | « Ce client est encore désigné par le champ « parrain » de 2 clients. » |
| Champ nouveau sans valeur de départ | « « pays » est nouveau, et 12 clients sont déjà conservés : donne-lui une valeur de départ, après son type : « (texte), … au départ ». » |
| Champ retiré | « « pays » a disparu de « client » : 12 valeurs conservées seraient perdues. … » |
| Recherche sans résultat unique | « 3 clients conservés répondent à cette condition : « le client conservé dont … » en attend un seul. » |
| Condition « dont » mal formée | « Une condition « dont » compare un champ du client à une valeur : « dont le solde est négatif ». » |
| Classe inconnue | « Classe « fournisseur » inconnue. » |
| Champ hérité redéclaré | « « nom » est déjà un champ hérité de « personne ». » |
| Version en double | « « saluer » existe déjà pour « personne ». » |
| Aucune version (exécution) | « Aucune version de « saluer » pour une ville. » |
| Accord d'une aptitude | « Accord : « personne horodatée ». » |
| Conflit d'aptitudes | « « décrire » est défini par les aptitudes « horodatée » et « numérotée » de « membre » : définis sa version pour « membre » afin de trancher. » |
| Accord de « nouveau » | « « client » est masculin : écris « un nouveau client ». » |
| Champ modifié avec `vaut` | « Un champ se modifie avec « devient » : « Le solde du client devient … ». » |
| Champ absent (exécution) | « Un client n'a pas de champ « montant ». » |
| Champ vide (exécution) | « Le champ « solde » n'a pas de valeur. » |
| Pas un objet (exécution) | « « nom » : la valeur n'est pas un objet, c'est un nombre. » |
| Champ multiple lu comme une valeur | « « genres » est un champ multiple, pas une valeur : il se lit avec « Pour chaque genre de … » ou « le nombre de genres de … », et change avec « Les genres de … gagnent … ». » |
| Champ multiple facultatif, unique, avec valeur de départ | « « genres » est multiple : il n'est pas facultatif, un ensemble vide lui suffit. » |
| Objet non conservé qui gagne (exécution) | « Une œuvre qui n'est pas conservée ne gagne rien : ses « genres » vivent dans la base. Conserve-la d'abord. » |
| Élément de la corbeille (exécution) | « Le champ « genres » gagnerait un genre supprimé : rétablis-le d'abord. » |
| Ambiguïté d'une relation (exécution) | « Plusieurs champs relient une œuvre à une personne : « compositeur » et « interprètes ». Précise avec « dont … est le compositeur » ou « dont … est parmi les interprètes ». » |
| `Essayer` sans son bloc d'échec | « « Essayer » attend son « En cas d'échec », aligné sur lui : une erreur ne passe jamais sous silence. » |
| Motif hors du bloc d'échec | « « le motif de l'échec » ne s'emploie que dans un bloc « En cas d'échec ». » |
| Récursion sans fin (exécution) | « Trop d'appels imbriqués : plus de 1000. Une formule s'appelle-t-elle sans fin ? » |

Chaque message est précédé du fichier, de la ligne et de la colonne (charte, art. 8) : `facture.grym:7:18 : erreur : Division par zéro.`

---

## 8. Suites attendues

À chaque position, l'analyseur calcule l'ensemble exact des suites valides (charte, art. 9).

- Catégories : début de phrase (`Le`, `La`, `L'`, `Afficher`, `Si`, `Pour`, `Remarque :`, et les actions déclarées, avec une majuscule), nombre, nom déclaré, nouveau nom, parenthèse, négation, texte, `vrai` et `faux`, opérateurs, comparaisons (`est`, `n'est pas`, symboles), `et` et `ou`, parenthèse fermante, `vaut` et `devient`, `,` et `:` après une condition, `puis`, point final.
- Après `est`, les tournures accordées au genre du sujet (`supérieure à`, `positive`…) ; après `supérieur`, `à`, `au` ou `ou`.
- `Tant que`, `Répéter`, `Pour chaque`, `Selon` et `Essayer` en début de phrase ; dans une boucle, `Sortir de la boucle` et `Passer au tour suivant`.
- Après le nom d'un calcul, `de` ou `du`. Dans un calcul, seuls ses paramètres, ses noms locaux et les formules sont proposés.
- S'y ajoutent les mots qui prolongent un nom composé déclaré : après `prix`, `unitaire` si `prix unitaire` existe.
- Dans un écran (§ 22) *(1.85)* : au début d'un élément, les tournures qui le commencent (`un bouton «`, `le texte «`, `la liste des`, `le graphique des`, `l'image «`, `l'image de`, les blocs), selon le bloc ouvert : dans un menu, `un bouton «` seulement ; dans `les onglets`, `l'onglet «` seulement ; `le menu «` au premier niveau seulement. Un premier mot déjà écrit (`le`, `l'`, `un`…) fait proposer la suite de chaque tournure. Après la virgule d'un élément, ses états, accordés à son genre (`facultative`, `active si`, `visible si`…), et, dans un bloc libre, ce qui reste de sa place et de sa taille (`à`, `large de`, `haut de`). Après la virgule d'une liste, `par` et `avec` ; d'un graphique, `par`, `avec la somme de`, `en secteurs` ; après `par`, les champs de l'entité *(1.90)*.
- Premier usage : les messages d'erreur (« `« 2 » inattendu, attendu : un opérateur ou un point final.` »).
- Second usage : l'aide à la saisie. Les suites sont calculées à la position du curseur ; si un mot est en cours de frappe, seules les suites qui le prolongent sont proposées, sans tenir compte de la casse.

Limites de la v0.1 :

- Une erreur placée avant le curseur supprime les suggestions. La reprise sur erreur viendra avec le serveur d'aide à la saisie (charte, art. 12, v0.4).
- Un nom entre crochets en cours de frappe n'est complété que sur son premier mot.
- Après un article, les noms proposés ne sont pas filtrés par genre.

---

## 9. Formules

Une formule est un calcul, qui vaut quelque chose, ou une action, qui fait quelque chose.

### 9.1 Calculs

Un calcul se définit comme il s'utilise :

```
Le carré d'un nombre vaut nombre × nombre.
Afficher le carré de 7.                        →  49
```

En bloc, quand il faut plusieurs étapes, chaque chemin se termine par `Rendre` :

```
La valeur absolue d'un nombre :
    Si nombre est négatif, rendre −nombre.
    Rendre nombre.
```

- Appel : `le carré de 7`, `la moyenne de 4 et de 6`, `le carré du prix` (contraction, § 5.2). L'article est facultatif ; s'il est écrit, il s'accorde avec le genre du calcul.
- Un argument se lie plus fort que les opérateurs : `le carré de 3 + 1` vaut 10. Pour passer une somme, parenthésez : `le carré de (3 + 1)`.
- *(3.19)* Un argument peut être `vrai`, `faux` ou une condition entre parenthèses, comme pour une action (§ 9.2) : `l'inverse de vrai`, `l'inverse de (faux)`, `l'inverse de (x > 2)`. Avant la 3.19, ces trois formes étaient refusées (« « vrai » inattendu »).
- `et` suivi de `de`, `d'` ou `du` continue la liste des arguments ; sinon c'est le `et` logique. *(3.47)* Cela vaut aussi entre parenthèses : `(la moyenne de 4 et de 6) + 2` vaut 7. Avant la 3.47, cette parenthèse passait pour une condition, à cause de son `et`, et la phrase était refusée (« « + » inattendu »).
- Un calcul en bloc se termine par une phrase `Rendre` au premier niveau de son bloc.

### 9.2 Actions

```
Pour relancer un client :
    Si le client est négatif, afficher « Relance ».

Relancer le client.
```

- Une action s'écrit en bloc, après `Pour` et son nom (un ou plusieurs mots, à l'infinitif).
- Appel : le nom de l'action commence la phrase, suivi des arguments séparés par `et`. Chaque argument est une comparaison ou une expression ; un `et` logique dans un argument demande des parenthèses. *(2.38)* Entre parenthèses, l'argument est un groupe logique, comme dans une condition : `Encaisser la dette et le jour et (le reste > 1 et le dé ≤ 15).` La 2.37 le refusait encore (« Parenthèse fermante manquante ») ; l'essai de charge de Praxis l'a révélé.
- Une action ne rend rien : `Rendre` y est une erreur.
- *(2.31)* Un nom qui finit par `de` devant son premier paramètre s'écrit avec l'élision : `Pour acquitter le solde d'un relevé :`. L'appel contracte comme partout : `Acquitter le solde du relevé.`, `… de 4.`, `… d'Anne.`, `… des notes.`

### 9.3 Paramètres

- L'article indéfini déclare un paramètre et fixe son genre : `d'un nombre` (calcul), `un client` (action), `une remise` (féminin).
- Plusieurs paramètres : `d'un premier nombre et d'un second nombre`, `un montant et une remise`.
- Dans le corps, un paramètre se nomme comme tout autre nom : `nombre`, `le nombre`. Deux paramètres d'une même formule portent des noms distincts.

### 9.3 bis Paramètres facultatifs *(2.98)*

```
Pour relancer un client, avec un délai de 30 et un ton de « poli » :
    Afficher nom du client puis délai puis ton.

Relancer le client.                                           →  Ana 30 poli
Relancer le client, avec le ton de « ferme ».                 →  Ana 30 ferme
Relancer le client, avec le délai de 10 et le ton de « ferme ».
```

- Une **action** peut avoir des paramètres facultatifs : après ses paramètres, `, avec` puis `un délai de 30`, `une remise de 0`, séparés par `et` ; et avant `, dans l'écran …` (§ 22.2) s'il y en a un. Dans le corps, ils se nomment comme les autres paramètres.
- **La valeur de départ est une constante** : un texte, un nombre (négatif compris), une date, une heure, vrai ou faux, comme celle d'un champ d'entité (« « Suisse » au départ », § 16.7). Une durée n'en est pas une, puisqu'elle ne vit pas seule (§ 14) : un délai en jours s'écrit `un délai de 30`. Le nom va jusqu'au `de` qui précède la constante : `un délai de paiement de 30` nomme « délai de paiement ».
- **À l'appel**, après les arguments : `, avec le délai de 10`, plusieurs séparés par `et`, dans l'ordre qu'on veut, chacun avec son article (`le`, `la`, `l'`) ; `de` se contracte (`avec le ton du message`). Un facultatif omis prend sa valeur de départ. Quand deux noms commencent pareil (`délai`, `délai de paiement`), le plus long l'emporte.
- **Les refus** : un nom inconnu (« « relancer » a pour facultatifs « délai » ou « ton », suivis de « de » et de leur valeur : « , avec le délai de … ». »), un facultatif donné deux fois, sans article, une valeur de départ qui n'est pas une constante, un facultatif qui porte le nom d'un paramètre. Le compte des arguments ne compte que les paramètres obligatoires : « « relancer » attend 1 paramètre (et des facultatifs, après « , avec »), 0 donné. »
- **La machine ne change pas** : l'appel lui passe tous les paramètres, la valeur de départ d'un facultatif omis étant recopiée à la compilation. Une action à facultatifs se compile et s'exécute comme une action ordinaire.
- La forme canonique n'écrit que les facultatifs écrits, dans l'ordre de la déclaration.
- Les **calculs** n'en ont pas : leur appel (`le carré de 7`) n'a pas de virgule où loger `, avec`.
- En forme compacte : `_action relancer(_un client ; _un délai << 30 ; _un ton << « poli »)`, et à l'appel `relancer(c ; ton << « ferme »)`. La forme compacte n'écrit pas le genre du facultatif à l'appel : la forme littéraire reprend celui de la déclaration.

### 9.4 Pureté et visibilité

- **Un calcul ne voit que ses paramètres, ses noms locaux, les formules et la base, en lecture.** Les variables du programme lui sont invisibles, il n'affiche rien, n'appelle pas d'action et n'écrit jamais dans la base. Même entrée, même résultat, l'état de la base au moment de l'appel faisant partie de l'entrée : deux appels sans écriture entre eux rendent la même valeur. `Le solde d'un compte vaut la somme des débits des lignes du compte − …` est un calcul.
- **Une action voit et modifie les variables du programme.** Elle peut afficher et appeler d'autres formules.
- Un nom créé dans une formule lui est local et disparaît à la fin de l'appel.

### 9.5 Règles de définition

- Une formule se définit au premier niveau du programme, hors de tout bloc, et avant son premier usage.
- Une formule peut s'appeler elle-même (récursion). Au-delà de 1000 appels imbriqués, l'exécution s'arrête avec une erreur.
- Un calcul ne se modifie pas (`devient` est une erreur) ; un nom de formule ne se réutilise pas.
- Une action qui échoue n'écrit rien (charte, art. 7) : comme toute exécution, elle est annulée par le journal (docs/vm.md, § 6).
- Dans la boucle interactive, une formule définie par une saisie ratée n'existe pas.

---

### 9.6 Exemples

```
Le carré d'un nombre vaut nombre × nombre.
Exemple : le carré de 7 vaut 49.
Exemple : le carré de −1,5 vaut 2,25.
```

- `Exemple : expression vaut résultat.` dit ce qu'une formule doit rendre. C'est de la documentation qui se vérifie : elle montre au lecteur comment s'emploie la formule, et `grym exemples` la contrôle.
- `grym lancer` ignore les exemples. `grym exemples fichier.grym` ne fait que les vérifier : il compile les déclarations (classes, formules, règles, fichiers utilisés) et les exemples, et n'exécute rien d'autre ; la base est vide, en mémoire, jamais celle du programme.
- Chaque exemple s'affiche, juste ou faux, avec sa ligne : `✓ ligne 2 : le carré de 7 vaut 49`, `✗ ligne 3 : le carré de 2 vaut 5 ; obtenu : 4`, ou `✗ … ; erreur : …` si le calcul échoue. Puis le bilan : « 3 exemples, 2 justes. » La commande réussit si tous sont justes ; un script ou l'intégration continue peuvent s'en servir.
- L'égalité est celle des ensembles (§ 13.9) : `2` vaut `2,0`, un texte se compare exactement, un objet par identité.
- Un exemple se place au premier niveau du fichier. Son expression se lit comme dans un calcul (§ 9.4) : formules, constantes et base en lecture, jamais les variables du programme, ni `aujourd'hui`. Un exemple qui dépend du jour ne serait plus vrai demain.
- Aucun mot réservé : `Exemple` ne commence une phrase que suivi de « : ».
- En forme compacte : `_exemple carré(7) << 49`.

### 9.7 Scénarios *(3.05)*

```
Scénario « une relance se crée » :
    Le c vaut un nouveau client :
        Le nom vaut « Ana ».
    Conserver le c.
    Relancer le c.
    Vérifier que le nombre de relances conservées = 1.
```

- **Un scénario** éprouve ce que les exemples (§ 9.6) ne peuvent pas : des actions, la base, les règles. `Scénario « titre » :` et son bloc, au premier niveau ; un titre par scénario (« Le scénario « a » existe déjà : chacun a son titre. »).
- **`Vérifier que condition.`** : fausse, le scénario échoue, à sa ligne : « Vérification fausse : le nombre de relances conservées = 3. » Elle ne s'écrit que dans un scénario.
- **`grym scenarios fichier.grym`** joue chaque scénario **seul, sur une base neuve en mémoire** : ce qu'un scénario conserve, le suivant ne le voit pas, et la base du programme n'est jamais touchée. Le programme lui-même ne s'exécute pas : seules ses déclarations (classes, entités, aptitudes, types, contrats, calculs, actions, règles, fichiers utilisés) sont compilées. Chaque scénario s'affiche, `✓ « une relance se crée »` ou `✗ « un échec se voit » : fichier:25:5 : Vérification fausse : …`, puis le bilan : « 3 scénarios, 2 réussis. » La commande réussit si tous réussissent : un script ou l'intégration continue s'y fie. Les règles (§ 16.14) se vérifient à la fin du scénario comme à la fin d'un programme.
- **Ce qu'un scénario voit** : les déclarations du programme, et ses propres noms, qui disparaissent avec lui. Les variables du programme lui sont invisibles, puisque le programme ne s'exécute pas (« « total » est une variable du programme : un scénario ne la voit pas … Crée-la dans le scénario. »).
- **Les gestes** *(3.08)* : un scénario ouvre des écrans, joués par des gestes préparés **avant** `Ouvrir`, puisque l'ouverture attend jusqu'à la fermeture :
  ```
  On écrit « Ana Roth » dans le nom de l'écran de saisie.
  On choisit « Suisse » dans le pays de l'écran de saisie.
  On choisit le p dans l'écran liste.
  On clique sur « Enregistrer » dans l'écran de saisie.
  On ferme l'écran de saisie.
  Ouvrir l'écran de saisie.
  ```
  `On écrit` va dans une zone ; `On choisit` une valeur d'une zone à choix, ou un objet conservé d'une liste de l'écran ; `On clique sur « B »` ; `On ferme l'écran`. Chaque geste nomme son écran : il est joué quand cet écran attend, dans l'ordre écrit ; un écran qui ouvre un autre écran reçoit ses gestes à son tour. Quand il n'y a plus de geste, l'écran se ferme seul.
  - **Un geste impossible arrête le scénario**, à sa ligne : un bouton inactif ou caché (« Geste de la ligne 28 : « Enregistrer » est inactif dans l'écran de saisie : le geste ne peut pas se faire. »), une zone en lecture seule, un choix hors de la liste, un objet qu'aucune liste ne montre, un geste destiné à un autre écran que celui qui attend. Un geste préparé qu'aucun écran ne reçoit est une erreur aussi. Une erreur qu'un événement montre dans l'écran (`Refuser`) arrête le scénario, avec son message.
  - Un bouton inconnu se signale dès l'analyse. Un geste hors d'un scénario est refusé.
  - **Le refus attendu** *(3.19)* : `On voit l'erreur « Pas de Zut » dans l'écran de saisie.`, juste après le geste qui doit être refusé. L'erreur que l'écran montre (un `Refuser`, une zone obligatoire vide) doit **contenir** ce texte ; elle est alors consommée et le scénario continue. Trois échecs, à sa ligne : un autre message (« Geste de la ligne 26 : l'écran de saisie a montré « Pas de Zut ici. », pas « Autre chose ». »), aucune erreur (« … n'a montré aucune erreur ; « Pas de Zut » était attendue. ») ; une erreur sans `On voit l'erreur` arrête le scénario comme avant. En forme compacte : `_on_voit « Pas de Zut » _écran de_saisie`.
  - En forme compacte : `_on_écrit X _dans nom _écran de_saisie`, `_on_choisit X [_dans pays] _écran …`, `_on_clique « B » _écran …`, `_on_ferme _écran …`.
- **L'agenda** *(3.12)* : `On choisit le créneau du 05.11.2026 à 10:30 dans l'écran du calendrier.` est un clic dans la grille, hors des objets (`Quand on choisit un créneau`) ; `On déplace la séance au 06.11.2026 à 14:15 dans l'écran du calendrier.` glisse un objet de l'agenda et le dépose (`Quand on déplace une séance`). Le jour et l'heure sont des expressions (`à aujourd'hui à 15:30`). Un écran sans agenda, ou un objet que l'agenda ne montre pas, arrête le scénario. En forme compacte : `_on_créneau 05.11.2026 ; 10:30 _écran …`, `_on_déplace s ; 06.11.2026 ; 14:15 _écran …`.
- **La date du jour** *(3.21)* : `On est le 15.03.2027.` fixe `aujourd'hui` pour la suite du scénario, écrans et actions compris ; une expression se met entre parenthèses (`On est le (aujourd'hui + 1 jour).`). Sans elle, `aujourd'hui` est celui de l'horloge, et un scénario qui en dépend peut casser un 31 décembre sans qu'une ligne ait changé. Seulement dans un scénario ; une valeur qui n'est pas une date échoue à sa ligne. `maintenant` (l'heure) reste celle de l'horloge. Forme compacte : `_on_est 15.03.2027`.
- **Le temps qui passe** *(3.52, § 23.6)* :
  - `On est le 15.03.2027 à 6:00.` fixe aussi `maintenant` ; c'est le moment du scénario, et la naissance de ses échéances (une occurrence passée avant lui ne se rattrape pas). Une heure qui n'existe pas devient la première minute qui existe. Sans `à`, rien ne change, et une heure fixée auparavant redevient celle de l'horloge. Une valeur qui n'est pas une heure : « « On est le … à … » attend une heure : « On est le 15.03.2027 à 6:00. » »
  - `On attend jusqu'au 15.03.2027 à 7:05.` : l'ordinateur reste allumé. Chaque occurrence due après le moment du scénario et jusqu'à celui-ci se joue, dans l'ordre du temps (au même instant, dans l'ordre du programme), chacune dans son essai ; `aujourd'hui` et `maintenant` valent son moment. Le scénario est ensuite à ce moment. Au-delà de 1'000 occurrences : « Ce temps ferait jouer 2'880 occurrences : un scénario en joue 1'000 au plus. »
  - `On rallume l'ordinateur le 19.03.2027 à 9:00.` : il était éteint depuis le moment du scénario. Chaque échéance en retard se rattrape une fois, avec la dernière occurrence due pour `la date prévue` ; `aujourd'hui` et `maintenant` sont ceux du réveil.
  - Les deux partent d'un moment connu : « « On attend » part d'un moment connu : écris d'abord « On est le 15.03.2027 à 6:00. ». » ; le temps ne recule pas : « Le 14.03.2027 à 7:05 est avant le moment du scénario, le 15.03.2027 à 6:00 : le temps ne recule pas. »
  - `On dépose le fichier « essais/court.wav » dans « à classer ».` *(3.54, § 23.8)* joue tout de suite l'arrivée de ce fichier dans le dossier surveillé, dans son essai, comme le veilleur le ferait, sans toucher au disque : le fichier est lu (un chemin relatif part du dossier du programme, § 15.2), rien n'est écrit, et le dossier n'a pas besoin d'exister. Le même fichier déposé deux fois n'est traité qu'une fois (ce qui l'identifie, § 23.8). Le dossier est celui d'une échéance du programme, sinon : « Aucune échéance ne surveille « ailleurs » : « Quand un fichier arrive dans « ailleurs » : ». » ; un fichier absent arrête le scénario. Le fichier et le dossier s'écrivent entre guillemets : « « On dépose le fichier « essais/court.wav » dans « à traiter ». » attendu : le fichier et le dossier, entre guillemets. » Une action déclarée dont le nom commence par `on dépose` (ou `on attend`, `on rallume`) garde son appel. Forme compacte : `_on_dépose « essais/court.wav » _dans « à classer »`.
  - `On choisit le fichier « essais/voix.wav » dans la prise de voix de l'écran du montage.` *(3.115)* remplit une zone de fichier, d'image ou de son : le fichier est lu sur le disque, la zone reçoit ses octets et son nom, et `Quand on change …` se joue. Avant, le geste s'analysait mais la zone restait vide (« Choisis un fichier. »).
  - `On voit l'échec « Division par zéro ».`, juste après le geste qui joue l'occurrence qui doit échouer (un par échec, dans l'ordre) : l'échec doit **contenir** ce texte. Sinon : « L'échéance « chaque jour à 7:00 » a échoué avec « Division par zéro. », pas « Calendly ». » ; ou « Aucune échéance n'a échoué : « zéro » était attendu. » Un échec qu'aucun `On voit l'échec` ne suit arrête le scénario, avec son texte.
  - Forme compacte : `_on_est 15.03.2027 ; 6:00`, `_on_attend 15.03.2027 ; 7:05`, `_on_rallume 19.03.2027 ; 9:00`, `_on_voit_échec « … »`. Hors d'un scénario, refusés comme tout geste.
- **L'état de départ** *(3.12)* : les créations de premier niveau du programme (`La grille de l'agenda vaut …`, `La pièce en cours vaut absent.`) s'exécutent avant chaque scénario, dans l'ordre écrit : un écran ou une action qui les lit les trouve. Les autres phrases du programme (afficher, ouvrir, appeler) ne s'exécutent pas, et ses variables restent invisibles au scénario.
- **Les confirmations** *(3.09)* : un bouton `à confirmer par « … »` (§ 22.23) pose sa question ; le geste qui suit le clic y répond, `On confirme.` ou `On renonce.` (rien ne se passe alors). Sans réponse : « Geste de la ligne 32 : « Supprimer » demande une confirmation (« Supprimer ce patient ? ») : écris « On confirme. » ou « On renonce. » juste après le clic. » Une réponse sans question est une erreur aussi.
- **Les documents** *(3.09)* : un scénario les fabrique sans PDF réel (la page du document en tient lieu) et ne les montre nulle part. **`les documents sortis`** est la liste des titres des documents ouverts (`Ouvrir le document de quittance.`), dans l'ordre, *(3.173)* chacun en français, quelle que soit la langue du document (§ 26.6), comme un bouton se clique par son nom français ; elle se range, puis se lit par rang : `Les docs valent les documents sortis.`, `Vérifier que le premier élément des docs = « Quittance ».` (la 3.09 donnait ici `est parmi`, qui ne s'emploie encore que dans une condition `dont` : l'exemple était faux, corrigé à la 3.10). Un document fabriqué pour être rangé (`L'exemplaire de la q devient le document de quittance.`) n'est pas sorti ; un exemplaire gardé qu'on rouvre (`Ouvrir l'exemplaire de la f.`, un fichier) n'en fait pas sortir un nouveau : la liste dit ce qui a été fabriqué et montré. Hors d'un scénario, `les documents sortis` est refusé.
- **Le presse-papiers** *(3.75)* : **`le presse-papiers`** est le dernier texte qu'un `Copier … dans le presse-papiers.` (§ 22.22) a donné pendant le scénario, ou absent s'il n'y en a eu aucun. Un nouveau `Copier` le remplace ; un `Copier` refusé (texte absent) ne le change pas. `Vérifier que le presse-papiers = « Bonjour ».`, `Vérifier que le presse-papiers commence par « Rendez-vous ».`, `Vérifier que le presse-papiers est absent.` Hors d'un scénario, il est refusé : « « le presse-papiers » se lit dans un scénario (§ 9.7) : un programme le remplit, il ne le lit pas. » Forme compacte `_presse_papiers` ; instruction `PRESSE_PAPIERS` (157, `docs/vm.md`).
- **Ce qu'il ne fait pas** : ouvrir une fiche (§ 20.1), dont les gestes et la modification au clavier ne se simulent pas (refusé dès l'analyse ; une action qui en ouvre une échoue à sa ligne) ; une saisie y échoue au lieu d'attendre le clavier (« Aucune entrée : la question ne peut pas être posée ici. »).
- En forme compacte : `_on_confirme`, `_on_renonce`, `_documents_sortis`.
- **Annuler, refaire** *(3.67)* : `On annule dans l'écran du montage.` et `On refait dans l'écran du montage.` jouent « Annuler » et « Refaire » d'un écran qui le permet (§ 22.30). Sans geste à défaire, l'écran le dit, et `On voit l'erreur « Rien à annuler » dans l'écran du montage.` le constate. En forme compacte : `_on_annule _écran du_montage`, `_on_refait _écran du_montage`.
- **La ligne de temps** *(3.69)* : `On déplace le plan à l'image 120 de la piste 2 dans l'écran du montage.` dépose un objet d'une ligne de temps (`Quand on déplace un plan`, § 22.31) ; `On retaille le plan à l'image 10 pour 50 images dans l'écran du montage.` tire un de ses bords (`Quand on retaille un plan`). L'image, la piste et le nombre d'images sont des expressions, des nombres entiers (« Sur une ligne de temps, une image et une piste sont des nombres entiers ») ; une expression qui contient `de` ou `pour` s'entoure de parenthèses. Un écran sans ligne de temps, ou un objet qu'elle ne montre pas, arrête le scénario. En forme compacte : `_on_place plan ; 120 ; 2 _écran du_montage`, `_on_retaille plan ; 10 ; 50 _écran du_montage`.
- **Les images clés d'une ligne de temps** *(3.151)* : `On déplace le plan de l'image clé 12 à l'image clé 40 dans l'écran du montage.` tire un losange (`Quand on déplace une image clé d'un plan`, § 22.31). L'objet vient avant `de l'image clé` ; les deux images sont des expressions, des nombres entiers (« Une image clé se compte en images, des nombres entiers : « de l'image clé 12 à l'image clé 40 ». ») ; une expression qui contient `de` s'entoure de parenthèses, l'objet comme les images. Mal écrit : « « de l'image clé 12 à l'image clé 40 » attendu : la clé tirée, et là où on la lâche. », « « dans l'écran … » attendu. ». Ce qui arrête le scénario : un écran sans ligne de temps, une ligne de temps sans images clés (« La ligne de temps de l'écran sans clés n'a pas d'images clés : « …, en ligne de temps, les images clés par … ». »), un objet qu'elle ne montre pas (« On déplace une image clé d'un objet conservé que la ligne de temps montre. »). En forme compacte : `_on_déplace_clé plan ; 12 ; 40 _écran du_montage`.
- **Les fondus d'une ligne de temps** *(3.124)* : `On fond le plan de 30 images en entrée et de 0 en sortie dans l'écran du montage.` tire les poignées de fondu d'un objet (`Quand on fond un plan`, § 22.31). Les deux nombres sont des expressions, des nombres entiers d'images (« Un fondu se compte en images, des nombres entiers : « de 30 images en entrée et de 0 en sortie ». ») ; `images` (ou `image`) peut suivre chacun, la forme canonique ne l'écrit qu'après le premier ; une expression qui contient `de` s'entoure de parenthèses, l'objet comme les nombres. Mal écrit : « « de 30 images en entrée et de 0 en sortie » attendu : les deux fondus de l'objet. », « « en entrée » attendu : … », « « et de 0 en sortie » attendu : le fondu de sortie. », « « en sortie » attendu : … », « « dans l'écran … » attendu. ». Ce qui arrête le scénario : un écran sans ligne de temps (« L'écran sans piste n'a pas de ligne de temps. »), une ligne de temps sans fondus (« La ligne de temps de l'écran du montage n'a pas de fondus : « …, en ligne de temps, les fondus par … et … ». »), un objet qu'elle ne montre pas (« On fond un objet conservé que la ligne de temps montre. », « « … » n'est pas sur la ligne de temps de l'écran du montage. »). En forme compacte : `_on_fond plan ; 30 ; 0 _écran du_montage`.
- **Un fichier de scénarios** *(3.10)* : `Ces scénarios éprouvent « Praxis ».`, en tête d'un fichier à part (`scenarios.grym`, à côté du programme). Il lit le programme comme `Utiliser`, mais en accepte les phrases qui s'exécutent (§ 21.2 les refuse dans un fichier utilisé), sans jamais les exécuter : seuls ses déclarations, ses écrans et ses formules servent. Le programme reste intact ; ses scénarios vivent à côté. Lancé seul, un tel fichier refuse : « Un fichier de scénarios se joue avec « grym scenarios », jamais seul : il ne lance pas le programme qu'il éprouve. » Il déclare ses propres actions d'aide (préparer un cabinet, poser une séance). En forme compacte : `_éprouver « Praxis »`.
- `grym lancer` ignore les scénarios, comme les exemples. Aucun mot réservé : `Scénario` ne commence une phrase que suivi d'un titre et de « : », `Vérifier` que suivi de « que ».
- En forme compacte : `_scénario « titre »` … `_fin` ; `_vérifier condition`.

## 10. Répéter

### 10.1 Tant que

```
Tant que le solde est négatif :
    Le solde devient solde + 100.
```

Même forme que `Si` (§ 5.4) : une condition, puis une phrase après une virgule ou un bloc après deux-points. La condition se teste avant chaque tour.

### 10.2 Répéter … fois

```
Répéter 3 fois :
    Afficher « Bip ».
```

- Le nombre de tours se calcule une fois, avant le premier tour.
- Il doit être un entier positif ou nul (`3`, `3,00`, `0`). `2,5` ou `−1` produisent une erreur à l'exécution, jamais un arrondi.

### 10.3 Pour chaque

```
Pour chaque mois de 1 à 12 :
    Afficher mois.
Pour chaque i du début à la fin, afficher i.
Pour chaque taux de 0 à 1 par pas de 0,25, afficher taux.
```

- Les deux bornes sont incluses. Début, fin et pas se calculent une fois, avant le premier tour.
- `du` et `au` s'écrivent devant une borne sans article (`du 05.10.2026 au 02.11.2026`) ; la forme canonique les conserve, comme toute contraction (§ 12).
- Sans pas écrit, le sens est automatique : `+1` si le début est inférieur ou égal à la fin, `−1` sinon. `de 10 à 1` compte à rebours.
- Avec un pas écrit, la boucle avance du pas tant que le compteur ne dépasse pas la fin, dans le sens du pas. Un pas qui s'éloigne de la fin donne zéro tour.
- Les pas décimaux sont exacts : `de 0 à 1 par pas de 0,1` fait exactement 11 tours. Les valeurs gardent les décimales du pas (§ 3.2) : `0`, `0,25`, `0,50`.
- Un pas nul est une erreur à l'exécution.
- Le compteur est un nom créé par la boucle, en lecture seule, sans article (`Pour chaque mois`). Il disparaît à la fin de la boucle et ne doit pas déjà exister.
- Le nom du compteur s'arrête au premier `de`, `d'` ou `du` : il ne peut pas en contenir.

### 10.4 Sortir, passer

- `Sortir de la boucle.` quitte la boucle la plus proche.
- `Passer au tour suivant.` saute à la fin du tour en cours : test suivant (`Tant que`, `Répéter`) ou incrémentation du compteur (`Pour chaque`).
- Hors d'une boucle, ces phrases sont des erreurs. Une formule ne voit pas les boucles de son appelant.

### 10.5 Selon

```
Selon le mois :
    Cas 2 :
        Le nombre de jours devient 28.
    Cas 4 ou 6 ou 9 ou 11 :
        Le nombre de jours devient 30.
    Autrement :
        Le nombre de jours devient 31.
```

- Le sujet se calcule une seule fois.
- Les cas s'alignent sous le `Selon`, plus indentés, chacun en forme courte ou en bloc (comme `Si`).
- Une condition de cas est une valeur (égalité par valeur, `1,0` = `1`), un intervalle `de a à b` (bornes incluses, dans un ordre quelconque) ou une tournure de `est` sans le `est` (`négatif`, `supérieur ou égal à 100`, `vrai`).
- Plusieurs conditions se séparent par `ou`, jamais par une virgule : `Cas 1,3` désigne le nombre 1,3.
- Seul le premier cas vrai s'exécute : aucun cas ne « tombe » dans le suivant.
- `Autrement`, facultatif, vient en dernier. Sans lui, si aucun cas ne convient, rien ne se passe.
- `Cas` et `Autrement` hors d'un `Selon` sont des erreurs.

### 10.6 Boucles infinies et interruption

- Aucune limite de tours : `Tant que vrai` est un programme légitime.
- Ctrl+C interrompt l'exécution proprement : « Interrompu (Ctrl+C). » Dans la boucle interactive, la saisie interrompue est annulée comme toute saisie ratée (§ 3.3).

### 10.7 Mots de construction

`tant`, `répéter`, `chaque`, `sortir`, `passer`, `selon`, `cas`, `autrement`, `essayer`, `saisir`, `utiliser` (§ 21), `quand`, `ouvrir`, `fermer` (§ 22) (avec `afficher`, `si`, `sinon`, `pour`, `rendre`) commencent des constructions : ils ne peuvent pas commencer le nom d'une action.

---

## 11. Forme compacte

La forme compacte (`.grymc`) écrit le même programme avec des mots-clés préfixés d'un souligné. Elle produit le même arbre que la forme littéraire (charte, art. 4).

### 11.1 Règles de lecture

- Les mots-clés commencent par un souligné : `_si`, `_fin`. Tout mot sans souligné initial est un nom.
- Un nom composé s'écrit avec des soulignés internes : `prix_unitaire` désigne `prix unitaire`. L'apostrophe d'une élision reste : `prix_de_l'article`. Aucun crochet n'est nécessaire : `frais_de_port_et_d'emballage`.
- Nombres, textes et opérateurs s'écrivent comme en forme littéraire (§ 1). Les comparaisons s'écrivent en symboles.
- Une instruction par ligne ; un bloc se ferme par `_fin`. L'indentation est libre ; l'imprimeur indente de quatre espaces.
- `#` commence une remarque jusqu'à la fin de la ligne.
- Les éléments d'une liste (`_afficher`, arguments, paramètres) se séparent par `;`, jamais par une virgule (virgule décimale).

### 11.2 Correspondances

| Forme littéraire | Forme compacte |
|------------------|----------------|
| `Remarque : note` | `# note` |
| `Le total vaut 0.` / `La quantité vaut 3.` / `L'addition vaut 0.` | `_le total << 0` / `_la quantité << 3` / `_l'addition << 0` |
| `Le total devient total + 1.` | `total << total + 1` |
| `Afficher « a » puis x.` | `_afficher « a » ; x` |
| `le total est supérieur à 100` | `total > 100` |
| `x est positif`, `négatif`, `nul`, `vrai`, `faux` | `x _positif`, `_négatif`, `_nul`, `_vrai`, `_faux` |
| `x n'est pas nul` | `_non (x _nul)` |
| `et`, `ou`, `vrai`, `faux` | `_et`, `_ou`, `_vrai`, `_faux` |
| `Si c :` … `Sinon si d :` … `Sinon :` … | `_si c _alors` … `_sinon_si d _alors` … `_sinon` … `_fin` |
| `Le carré d'un nombre vaut nombre × nombre.` | `_calcul _le carré(_un nombre) << nombre × nombre` |
| `La valeur absolue d'un nombre :` + bloc | `_calcul _la valeur_absolue(_un nombre)` + bloc + `_fin` |
| `le carré de 7`, `la moyenne de 4 et de 6` | `carré(7)`, `moyenne(4 ; 6)` |
| `Pour relancer un client :` + bloc | `_action relancer(_un client)` + bloc + `_fin` |
| `Relancer le client.`, `Saluer.` | `relancer(client)`, `saluer()` |
| `l'arrondi de x à 0,05`, `… vers le bas`, `… vers le haut`, `… au pair` | `_arrondi(x ; 0,05)`, `_arrondi_bas(…)`, `_arrondi_haut(…)`, `_arrondi_pair(…)` |
| `la longueur de t`, `t en majuscules`, `t en nombre` | `t.longueur`, `t _en_majuscules`, `t _en_nombre` |
| `t contient p`, `t commence par p`, `t ne finit pas par p` | `t _inclut p`, `t _commence p`, `_non (t _finit p)` |
| `la moyenne des soldes des clients conservés`, `le plus grand solde des …` | `_moyenne_de solde _de client _conservé`, `_plus_grand_de …`, `_plus_petit_de …` |
| `le client conservé au plus grand solde` | `_le client _conservé _au_plus_grand solde` |
| `un état (« à faire », « en cours » ou « fini »)` | `_un état (« à faire » ; « en cours » ; « fini »)` |
| `le reste de 17 par 5`, `la valeur absolue de x`, `la partie entière de x` | `_reste(17 ; 5)`, `x.valeur_absolue`, `x.partie_entière` |
| `Exporter les membres conservés, par nom, avec le nom et la cotisation, dans « m.csv ».` | `_exporter membre _conservé _par nom _avec nom ; cotisation _dans « m.csv »` |
| `Pour chaque ligne du tableau « f.csv » :`, `la colonne « Nom » de la ligne` | `_pour_chaque ligne _tableau « f.csv »`, `_colonne(« Nom » ; ligne)` |
| `Saluer m comme une personne.` | `saluer(m) _comme personne` |
| `Les couleurs valent « a » et « b ».`, `Les invités gagnent m.` | `_les couleurs << « a » ; « b »`, `_les invités _gagnent m` |
| `Exemple : le carré de 7 vaut 49.` | `_exemple carré(7) << 49` |
| `le nombre de mois entre d1 et d2`, `un nombre au hasard de 1 à 6` | `_écart_mois(d1 ; d2)`, `_hasard(1 ; 6)` |
| `19:30 + 15 minutes`, `maintenant`, `le nombre de minutes entre h1 et h2` | `19:30 + 15 _minutes`, `_maintenant`, `_écart_minutes(h1 ; h2)` |
| `Rendre x.` | `_rendre x` |
| `Tant que c :` | `_tant_que c` … `_fin` |
| `Répéter 3 fois :` | `_répéter 3 _fois` … `_fin` |
| `Pour chaque i de 1 à 9 par pas de 2 :` | `_pour_chaque i _de 1 _à 9 _pas 2` … `_fin` |
| `Sortir de la boucle.`, `Passer au tour suivant.` | `_sortir`, `_passer` |
| `Selon x :` / `Cas 1 ou de 2 à 3` / `Cas supérieur à 10` / `Autrement` | `_selon x` / `_cas 1 _ou _de 2 _à 3` / `_cas > 10` / `_autrement` … `_fin` |
| `Un client a : un nom, une date.` | `_classe _un client` / `_un nom` / `_une date` / `_fin` |
| `Un membre est une personne.` + `Un membre a : une licence.` | `_classe _un membre _est _une personne` / `_une licence` / `_fin` |
| `Une chose horodatée a : une date.` | `_aptitude horodatée` / `_une date` / `_fin` |
| `Un membre est une personne horodatée et active.` | `_classe _un membre _est _une personne _adopte horodatée ; active` |
| `Pour dater une chose horodatée :` | `_action dater(_une chose_horodatée)` |
| `un nouveau client`, `une nouvelle facture` | `_nouveau client`, `_nouveau facture` |
| `Le c vaut un nouveau client :` + `Le nom vaut « a ».` | `_le c << _nouveau client _avec` / `nom << « a »` / `_fin` |
| `le nom du client de la facture` | `facture.client.nom` |
| `Le solde du client devient 0.` | `client.solde << 0` |

- La forme compacte ne connaît pas les formes courtes : chaque construction ouvre un bloc fermé par `_fin` (sauf `_sinon`, `_sinon_si`, `_cas` et `_autrement`, qui continuent la construction en cours).
- Un argument de calcul est délimité par les parenthèses et les `;` : `carré(3 + 1)` vaut 16.
- Les articles n'apparaissent qu'à la création et dans l'en-tête d'un calcul : ils portent le genre, qui sert aux accords quand on revient à la forme littéraire.

- Un suffixe `_positif`, `_négatif`, `_nul`, `_vrai`, `_faux` après une valeur est une comparaison ; ailleurs, `_vrai` et `_faux` sont des valeurs. Une tournure écrite en forme compacte ne porte pas de genre : aucun accord n'y est vérifié.
- Une instruction occupe une ligne ; elle continue sur la ligne suivante tant qu'une parenthèse reste ouverte.

### 11.3 Outils

- `grym lancer`, `grym compiler`, `grym desassembler`, `grym formater` et `grym verifier` acceptent les fichiers `.grymc`.
- `grym verifier fichier.grym` *(28 novembre 2026)* analyse et compile le programme et les fichiers qu'il utilise, puis s'arrête : rien ne s'exécute, rien ne s'écrit (ni base, ni bytecode, ni fichier). Erreurs et avertissements sortent comme pour `grym lancer` ; puis « « fichier.grym » : rien à signaler. » ou « … : 2 avertissements, aucune erreur. » La commande échoue s'il y a une erreur : un éditeur, un script ou l'intégration continue s'y fient. Ce que seule l'exécution révèle (une division par zéro, une clé absente) lui échappe : c'est le rôle des exemples (§ 9.6) et des scénarios (§ 9.7).
- `grym verifier` *(3.133)* dit aussi, pour un programme qui porte `L'application parle …` (§ 26), les textes que la machine cherche dans le catalogue des traductions et qui n'ont pas de traduction : une ligne par langue déclarée hors français, `« a.grym » : 37 textes sans traduction en allemand.` (`1 texte` au singulier), suivie de la liste, un texte par ligne avec son emplacement, `  « Enregistrer » (a.grym:4)`. Ce sont des **avertissements**, comptés dans le bilan, sur la sortie d'erreur comme les autres ; la commande sort 0. `grym verifier --langues-completes fichier.grym` sort **1** s'il en manque un (bilan : `« a.grym » : des textes n'ont pas de traduction.`), pour l'intégration continue. Sans `L'application parle …`, ou si tout est traduit, la sortie ne change pas d'un octet. *(3.138)* Les libellés que GrymoiR déduit des noms et les valeurs permises comptent comme les autres textes (§ 26.2) ; un texte que la table livrée traduit là où la machine la consulte (« Fermer » sur un bouton, « Supprimer » dans un menu) ne manque pas, même sans catalogue.
- `grym verifier` *(3.55)* dit aussi, pour un programme qui porte la phrase `Le site montre l'écran …` (§ 24), ce qu'une page fixe ne saurait pas montrer dans les écrans qu'on atteint depuis cet écran : des **avertissements**, jamais des erreurs, sous la forme `fichier:ligne:colonne : avertissement : …`, comptés dans le bilan. Un programme sans la phrase n'en reçoit aucun ; `grym lancer`, `grym servir` et les autres commandes n'en disent rien.
- `grym publier fichier.grym [--base f.grymd] [--dossier d]` *(3.57)* : le site, un dossier de pages fixes, depuis la base ouverte en lecture seule (§ 24.5 à 24.8). Tout refus se dit avant d'écrire quoi que ce soit. *(3.59)* Un dossier déjà publié par grym est remplacé en entier (§ 24.10).
- `grym echeances fichier.grym` *(3.51)* analyse et compile le programme sans l'exécuter, comme `grym verifier`, puis liste ses échéances avec leur dernière occurrence due et leur prochaine (§ 23.5). Rien ne se joue. *(3.53)* Une échéance que le veilleur laisse à l'application le dit en fin de ligne : « Elle attend l'application : elle envoie un courriel. » *(3.54)* Un dossier surveillé se liste avec le dossier qu'il regarde, et s'il existe (§ 23.8).
- `grym veiller fichier.grym` *(3.53)* : le veilleur, qui joue les échéances du programme à leur heure, sans personne (§ 23.7) ; *(3.54)* et les fichiers qui arrivent dans ses dossiers surveillés (§ 23.8).
- `grym traduire fichier.grym` produit `fichier.grymc` ; `grym traduire fichier.grymc` produit `fichier.grym`. Le fichier produit ne doit pas exister : `grym traduire` n'écrase jamais un fichier.

### 11.4 Lecture

La lecture réécrit chaque instruction compacte en la phrase littéraire équivalente, puis l'analyse comme telle. Les deux formes passent donc par les mêmes vérifications et produisent le même arbre. Les erreurs sont localisées dans le fichier compact (ligne et colonne).

**Articles** *(14 octobre 2026)* : la forme compacte n'écrit pas d'article (`_écran.compositeur_choisi.portrait`, `_avec titre`). Traduite en littéraire, elle les retrouve par le genre déclaré du champ, de la variable ou de l'entité, avec contraction et élision : `l'image du portrait du compositeur choisi de l'écran`, `avec le titre et la date de naissance du compositeur`, `le montant de la f`. L'objet ne prend son article que si son champ a pris le sien : un champ au genre inconnu (`longueur`, propriété d'un texte) laisse `longueur de n` tel quel, plutôt qu'un mélange. Seul ce qui vient de la forme compacte est touché : une phrase littéraire écrite sans article (`nom du c`) le reste, même formatée. Les variables aussi *(1.87)* : une variable créée avec un article (`L'effectif vaut 12.`) le retrouve partout où la forme compacte l'a perdu (`l'effectif + 3`, `la photo`, `du r`) ; un paramètre, ou une variable créée sans article, reste nu, même s'il porte le nom d'un champ. Deux exceptions gardent le nom nu : l'objet d'un champ resté sans article (`longueur de n`), et `puis de …`, `suivi de …`, qui ne contractent pas (`puis de nom`). Dans une condition `dont`, `=` devant une constante revient en `est` *(1.88)* (`dont le numéro est 2`, `dont le nom est « Actif »`), comme le guide l'écrit ; devant une variable, et pour `<`, `>`, `≤`, `≥`, `≠`, le symbole reste. Hors d'un `dont`, `est 2` ne se relirait pas. La forme compacte n'écrit le `Si` et le `Cas` qu'en bloc ; à la traduction, une branche d'une seule phrase `afficher …` ou `rendre …` revient en forme courte *(1.89)* (`Si âge < 18, rendre 40,00.`, `Sinon, afficher « réduite ».`, `Cas de 1000 à 1999, rendre « actif ».`), comme le guide l'écrit ; une affectation ou un appel restent en bloc. Mesuré sur le guide, les exemples et les projets : l'aller-retour passe de 544 lignes différentes (avant les articles) à 283, et chaque programme revenu se relit. Ce qui ne revient pas encore à l'identique tient surtout à l'usage du guide, qui écrit la même chose tantôt avec, tantôt sans article : le sens est le même, la forme diffère.

Limite de la v0.2 : les erreurs de structure propres à la forme compacte (`_fin` manquant, `_alors` attendu…) s'expriment en forme compacte ; les autres (nom inconnu, accord, pureté) empruntent encore le vocabulaire de la forme littéraire (charte, art. 8).

## 12. Forme canonique

`grym formater fichier.grym` réécrit un programme dans la forme littéraire canonique.

- Le programme est conservé : même arbre, mêmes noms, mêmes valeurs, mêmes remarques, mêmes choix d'écriture (articles, crochets, tournures en mots ou en symboles, contractions, formes courtes ou en bloc).
- La présentation est normalisée : une phrase par ligne, indentation de quatre espaces, majuscule en début de phrase, espaces simples, nombres au style suisse (`12,50` ; un nombre groupé l'est par l'apostrophe, `1 000` devient `1'000`, et un nombre écrit sans séparateur le reste, `1747`), textes entre `« »` (ou `" "` si le texte commence ou finit par une espace, ce que `« »` rognerait ; un texte vide s'écrit `« »`, avec une seule espace), une seule ligne vide là où la source en avait une ou plusieurs.
- La forme canonique est un point fixe : la formater ne change plus rien.

Garanties de la traduction (charte, art. 4) :

1. Compacte → littéraire → compacte : le texte compact revient à l'identique, une fois écrit par l'imprimeur.
2. Littéraire → compacte → littéraire : le même programme, en forme canonique. Les choix d'écriture que la forme compacte ne porte pas (articles dans les expressions, tournures en mots, contractions, formes courtes) prennent leur forme par défaut.
3. Un texte littéraire canonique écrit sans ces choix fait l'aller-retour à l'identique.

Vérification (21 septembre 2026) : sur les 147 programmes valides des suites de tests, la forme littéraire et sa traduction compacte donnent la même sortie à l'exécution, et les garanties 1 et 3 tiennent sans exception.

## 13. Objets

### 13.1 Classes

```
Un client a :
    un nom,
    un solde.
```

- Une classe est un nom : l'article indéfini fixe son genre (`Une facture a :`), comme pour chaque champ.
- Les champs se séparent par des virgules ; le dernier se termine par un point. La présentation est libre : `Un point a : un x, un y.`
- Les champs ne sont pas typés en v0.2 (charte, art. 5).
- Une classe se déclare au premier niveau du programme, avant son premier usage. Un nom de classe ne se réutilise pas.
- Un champ ne porte pas le nom d'un calcul ou d'une action. Un même nom de champ peut servir dans plusieurs classes, avec le même genre.

### 13.2 Créer un objet

```
Le client vaut un nouveau client.
Le client vaut un nouveau client :
    Le nom vaut « Dupont ».
    Le solde vaut 0.
```

- `un nouveau`, `un nouvel` (devant une voyelle), `une nouvelle` : l'article et l'adjectif s'accordent avec le genre de la classe.
- Le bloc facultatif initialise des champs de la classe, chacun au plus une fois, avec `vaut`.
- Un champ non initialisé n'a pas de valeur : le lire est une erreur à l'exécution, jamais une valeur par défaut.

### 13.3 Champs

```
Afficher le nom du client.
Le solde du client devient solde du client − 10.
Afficher le nom du client de la facture.            →  nom de (client de (facture))
```

- Un champ se lit par le complément du nom : `le solde du client`, `la date de la facture`, `le nom de l'employé`. Les compléments s'enchaînent de droite à gauche.
- Un champ se modifie avec `devient`, jamais avec `vaut`.
- Quand un nom de champ suivi de `de` peut aussi se lire comme un nom déclaré, la plus longue correspondance l'emporte ; à longueur égale, le champ l'emporte. `Le prix de vente vaut 3.` crée un nom, même si `prix` est un champ, tant que `vente` n'est pas un nom existant. *(3.31)* Sauf face à un calcul du même nom quand le champ n'existe que comme zone d'écran : `la période de l'année des comptes` appelle le calcul `La période d'une année`, même si un écran a une zone `période` ; devant `l'écran`, la zone reste lue (`la période de l'écran`).
- Un calcul lit les champs de ses paramètres, mais ne les modifie pas (§ 9.4).
- Qu'un objet ait bien le champ demandé se vérifie à l'exécution.

### 13.4 Identité, affichage, ramasse-miettes

- `a = b` compare l'identité : vrai si les deux noms désignent le même objet, pas si leurs champs sont égaux.
- `Afficher le client.` écrit `un client`.
- Un objet vit tant qu'un nom, un champ ou une case locale le désigne ; le ramasse-miettes libère les autres, même quand ils forment des cycles.
- Une modification de champ passe par le journal : une saisie ratée rend à chaque champ sa valeur d'avant (§ 3.3).

### 13.5 Héritage

```
Une personne a :
    un nom.
Un membre est une personne.
Un membre a :
    une licence.
```

- Une classe hérite d'une seule classe, déjà déclarée (charte, art. 6). L'article s'accorde avec la classe parente : `Un membre est une personne.`
- Ses champs propres se déclarent dans la phrase qui suit immédiatement, avec `a :`. Sans cette phrase, la classe n'a que les champs hérités. Plus loin, redéclarer la classe est une erreur.
- Une classe a les champs de toute sa lignée. Un champ propre ne reprend pas le nom d'un champ hérité.
- Un objet d'une classe héritière s'initialise et se lit avec tous ses champs, hérités compris.
- En forme compacte : `_classe _un membre _est _une personne`, puis les champs propres et `_fin`.

### 13.6 Méthodes

```
Pour saluer une personne :
    Afficher « Bonjour » puis nom de la personne.
Pour saluer un membre :
    Afficher « Salut » puis nom du membre.

Saluer m.
```

- Quand le premier paramètre d'une formule porte le nom d'une classe, la formule est une méthode de cette classe. Rien d'autre à écrire.
- Une formule peut avoir plusieurs versions : une par classe de son premier paramètre. Toutes ont le même nombre de paramètres et sont de la même sorte (calcul ou action).
- L'appel choisit la version à l'exécution, selon la classe réelle du premier argument : celle de sa classe, sinon celle de la classe parente la plus proche. Un membre est salué par `Pour saluer un membre`, un invité par `Pour saluer une personne`.
- Seul le premier paramètre choisit la version ; les autres ne sont pas vérifiés.
- Erreurs à l'exécution : un premier argument qui n'est pas un objet, ou une classe sans version dans sa lignée (« Aucune version de « saluer » pour une ville. »).
- Une formule sans classe et une méthode ne partagent pas un nom.
- Dans la boucle interactive, une saisie peut ajouter une version à une formule existante ; les appels suivants la trouvent.

### 13.7 Aptitudes

```
Une chose horodatée a :
    une date de création.
Une chose active (actif) a :
    un état.

Un membre est une personne horodatée et active.
Un document est une chose horodatée.

Pour dater une chose horodatée :
    La date de création de la chose devient …
```

- Une aptitude est un adjectif. Elle se déclare avec `Une chose` et sa forme féminine ; sa forme masculine se déduit en retirant le « e » final, ou se déclare entre parenthèses quand elle est irrégulière.
- Une classe adopte des aptitudes en les ajoutant après sa classe parente. L'adjectif s'accorde avec le nom qu'il suit : `une personne horodatée`, `un employé horodaté`. Avec `une chose`, la classe n'a pas de parent, seulement ses aptitudes.
- `chose` est réservé aux aptitudes : ce n'est pas un nom de classe. Une aptitude et une classe ne partagent pas un nom.
- Une classe reçoit les champs de ses aptitudes. Deux sources (classe parente, aptitudes, champs propres) ne fournissent pas le même champ.
- `Pour dater une chose horodatée` : le premier paramètre s'appelle `chose` dans le corps, et la formule devient une version pour l'aptitude.
- Choix de la version, pour chaque classe de la lignée, en partant de la classe réelle : la version de la classe, sinon celle de l'une de ses aptitudes, sinon on passe à la classe parente.
- Conflit (charte, art. 6) : si deux aptitudes d'une classe définissent la même formule, la classe doit définir sa propre version, sinon l'analyse échoue. Aucune résolution implicite.
- En forme compacte : `_aptitude horodatée`, `_aptitude active (actif)` ; `_classe _un membre _est _une personne _adopte horodatée ; active` ; `_une chose_horodatée` pour le paramètre.

### 13.7 bis Contrats d'aptitude *(3.01)*

```
Une chose payable a :
    un montant.
Une chose payable doit savoir : le montant dû d'une chose payable.
Une chose payable doit savoir : encaisser une chose payable et un mode.

Une facture est une chose payable.
Un abonnement est une chose payable.
Le montant dû d'une facture vaut montant de la facture.
Le montant dû d'un abonnement vaut montant de l'abonnement × 12.
Pour encaisser une chose payable et un mode :
    Afficher « encaissé » puis le montant dû de la chose puis mode.
```

- **`Une chose payable doit savoir : …`** déclare une formule que chaque classe de l'aptitude doit avoir, écrite comme l'en-tête de sa définition : un **calcul** avec son article (`le montant dû d'une chose payable`), une **action** à l'infinitif (`encaisser une chose payable et un mode`). Le premier paramètre est l'aptitude elle-même (« Le premier paramètre d'un contrat est l'aptitude elle-même : « une chose payable ». »). L'aptitude est déclarée plus haut ; un contrat par phrase, au premier niveau.
- **Ce qui le remplit** : pour chaque classe qui adopte l'aptitude, elle-même ou par sa lignée, une version concrète de la formule, la sienne, celle d'un ancêtre, ou celle d'une aptitude de sa lignée. Une version écrite pour l'aptitude (`Pour encaisser une chose payable et un mode :`) sert de version par défaut à toutes ses classes : le contrat est rempli d'un coup.
- **La vérification** se fait à la fin de l'analyse, quand toutes les versions sont connues, et signale la classe, à sa ligne, avec ce qu'il faut écrire : « « abonnement » est une chose payable : il lui faut sa version de « montant dû », que l'aptitude exige. Écris : Le montant dû d'un abonnement … » Une sous-classe hérite de la version de sa classe parente ; une version sur la seule sous-classe laisse la classe parente en faute.
- Les versions suivent les règles du § 13.6 : même sorte, même nombre de paramètres que le contrat.
- **Dans la boucle interactive**, la vérification n'a pas lieu : une classe et sa version arrivent souvent sur deux saisies.
- Le contrat ne produit aucun code : c'est une promesse vérifiée à l'analyse. L'appel choisit la version comme d'habitude (§ 13.7).
- `doit savoir` après `Une chose …` est une tournure nouvelle ; aucune phrase ne commençait ainsi.
- En forme compacte : `_contrat payable _calcul _le montant_dû(_une chose_payable)`, `_contrat payable _action encaisser(_une chose_payable ; _un mode)`.

### 13.8 Appeler une autre version

```
Pour saluer un membre :
    Saluer le membre comme une personne.
    Afficher « Licence : » puis licence du membre.
Le titre d'un membre vaut « membre » suivi du titre du membre comme une personne.
```

- `comme une personne`, après les arguments d'une méthode (§ 13.6), choisit la version de cette classe au lieu de celle de la classe réelle du premier argument : c'est le `super` de Java, en nommant la classe. Si `personne` n'a pas sa propre version, celle de sa parente la plus proche, comme d'habitude, en partant d'elle.
- Le premier argument doit être de cette classe ou d'une classe qui en hérite : « « saluer » comme une personne : une ville n'en est pas une. »
- Une classe seulement, pas une aptitude ; l'article s'accorde (`comme un membre`, `comme une personne`). Sur une formule qui n'est pas une méthode : « « saluer » n'est pas une méthode : « comme une personne » ne choisit aucune version (§ 13.6). »
- La classe nommée peut être n'importe quel ancêtre, pas seulement la parente directe : `Saluer c comme un membre.` pour un cadet.
- Pour un calcul, `comme` suit ses arguments : `le titre du membre comme une personne`.
- Aucun mot réservé : `comme` ne compte que suivi de `un` ou `une`, après un appel.
- En forme compacte : `saluer(m) _comme personne`, `titre(m) _comme personne`.

### 13.9 Ensembles

```
Les couleurs valent « rouge », « vert » et « bleu ».
Les invités valent un ensemble vide.
Les invités gagnent m.
Les invités perdent m.
Si m est parmi les invités, …
Pour chaque invité parmi les invités :
Afficher le nombre d'invités puis les couleurs jointes par « , ».
```

- Un ensemble regroupe des valeurs, sans doublon, dans l'ordre où elles sont arrivées : textes, nombres, dates, objets, mélangés au besoin. Il se nomme au pluriel, avec `les`, et se crée avec `valent` : une liste d'éléments séparés par des virgules et un `et`, ou `un ensemble vide`.
- *(3.19)* `est parmi` et `n'est pas parmi` s'écrivent dans toute condition, plus seulement dans un `dont` : un ensemble, une liste (§ 13.10), une liste calculée (`les lignes de t`, `les documents sortis`, `les clés des tarifs`), le champ multiple d'un objet (`baroque est parmi les genres de m`, § 16.13) et la relation inverse (`m est parmi les œuvres de baroque`, § 16.10). Un champ multiple sans son objet est refusé : « « genres » est un champ multiple : de quel objet ? « est parmi les genres de p ». » ; une valeur qui n'est pas un objet aussi, à l'exécution : « « parmi » cherche un objet dans ces objets, pas un nombre. » En forme compacte : `_les genres _de m _contient x`, `_lignes t _contient x`, `_les œuvres _de baroque _contient m`.
- Il reprend le vocabulaire du champ multiple (§ 16.13) : `gagnent`, `perdent`, `parmi`, `Pour chaque … parmi les …`, `le nombre de …`. Gagner une valeur déjà présente, ou perdre une valeur absente, ne change rien. Deux valeurs sont la même si elles sont égales comme pour `=` : `2` et `2,0` ne font qu'un ; deux objets, s'ils sont le même objet.
- `Les autres valent les couleurs.` copie : changer l'un ne change pas l'autre. `Les invités deviennent …` remplace tout le contenu.
- `Pour chaque invité parmi les invités :` parcourt l'ensemble tel qu'il était au début de la boucle, comme une recherche (§ 16.4) ; le nom de l'élément est en lecture seule.
- `les couleurs jointes par « , »` (ou `joints`) est un texte : les éléments tels qu'`Afficher` les montre, un objet par sa clé (§ 22.1). `Afficher les couleurs.` les sépare par « , ».
- Une valeur absente n'entre pas dans un ensemble : « … est absente ». Un ensemble ne se range pas dans un champ d'entité : le champ multiple (§ 16.13) existe pour cela.
- Aucun mot réservé : `les` suivi d'un ensemble connu, `valent`, `deviennent`, `gagnent`, `perdent` ne valent qu'ainsi placés.
- Les listes ordonnées, avec doublons, sont faites depuis la 2.89 (§ 13.10) : Écoutille les demandait pour les mots d'une transcription, les décodages WSJT et les réponses des services. Les rangs (`le 3e élément de …`) valent aussi pour un ensemble.
- En forme compacte : `_les couleurs << « a » ; « b »`, `_les invités << _ensemble_vide`, `_les invités _gagnent m`, `_perdent`, `_deviennent`, `invités _contient m`, `_pour_chaque invité _parmi invités`, `_nombre_de invités`, `couleurs _jointes « , »`.

- *(3.06)* `vrai` et `faux` s'écrivent comme éléments : `Les réponses valent vrai, faux et vrai.` Avant la 3.06, ils étaient refusés là (« « vrai » inattendu »), faute d'y être attendus.

### 13.10 Listes *(2.89)*

```
Les étapes valent la liste « tri », « lavage », « tri » et « séchage ».
Les relevés valent une liste vide.
Les relevés gagnent « FA014074000; ».
Afficher le 3e élément des étapes.                          →  tri
Afficher le premier élément des étapes puis le dernier élément des étapes.   →  tri séchage
Afficher l'élément de rang n + 1 des étapes.
Les morceaux valent les mots de la transcription.
Les décodages valent les décodages WSJT.
Les réservations valent les éléments du champ « collection » de la réponse.
```

- Une **liste** est un ensemble (§ 13.9) qui garde ses doublons. Elle se nomme au pluriel, avec `les`, et se crée avec `valent la liste` suivi des éléments, séparés par des virgules et un `et`, ou avec `valent une liste vide`. Les éléments restent dans l'ordre où ils sont arrivés : textes, nombres, dates, objets, mélangés au besoin.
- Elle reprend tout le vocabulaire des ensembles : `parmi`, `Pour chaque … parmi les …`, `le nombre de …`, `jointes par`, `un élément au hasard parmi`, `deviennent`, la copie par `Les autres valent les étapes.` (une copie : changer l'une ne change pas l'autre).
- **Gagner, perdre.** `Les relevés gagnent x.` ajoute `x` à la fin, même s'il y est déjà. `Les relevés perdent x.` retire **la première** occurrence de `x`, et rien s'il n'y est pas : perdre défait exactement un gain. Deux valeurs sont la même comme pour `=` (`2` et `2,0`, un objet par identité).
- **Une liste reste une liste.** `deviennent` remplace le contenu sans changer la nature : `Les étapes deviennent « a » et « a ».` garde les deux « a », et la forme canonique écrit `la liste`. Un ensemble ne devient pas une liste : « « couleurs » est un ensemble : il ne devient pas une liste. » Une liste ne devient pas un ensemble non plus : `un ensemble vide` y est refusé (« « étapes » est une liste : « une liste vide ». »).
- **Les rangs** valent pour une liste **et pour un ensemble**, puisque tous deux gardent l'ordre d'arrivée. Le premier élément a le rang 1.
  - `le 3e élément des étapes`, `le 1er élément des étapes` : un rang écrit en chiffres, abrégé comme en typographie française : `1er`, puis `2e`, `3e`, `10e`. `élément` étant masculin, `1re` est refusé : « « élément » est masculin : écris « 1er ». » Les autres graphies sont refusées dès la lecture, avec la bonne : « « 3ème » s'écrit « 3e ». », de même pour `3eme`, `3è`, `3ième`, `2nd`, `2nde`, et `1e` (« « 1e » s'écrit « 1er ». »). Ces formes étaient déjà des erreurs (« un nombre ne peut pas être collé à un mot ») : aucun programme accepté hier n'est refusé.
  - `le premier élément des étapes`, `le dernier élément des étapes`.
  - `l'élément de rang k des étapes` : un rang calculé ; l'expression s'étend jusqu'à `des` (`de rang n + 1 des étapes`).
  - Le rang est un nombre entier d'au moins 1 (`3,0` convient). Les refus, à l'exécution : « Un rang est un nombre entier à partir de 1, pas 2,5. » ; « Pas de 5e élément : il n'y en a que 3. » ; « Pas de premier élément : la liste est vide. » (de même pour le dernier) ; et sur autre chose qu'une liste ou un ensemble : « « le 3e élément de » se lit dans une liste ou un ensemble, pas dans un nombre. ». `le 0e élément` est refusé à l'analyse : « Le premier élément a le rang 1 : « le 1er élément ». »
  - Après `des`, le nom d'une liste ou d'un ensemble déclaré : « « le 3e élément des … » : une liste ou un ensemble attendu (§ 13.9, § 13.10). »
- **Une liste rendue par une action** *(3.72)* : `Rendre les autres.` rend la liste elle-même ; on la reçoit dans une variable (`Récolter 3, qui donne la récolte.`), puis on range ses éléments par `en liste` (§ 13.11 bis) : `Les sorties deviennent la récolte en liste.` Écrit sans `en liste`, `Les sorties deviennent la récolte.` range une liste d'**un seul élément**, la liste entière, comme le veut la règle des éléments ci-dessus ; la forme canonique l'écrit d'ailleurs `la liste la récolte`. L'analyse en avertit, sans rien refuser : « « la récolte » contient une liste, rendue par une action : rangée ainsi, elle compte pour un seul élément des sorties. Pour ses éléments : « la récolte en liste ». » L'avertissement vaut pour une variable qui a reçu, par `, qui donne`, ce que rend une action dont un `Rendre` rend une liste ou un ensemble nommé ; un paramètre qui reçoit une liste n'est pas suivi. Rien ne change dans le sens d'aucun programme.
- **Les listes du langage se rangent.** `les mots de t` (§ 4.5), `les éléments du champ « … » de r` (§ 22.18) et `les décodages WSJT` (§ 22.26) sont des listes : elles se rangent dans une liste par `valent` ou `deviennent`, et ne se rangent que là. `Les morceaux valent les mots de t.` crée une liste, même sans `la liste`.
- **Égalité.** Deux listes sont égales si elles ont les mêmes éléments, dans le même ordre, doublons compris. Deux ensembles le sont s'ils ont les mêmes éléments, dans un ordre quelconque. Une liste n'est jamais égale à un ensemble. Cela vaut aussi pour les exemples (§ 9.6).
- Un calcul emploie librement les listes et les rangs : rien ne dépend de l'extérieur.
- Une liste ne se range pas dans un champ d'entité, comme un ensemble.
- Aucun mot réservé : `liste`, `élément`, `rang`, `premier`, `dernier` ne comptent qu'ainsi placés ; un nom, un calcul ou un champ déclaré l'emporte.
- **Les tranches** *(3.48)* : `les 3 premiers éléments des étapes`, `les 2 derniers éléments des étapes`, `les éléments 2 à 4 des étapes` rendent une **nouvelle liste** ; celle d'origine ne change pas. Elles suivent les tranches d'un texte (§ 4.6). Le nombre se calcule (`les n + 1 premiers éléments des étapes`) ; c'est un entier positif ou nul, sinon : « Un nombre d'éléments est un nombre entier positif ou nul, pas 2,5. » Une liste plus courte se rend entière. Les bornes de `les éléments a à b des …` sont comprises et se calculent ; il faut 1 ≤ a ≤ b ≤ le nombre d'éléments : « Les éléments 7 à 3 : la première borne dépasse la seconde. », « Pas de 9e élément : il n'y en a que 4. » Une tranche se range (`Les finalistes valent les 3 premiers éléments des classés.`), s'affiche, se parcourt (`Pour chaque e parmi les 2 derniers éléments des étapes`), se teste (`est parmi`), se trie (`… des notes triés`). La tranche d'un ensemble est une liste. D'une table : « une liste ou un ensemble attendu ». Un nom déclaré `éléments` ou `premiers éléments` l'emporte ; `les éléments du champ « … » de r` (§ 22.18) garde son sens. En forme compacte : `_premiers(étapes ; 3)`, `_derniers(étapes ; 2)`, `_éléments(étapes ; 2 ; 4)`. Dans la machine : `RANG` 3, 4 et 5 (docs/vm.md).
- Trier : § 13.12. Reporté : insérer ou retirer à un rang ; la tranche des clés d'une table (`les 2 premiers éléments des clés des tarifs`), qui se range d'abord dans une liste.
- En forme compacte : `_les étapes << _liste « tri » ; « lavage »`, `_les relevés << _liste_vide`, `_élément(étapes ; 3)`, `_premier(étapes)`, `_dernier(étapes)` ; `_les m << _mots t`, `_les d << _décodages_wsjt`, `_les r << _éléments « collection » réponse`. Un rang constant revient en forme littéraire en chiffres (`le 3e élément`), un rang calculé en `l'élément de rang … des …`.

### 13.11 Tables *(2.91)*

```
Les tarifs valent la table où « 7601 » vaut 24 et « 7602 » vaut 12.
Les compteurs valent une table vide.
Dans les compteurs, « CQ » vaut 0.
Dans les compteurs, « CQ » devient la valeur de « CQ » dans les compteurs + 1.
Afficher la valeur de « 7601 » dans les tarifs.                  →  24
Pour chaque code parmi les clés des tarifs :
    Afficher code puis la valeur de code dans les tarifs.
Si « 7603 » n'est pas parmi les clés des tarifs, afficher « inconnu ».
Les tarifs perdent « 7602 ».
Afficher le nombre de tarifs puis les tarifs.                    →  1 7601 : 24
```

- Une **table** range des valeurs sous des clés : à chaque clé, une valeur. Elle se nomme au pluriel, avec `les`, comme un ensemble (§ 13.9), et se crée avec `valent une table vide` ou `valent la table où` suivi de paires `clé vaut valeur`, séparées par des virgules et un `et`. Une clé est un texte, un nombre, une date, une heure, une année, vrai ou faux, ou un objet ; une valeur, n'importe quelle valeur sauf absente. Deux clés sont la même si elles sont égales comme pour `=` : `2` et `2,0`, un objet par identité.
- **Créer une clé, la modifier : deux verbes**, comme pour un nom (§ 2.1). `Dans les compteurs, « CQ » vaut 0.` ajoute la clé ; si elle y est déjà : « « CQ » est déjà une clé des compteurs. Pour changer sa valeur, écris : Dans les compteurs, « CQ » devient … » `Dans les compteurs, « CQ » devient 5.` change sa valeur ; si elle n'y est pas : « « CQ » n'est pas une clé des compteurs. Pour l'ajouter, écris : Dans les compteurs, « CQ » vaut … » Une faute de frappe dans une clé ne crée jamais d'entrée en silence. Dans `la table où`, une clé écrite deux fois est refusée de même.
- **Lire.** `la valeur de « CQ » dans les compteurs`. Une clé absente est une erreur, rattrapable par `Essayer` : « « CQ » n'est pas une clé des compteurs. » ; la vérifier d'abord : `Si « CQ » est parmi les clés des compteurs`. La clé s'étend jusqu'à `dans`. La tournure ne vaut que si `dans les …` désigne une table déclarée, plus loin dans la phrase : un champ `valeur` garde son sens partout ailleurs.
- **Retirer.** `Les compteurs perdent « CQ ».` retire la clé et sa valeur ; une clé absente ne change rien, comme pour un ensemble. `gagnent` n'existe pas pour une table : « Une table ne gagne pas : écris « Dans les compteurs, … vaut … ». »
- **Les clés, les valeurs.** `les clés des tarifs`, `les valeurs des tarifs` sont des listes (§ 13.10), dans l'ordre où les clés sont arrivées ; une clé modifiée garde sa place. Elles se parcourent (`Pour chaque code parmi les clés des tarifs :`, la table figée au début de la boucle), se testent (`parmi`), se rangent (`Les codes valent les clés des tarifs.`).
- `le nombre de tarifs` compte les clés. `Afficher les tarifs.` écrit `7601 : 24, 7602 : 12`. `Les autres valent les tarifs.` copie : changer l'une ne change pas l'autre. `Les tarifs deviennent …` remplace tout le contenu, par une table seulement.
- **Égalité.** Deux tables sont égales si elles ont les mêmes clés, avec les mêmes valeurs, dans un ordre quelconque. Une table n'est égale qu'à une table.
- Une table ne se mélange pas aux ensembles : `parmi les tarifs`, `le 2e élément des tarifs`, `les tarifs jointes par` sont refusés à l'analyse, avec la tournure de la table (« « tarifs » est une table : « parmi les clés des tarifs ». »).
- Un calcul emploie une table librement, y compris une table locale qu'il remplit : elle n'est visible que de lui.
- Une table ne se range pas dans un champ d'entité : une entité, avec un champ unique pour la clé, est la table conservée.
- `dans`, en tête de phrase, devient un mot de construction (§ 10.7) : il ne commence plus le nom d'une action. Aucun programme du dépôt n'en avait.
- Aucun autre mot réservé : `table`, `où`, `valeur`, `clés`, `valeurs` ne comptent qu'ainsi placés.
- En forme compacte : `_les tarifs << _table « 7601 » _vaut 24 ; « 7602 » _vaut 12`, `_les c << _table_vide`, `_dans compteurs « CQ » _vaut 0`, `_dans compteurs « CQ » _devient 5`, `_valeur(« CQ » ; compteurs)`, `_clés(tarifs)`, `_valeurs(tarifs)`, `_les tarifs _perdent « 7602 »`.

### 13.11 bis Lire un JSON en table, en liste *(3.70)*

```
Les données valent le fichier « projet.clap » en table.
Pour chaque clé parmi les clés des données, afficher clé.          →  app, version, montage…
Les réglages valent la valeur de « retouche » dans les données en table.
Les points valent « [1, 2.5, "a"] » en liste.
Afficher le JSON des données.                                       →  le JSON, tel qu'il est entré
```

- `x en table` lit un **objet JSON** dans une table (§ 13.11) ; `x en liste` lit un **tableau JSON** dans une liste (§ 13.10). x est un texte ou un fichier. Les clés se lisent sans les connaître d'avance : `les clés des données`, dans l'ordre du JSON.
- **En profondeur.** Un objet dans l'objet devient une table, un tableau une liste, une chaîne un texte, un nombre un nombre exact (`12.50` garde ses deux décimales, `5e-7` s'écrit `0,0000005`, `-0` vaut `0`), `true` et `false` vrai et faux. Les valeurs imbriquées se lisent ensuite avec `la valeur de « retouche » dans les données`, et cette table, ou cette liste, se range telle quelle : `en table` sur une table la rend sans rien changer, `en liste` de même sur une liste.
- **`null`.** Une table n'a pas de valeur absente : dans un objet, une clé qui vaut `null` n'entre pas. Dans un tableau, `null` décalerait les rangs : il est refusé, « Une liste n'a pas de valeur absente : l'élément 2 de ce tableau JSON est « null ». »
- **Une clé écrite deux fois** garde sa dernière valeur, à la place de la première, comme la plupart des lecteurs JSON.
- **`le JSON de`** (§ 15.9) écrit la table lue, imbriqués compris : `{"a": {"b": [1, true]}}`. Lire puis écrire normalise les espaces et la forme des nombres (`1E+3` devient `1000`), rien d'autre ; une clé `null` disparaît.
- **Refus.** Un tableau lu `en table` : « Ce JSON est un tableau : il se lit « en liste », pas « en table ». » ; un objet lu `en liste`, de même. Un texte qui n'est pas du JSON : « Ce texte n'est pas du JSON : il ne se lit pas « en table ». » suivi de ce que le lecteur a trouvé. Du XML ou de l'iCalendar : « « en table » lit du JSON ; ceci est du XML : lis-le avec « le champ « … » de ». » Une autre valeur : « « en table » lit un texte ou un fichier en JSON, pas un nombre. » Une valeur absente : « Rien à lire « en table » : la valeur est absente. », rattrapable par `Essayer`. Un nombre au-delà de 10^400 : « Le nombre JSON « 1e999 » ne se lit pas : il est trop grand ou trop petit. »
- `Les données valent … en table.` déclare une table, `Les points valent … en liste.` une liste : `le 1er élément des données` est refusé à l'analyse, comme pour toute table.
- `le champ « a.b » de` (§ 22.18) reste la lecture d'un chemin connu, et la seule pour le XML.
- Aucun mot réservé nouveau : `table` et `liste` ne comptent ainsi qu'après `en`, en fin d'expression. En forme compacte : `x _en_table`, `x _en_liste`.

### 13.12 Trier *(2.96)*

```
Les notes valent la liste 6, 4,5 et 5.
Afficher les notes triées.                                 →  4,5, 5, 6
Afficher les notes triées par ordre décroissant.           →  6, 5, 4,5
Les noms valent la liste « élodie », « Zoé » et « Émile ».
Afficher les noms triés.                                   →  élodie, Émile, Zoé
Afficher les inscrits triés par nom puis les inscrits triés par cotisation décroissant.
```

- **`les notes triées`** rend une **nouvelle liste**, triée du plus petit au plus grand ; la liste d'origine ne change pas. Elle se range (`Les classées valent les notes triées.`), s'affiche, se parcourt. Un ensemble se trie aussi, et rend une liste. `triés` ou `triées`, selon le genre du nom : les deux s'acceptent, et la forme canonique garde celui qui est écrit.
- **`par ordre décroissant`**, du plus grand au plus petit ; `par ordre croissant`, l'ordre par défaut, s'écrit au besoin.
- **`par nom`** trie une liste d'objets par un champ, comme `, par nom` trie une recherche (§ 16.4) ; `par cotisation décroissant` à l'envers (`décroissant` invariable, comme dans la base). Un élément qui n'est pas un objet, ou dont l'entité n'a pas ce champ : « « nom » : l'élément 3 n'a pas ce champ. » ; un champ absent : « Le champ « nom » est absent : vérifie-le d'abord avec « est présent ». » (sorte `absence`).
- **Ce qui se trie** : des nombres, des dates, des heures, et **des textes, dans l'ordre du dictionnaire, sans tenir compte des accents ni de la casse**, exactement comme la base trie un champ texte (collation `GRYM_TEXTE`, la même fonction) : `élodie`, `Émile`, `Zoé`. Tous de la même sorte : « Tri impossible : un nombre et un texte ne se comparent pas. » Vrai ou faux, un objet, un fichier ne se trient pas.
- **Stable** : deux éléments égaux gardent leur ordre d'arrivée, comme dans la base. Deux tris successifs font donc un tri sur deux clés : trier par prénom, puis le résultat par nom, range par nom puis par prénom.
- Un calcul trie librement.
- `triés` et `triées` ne comptent qu'ainsi placés, après une liste ou un ensemble ; aucun mot réservé.
- **Par un calcul** *(2.97)* : `les mots triés par le calcul longueur`, `… par le calcul poids décroissant`. Le calcul est déclaré, avec **un** paramètre ; il est appelé une fois par élément, dans l'ordre de la liste, et ce qu'il rend est la clé du tri, qui suit les règles ci-dessus (nombres, dates, heures ou textes, d'une seule sorte). Un nom qui n'est pas un calcul : « « poids » n'est pas un calcul déclaré. » ; un calcul à deux paramètres : « « poids » attend 2 paramètres : pour trier, un calcul n'en a qu'un, l'élément. » ; une erreur dans le calcul arrête le tri, avec sa position dans le calcul. Les clés se calculent une fois chacune, jamais à chaque comparaison : un calcul coûteux reste raisonnable.

```
Le poids d'un mot vaut la longueur de mot.
Les mots valent les mots de « le chat dort profondément ».
Afficher les mots triés par le calcul poids.               →  le, chat, dort, profondément
```

- En forme compacte : `_trier(notes)`, `_trier(notes ; _décroissant)`, `_trier(inscrits ; nom)`, `_trier(inscrits ; cotisation ; _décroissant)`, `_trier(mots ; _calcul poids ; _décroissant)`. La forme compacte ne garde pas le genre : `triés` revient par défaut.

Un vrai affichage des objets reste à concevoir. L'absence de valeur est faite (§ 16.9).

## 14. Dates *(v0.3)*

### 14.1 Écriture

```
La date d'inscription du membre devient 21.09.2026.
```

- Une date s'écrit `jour.mois.année`, l'année sur quatre chiffres : trois groupes de chiffres séparés par des points, sans espace. `21.09` ou `21.9.26` sont des erreurs.
- Le lexeur la distingue d'un nombre sans ambiguïté : le point décimal est déjà refusé (`3.5`), et le point final d'une phrase suit la date sans la toucher (`… 21.09.2026.`).
- Forme canonique : jour et mois sur deux chiffres. `1.3.2026` devient `01.03.2026`.
- Calendrier grégorien, années 1 à 9999. Une date impossible est refusée à l'analyse : « Le 31 février 2026 n'existe pas. » Le 29 février n'existe que les années bissextiles.

### 14.2 Calcul

| Opération | Résultat |
|---|---|
| date + nombre entier | date, tant de jours plus tard |
| date − nombre entier | date, tant de jours plus tôt |
| date − date | nombre de jours, négatif si la seconde est plus tardive |
| date ± n `jours`, `semaines`, `mois`, `ans` | date, tant de jours, de semaines, de mois ou d'années plus tard ou plus tôt |
| année ± n `ans` | année (§ 14.5) |
| `=`, `≠`, `<`, `≤`, `>`, `≥` entre deux dates | ordre chronologique |

#### Mois, années, semaines

```
L'échéance vaut la date d'adhésion + 1 an.
Le rappel vaut échéance − 2 semaines.
La fin d'essai vaut aujourd'hui + 3 mois.
Pour chaque échéance du 31.01.2026 au 31.12.2026 par pas de 1 mois :
    Afficher échéance.                             →  31.01.2026, 28.02.2026, 31.03.2026, 30.04.2026…
```

- **Dernier jour du mois.** Un jour qui n'existe pas dans le mois d'arrivée est ramené au dernier jour de ce mois : le 31.01.2026 + 1 mois donne le 28.02.2026 ; le 29.02.2028 + 1 an donne le 28.02.2029. C'est la règle des échéances et des contrats. Elle ne se renverse pas : 31.01.2026 + 1 mois − 1 mois donne le 28.01.2026.
- Unités : `jour`, `semaine`, `mois`, `an` ou `année`. Une semaine vaut 7 jours, un an 12 mois. `d + 30` et `d + 30 jours` disent la même chose.
- L'unité suit l'opérande de droite d'un `+` ou d'un `−` et porte sur tout ce terme : `d + 2 × n mois` ajoute 2 × n mois ; une somme se met entre parenthèses, `d + (n + 1) mois`. Les opérations s'appliquent de gauche à droite : `d + 1 mois + 10 jours` ajoute d'abord le mois.
- `3 mois` n'est pas une valeur : « Une durée ne se range pas seule : elle s'ajoute à une date ou s'en retire, « d + 3 mois », « d − 1 an ». » Une durée variable se range comme un nombre : `d + (périodicité de la cotisation) mois`.
- Accord avec un nombre écrit : `0 jour`, `1 an`, `2 ans`, « Accord : « 2 ans ». » `mois` ne change pas. Avec une valeur calculée, les deux formes sont admises.
- Le nombre doit être entier : `d + 1,5 mois` est une erreur, « Une date se décale d'un nombre entier de mois. », jamais un arrondi. `3,00 mois` est admis.
- Une unité termine le nom qui la précède, comme `à` ou `fois` : `d + n mois` lit le nom `n`. Un nom déclaré qui contient l'unité l'emporte (plus longue correspondance, § 2.2).
- Une année (§ 14.5) se décale d'années : `l'année de d + 10 ans`. « Une année se décale d'années, pas de mois. »
- Boucles : `par pas de 1 mois`, `de 2 semaines`, `de −3 mois` (à rebours). Le compteur vaut le départ plus k pas, recalculé depuis le départ à chaque tour : 31.01, 28.02, puis 31.03, et non 28.03. Un tableur qui décale la cellule précédente dérive, lui, au 28 de chaque mois.
- Reporté : l'écart entre deux dates en mois ou en années (une ancienneté), qui pose son propre problème d'arrondi.
- Vérification (29 septembre 2026) : 5'251 opérations (tirées au hasard, plus toutes les fins de mois et tous les 29 février de 1900, 2000, 2024, 2026 et 2100) donnent les mêmes résultats que `relativedelta` de la bibliothèque Python `dateutil`, qui applique la même règle ; 26 résultats hors du calendrier sont refusés.
- Toute autre opération est une erreur à l'exécution : « On n'additionne pas deux dates. »
- `jours + date` vaut `date + jours`. Le décalage accepte `3,00`, pas `2,5`.
- Les boucles et `Selon` acceptent les dates : `Pour chaque jour du 01.01.2026 au 31.01.2026` avance d'un jour, `par pas de 7` d'une semaine ; `Cas de 01.07.2026 à 31.08.2026` teste un intervalle.
- Vérification (21 septembre 2026) : les 3 652 059 jours du calendrier et 2 951 opérations tirées au hasard donnent les mêmes résultats que le module `datetime` de Python.

### 14.3 `aujourd'hui`

- `aujourd'hui` vaut la date du jour, selon l'horloge locale, lue une fois au début de l'exécution : une exécution qui franchit minuit garde la même date du début à la fin.
- Un calcul ne peut pas l'utiliser (§ 9.4, pureté) : « Un calcul ne dépend pas du jour : passe la date en paramètre. »
- En forme compacte : `_aujourd'hui`.

### 14.4 Affichage et stockage

- En base : texte ISO 8601, `2026-09-21`, qui se trie dans l'ordre chronologique.
- `Afficher` écrit la forme de la source : `21.09.2026`.
- Reporté : l'heure, un type `(moment)`, et les fuseaux horaires.

### 14.5 Années

```
Une œuvre, conservée, a :
    un titre (texte),
    une composition (année).

La composition de o devient 1747.
Afficher composition de o.                         →  1747
Afficher composition de o + 3.                     →  1750
Afficher l'année de 21.09.2026.                    →  2026
Si l'année de la date de sortie > 1700, …
```

- Une année est une valeur à part entière, de 1 à 9999, comme les dates. Elle s'affiche sans séparateur de milliers : `1747`, jamais `1'747`.
- Aucun littéral : une année naît d'un champ `(année)`, où un nombre entier de 1 à 9999 devient une année (comme `3,0` devient un nombre entier dans un champ `(nombre entier)`, § 16.2) ; de `l'année de d`, champ intégré de toute date, qui ne réserve rien (§ 15.3) ; ou d'un calcul sur une année. `Le millésime vaut 1747.` crée un nombre : il s'affiche `1'747` (§ 4.1), mais la source garde `1747` (§ 12).
- Ranger `2,5`, `0` ou `12000` dans un champ `(année)` est une erreur : « Le champ « composition » attend une année (de 1 à 9999), pas 2,5. »

| Opération | Résultat |
|---|---|
| année + nombre entier, nombre entier + année, année − nombre entier | année |
| année − année | nombre d'années |
| année + année | erreur : « On n'additionne pas deux années. » |
| ×, ÷, ^, opposé | erreur : « On ne multiplie pas une année. »… |

- Une année se compare à une année ou à un nombre, par valeur : `année de o > 1700`, `1747 = année de o`. Elle ne se compare pas à une date : « Une année ne se compare pas à une date : compare l'année de la date, « l'année de d ». »
- `l'année de d` est permis dans un calcul : il ne dépend que de son paramètre. `l'année d'aujourd'hui` reste réservé aux actions (§ 14.3).
- Boucles : le compteur est une année dès que le début en est une (`Pour chaque an de l'année de d à 2026`). `Selon` : `Cas de 1700 à 1750` compare par valeur.
- En base : `INTEGER`. Une condition `dont` compare le champ à une année ou à un nombre ; le tri est numérique.
- Migrations (§ 16.7) : `(nombre entier)` devient `(année)` si toutes les valeurs conservées sont entre 1 et 9999, sinon refus avec leur nombre ; `(année)` redevient `(nombre entier)` sans perte.
- `année` est un nom de type : une entité ne peut pas le porter, pas plus que `texte` ou `date`.
- En forme compacte : `(année)`, `d.année`.

### 14.6 Écart entre deux dates

```
L'âge vaut le nombre d'années entre la naissance du membre et aujourd'hui.
Afficher le nombre de mois entre 31.01.2026 et 28.02.2026.     →  1
```

- `le nombre de jours`, `de semaines`, `de mois`, `d'années` (ou `d'ans`) `entre d1 et d2` compte les unités **entières** de d1 à d2 : l'âge, l'ancienneté, la durée d'un abonnement.
- Mois et années suivent la règle de `d + 3 mois` (§ 14.2) : c'est le plus grand n tel que `d1 + n mois` ne dépasse pas d2. Du 31.01 au 28.02, 1 mois ; au 27.02, 0. Du 29.02.2024 au 28.02.2025, 1 an : l'anniversaire d'un 29 février tombe le 28 les années ordinaires.
- Semaines : les jours divisés par 7, sans les jours restants.
- Si d2 précède d1, l'écart est négatif : `le nombre d'années entre 21.09.2026 et 21.09.1990` vaut −36.
- La seconde date se lie comme un argument (§ 9.1) : `entre d et (d + 3)`.
- Deux dates seulement : « Un écart se mesure entre deux dates, pas avec un nombre. » L'écart en jours reste aussi `d2 − d1` (§ 14.2).
- Aucun mot réservé. En forme compacte : `_écart_jours(d1 ; d2)`, `_écart_semaines`, `_écart_mois`, `_écart_années`.
- `le nombre de jours ouvrables entre d1 et d2` *(2.4)* : les jours du lundi au vendredi, d1 exclu et d2 compris, comme `d2 − d1` ; négatif à rebours. Du lundi 12 au vendredi 16 octobre 2026 : 4. Les jours fériés ne sont **pas** retirés : ils changent d'un canton à l'autre. Forme compacte : `_écart_ouvrables(d1 ; d2)`.

### 14.7 Heures

```
Une réunion, conservée, a : un titre (texte), un début (heure).
Le début vaut 19:30.
Afficher le début + 15 minutes.                         →  19:45
Afficher le nombre de minutes entre 8:05 et 19:30.      →  685
Si maintenant > 12:00, afficher « Bon après-midi ».
```

- Une heure s'écrit `heures:minutes`, sans espace : `14:30`, `8:05`, de `0:00` à `23:59`. Sinon : « L'heure « 24:00 » n'existe pas : de 0:00 à 23:59. » C'est l'heure locale, sans fuseau ni secondes : un horaire, un rendez-vous, un planning. Une date et une heure restent deux valeurs distinctes : décision du 12 octobre 2026.
- `Afficher` l'écrit sur deux chiffres, comme un horaire : `08:05`. La forme canonique du programme garde `8:05`.
- `maintenant` est l'heure, lue une fois au début de l'exécution, comme `aujourd'hui` (§ 14.3) ; interdit dans un calcul et un exemple (§ 9.4, § 9.6). Un nom `maintenant` déclaré l'emporte.
- `h + 15 minutes`, `h − 2 heures` : l'heure tourne comme une horloge, `23:50 + 15 minutes` donne `00:05`. Une heure ne se décale que de minutes ou d'heures ; un nombre seul est refusé (« ADDITION impossible avec une heure »), comme les jours ne s'ajoutent qu'à une date.
- `h2 − h1` donne des minutes, négatives si h2 précède : `14:30 − 8:05` vaut 385. `le nombre de minutes entre h1 et h2`, `le nombre d'heures entre h1 et h2` comptent les unités entières (§ 14.6).
- Les heures se comparent (`<`, `≥`…) et se trient. Un champ `(heure)` d'entité se range en texte `14:30`, triable ; dans `dont`, `le début est supérieur à 12:00`.
- *(2.54)* Une heure saisie (une zone, `t en heure`, une réponse) se tape aussi `13h30`, `13.30`, `13 30`, `1330`, `930` ou `13h`.
- `t en heure` lit un texte (§ 4.5) ; `la réponse en heure à « Début ? »` aussi (§ 17) : « « 25:00 » n'est pas une heure : écris heures:minutes (14:30). »
- Les unités `minute`, `minutes`, `heure`, `heures` après un nombre, comme `jours` ou `mois`, ne réservent rien ailleurs.
- En forme compacte : `8:05 + 15 _minutes`, `_maintenant`, `_écart_minutes(h1 ; h2)`, `_écart_heures(h1 ; h2)`, `t _en_heure`.

### 14.8 Le mois, le jour, en toutes lettres *(2.4)*

```
Afficher le mois de l'échéance.                  →  10
Afficher le jour de l'échéance.                  →  16
Afficher le jour de la semaine de l'échéance.    →  vendredi
Afficher l'échéance en toutes lettres.           →  vendredi 16 octobre 2026
```

- Comme `l'année de d` (§ 14.5) : `le mois de d` et `le jour de d` sont des nombres entiers ; `le jour de la semaine de d` est un texte, de « lundi » à « dimanche ».
- `d en toutes lettres` est un texte : le jour de la semaine, le jour (« 1er » le premier du mois), le mois, l'année. Seulement d'une date : « « en toutes lettres » s'applique à une date ».
- Forme compacte : `d.mois`, `d.jour`, `d.jour_de_la_semaine`, `d _en_toutes_lettres`.

## 15. Fichiers et images *(v0.3)*

### 15.1 Valeurs

- Deux sortes de valeurs : un **fichier**, contenu quelconque, et une **image**, dont les premiers octets désignent un format PNG, JPEG, GIF ou WebP.
- Leur contenu voyage avec la valeur : dans une entité, il est rangé dans la base, pas sous forme de chemin.
- Taille maximale : celle de SQLite, 1 000 000 000 octets (`SQLITE_MAX_LENGTH`).

### 15.2 Lire et écrire

```
La photo du membre devient le fichier « photos/ana.jpg ».
Enregistrer la photo du membre dans « copie.jpg ».
```

- `le fichier « chemin »` lit un fichier du disque. Le chemin est un texte écrit tel quel, ou une expression entre parenthèses : `le fichier (chemin)`. Sans texte ni parenthèse après lui, `le fichier` reste un nom ordinaire.
- Un chemin relatif part du dossier du programme ; dans la boucle interactive, du dossier courant. Fichier absent ou illisible : erreur à l'exécution.
- Une image est un fichier dont la signature est reconnue. Ranger dans un champ `(image)` un fichier qui n'en est pas une est une erreur : « « rapport.pdf » n'est pas une image (PNG, JPEG, GIF ou WebP). »
- *(2.83)* `t en fichier` fait d'un texte un fichier, en UTF-8, tel quel, pour l'enregistrer : `Le f vaut le carnet en fichier.` puis `Enregistrer le f dans « carnet.adi ».` Un carnet de trafic, un fichier de réglages, un texte pour un autre logiciel. Autre chose qu'un texte : « « en fichier » s'applique à un texte, pas à un nombre. » Forme compacte : `t _en_fichier`.
- `Enregistrer … dans « chemin ».` écrit le contenu. Un fichier existant n'est jamais écrasé : erreur, vérifiée à la phrase puis au moment d'écrire. Enregistrer deux fois au même chemin dans une exécution est aussi une erreur. *(Écraser explicitement demandera sa propre tournure.)*
- *(3.115)* **`Enregistrer … dans « chemin », sur-le-champ.`** écrit le fichier à cette phrase, pas à la fin de l'exécution : la phrase suivante peut le relire, le mesurer, le passer à une commande. Il n'écrase pas plus qu'un autre (« existe déjà : il n'est jamais écrasé »). Il ne se défait pas : si la suite de l'exécution échoue, le fichier reste, alors que les écritures sans la clause sont abandonnées. Après le chemin, rien d'autre ne se dit : « Après le chemin, seul « , sur-le-champ » se dit ». Forme compacte : `_enregistrer photo _dans « copie.jpg » _sur_le_champ`.
- *(3.115)* **`le fichier « chemin » existe`**, **`n'existe pas`** : une condition, vraie si le fichier est sur le disque (là où il serait lu, ou là où il serait écrit). Le chemin s'écrit tel quel ou entre parenthèses : `Tant que le fichier (l'endroit) existe : …` cherche un nom libre. Le fichier n'est pas lu. Un fichier qu'un `Enregistrer` sans `sur-le-champ` écrira à la fin de l'exécution n'existe pas encore. `existe` ne suit qu'un `le fichier …`. Forme compacte : `_fichier « a.wav » _existe`, `_non (_fichier « a.wav » _existe)`.
- `enregistrer` ne peut pas commencer le nom d'une action.
- Lire ou écrire sur le disque est un effet de bord : réservé aux actions, jamais aux calculs.
- Écrire sur le disque ne s'annule pas avec la transaction : les écritures sur le disque sont donc différées à la fin de l'exécution, et n'ont lieu que si elle réussit. Elles se font toutes ou aucune : si l'une échoue, celles déjà faites sont retirées, et l'exécution échoue.

### 15.3 Ce qu'on en connaît

| Tournure | Valeur |
|---|---|
| `la taille de la photo` | nombre d'octets |
| `le format de la photo` | texte : `« PNG »`, `« JPEG »`, `« GIF »`, `« WebP »`, ou `« inconnu »` pour un fichier |
| `le nom de fichier de la photo` | texte : le nom du fichier d'origine, sans son dossier |

- Ces trois noms (`taille`, `format`, `nom de fichier`) sont des champs de toute valeur fichier. Ils ne réservent rien : une classe peut déclarer des champs du même nom, un calcul peut s'appeler `taille`, et un nom déclaré l'emporte toujours.
- Un fichier ne se modifie pas. Deux fichiers sont égaux s'ils ont le même contenu ; ils ne se comparent pas par ordre.
- `Afficher la photo.` écrit `une image JPEG de 2,3 Mo`, ou `un fichier de 7 octets`. Unités : octets, Ko, Mo, Go, en puissances de 1000, une décimale au plus, arrondie au plus proche (1 050 octets : `1,1 Ko`).
- Afficher l'image elle-même attend les interfaces graphiques (charte, art. 11).

### 15.4 Exporter un tableau

```
Exporter les membres conservés, par nom, avec le nom, le prénom et la cotisation, dans « membres.csv ».
Exporter les œuvres conservées dont la cotisation est positive dans « œuvres.csv ».
```

- Les objets d'une recherche (§ 16.4), avec `dont` et `, par …` comme une boucle, deviennent les lignes d'un tableau CSV, qu'un tableur ouvre directement.
- `, avec …` choisit les colonnes, comme une liste d'écran (§ 22.1) : des champs de l'entité, ou le champ d'un objet qu'elle désigne (`le nom du compositeur`). Le titre de chaque colonne reprend ce qui est écrit, sans l'article et avec une majuscule : `Nom du compositeur`. Sans `avec`, tous les champs, sauf les fichiers, les images et les champs multiples.
- **Le fichier** suit la règle d'`Enregistrer` (§ 15.2) : écrit à la fin d'une exécution réussie, jamais si elle échoue, jamais par-dessus un fichier existant (« « membres.csv » existe déjà : il n'est jamais écrasé. »), jamais deux fois le même chemin dans une exécution.
- **Le format.** UTF-8 avec marque d'ordre (les tableurs reconnaissent alors les accents), séparateur `;`, lignes terminées par CR LF, cellules entre guillemets quand elles contiennent un `;`, un guillemet (doublé), un retour à la ligne ou une espace au bord (RFC 4180, citée de mémoire). Nombres en forme exacte, virgule décimale, sans séparateur de milliers (`1234,5`, `-3`) ; dates `jour.mois.année` ; `vrai`, `faux` ; un lien par sa clé (§ 22.1) ; un champ absent : une cellule vide.
- Le point-virgule et la virgule décimale sont ce qu'attend un tableur réglé en français ou en suisse romand. Ce réglage dépend de l'ordinateur : non vérifié sur toutes les versions d'Excel, de Numbers et de LibreOffice.
- Aucun mot réservé : `Exporter` n'est une phrase que suivi de `les` et d'une entité conservée. `Pour exporter les clients :` reste une action, appelée par `Exporter les clients.`
- Un calcul n'exporte pas (§ 9.4) : « Un calcul n'écrit pas sur le disque : exporte dans une action. »
- Lire un tableau : § 15.5.
- En forme compacte : `_exporter membre _conservé [_dont …] [_par nom [_décroissant]] [_avec nom ; compositeur.nom] _dans « m.csv »`.
- *(3.158)* **La langue d'un export** : `Exporter les séances conservées dans « seances.csv », dans la langue du patient.` (ou `, en allemand`) écrit les titres des colonnes, la ligne « Total » et les valeurs permises dans cette langue, et les nombres à son style (`1234.50` en allemand) ; sans portée, l'export reste en français, quelle que soit la langue de session (un fichier exporté se relit) : § 26.6.

### 15.5 Lire un tableau

```
Pour chaque ligne du tableau « import.csv » :
    Le m vaut un nouveau membre :
        Le nom vaut la colonne « Nom » de la ligne.
        La cotisation vaut la colonne « Cotisation » de la ligne en nombre.
    Conserver m.
```

- `Pour chaque ligne du tableau « f.csv » :` lit le fichier une fois, au début, et parcourt ses lignes dans l'ordre. Le nom de la ligne est libre (`Pour chaque l du tableau …`), sans article, en lecture seule, comme un compteur ; `Sortir de la boucle.` et `Passer au tour suivant.` s'y emploient.
- La première ligne du fichier porte les titres. Les lignes vides sont ignorées. Une ligne qui n'a pas autant de cellules que de titres arrête la lecture : « « import.csv », ligne 3 : 2 cellules pour 3 colonnes. » ; de même un guillemet jamais refermé.
- `la colonne « Nom » de la ligne` est un texte : la cellule telle qu'écrite. Le titre se reconnaît sans tenir compte des accents ni de la casse, comme `contient` (§ 4.5). Une cellule vide est **absente** (§ 16.9) : un champ facultatif la reçoit, un champ obligatoire la refuse. Une colonne inconnue : « Aucune colonne « Pays » dans ce tableau : Nom, Cotisation, Ville. »
- Les conversions du § 4.5 lisent la cellule : `… en nombre`, `… en date`, `… en vrai ou faux`.
- Le format est celui d'un tableur ou d'un export (§ 15.4) : UTF-8, marque d'ordre ignorée ; séparateur deviné sur la ligne des titres, le plus fréquent de `;`, `,` et la tabulation, hors guillemets ; guillemets selon la RFC 4180 (citée de mémoire) ; lignes CR LF ou LF.
- `Afficher ligne.` montre ses cellules, séparées par « ; ».
- Un calcul ne lit pas de tableau (§ 9.4). Aucun mot réservé : `colonne` et `tableau` ne comptent qu'ainsi placés ; un nom, un calcul ou un champ `colonne` déclaré l'emporte.
- En forme compacte : `_pour_chaque ligne _tableau « f.csv »`, `_colonne(« Nom » ; ligne)`.

### 15.6 Un rapport *(implémenté le 16 octobre 2026)*

```
Exporter les membres conservés, par nom, avec le nom, la catégorie et la cotisation,
    avec le titre « Cotisations 2026 », avec le total de la cotisation, dans « cotisations.pdf ».
```

- **L'extension décide du format.** `.csv` : le tableau (§ 15.4). `.html` : une page prête à imprimer (A4, l'en-tête du tableau répété à chaque page, la date d'édition en pied, « Édité le »), que la machine écrit elle-même, partout. `.pdf` : la même page mise en page par l'atelier ou par une application fabriquée, numérotée « page 1 / 3 » ; l'attribut `lang` de la page, « Édité le » et le pied de page suivent la langue de rendu, le français sans portée (§ 26.6, 3.158) ; en console et dans le navigateur, « Un PDF se fabrique dans l'atelier ou dans une application fabriquée ; ici, exporte en « .html » et imprime la page depuis le navigateur. »
- `, avec le titre « … »` : en tête du rapport ; un CSV n'en a pas.
- `, avec le total de la cotisation [et du montant]` : une dernière ligne « Total », la somme des nombres de chaque colonne nommée ; aussi dans un CSV. Une colonne exportée seulement : « Le total porte sur une colonne exportée : ajoute « … » aux colonnes. »
- Les nombres s'alignent à droite ; un mot de passe s'écrit « •••••• » (§ 22.14).
- **Où s'écrit le fichier** : à côté du programme, comme `Enregistrer` (§ 15.2) ; dans une application fabriquée, qui n'est pas modifiable, dans le dossier `Documents/<Nom de l'application>` de l'utilisateur.
- Forme compacte : `_exporter membre _conservé _avec nom ; cotisation _titre « C » _total cotisation _dans « m.pdf »`.

### 15.6 bis Sauvegarder la base *(2.29, implémenté le 20 octobre 2026)*

```
Sauvegarder la base dans « Sauvegarde Cabinet.grymd ».
Sauvegarder la base dans (« Cabinet du » suivi d'aujourd'hui suivi de « .grymd »).
```

- Une copie complète de la base du programme, telle que l'exécution la voit à cette phrase (ce qu'elle a conservé avant compris), dans un fichier qu'un atelier restaure (docs/atelier.md, § 5 sexies) ou qu'un programme ouvre comme base.
- Écrite comme `Enregistrer` (§ 15.2) : à la fin de l'exécution réussie, jamais si elle échoue ; à côté du programme, ou dans `Documents/<Nom de l'application>` d'une application fabriquée (§ 15.6). Jamais par-dessus un fichier : si le nom est pris, sur le disque ou par cette exécution, la copie s'appelle « Sauvegarde Cabinet (2).grymd », puis « (3) »…
- Un programme sans entité conservée n'a pas de base : « Ce programme n'a pas de base : il ne conserve aucune entité. ». Un calcul ne sauvegarde pas (§ 9.4).
- Aucun mot réservé : `Sauvegarder` n'est cette phrase que suivi de `la base dans`.
- **Une par jour passé** *(2.53)* : `Sauvegarder la base dans « Sauvegardes/Praxis », une par jour passé.` Le chemin devient un préfixe : la copie s'appelle `Praxis-2026-10-24-1017.coffre` (`.grymd` pour une base non chiffrée), à la date et à l'heure de la phrase ; puis, dans ce dossier, pour chaque jour avant aujourd'hui, seule la copie la plus récente de ce préfixe reste, les autres s'effacent. Aucun autre fichier n'est touché, ni un autre préfixe. Sans mot de passe : « une par jour passé » ne se combine pas avec `avec le mot de passe`. Forme compacte : `_sauvegarder _dans « … » _une_par_jour_passé`.
- Forme compacte : `_sauvegarder _dans « c.grymd »`.

#### Le coffre *(2.30)*

```
Sauvegarder la base dans « ~/Sauvegardes/Cabinet.coffre » avec le mot de passe le code de l'écran.
Restaurer la base depuis la sauvegarde de l'écran avec le mot de passe le code de l'écran.
Restaurer la base depuis « Cabinet 20.10.2026.grymd ».
```

- **`avec le mot de passe m`** chiffre la copie : rien ne l'ouvre sans `m`. La clé vient du mot de passe par Argon2id (RFC 9106, 64 Mio, 3 passes, un sel aléatoire de 16 octets), le contenu est chiffré et authentifié par XChaCha20-Poly1305 (un nonce aléatoire de 24 octets), par Monocypher 4.0.2 (`vendor/monocypher`). Le fichier commence par `GRYMCOFFRE1` ; un octet changé, ou un en-tête retouché, et il ne s'ouvre plus. Le mot de passe n'est rangé nulle part : perdu, la copie est perdue.
- **`Restaurer la base depuis f`** : `f` est un chemin ou un fichier (une zone `(fichier)` d'un écran). Une copie chiffrée demande son mot de passe ; elle est déchiffrée, puis vérifiée : une base GrymoiR (table `grym_schema`) intacte (`PRAGMA integrity_check`). Sinon, rien ne change : « Mot de passe faux, ou sauvegarde abîmée : elle ne s'ouvre pas. », « Cette sauvegarde est chiffrée : il faut son mot de passe. », « Ce fichier n'est pas une base GrymoiR. ».
- **Quand elle a lieu.** La copie vérifiée s'écrit à côté de la base, `base.grymd.restaurer`, à la fin de l'exécution réussie, comme `Enregistrer` ; elle prend la place de la base **à la prochaine ouverture**, avant qu'aucun objet ne soit lu : un programme en cours garde en mémoire des objets de l'ancienne base, qui ne doivent pas se mêler à la nouvelle. La base d'avant n'est jamais perdue : elle devient `base.grymd avant restauration 2026-10-20 14h26.grymd`. Une seconde restauration demandée avant la réouverture remplace la première.
- **Chemins** *(2.30, pour toutes les écritures)* : `~/` en tête désigne le dossier de l'utilisateur (`~/Library/Mobile Documents/com~apple~CloudDocs/Cabinet`, le dossier iCloud Drive sur un Mac) ; sous Windows, `~/Documents` est le vrai dossier Documents, là où OneDrive l'a peut-être déplacé (`C:\Users\x\OneDrive\Documents`), et non `C:\Users\x\Documents`, que l'Explorateur ne montre alors pas sous ce nom *(3.78)* ; un dossier qui manque se crée, pour `Enregistrer`, `Exporter` et `Sauvegarder`. `Sauvegarder` crée et essaie son dossier dès la phrase : une sauvegarde impossible (un dossier synchronisé absent, un disque plein) se dit là, où `Essayer` la rattrape (« Sauvegarde impossible dans « … » : le dossier ne s'écrit pas. »).
- Forme compacte : `_sauvegarder _dans « c.coffre » _mot_de_passe m`, `_restaurer _depuis f [_mot_de_passe m]`.
- *(2.85)* **`Vérifier la sauvegarde f [avec le mot de passe m].`** fait tout ce que `Restaurer` fait avant de remplacer : la copie se lit, se déchiffre (un coffre de format 2 avec son mot de passe, sinon celui de la séance ; un coffre de format 1 avec le sien), puis se vérifie : une base GrymoiR (`grym_schema`), intacte (`PRAGMA integrity_check`). Rien ne change, ni la base ni le disque. Sinon, l'échec se rattrape et dit pourquoi : « Ce fichier n'est pas une base GrymoiR. », « Ce fichier n'est pas une base GrymoiR intacte : la sauvegarde est abîmée ou incomplète. », « Mot de passe faux, ou sauvegarde abîmée : elle ne s'ouvre pas. », « Aucune sauvegarde à vérifier. » (f absent). Le programme n'a pas besoin d'une base pour vérifier une copie en clair. Après « Vérifier la sauvegarde », un mot qui n'est ni « de », « du », « des » ni « d' » : `Vérifier la sauvegarde du cabinet.` reste une action du programme. Pas dans un calcul : « Un calcul ne lit pas le disque : vérifie la sauvegarde dans une action. » Forme compacte : `_vérifier_sauvegarde f [_mot_de_passe m]`.
- *(2.85)* **`la dernière sauvegarde de « Sauvegardes/Praxis »`** : le chemin de la copie la plus récente qu'a écrite `Sauvegarder la base dans « Sauvegardes/Praxis », une par jour passé.` (`Praxis-AAAA-MM-JJ-HHMM[ (n)].coffre` ou `.grymd`, la date puis l'heure puis le rang), ou absent s'il n'y en a aucune. Les copies écrites par l'exécution en cours, qui n'arrivent sur le disque qu'à sa fin, n'y sont pas encore. Après « de », un texte écrit ou une parenthèse : `la dernière sauvegarde du cabinet` reste le champ d'un objet. Pas dans un calcul. Forme compacte : `_dernière_sauvegarde « p »`. Praxis vérifie ainsi, une fois par jour, la copie de la veille avant d'écrire celle du jour : `Vérifier la sauvegarde (la dernière sauvegarde de (dossier suivi de « /Praxis »)).`

### 15.7 Un son *(implémenté le 16 octobre 2026)*

```
Une visite, conservée, a :
    un lieu (texte),
    un mémo (son), facultatif.
```

- `(son)` est un fichier dont la signature est reconnue, comme `(image)` (§ 15.3) : WAV, MP3, AAC, M4A, Ogg, WebM, FLAC. Un autre fichier est refusé : « « contrat.pdf » n'est pas un son (WAV, MP3, M4A, Ogg, WebM ou FLAC). » `le format du mémo` donne le format reconnu.
- *(3.115)* **`la durée du mémo`** : la durée d'un son, un nombre entier de **millisecondes** (2,5 secondes : 2500). Un son n'a pas de cadence, d'où cette unité, quand une vidéo se compte en images (§ 15.11). La machine lit seule l'en-tête d'un WAV ; l'atelier et les applications fabriquées décodent les autres formats. Absente si le fichier n'est pas un son, ou si rien ne sait le mesurer (un MP3 en console) : `Si la durée du mémo est absente, …`.
- M4A se reconnaît à son conteneur MP4, qui peut aussi porter une vidéo : on n'en écouterait que le son.
- Dans le navigateur, `Afficher le mémo de v.` et les fiches, affichée ou déduite *(2.9)*, montrent un lecteur, avec ses commandes. Une zone `(son)` accepte un fichier sonore ; sur un téléphone, elle propose aussi d'enregistrer au micro (attribut `capture`, selon le navigateur du téléphone).
- Dans l'atelier et les applications fabriquées *(2.9)*, une zone `(son)` accepte un fichier sonore, l'écoute (« ▶ Écouter ») et l'enregistre au micro (« ● Dicter », un second clic arrête ; le menu « Micro » choisit l'entrée) ; l'enregistrement remplit la zone comme un fichier choisi, et la transcription suit (§ 15.8). Le format enregistré est le premier que le système sait écrire parmi M4A, Ogg, FLAC et WAV. `Afficher le mémo de v.` pose un lien « ▶ Écouter » dans le fil ; les fiches, un lecteur. Sous macOS, le système demande une fois l'accord pour le micro.
- **Le son d'une vidéo** *(3.71)* : dans l'atelier et les applications fabriquées, le sélecteur d'une zone `(son)` propose aussi les vidéos MP4, MOV et M4V (l'extension, en minuscules ou en capitales). Au moment du choix, la piste son en est tirée, lue sur le disque morceau par morceau sans charger les images, puis allégée en MP3 comme par `en MP3` (§ 15.8) : la zone reçoit ce MP3, nommé comme la vidéo (« réunion.mov » donne « réunion.mp3 »), et la vidéo n'entre jamais dans la base (une heure de vidéo pèse des gigaoctets, son son en MP3 environ 29 Mo). Un son AAC (celui des téléphones et des appareils photo) ou MP3 se lit ; un autre codec, une vidéo sans son, tronquée, rangée en fragments, ou un fichier qui n'est pas une vidéo laissent la zone telle quelle et l'écran le dit : « « réunion.mov » : Cette vidéo n'a pas de son. ». De même, un MP4 qui porte des images, arrivé autrement dans un son (`le fichier « x.mp4 »`, un son déjà rangé), passe au décodeur par sa piste son seule, pour `en MP3`, la transcription et `les segments de` : jusqu'à la 3.70, le moteur GStreamer de Qt 6.4.2 (Linux) tombait sur un tel fichier (erreur de segmentation, reproduite le 2 décembre 2026), le traitant comme un M4A. Un décodeur qui ne rend plus rien pendant trente secondes échoue au lieu de tenir l'application. Un WebM qui porte des images n'est pas concerné : non traité. Rien ne change dans la langue ; le navigateur et la console, qui ne décodent rien, non plus.
- La transcription en texte (`transcrite du mémo`) est à l'étude : reconnaissance locale (Whisper), rien ne quitte l'ordinateur.

### 15.8 Une transcription *(étape 1, le 17 octobre 2026)*

```
Une visite, conservée, a :
    un mémo (son), facultatif,
    une note (texte), facultative, transcrite du mémo.
```

- `, transcrite du mémo` (accordé : `transcrit` pour un champ masculin ; `du`, `de la`, `de l'`) : un champ de texte d'une entité reçoit le texte d'un champ `(son)` de la même entité, déclaré avant lui. Chaque fois que le son change, la machine le fait transcrire et range le texte dans le champ, conservé en base avec lui.
- **Dans un écran aussi** : une zone (texte) peut être `transcrite du mémo`, le mémo étant une zone (son) de l'écran déclarée avant elle. Choisir un son la remplit aussitôt, dans l'atelier et les applications :
  ```
  L'écran de visite montre :
      un mémo (son),
      une transcription (texte), facultative, sur plusieurs lignes, transcrite du mémo.
  ```
  Dans l'atelier, l'entrée « Son » de la palette pose ces deux zones d'un coup, la transcription juste dessous ; ce sont deux éléments, chacun avec sa taille.
- Le texte transcrit reste un texte ordinaire, **que l'utilisateur peut corriger**. Il est remplacé si le son change de nouveau.
- La transcription est faite par l'interface. Sans transcripteur (la console, le navigateur aujourd'hui), le champ reste tel quel.
- **Le transcripteur** (étape 2, le 17 octobre 2026) : Whisper, par whisper.cpp (v1.9.5), dans l'atelier et les applications fabriquées, sur l'ordinateur, sans rien envoyer ; le modèle large-v3-turbo, sans contexte entre les passages (`-mc 0`) et sans découpe du son, configuration retenue après essai sur une assemblée de 71 minutes (complète, sans boucle, environ 12 fois le temps réel sur un Mac à puce Apple). Les phrases que Whisper invente dans les silences sont retirées. Un WAV se lit directement ; MP3, M4A, Ogg, WebM et FLAC passent par le décodeur de Qt. Le modèle (`ggml-large-v3-turbo-q5_0.bin`) est cherché dans l'application, puis dans le dossier de données de GrymoiR ; `GRYMOIR_MODELE_TRANSCRIPTION` en désigne un autre. Le modèle est inclus dans l'atelier (il transcrit hors ligne dès l'installation) et, *(2.39)*, dans toute application fabriquée, qu'elle transcrive ou non : 547 Mo de plus pour chacune ; jusqu'au 22 octobre 2026, seulement si son programme déclarait un champ transcrit. - **La relecture** (étape 3b) : dans la zone de saisie où on lit le texte transcrit, **tous les nombres** sont surlignés, et les **mots dont Whisper doute** (probabilité sous 0,5) sont en plus soulignés ; corriger un mot douteux retire son doute. Les marques sont des caractères Unicode invisibles, rangés dans le texte même (U+2064 en tête : « transcrit » ; U+2062 et U+2063 autour d'un mot douteux), pour qu'elles suivent le texte partout, base, écrans et copies d'un champ à l'autre. Elles ne se voient pas dans une fiche, un rapport ou un PDF, et sont retirées d'un export CSV. Elles comptent dans `la longueur de` un texte, et une recherche `contient` qui chevauche le bord d'un mot douteux ne le trouve pas. En console et dans le navigateur, pas encore de transcription.
- Forme compacte : `_une note (texte) _transcrit mémo`.
- **Sur demande** *(2.78)* : `la transcription de x`, x un son, rend son texte par le même transcripteur, ou absent (sans transcripteur, son muet, échec). Le programme décide alors quand transcrire : `Si le morse du p est absent et la parole transcrite du poste, la transcription du p devient la transcription du son capté.`
- **L'amorce** *(2.80)* : `Amorcer la transcription avec t.`, t un texte, donne au transcripteur le vocabulaire attendu (indicatifs, codes, noms propres, termes d'un métier), pour toutes les transcriptions suivantes de l'exécution : champs transcrits, zones transcrites et `la transcription de x`. Whisper le reçoit comme le texte qui précède, à chaque fenêtre de 30 secondes, et en tient compte pour l'orthographe ; le texte déjà transcrit n'y entre toujours pas (`-mc 0` tenu). `Amorcer la transcription avec absent.` retire l'amorce. Whisper n'en garde que les 223 derniers morceaux de mots (whisper.cpp v1.9.5 : la moitié de son contexte de texte, moins une marque) : une amorce courte, l'essentiel à la fin. Une phrase d'action : « Un calcul n'amorce rien : amorce dans une action. » Sans transcripteur (console, navigateur), elle ne fait rien. Forme compacte : `_amorcer t`.
- **En toute langue** *(2.86)* : `Amorcer la transcription avec t, en toute langue.` fait de même, et laisse Whisper reconnaître la langue parlée : la parole s'écrit dans sa langue, telle qu'elle est dite. Sans cette mention, le français est imposé, comme avant : une parole dans une autre langue risque alors d'être mal transcrite, ou rendue à peu près en français (non mesuré ici). La mention vaut jusqu'à la prochaine phrase `Amorcer` ; sans transcripteur, la phrase ne fait rien. Forme compacte : `_amorcer t _toute_langue`.
- **Les segments** *(3.39)* : `les segments de x`, x un son, rend la transcription découpée, une liste de textes JSON qui se lisent avec `le champ « … » de s` (§ 22.18), comme `les décodages WSJT` (§ 22.26) : `début` et `fin` (en secondes depuis le début du son, au centième, écrits avec un point : « 3.75 »), `langue` (le code ISO 639-1 de la langue reconnue : « tr », « fr »), `texte` (le segment, sans les marques de relecture), `mots` (`Pour chaque mot du champ « mots » de s :`, chacun avec `mot`, `début`, `fin`, et `douteux`, vrai sous une probabilité de 0,5). Le son est d'abord **coupé aux pauses** (0,4 seconde au moins sous un seuil tiré de l'enregistrement même : huit décibels au-dessus du bruit de fond, dix au moins sous la voix, comme la dictée), chaque morceau ramené à sa parole avec 0,2 seconde de marge, le silence écarté, un morceau de moins d'une seconde recollé à son voisin le plus proche, un morceau de plus de 28 secondes coupé à son endroit le plus calme ; puis **chaque morceau est transcrit à part**. Sous `Amorcer … en toute langue`, chacun reçoit ainsi sa propre langue : whisper.cpp ne reconnaît la langue qu'une fois par passe, et un entretien où l'on passe du français au turc serait sinon transcrit dans une seule langue. Sur un morceau très court, la langue reconnue est moins sûre (non mesuré). Sans la mention, le français est imposé, comme pour `la transcription de x`. Les heures des mots viennent de l'horodatage par morceau de mot de whisper.cpp (`token_timestamps`) : approchées, non mesurées sur un vrai entretien. Sans transcripteur (console, navigateur), ou si la transcription échoue, la liste est vide. Autre chose qu'un son : « « les segments de » se lisent dans un son, pas dans un texte. » Les nombres se lisent après `en remplaçant « . » par « , »` puis `en nombre`. `Pour chaque s parmi les segments de x :`, `Les morceaux valent les segments de x.` ; `segments` ne compte qu'ainsi placé, un nom déclaré l'emporte. Écrit pour Drogman (transcription d'entretiens, 17 novembre 2026). Forme compacte : `_segments x`.
- **Les voix** *(3.40)* : `les voix de x`, x un son, dit qui parle quand : une liste de textes JSON lus par `le champ « … » de p`, `début` et `fin` (secondes, au centième, avec un point) et `voix` (1, 2, 3… : la voix 1 est celle qui parle la première, la 2 la deuxième à prendre la parole). `les 3 voix de x`, ou `les (n) voix de x`, donne le nombre de personnes quand on le connaît, de 1 à 20 : sherpa-onnx conseille de le donner ; sans lui, les voix se regroupent sous un seuil (0,5, celui de ses exemples), et deux personnes à la voix proche peuvent n'en faire qu'une, ou une seule en faire deux. La séparation se fait sur l'ordinateur, sans rien envoyer : sherpa-onnx (k2-fsa, v2.0.1), chargé à l'exécution, avec la segmentation de pyannote 3.0 et l'empreinte vocale CAM++ de 3D-Speaker entraînée sur VoxCeleb ; les passages de moins de 0,3 seconde tombent, deux passages de la même voix séparés de moins d'une demi-seconde se rejoignent. Le dossier `voix` (la bibliothèque, onnxruntime, les deux modèles) est téléchargé par CMake (macOS, Linux x86-64), embarqué dans l'atelier et dans toute application fabriquée ; `GRYMOIR_VOIX` en désigne un autre. Sans lui, ou si la séparation échoue, `les voix de x` **échoue** (rattrapable par `Essayer`) : « Les voix ne se séparent pas : les modèles des voix sont introuvables (…). » ; un nombre hors de 1 à 20 : « Le nombre de voix est un nombre entier de 1 à 20. ». Sans séparateur (console, navigateur), la liste est vide. Essai du 17 novembre 2026, sur un entretien fabriqué par synthèse vocale (espeak-ng, une voix française d'homme, une voix turque de femme, six tours en alternance, 28 secondes) : les six passages trouvés à moins d'un tiers de seconde de leurs bords, cinq rendus à la bonne voix, le cinquième (français) donné à la voix turque, avec ou sans le nombre de personnes ; une vraie conversation reste à mesurer. Windows : pas encore (aucune archive « win-x64-shared » sous ce nom dans la publication de sherpa-onnx, relevé le 17 novembre 2026). `Pour chaque p parmi les voix de x :`, `Les passages valent les 3 voix de x.` ; `voix` ne compte qu'ainsi placé. Écrit pour Drogman. Forme compacte : `_voix x`, `_n_voix(3) x`.
- **Écouter** *(3.41)* : `Écouter x.` joue le son x sur l'ordinateur, en entier ; `Écouter x, de 4,5 à 7.` de la seconde 4,5 à la seconde 7 (le passage d'un segment ou d'une voix) ; `Arrêter l'écoute.` l'arrête. Le programme n'attend pas la fin du son ; une nouvelle écoute remplace la précédente ; le même son, rejoué, ne se recharge pas. Le son garde son format (WAV, MP3, M4A…), lu par le lecteur du système. Le début et la fin sont des nombres de secondes, la fin plus loin que le début : « Une écoute va d'une seconde positive à une seconde plus loin. » ; autre chose qu'un son : « « Écouter » joue un son, pas un texte. ». Un nom fait de plusieurs mots s'entoure de parenthèses, sans quoi « à » s'y joindrait : `Écouter le son, de (le départ) à (la fin du t + 0,3).` Hors de l'atelier et des applications fabriquées (console, navigateur), rien ne se joue. Écrit pour Drogman (réécouter un tour de parole). Forme compacte : `_écouter x`, `_écouter x _dès d _jusqu f`, `_arrêter_écoute`.
- **Les langues attendues** *(3.42)* : `Amorcer la transcription avec t, en toute langue parmi « fr, tr ».` nomme les langues de l'enregistrement, par leur code ISO 639-1, séparés comme on veut. Pour `les segments de x`, un morceau que Whisper reconnaît dans une autre langue (trois mots de turc pris pour de l'azéri ou du néerlandais) est transcrit de nouveau dans la plus probable des langues attendues, d'après les probabilités de Whisper lui-même ; une seule langue nommée : elle est imposée. Un code que Whisper ne connaît pas est ignoré ; aucun code connu : comme `en toute langue`. Ce que la liste ne répare pas : une langue attendue prise pour l'autre (du turc pris pour du français). `la transcription de x`, d'un seul tenant, n'en tient pas compte. Éprouvé avec le modèle d'essai de whisper.cpp seulement (il reconnaît « nl » sur tout : les six morceaux d'un entretien fabriqué sont repris en français) ; avec le vrai modèle : non mesuré. Écrit pour Drogman. Forme compacte : `_amorcer t _toute_langue _parmi_langues « fr, tr »`.
- **En MP3** *(3.43)* : `x en MP3`, x un son, rend ce son allégé pour la parole : un MP3 mono, 16 kHz, 64 kbit/s, soit environ 29 Mo par heure, quel que soit le format de départ (une heure de WAV pèse plusieurs centaines de mégaoctets). `Si la taille du mémo > 30000000, le mémo devient le mémo en MP3.` Le son est décodé comme pour la transcription (qui le lit de toute façon à 16 kHz), puis encodé par Shine (`vendor/shine`, LGPL 2, compilé dans l'atelier seul). `absent en MP3` reste absent ; autre chose qu'un son : « « en MP3 » s'applique à un son, pas à un texte. » ; un son qui ne se décode pas : « Le son ne se compresse pas : … » (un échec, rattrapable). Hors de l'atelier et des applications fabriquées (console, navigateur), le son reste tel quel. La compression perd de la qualité, et ne se défait pas : pour de la musique, garder l'original. Éprouvé : dix secondes de WAV donnent 278 trames de 288 octets, relues par un autre lecteur (mutagen) à 10,008 secondes. Écrit pour Drogman. Forme compacte : `x _en_MP3`.
- **La langue d'un texte** *(2.86)* : `la langue reconnue de t` rend le code ISO 639-1 de sa langue, `« fr »`, `« en »`, `« de »`, `« es »`, `« it »`, `« nl »` ou `« pt »`, d'après ses mots outils (articles, pronoms, prépositions, salutations courantes), sans accents ni casse, les élisions coupées (« c'est » : « c » et « est ») ; la langue qui en compte le plus l'emporte si elle en a deux au moins et un de plus que la suivante. Sinon, absent : un texte trop court, des indicatifs, des chiffres (« CQ CQ HB9 »). C'est une estimation, sans dictionnaire ni service extérieur ; elle se trompe sur une phrase très courte ou mêlée de deux langues. t absent : absent ; autre chose qu'un texte : « « la langue reconnue de » attend un texte. » Permise dans un calcul. Forme compacte : `_langue t`. Écoutille s'en sert pour n'envoyer à DeepL que la parole qui n'est pas française.
- **Le morse** *(2.78)* : `le morse de x`, x un son (un WAV PCM 16 bits, mono ou non, à toute fréquence), rend le texte lu en capitales (« CQ DE HB9ABC K »), ou absent s'il n'y a pas de morse (de la voix, du bruit). Le décodage se fait sur l'ordinateur (`src/morse.c`) : la note dominante de 300 à 1500 Hz, qui doit porter l'essentiel de l'énergie ; son enveloppe toutes les 4 ms, avec deux seuils ; la durée du point tirée des porteuses et des silences (de 5 à 50 mots par minute) ; la table de l'UIT (lettres, chiffres, ponctuation, « `<SK>` »). Une suite inconnue s'écrit « ? » ; au-delà de trois sur dix, ou moins de deux signes reconnus : absent. Éprouvé sur du morse fabriqué, de 8 à 40 mots par minute, jusqu'à un bruit plus fort que la note.

### 15.9 Les lignes, le JSON *(3.02)*

```
Pour chaque ligne parmi les lignes du fichier « journal.log » :
    Si ligne contient « ERREUR », afficher ligne.
Les relevés valent les lignes de la réponse.

Les articles valent la liste « pain » et « lait ».
Les données valent la table où « client » vaut « Ana », « total » vaut 12,50 et « articles » vaut les articles.
Afficher le JSON des données.         →  {"client": "Ana", "total": 12.50, "articles": ["pain", "lait"]}
```

- **`les lignes de x`** est une liste (§ 13.10) : les lignes d'un texte, ou d'un fichier lu comme un texte en UTF-8. Le séparateur est le retour à la ligne ; un `\r` qui le précède (fichier Windows) tombe ; un dernier retour à la ligne ne fait pas de ligne vide de plus. Un texte vide n'a aucune ligne. Elle se parcourt (`Pour chaque ligne parmi …`), se range, se trie, comme toute liste. Un fichier qui n'est pas du texte : « Le fichier « photo.png » n'est pas un texte en UTF-8. »
- **`le JSON de x`** est un texte : la valeur écrite en JSON, récursivement. Une **table** (§ 13.11) devient un objet, ses clés dans leur ordre d'arrivée ; une **liste** ou un **ensemble**, un tableau ; un texte, une chaîne, échappée (`\"`, `\\`, `\n`, les caractères de contrôle en `\u00XX`, les autres en UTF-8) ; un nombre, sa forme canonique (`12.50`) ; vrai ou faux, `true`, `false` ; une date, `"AAAA-MM-JJ"` ; une heure, `"HH:MM"` ; une valeur absente, `null`. Une clé de table est un texte, un nombre ou une date, écrits comme ci-dessus.
- **Les refus** : un objet (« Un objet ne s'écrit pas en JSON : range ses champs dans une table. »), un fichier, une clé qui n'est ni texte ni nombre ni date, une imbrication de plus de 64 niveaux.
- `le JSON de x` est un texte : il s'écrit dans un fichier (`… en fichier`), s'affiche, se range. Dans un envoi (§ 22.18), il resterait une chaîne JSON comme tout texte : l'envoi n'a pas encore de corps brut, ce qui permettrait d'y poser un document imbriqué ; reporté. Un JSON se lit par un chemin connu (§ 22.18 : `le champ « a.b » de r`, `les éléments du champ … de r`), ou tout entier, en table ou en liste (§ 13.11 bis, 3.70).
- Un calcul les emploie librement. `lignes` et `JSON` ne comptent qu'ainsi placés ; un nom déclaré l'emporte.
- En forme compacte : `_lignes x`, `_json(x)`.

### 15.10 Une commande *(3.04)*

```
Les arguments valent la liste « -m », « 2 » et « f ».
La fréquence vaut la sortie de la commande « rigctl » avec les arguments.
Essayer :
    Pour chaque ligne parmi les lignes de la sortie de la commande « wsjtx-decodes », afficher ligne.
En cas d'échec de commande :
    Afficher « Le décodeur ne répond pas : » puis le motif de l'échec.
```

- **`la sortie de la commande « p »`**, et **`… avec les arguments`** : lance le programme `p`, attend qu'il finisse, et rend ce qu'il a écrit, en texte, tel quel, retour à la ligne final compris (`les lignes de` s'en charge, § 15.9). Les arguments sont une liste (§ 13.10) de textes ou de nombres.
- *(8 novembre 2026)* La console sous Windows lance aussi la commande (`CreateProcessW`, sans shell, mêmes limites). Les arguments s'y citent selon les règles de la bibliothèque C de Microsoft : un programme ordinaire les reçoit tels quels ; `cmd` a ses propres règles et les reçoit mal, on lui préfère le programme lui-même.
- **Sans shell.** Le programme et chaque argument passent tels quels au système : rien n'y est interprété, ni `;`, ni `|`, ni `*`, ni `$`. Un texte saisi par un utilisateur, mis dans les arguments, reste un texte : `« deux ; rm -rf / »` arrive au programme comme ces mots-là. Le programme est cherché dans le chemin du système (`PATH`), ou donné par son chemin complet. Son entrée est vide.
- **Les échecs**, rattrapables, de sorte `commande` (§ 18.2) : « La commande « x » est introuvable. » ; un code de sortie non nul, avec la première ligne de ce qu'il a écrit en erreur, « La commande « sh » a échoué (code 3) : oups » ; « … n'a pas fini en 30 secondes : arrêtée. » (le programme est arrêté) ; plus de 16 Mo écrits ; une sortie qui n'est pas du texte en UTF-8.
- **Où.** Dans la console (`grym lancer`), sous Mac et Linux ; dans l'atelier et l'application fabriquée, sous Mac, Windows et Linux. La console sous Windows refuse pour l'instant ; le navigateur refuse (« Une commande se lance dans la console, l'atelier ou une application fabriquée, pas dans le navigateur. »).
- *(3.79)* **D'où elle part, dans l'atelier et l'application fabriquée** : du dossier où le programme écrit ses fichiers (celui du programme ; `Documents/<Nom>` pour une application fabriquée, § 15.6). Un chemin relatif donné à la commande est donc celui qu'`Enregistrer` emploierait. Et un outil livré avec l'atelier, posé à côté de lui (`grym-film`, `docs/film.md`), est trouvé avant d'être cherché dans le `PATH`. La console ne change pas : la commande y part du dossier d'où `grym` est lancé.
- Un calcul ne lance pas de commande (« Un calcul ne lance pas de commande : lance-la dans une action. ») : elle a des effets hors du programme, comme un envoi. Pour la même raison, une transaction annulée n'annule pas ce qu'une commande a fait.
- En forme compacte : `_commande(« rigctl » ; arguments)`.

### 15.11 Une vidéo *(3.68)*

```
Un média, conservé, a :
    un nom (texte),
    un fichier (vidéo).

Le fichier du média devient « rushes/partie-1.mkv ».
Afficher la durée du fichier du média.
```

- `(vidéo)` est un type, pour un champ d'entité ou une zone d'écran. Contrairement à `(son)` et `(image)` (§ 15.1), **le fichier reste sur le disque** : la base garde son chemin, un texte. Un rush de plusieurs dizaines de gigaoctets se déclare ainsi sans rien copier ; la limite de 1 000 000 000 octets (§ 15.1) ne le concerne pas. En contrepartie, la sauvegarde de la base (§ 15.6 bis) ne contient pas les vidéos, et un fichier déplacé est à relier.
- Le chemin s'écrit comme celui de `le fichier « … »` (§ 15.2) : relatif, il part du dossier du programme ; `~/Vidéos/x.mp4` et un chemin absolu restent tels quels.
- Conteneurs reconnus : MP4, MOV, MKV et WebM, à leur contenu, pas à leur extension. Il faut au moins une piste d'images : un son seul dans un MP4 ou un WebM n'est pas une vidéo.
- **À l'écriture du champ ou de la zone** : un fichier qui est là sans être une vidéo est refusé, « « contrat.pdf » n'est pas une vidéo (MP4, MOV, MKV ou WebM). ». Un fichier **absent se garde** : c'est un média à relier (un montage ouvert sur un autre ordinateur, un disque débranché). Un texte vide est refusé.
- **Ses parties** se lisent dans l'en-tête du fichier, à chaque demande, sans décoder une image :

| Tournure | Valeur |
|---|---|
| `la durée du fichier` | nombre entier : la durée **en images**, à la cadence du fichier |
| `la largeur du fichier`, `la hauteur du fichier` | nombres entiers : les pixels de l'image codée |
| `la cadence du fichier` | texte : les images par seconde, en fraction réduite, `« 25 »`, `« 30000/1001 »` |
| `la taille du fichier` | nombre d'octets |
| `le format du fichier` | texte : `« MP4 »`, `« MOV »`, `« MKV »` ou `« WebM »` |
| `le nom de fichier du fichier` | texte : le nom sans son dossier, tiré du chemin |

- **Le fichier n'est pas là, ou n'est plus une vidéo : ses parties sont absentes** (§ 16.9), sauf le nom de fichier, qui se lit toujours. `Si la taille du fichier du média est absente, …` reconnaît un média à relier ; `Le fichier du média devient « autre/chemin.mkv ».` le relie.
- Une partie que l'en-tête ne dit pas est absente elle aussi : la durée d'un MKV dont l'enregistrement a été coupé net, par exemple.
- **Une cadence variable** (une capture d'écran qui saute des images) : la cadence est la plus fréquente du fichier, et la durée est le temps du film compté à cette cadence, pas le nombre d'images qu'il contient. À 2 % près, la cadence est tenue pour constante et la durée est le nombre d'images.
- **Un enregistrement en fragments** (MP4 et MOV fragmentés) : la durée se compte de fragment en fragment ; coupé net par une panne, il donne la durée de ses fragments entiers.
- **MKV et WebM** : la durée est celle que l'en-tête annonce, multipliée par la cadence ; la cadence annoncée est ramenée à la cadence courante la plus proche (`« 60000/1001 »` pour 59,94). Quand l'en-tête ne la donne pas, elle est estimée sur les premières images, à 3 % près.
- La rotation d'une vidéo de téléphone n'est pas lue : la largeur et la hauteur sont celles de l'image codée.
- Ces noms (`durée`, `largeur`, `hauteur`, `cadence`) ne réservent rien, comme `taille` et `format` (§ 15.3) : un champ déclaré du même nom l'emporte. `la longueur du fichier` reste celle du texte, le chemin. Une de ces parties demandée à un autre texte fait prévenir l'analyse (« « hauteur » est la partie d'une vidéo, et se lit ici sur un texte… ») ; à l'exécution, ce texte est pris pour un chemin, et la partie est absente s'il ne désigne pas une vidéo.
- Pour le reste, une vidéo se comporte comme un texte, son chemin : elle s'affiche, se compare, se cherche et s'exporte comme lui. Dans le navigateur, l'atelier et les applications, une zone `(vidéo)` est une zone de texte où l'on écrit le chemin ; le bouton qui parcourt le disque et l'image de la vidéo viennent avec l'aperçu (`conceptions/9-hyperclap.md`).
- **Dans une application servie** (`grym servir`), le chemin est celui d'un fichier de l'ordinateur qui sert : une zone `(vidéo)` laisse donc qui la remplit apprendre si un fichier y existe et s'il est une vidéo. À réserver aux écrans de personnes de confiance ; rien ne l'interdit encore sur une page publique.
- Le nombre de pistes son est mesuré mais pas encore lisible : il attend l'étape des streams du même plan.
- Lire le disque n'est pas un calcul pur : comme `le fichier « … »`, les parties d'une vidéo changent si le fichier change.
- Forme compacte : `_un fichier (vidéo)`, comme tout type.
- Éprouvé sur neuf fichiers fabriqués par ffmpeg 6.1.1 (`tests/videos/`), les mesures comparées à celles de ffprobe ; aucun enregistrement réel d'OBS ni d'un téléphone n'a encore été lu.

## 16. Entités *(v0.3)*

### 16.1 Déclaration

```
Un client, conservé, a :
    un nom (texte),
    un solde (nombre),
    un nombre de commandes (nombre entier),
    un statut actif (vrai ou faux),
    une date d'inscription (date),
    une photo (image),
    un contrat (fichier),
    un parrain (client),
    une licence (texte), unique.
```

- `, conservé,` (ou `, conservée,` pour une entité féminine) fait d'une classe une entité : ses objets peuvent survivre au programme. Héritage, méthodes et aptitudes s'y appliquent comme aux classes.
- Chaque champ déclare son type entre parenthèses, obligatoirement.

| Type | En base |
|---|---|
| `(texte)` | `TEXT` |
| `(nombre)` | `TEXT`, décimal exact sous forme canonique |
| `(nombre entier)` | `INTEGER` |
| `(vrai ou faux)` | `INTEGER`, 0 ou 1 |
| `(date)` | `TEXT`, ISO 8601 |
| `(année)` | `INTEGER`, de 1 à 9999 (§ 14.5) |
| `(fichier)`, `(image)` | `BLOB`, plus le nom de fichier d'origine |
| `(client)`, le nom d'une entité | clé étrangère |

- Un lien pointe vers une entité, jamais vers une classe ordinaire.
- `, unique` : deux objets conservés n'ont pas la même valeur pour ce champ.
- Un champ est obligatoire, sauf s'il est déclaré `, facultatif` (§ 16.9) : conserver un objet dont un champ obligatoire n'a pas de valeur est une erreur.
- Un champ qui ne sert plus se déclare `, abandonné` *(2.49)* : `un code d'accès (mot de passe), abandonné`. Le programme ne le connaît plus (« « code d'accès » inconnu ») ; la migration efface ses valeurs, même conservées, et le dit (« champ « code d'accès » abandonné ; 1 valeur effacée »). On garde la ligne : une base qui n'a pas été lancée depuis l'abandon s'y retrouve aussi, alors que retirer le champ plein serait refusé (2.36). Forme compacte : `_abandonné`.
- `conservé` s'accorde avec le genre de l'entité (`Une facture, conservée, a :`). Seule une entité déclare un type, `, unique` ou un pluriel ; une aptitude peut typer ses champs, sans `, unique`.
- Une entité peut se désigner elle-même dans un lien (`un parrain (client)` dans `client`) ; un lien vers une autre entité suppose qu'elle soit déclarée avant.
- Une entité qui hérite se déclare `Un membre, conservé, est un client.` ; ses champs propres suivent dans la phrase suivante, `Un membre a :`, sans répéter `conservé`. `Un document, conservé, est une chose datée.` déclare une entité qui n'a que des aptitudes.
- Une entité hérite d'une entité, jamais d'une classe ordinaire, et une classe ordinaire n'hérite pas d'une entité. Une aptitude adoptée par une entité doit typer ses champs.
- Pluriel : `s` ajouté au nom ; un pluriel irrégulier se déclare entre parenthèses, comme le masculin d'une aptitude : `Un cheval (chevaux), conservé, a :` (charte, art. 4). *(3.151)* Il peut avoir plusieurs mots, quatre au plus : `Une image clé (images clés), conservée, a :`, puis `le nombre d'images clés conservées`. La forme canonique l'écrivait déjà ainsi, et ne se relisait pas.
- `, hors des fiches,` *(2.10)*, après `, conservé,` : l'entité ne paraît pas en tableau dans la fiche des objets qu'elle désigne (§ 22.3). `Une note, conservée, hors des fiches, a :`, `Une cliente, conservée, hors des fiches, est une personne.` Sur une classe ordinaire : « Seule une entité se tient hors des fiches : … ». Rien ne change en base : l'ajouter ou le retirer ne demande aucune migration. Forme compacte : `_classe _une note _conservé _hors_des_fiches`.

### 16.2 Typage strict

Le typage des entités est vérifié (charte, art. 5) :

- **à l'analyse**, quand le type de la valeur y est connu (une constante, une date, `aujourd'hui`, un fichier lu, un nouvel objet, une comparaison) et le type du champ aussi : dans le bloc d'un nouvel objet, dont la classe est connue ; ailleurs, quand toutes les classes qui déclarent ce nom de champ lui donnent le même type. `Le solde du client devient « abc ».` est alors refusé avant toute exécution ;
- **sinon, avant toute écriture** : la valeur est vérifiée au moment de la ranger dans le champ, et jamais une valeur du mauvais type n'atteint la base.

Un `(nombre entier)` refuse `2,5` et accepte `3,0` ; un `(nombre)` accepte `2`. Un lien accepte un objet de l'entité ou d'une entité qui en hérite. Une `(image)` refuse un fichier dont le format n'est pas reconnu : « « rapport.pdf » n'est pas une image (PNG, JPEG, GIF ou WebP). »

- **Les types déduits** *(3.33)* : l'analyse déduit aussi le type d'une variable, par sa création (`Le n vaut 3.`, `La f vaut la facture conservée dont …`) ou, à défaut, par son nom quand il est celui d'une entité (`Pour régler une facture :`, `Pour chaque personne conservée :`) ; celui d'un champ d'un objet de type connu, d'une zone lue dans un écran (`le patient de l'écran`), d'une recherche d'un objet (`la facture conservée dont …`) ou d'un nombre (`le nombre de …`). Elle **avertit, sans rien refuser**, d'une lecture qui échouerait à l'exécution :
  - le champ d'une valeur : « « période » se lit ici comme le champ d'une valeur (nombre entier), qui n'a pas de champ : à l'exécution, cette lecture échouera. Un calcul « période » manque-t-il, ou un autre objet était-il voulu ? » (la faute que la 3.31 a corrigée dans Praxis, attrapée avant l'exécution) ; les champs intégrés (`l'année de la date`, `la longueur du texte`) n'en sont pas ;
  - un champ qu'aucune entité de la famille n'a : « « âge » n'est pas un champ de la facture, ni d'une entité qui en hérite : … ». Le champ d'une héritière n'est pas une faute : une variable désignée comme client peut tenir un membre.
  `grym` (`lancer`, `compiler`, `scenarios`…), l'aide à la saisie et l'atelier les montrent, comme ceux du § 1.5 ; ceux d'un fichier utilisé se montrent quand il est analysé seul. Les vrais programmes du dépôt (Praxis, Écoutille, les exemples) n'en ont aucun : `tests/avertissements-types` le garde. Mesuré sur Praxis, Écoutille et les actions de Praxis : le sujet d'une lecture de champ a désormais un type connu dans 77 à 91 % des cas (avant : presque jamais). *(3.34)* Un calcul rend le type de sa valeur, ou de chacun de ses `Rendre` s'ils s'accordent ; un paramètre qui porte le nom d'un type (`Le double d'un nombre`) est de ce type ; une variable créée absente prend le type de sa première valeur typée (`La créance en cours vaut absent.` puis `… devient la f.`) ; des nombres opérés donnent un nombre, une date plus un nombre ou une durée, une date. Un troisième avertissement en découle, pour une comparaison que l'exécution refuserait toujours : « Ici, un texte se compare à un nombre : à l'exécution, la comparaison sera impossible. » ; « Seuls des nombres, des dates ou des heures se comparent par ordre : ici, des textes. » (une année se compare à un nombre). Couverture mesurée du sujet d'une lecture de champ : 92 % dans Praxis, 78 % dans ses actions, 89 % dans Écoutille. Un paramètre qui ne porte le nom ni d'une entité ni d'un type reste sans type, et le calcul qui le lit aussi. *(3.35)* L'analyse lit le programme jusqu'à trois fois, et la lecture suivante applique ce que la précédente a relevé : un paramètre prend le type de tous les arguments de ses appels, écrits avant ou après lui (`Pour facturer une prestation :` puis `Facturer la séance.` : la prestation est une séance) ; une variable globale, celui de toutes les valeurs qu'elle reçoit, où qu'elles soient écrites (`La pièce en cours vaut absente.`, lue par une action, puis `… devient la q.` plus bas). Des entiers et des décimaux font un nombre, deux entités l'ancêtre commun ; un désaccord, une valeur de type inconnu, une formule à plusieurs versions (§ 13.6), et l'indice se tait. S'y ajoutent : un paramètre annoté (`d'une limite (nombre)`, § 16.16) est de son type ; une action qui rend est du type de ses `Rendre`, et `, qui donne la q` le donne à `q` ; chaque `Rendre` se type à sa lecture, ses variables locales encore visibles (`Rendre le d.`, `d` créé par `un nouveau décompte`) ; la longueur d'un texte est un nombre entier, l'année d'une date une année, son mois et son jour des nombres entiers, son jour de la semaine un texte ; un champ dans une condition `dont` est du type que lui donne l'entité cherchée. Une comparaison dans une condition `dont` garde sa propre vérification, qui refuse (§ 16.4) : `dont la pièce ≥ « C- »` reste permis. Les types ne servent qu'aux avertissements : chaque lecture fait le même programme, octet pour octet, et la boucle interactive ne lit qu'une fois. Couverture mesurée du sujet d'une lecture de champ : 99 % dans Praxis, 97 % dans Écoutille ; des opérandes d'une comparaison hors `dont` : 97 % et 96 %. Les actions de Praxis, analysées seules, restent à 77 % : leurs appels sont dans `Praxis.grym`. *(3.36)* Un champ intégré lu sur une valeur qui ne l'a pas avertit à son tour, comme l'exécution échouera : « « longueur » se lit ici sur un nombre, qui n'a pas ce champ (seulement « valeur absolue » et « partie entière ») : à l'exécution, cette lecture échouera. » Un texte n'a que sa longueur ; un nombre, sa valeur absolue et sa partie entière ; une date, son année, son mois, son jour et son jour de la semaine ; un fichier, sa taille, son format, son nom de fichier, son morse et sa transcription ; vrai ou faux, une heure et une année n'en ont aucun. *(3.37)* Une valeur au type déduit, rangée dans un champ (par `devient`, ou dans le bloc d'un nouvel objet), avertit quand l'exécution la refuserait toujours : « Ici, le champ « montant » reçoit un texte, alors qu'il attend un nombre : à l'exécution, cette écriture échouera. » Une constante reste refusée à l'analyse, comme avant. Ce qui dépend de la valeur se tait : un nombre dans un nombre entier ou une année, un texte dans un courriel, un téléphone ou une adresse web (sa forme se vérifie à l'exécution), une entité parente dans un lien vers une héritière (l'objet peut en être une). *(3.38)* Un paramètre qui porte le nom d'une entité n'en est plus quand ses appels le contredisent : `Pour cataloguer … et une prise :`, appelée avec des textes dans un programme qui a aussi une entité `prise`, reçoit des textes ; deux types connus en désaccord, ou un type connu sans parenté avec le nom, et le nom se tait. `(absent)`, entre parenthèses, compte comme `absent` : il ne dit rien du type.

### 16.3 Conserver, modifier, supprimer

```
Le client vaut un nouveau client :
    Le nom vaut « Ana ».
    …
Conserver le client.
Le solde du client devient 100.
Supprimer le client.
```

- Un nouvel objet vit en mémoire. `Conserver le client.` le range dans la base ; conserver deux fois le même objet est une erreur.
- Modifier un champ d'un objet conservé modifie la base aussitôt, dans la transaction de l'exécution (§ 16.6). Pas de second `Conserver`.
- `Supprimer le client.` le met dans la corbeille ; `Supprimer le client définitivement.` l'efface de la base (§ 16.12).
- Conserver, modifier et supprimer sont des effets de bord : réservés aux actions. `conserver` et `supprimer` ne commencent pas le nom d'une action.
- Un lien d'un objet conservé désigne un objet conservé : « Le champ « parrain » désigne un client qui n'est pas conservé : conserve-le d'abord. » Un objet peut se désigner lui-même (`Le parrain du a devient a.`, puis `Conserver a.`). Deux objets neufs qui se désignent l'un l'autre ne se conservent pas encore : il faudrait un champ facultatif (§ 13.8).
- `, unique` est vérifié à la conservation et à chaque modification : « « licence » est unique : un autre client conservé a déjà « A-1 ». »
- *(3.15)* Un nombre unique se compare comme partout ailleurs, par sa valeur : `1,0` est un doublon de `1`. Jusqu'à la 3.14, la base comparait les textes et laissait passer les deux, puis `le compte conservé dont le numéro est 1` en trouvait deux. Une base qui porte déjà de tels doublons s'ouvre comme avant ; l'aperçu des migrations (`grym migration`) les signale, et l'unicité de ces valeurs n'est pas vérifiée tant qu'elles restent.
- Un objet supprimé puis conservé à nouveau reçoit un nouvel identifiant : un identifiant n'est jamais réattribué.
- Une saisie ratée rend aussi à un objet son état : conservé ou non.

### 16.4 Retrouver

```
Pour chaque client conservé :
    …
Pour chaque client conservé dont le solde est négatif, par nom :
    …
Le client vaut le client conservé dont la licence est « A-12 ».
Afficher le nombre de clients conservés dont le statut actif est vrai.
```

- `Pour chaque client conservé` parcourt les objets conservés ; dans le corps, `le client` désigne l'objet du tour.
- `dont` introduit une condition sur les champs de l'entité : comparaisons et tournures du § 5, reliées par `et` / `ou`. Le programme ne voit jamais de SQL.
- `, par nom` trie ; `, par solde décroissant` trie à l'envers. Sans tri : dans l'ordre de conservation.
- `le client conservé dont …` exige exactement un objet. Aucun, ou plusieurs : erreur, avec leur nombre. Sans `dont` *(documenté en 2.21)*, `le cabinet conservé` désigne l'unique objet conservé de l'entité, avec la même exigence : c'est la façon d'atteindre une entité qui n'a qu'un objet (un cabinet, une association).
- `le nombre de clients conservés [dont …]` compte, au pluriel (§ 16.1).
- **L'existence** *(3.27)* : `S'il existe un barème conservé dont l'année est 2027, …` ; `S'il n'existe aucune facture conservée dont le payé < le montant :` ; `Sinon s'il existe …`. Vrai dès que la base trouve un objet (elle s'arrête au premier, sans compter les autres) ; `aucun` en est le contraire. Sans `dont`, un seul objet suffit. Ce que `le nombre de … dont … = 0` disait en comptant, sans le dire en français. L'article s'accorde (`un`/`une`, `aucun`/`aucune`) ; la corbeille ne s'y cherche pas. La tournure commence une phrase `Si` ou une branche `Sinon si`, et elle seule : `si il` s'élide (« « si il » s'élide : … »). Les refus : « Accord : « une facture ». », « « un » ou « une » attendu : … », « Une entité conservée attendue : … », « « il existe » cherche parmi les objets conservés, pas dans la corbeille. », « « il existe » attendu : … » (`S'il y a …`). En forme compacte : `_si _existe _un barème _conservé _dont année _est 2027 _alors`, `_si _aucune facture _conservé _alors`, `_sinon_si _existe …`.
- Dans une condition `dont`, un champ se lit aussi à travers un lien, de droite à gauche, sur autant d'étapes qu'il faut : `dont la comptabilisation de l'écriture est présente`, `dont le nom de la catégorie du membre est « Junior »`. Le dernier nom est un lien de l'entité examinée, chacun des autres un champ de l'entité que désigne le suivant. Un lien absent rend la condition fausse, comme un champ absent (§ 16.9), sauf `est absent`, qui la rend vraie : `dont la catégorie du membre est absente`. Une étape qui n'est pas un lien, ou un champ qui manque au bout, est une erreur d'analyse qui le dit : « « montant » n'est pas un lien vers une entité : « nom » ne se lit pas à travers lui. », « « couleur » n'est pas un champ du membre. » La base fait le travail, sans charger les objets. `parmi` (§ 16.13) ne s'emploie pas à travers un lien. En forme compacte : `_dont membre.catégorie.nom = « Junior »`.
- `la somme des soldes des clients conservés [dont …]` additionne un champ `(nombre)` ou `(nombre entier)` ; `la somme des débits des lignes du compte` passe par une relation inverse (§ 16.10). Le champ se met au pluriel par un s au premier mot (`débit` → `débits`, `nombre de parties` → `nombres de parties`) ; un premier mot en s, x ou z ne change pas. L'addition est exacte, en décimal, jamais en virgule flottante ; les champs absents ne comptent pas, les objets de la corbeille non plus ; une somme sur rien vaut 0. Un autre type : « « instrument » est un champ texte : seul un nombre s'additionne. » Comme toute recherche, elle n'entre pas dans un calcul. En forme compacte : `_somme_de solde _de client _conservé`, `_somme_de débit _de ligne _de compte`. Aucun mot n'est réservé : `La somme des prix vaut 3.` crée toujours un nom, tant que `prix` n'est le champ d'aucune entité suivie de « des ».
- `la moyenne des soldes des clients conservés [dont …]`, `le plus grand solde des clients conservés`, `la plus petite cotisation des membres conservés` : même construction que la somme, relations inverses comprises (`la moyenne des débits des lignes du compte`). Le champ est au pluriel après `la moyenne des`, au singulier après `le plus grand`, `le plus petit`, qui s'accordent avec lui : « Accord : « la plus grande cotisation ». » Un champ `(nombre)` ou `(nombre entier)` seulement. La moyenne divise la somme exacte par le nombre de valeurs présentes, selon les règles de la division (§ 3.2) : `l'arrondi de la moyenne des … à 0,05` la ramène aux centimes (§ 3.4). Les absents ne comptent pas. Sur rien, **pas de valeur, pas de 0** : « Aucun membre conservé n'a de « cotisation » : pas de moyenne. » Une moyenne nulle d'une liste vide serait un mensonge comptable ; la somme sur rien, elle, vaut 0. En forme compacte : `_moyenne_de solde _de client _conservé`, `_plus_grand_de …`, `_plus_petit_de …`.
- `le client conservé au plus grand solde [dont …]`, `le membre conservé à la plus petite cotisation` : **l'objet**, pas la valeur. Le champ, au singulier, est un nombre, une date ou une année ; l'accord suit le champ (`au plus grand`, `à la plus grande`). Seuls comptent les objets où le champ est présent ; à égalité, le plus ancien (le premier conservé). Aucun objet : « Aucun membre conservé n'a de « âge ». » Le tour se place avant `dont`. En forme compacte : `_le client _conservé _au_plus_grand solde`, `_au_plus_petit`.
- Un même objet conservé, retrouvé deux fois dans une exécution, est le même objet en mémoire : `=` compare toujours l'identité (§ 13.4).
- Un calcul lit la base, sans jamais y écrire (§ 9.4) : recherche, `le … conservé dont …`, nombre, somme, boucle `Pour chaque … conservé`. La règle d'origine l'interdisait, « prudente, qu'on pourra assouplir » ; elle a été assouplie le 28 septembre 2026, faute de quoi le solde d'un compte ne pouvait pas être un calcul. `aujourd'hui` reste interdit dans un calcul.
- Dans une condition `dont`, un champ de l'entité désigne celui de chaque objet examiné. Chaque comparaison met un champ face à une valeur calculée par le programme (une variable, une constante, un calcul), ou *(3.26)* face à un autre champ du même objet. `0 < solde` vaut `solde > 0`.
- **Deux champs** *(3.26)* : `dont le payé < le montant`, `dont l'envoi > l'échéance`, `dont le montant > le plafond de la catégorie` (un chemin, à droite comme à gauche). Les deux champs ont le même type ; un nombre entier se compare à un nombre (`dont le rang = le montant`). Par `=`, `≠`, `est`, `n'est pas` : tout champ comparable ; par `<`, `>`, `≤`, `≥` : nombres, dates, heures, années, textes (dans l'ordre du dictionnaire). La base compare colonne contre colonne, en décimal exact pour les nombres. Un champ absent rend la comparaison fausse, des deux côtés. Les refus : « « montant » (nombre) et « échéance » (date) ne se comparent pas : deux champs de même type. » ; « « solde » se compare à lui-même : … » ; « Deux champs se comparent par =, ≠, <, >, ≤ ou ≥. » (pas `contient`) ; un calcul qui lit un champ (`dont le payé < le montant − 10`) reste refusé : « … pas à un calcul qui lit un champ. ». Une variable qui porte le nom d'un champ reste refusée comme avant (`dont le nom est nom`). En forme compacte : `_dont payé < montant`, `_dont montant > catégorie.plafond`. Jusqu'à la 3.25, deux champs ne se comparaient pas : une facture impayée se cherchait dans une boucle, objet par objet.
- `est` suivi d'une valeur vaut l'égalité : `dont la licence est « A-12 »`, `dont le parrain est a`, et `n'est pas` sa négation. Cette tournure n'existe que dans une condition `dont`.
- Ce qui se compare : texte, nombre, nombre entier et date par égalité et par ordre ; vrai ou faux et lien par égalité ; `positif`, `négatif`, `nul` pour un nombre, `vrai`, `faux` pour un vrai ou faux. Un fichier ne se compare pas. Un nombre entier se compare à un nombre à virgule (`dont le rang ≥ 2,5`).
- Les nombres se comparent et se trient en décimal exact : `100,000000000000000001 > 9`, `0,10 = 0,1`. Les textes se trient comme dans un dictionnaire, sans tenir compte des accents ni de la casse (Ana, Bob, Élodie, émile, Zoé) ; leur égalité reste exacte.
- Une entité retrouvée inclut les objets des entités qui en héritent : `Pour chaque client conservé` parcourt aussi les membres, qui restent des membres.
- La liste d'une boucle est figée à son début : un objet conservé pendant la boucle n'y entre pas. `Sortir de la boucle` et `Passer au tour suivant` s'y emploient.
- Le nom de l'objet du tour est celui de l'entité ; s'il existe déjà, erreur : « « client » existe déjà : renomme-le, car « Pour chaque client conservé » donne ce nom à l'objet de chaque tour. »
- `par nom` trie selon un champ de texte, de nombre, de date ou vrai ou faux ; à valeurs égales, dans l'ordre de conservation.
- Un objet retrouvé n'est lu qu'au premier accès à ses champs ; ses liens, à leur tour, au premier accès aux leurs.

### 16.5 La base

- Un programme `factures.grym` utilise la base `factures.grymd`, à côté de lui, créée au premier besoin.
- La boucle interactive utilise une base en mémoire, perdue à la sortie, sauf si on lui donne un fichier : `grym --base factures.grymd`.
- `factures.grymc` et `factures.grymb` utilisent aussi `factures.grymd`.
- Tant que les migrations (§ 16.7) ne sont pas là, une entité dont la définition a changé depuis la dernière exécution est refusée : « La base « factures.grymd » connaît « client » avec une autre définition… » La base n'est pas touchée.
- Aucune base n'est ouverte si le programme ne déclare aucune entité.
- Chaque base porte un numéro de format (charte, art. 13). Une base d'un format plus récent que celui de `grym` est refusée avant toute écriture : « La base « factures.grymd » a le format 2, plus récent que celui de ce grym (1) : ouvre-la avec une version plus récente de grym. Elle n'a pas été modifiée. »

### 16.6 Transaction

- Une exécution, une transaction : chaque programme lancé, et chaque saisie de la boucle interactive, s'exécute dans une seule transaction. Une question à l'utilisateur la referme et en ouvre une autre après la réponse (§ 17) : une application interactive ne garde donc pas la base verrouillée pendant qu'elle attend.
- Si l'exécution réussit, la transaction est validée. Si elle échoue, ou si on l'interrompt par Ctrl+C, elle est annulée : le journal de la machine restaure la mémoire, SQLite restaure la base.
- Pendant l'exécution, la base est verrouillée en écriture pour les autres programmes, sauf pendant qu'une question attend sa réponse. Après deux secondes d'attente : « La base « … » est utilisée par un autre programme. » *(3.53)* Si c'est une échéance qui la tient, l'attente se prolonge jusqu'à sa fin, 30 secondes au plus, puis : « La base « … » est occupée par une échéance en cours (« chaque jour à 7:00 » du 15.03.2027 à 7:00, depuis 32 s) : réessaie dans un instant. » (§ 23.7).
- Les fichiers enregistrés (§ 15.2) sont écrits juste avant la validation de la base ; si la validation échoue, ils sont retirés.
- La création des tables fait partie de la transaction : une première exécution ratée ne laisse aucune table.

**Plusieurs programmes sur une base** *(3.16)*. Une question rend la base (§ 17) : pendant que l'utilisateur répond, un autre programme, une autre fenêtre de l'atelier ou, plus tard, une autre session du serveur peut écrire. Après la réponse, les objets déjà lus se relisent (`docs/vm.md`, § 8), et la machine garde ce qu'ils valaient avant : ce que l'utilisateur a eu sous les yeux. Écrire ensuite un champ que l'autre programme a changé entre-temps est refusé, avec la sorte `conflit` (§ 18.2) : « « ville » a changé dans la base depuis sa lecture : un autre programme ou une autre session l'a modifié entre-temps. Relis-le pour voir sa valeur actuelle, puis recommence. » Rien n'est écrasé en silence (charte, principe 1).

- Le conflit se juge **champ par champ** : deux personnes qui changent deux champs différents d'un même patient ne se gênent pas ; une valeur réécrite à l'identique n'est pas un conflit.
- Il ne vaut que pour l'écriture qui suit la question : la question suivante montre l'état nouveau, et ce qu'on y voit devient la référence.
- Nos propres écritures, avant ou après une question, ne sont jamais un conflit.
- *(3.19)* **Un champ multiple** (`gagnent`, `perdent`, § 16.13) se juge **élément par élément** : les identifiants liés se relèvent juste avant la question. Gagner un élément que l'autre a retiré entre-temps, ou perdre un élément qu'il a ajouté, défait son travail : `conflit`. Gagner un élément qu'il a aussi ajouté, ou perdre un élément qu'il a aussi retiré, ne change rien : pas de conflit, comme une valeur réécrite à l'identique.
- *(3.19)* **Une suppression** : `Supprimer` un objet dont l'autre a changé un champ, simple ou multiple, est un conflit (« Le patient a changé dans la base depuis sa lecture … Relis-le avant de le supprimer. ») ; écrire un champ d'un objet que l'autre a mis à la corbeille aussi (« Le patient a été supprimé depuis sa lecture … Rétablis-le d'abord, ou laisse-le. »). Supprimer un objet que l'autre a déjà supprimé reste le refus ordinaire (« Ce patient est déjà supprimé … »).
- *(3.19)* Deux champs facultatifs vides sont la même valeur : avant la 3.19, un champ `absent` lu avant la question comptait comme changé.
- Dans un bloc `Essayer` ouvert pendant la question, les objets ne se relisent pas (comme avant la 3.16) : il n'y a donc pas de conflit à constater.

### 16.7 Migrations

La charte (art. 7) promet des migrations de schéma automatiques ; le principe 1 interdit de détruire des données en silence.

| Changement dans le programme | Effet sur la base |
|---|---|
| nouvelle entité | table créée |
| nouveau champ, table vide | colonne ajoutée |
| nouveau champ, table non vide | refusé, sauf valeur de départ : `un pays (texte), « Suisse » au départ` |
| champ retiré ou retypé | refusé, avec un message qui dit combien de valeurs seraient perdues |
| champ ou entité renommé, avec `anciennement « … »` *(2.23)* | renommé : valeurs, liaisons, liens et objets gardés |
| `(nombre entier)` devenu `(nombre)` | accepté : aucune perte |
| `(nombre entier)` devenu `(année)`, et l'inverse | accepté si toutes les valeurs sont entre 1 et 9999 (§ 14.5) |

- Le schéma connu est rangé dans la base elle-même. La migration a lieu au début de l'exécution, dans sa transaction : si l'exécution échoue ensuite, la base garde son ancien schéma.
- La valeur de départ suit le type, et `, unique` s'il y a lieu : `un code (texte), unique, « C-1 » au départ`. C'est une constante (texte, nombre, date, vrai ou faux), vérifiée contre le type ; elle ne sert qu'aux objets déjà conservés au moment où le champ apparaît.
- Un champ nouveau et unique ne reçoit une valeur de départ que si un seul objet est déjà conservé.
- Un lien ou un fichier nouveau ne s'ajoute qu'à une entité sans objet conservé : il n'a pas de valeur de départ.
- Un champ retiré d'une entité sans objet conservé disparaît, sauf s'il est unique ou s'il est un lien.
- `, unique` s'ajoute à un champ existant si ses valeurs sont déjà toutes différentes. Il se retire seulement s'il a été ajouté par une migration.
- `(nombre entier)` devient `(nombre)` si le champ n'est pas unique.
- Changer la classe parente d'une entité est refusé.
- *(2.36)* Un champ retiré, ni unique ni lien, dont aucune valeur n'est présente (toutes absentes, corbeille comprise) part sans rien emporter, même si des objets sont conservés. Pour retirer un champ facultatif qui a encore des valeurs : un programme les efface d'abord (`Le rappel de la séance devient absent.`), puis la déclaration suivante ne le porte plus.
- Retirer un champ pour de bon, ou lever les limites ci-dessus, demandera une commande explicite de l'outil `grym`, à concevoir.

**Renommer** *(2.23)* :

```
Un patient, conservé, anciennement « client », a :
    un nom (texte), unique,
    un portrait (image), facultatif, anciennement « photo »,
    des humeurs (genre), anciennement « genres ».
Une séance, conservée, a :
    un patient (patient), anciennement « client »,
    un prix (nombre).
```

- `, anciennement « … »` dit le nom d'avant d'un champ d'entité, simple ou multiple, et `anciennement « … »,` après `conservé,` (et `hors des fiches,`) celui d'une entité. Sans la mention, un champ renommé est un champ retiré suivi d'un champ ajouté, et la migration le refuse dès qu'une valeur serait perdue ; le message propose alors la mention.
- Au lancement, avant toute autre migration, une entité renommée change de table, avec ses tables de liaison et ses index ; ses objets gardent leur numéro, et les entités qui la désignent (liens, champs multiples, classe parente) la retrouvent sous son nouveau nom. Puis chaque champ renommé change de colonne (et, pour un fichier ou une image, la colonne de son nom), ou de table de liaison pour un champ multiple. Rien n'est copié : SQLite renomme (`ALTER TABLE … RENAME`).
- L'aperçu des migrations l'annonce : « « client » devient « patient » : 6 objets gardés. », « « séance » : « client » devient « patient », 15 valeurs gardées. »
- La mention reste dans le programme, sans effet une fois la base à jour : une base restée à l'ancien nom (une sauvegarde, la base d'un client qui n'a pas encore mis l'application à jour) se renomme à son tour au premier lancement. On peut la retirer quand plus aucune base ne porte l'ancien nom.
- Le nom d'avant s'écrit entre guillemets, ramené à la forme d'un nom : `« Client »` s'écrit `« client »` en forme canonique, où la mention vient en dernier.
- Refus de l'analyse : le nom d'avant est le nom actuel (« « nom » est déjà le nom de ce champ. ») ; il est encore un champ de l'entité (« … un renommage suppose que l'ancien nom a disparu. ») ; deux champs revendiquent le même ; l'ancienne entité est encore déclarée ; la mention sur une classe ordinaire ou une aptitude (« Seule une entité se renomme »).
- Un champ hérité se renomme dans l'entité qui le déclare. Changer à la fois le nom et le type d'un champ reste refusé, comme un changement de type seul.
- Forme compacte : `_classe _un patient _conservé _anciennement « client »`, `_un patient (patient) _anciennement « client »`, `_des humeurs (genre) _anciennement « genres »`.
- Ces limites viennent de ce que SQLite modifie une table existante : il n'ajoute ni contrainte `UNIQUE` ni lien obligatoire à une colonne nouvelle, et ne retire pas une colonne unique ou liée.

### 16.8 Forme compacte

| Littéraire | Compacte |
|---|---|
| `Un client, conservé, a :` | `_classe _un client _conservé` (le genre n'est pas écrit) |
| `Un cheval (chevaux), conservé, a :` | `_classe _un cheval (chevaux) _conservé` |
| `Un membre, conservé, est un client daté.` | `_classe _un membre _conservé _est _un client _adopte datée` |
| `un âge (nombre entier)`, `un actif (vrai ou faux)` | `_un âge (nombre_entier)`, `_un actif (vrai_ou_faux)` |
| `un nom (texte)` | `_un nom (texte)` |
| `une licence (texte), unique` | `_une licence (texte) _unique` |
| `un pays (texte), « Suisse » au départ` | `_un pays (texte) _départ « Suisse »` |
| `un pays (texte), « Suisse » au départ` | `_un pays (texte) _départ « Suisse »` |
| `Conserver le client.` / `Supprimer le client.` | `_conserver client` / `_supprimer client` |
| `Supprimer le client définitivement.` / `Rétablir le client.` | `_supprimer client _définitivement` / `_rétablir client` |
| `Pour chaque client supprimé :` | `_pour_chaque client _supprimé` |
| `une partition (partition), et disparaît avec elle` | `_une partition (partition) _disparaît_avec` |
| `Pour chaque client conservé dont le solde est négatif, par nom décroissant :` | `_pour_chaque client _conservé _dont solde _négatif _par nom _décroissant` |
| `le client conservé dont la licence est « A-12 »` | `_le client _conservé _dont licence = « A-12 »` |
| `le nombre de clients conservés dont …` | `_nombre_de client _conservé _dont …` |
| `le fichier « photos/ana.jpg »` | `_fichier « photos/ana.jpg »` |
| `la taille de la photo` | `photo.taille` ; `(_fichier « a.jpg »).taille` |
| `Enregistrer la photo dans « copie.jpg ».` | `_enregistrer photo _dans « copie.jpg »` |
| `21.09.2026`, `aujourd'hui` | `21.09.2026`, `_aujourd'hui` |
| `d + 3 mois`, `d − 1 an`, `par pas de 2 semaines` | `d + 3 _mois`, `d − 1 _an`, `_pas 2 _semaines` |

### 16.9 Champs facultatifs et valeur absente

```
Une partition, conservée, a :
    un titre (texte),
    un arrangeur (compositeur), facultatif,
    une édition (date), facultative.

L'arrangeur de p devient absent.
Si l'arrangeur de p est présent, afficher nom de l'arrangeur de p.
Pour chaque partition conservée dont l'édition est absente :
    …
```

- `, facultatif` (accordé au champ : `une édition (date), facultative`) permet au champ de rester sans valeur. Il suit le type, avec `, unique` et la valeur de départ ; il vaut pour les champs d'entité, d'aptitude et de classe ordinaire.
- `absent` (`absente`) est la valeur d'un champ facultatif qui n'en a pas. Un champ facultatif d'un objet neuf est absent ; un champ facultatif se vide par `devient absent`. Le mot s'accorde avec le champ qu'il remplit : « Accord : « absente ». »
- `est absent`, `est présent` (et `n'est pas absent`…) testent un champ, dans une condition ordinaire comme dans une condition `dont`, pour tout type de champ, fichiers compris.
- Une valeur absente ne se laisse pas utiliser par mégarde : un calcul, une comparaison, le champ d'un lien absent ou l'appel d'une méthode sur elle donnent « Le champ « édition » est absent : vérifie-le d'abord avec « est présent ». » Elle s'affiche `absent`, se range dans un nom, et se copie dans un autre champ facultatif.
- Un champ obligatoire refuse `absent` : « Le champ « nom » n'est pas facultatif : il ne devient pas absent. »
- En base, un champ absent est `NULL`. Une condition `dont` autre que `est absent` ne retient jamais un objet dont le champ est absent (`dont l'édition < 01.01.2020` écarte les éditions absentes). Un tri place les absents en dernier, dans les deux sens.
- Deux objets neufs se désignent l'un l'autre en passant par un champ facultatif : conserver le premier avec le lien absent, puis le second, puis remplir le lien du premier.
- Migrations (§ 16.7) : un champ facultatif nouveau s'ajoute à une entité qui a déjà des objets, sans valeur de départ ; ils le reçoivent absent. Un champ existant ne devient pas facultatif, ni ne cesse de l'être, sur une table existante.
- En forme compacte : `_une édition (date) _facultatif`, `_absent`, `x.édition _absent`, `x.édition _présent`.

### 16.10 Relations inverses

```
Une chanson, conservée, a :
    un titre (texte),
    un compositeur (personne),
    un auteur (personne), facultatif.

Pour chaque œuvre de bach, par titre :
    Afficher titre de l'œuvre.
Afficher le nombre d'œuvres de bach.
Pour chaque chanson conservée dont brel est l'auteur :
    …
```

- `les œuvres de bach` désigne les œuvres conservées dont un lien désigne `bach`. L'inverse se déduit du lien : rien n'est à déclarer. Deux tournures : `Pour chaque œuvre de bach [dont …] [, par …] :` et `le nombre d'œuvres de bach [dont …]`. `conservée` n'y figure pas : un lien ne relie que des objets conservés.
- L'objet suit `de` : un nom, `du compositeur`, `de l'arrangeur de p`… Il doit être un objet ; absent, c'est l'erreur habituelle (§ 16.9).
- Le lien est choisi à l'exécution, selon la classe réelle de l'objet (un lien `(personne)` désigne aussi un membre, qui est une personne). S'il n'y en a aucun : « Aucun champ d'une œuvre ne peut désigner une œuvre : « les œuvres de … » ne désigne rien. » S'il y en a plusieurs : « Plusieurs champs d'une chanson peuvent désigner une personne : « compositeur » et « auteur ». Précise avec « dont … est le … », par exemple « dont … est le compositeur ». »
- Une entité sans aucun lien est refusée dès l'analyse : « Un « instrument » n'a aucun lien vers un autre objet : « les instruments de … » ne désigne rien. »
- La relation renversée, dans une condition `dont`, dit quel lien : `dont brel est l'auteur` vaut `dont l'auteur est brel`, écrit dans l'ordre naturel. Elle a sa négation : `dont rauber n'est pas l'auteur`, qui, comme toute condition, écarte les auteurs absents (§ 16.9).
- `Pour chaque i de 1 à 9` garde son sens de compteur : si un `à` suit `de` avant `dont`, `,` ou `:`, c'est un compteur, même si `i` est le nom d'une entité.
- `dont` devient un mot réservé (§ 2) : il termine le nom qui le précède.
- En forme compacte : `_pour_chaque œuvre _de bach _dont … _par titre`, `_nombre_de œuvre _de bach`. La relation renversée s'y écrit dans l'ordre ordinaire : `_dont auteur = brel`.

### 16.11 Accord avec la charte

La charte 1.9 reprend ce paragraphe : transaction par exécution (art. 7), typage vérifié à l'analyse ou avant toute écriture (art. 5), type `montant` retiré pour la v0.3, puisque tout `(nombre)` est déjà un décimal exact.

### 16.12 Corbeille et cascade

```
Un pupitre, conservé, a :
    une partition (partition), et disparaît avec elle,
    un instrument (instrument).

Supprimer p.                    ← dans la corbeille : invisible, rétablissable
Supprimer p définitivement.     ← effacée de la base, sans retour
Rétablir p.
Pour chaque partition supprimée :
    …
Afficher le nombre de partitions supprimées.
```

- `Supprimer x.` met l'objet dans la corbeille. Il garde ses valeurs, en base comme en mémoire, et la base note la date. La suppression simple ne casse aucun lien : elle est permise même si des liens désignent l'objet.
- Un objet de la corbeille disparaît de toutes les recherches (`conservés`, `le nombre de…`, `les œuvres de bach`). `supprimé` à la place de `conservé` cherche dans la corbeille : `Pour chaque client supprimé`, `le client supprimé dont …`, `le nombre de clients supprimés`.
- Les liens existants restent lisibles : la facture d'un client supprimé affiche toujours son client. Un nouveau lien vers un objet de la corbeille est refusé : « Le champ « client » désignerait un client supprimé : rétablis-le d'abord. »
- Un objet de la corbeille garde ses valeurs uniques : « « cote » est unique : « A-2 » appartient à une partition supprimée. Rétablis-la, ou supprime-la définitivement. »
- `Rétablir x.` le fait revenir. Supprimer deux fois est une erreur ; rétablir un objet qui n'est pas dans la corbeille aussi.
- `, et disparaît avec elle` (`avec lui`, accordé avec l'entité désignée) sur un lien : l'objet suit celui qu'il désigne. Il va dans la corbeille avec lui, revient avec lui, est effacé avec lui ; de proche en proche. Il ne se rétablit pas seul : « Ce pupitre a disparu avec un autre objet : rétablis celui-là, et il reviendra avec lui. » Un objet mis dans la corbeille pour lui-même, puis dont le lien désigne un objet supprimé, ne revient pas avant lui.
- `Supprimer x définitivement.` efface l'objet et ceux qui disparaissent avec lui, qu'ils soient dans la corbeille ou non. Tout autre lien qui les désigne l'empêche : « Cette partition est encore désignée par le champ « partition » d'une note. » ; si ces objets sont eux-mêmes dans la corbeille, le message le dit et propose de les supprimer définitivement d'abord. En mémoire, les objets effacés restent, mais ne sont plus conservés.
- `définitivement` est un mot réservé (§ 2).
- En base : `grym_objet` reçoit `supprime` (la date) et `supprime_avec` (l'objet dont la suppression a entraîné celle-ci). Une base plus ancienne reçoit ces colonnes à l'ouverture ; ses objets restent conservés. La mention `, et disparaît avec elle` ne vit que dans la définition sauvegardée : l'ajouter ou la retirer ne demande aucune migration.
- Reporté : vider la corbeille des objets supprimés depuis longtemps ; un lien facultatif qui deviendrait absent quand son objet est effacé ; l'autocomplétion des saisies de l'utilisateur, qui pourra puiser dans la corbeille.

### 16.13 Plusieurs vers plusieurs

```
Une œuvre, conservée, a :
    un titre (texte),
    un compositeur (personne),
    des interprètes (personne),
    des genres (genre).

Les genres de o gagnent baroque.
Les genres de o perdent fugue.
Pour chaque interprète de o, par nom :
    …
Afficher le nombre de genres de o.
Pour chaque œuvre de baroque :
    …
Pour chaque œuvre conservée dont callas est parmi les interprètes :
    …
```

- `des` suivi d'un nom au pluriel déclare un champ multiple ; son type, entre parenthèses, reste au singulier et désigne une entité. Seule une entité en déclare. Il passe par héritage aux entités filles.
- Le singulier se déduit : chaque mot perd son `s` ou son `x` final, jusqu'au premier complément (`genres` → `genre`, `pièces jointes` → `pièce jointe`, `numéros de téléphone` → `numéro de téléphone`). Un singulier irrégulier se déclare entre parenthèses, avant le type : `des travaux (travail) (tâche)`. Un nom sans `s` ni `x` final exige ce singulier.
- C'est un ensemble : gagner deux fois un même objet ne le compte qu'une fois ; perdre un objet que l'ensemble ne contient pas n'est pas une erreur.
- Un champ multiple n'est ni `, facultatif` (un ensemble vide suffit), ni `, unique`, n'a pas de valeur de départ et ne « disparaît » avec rien : chacune de ces mentions est une erreur, avec son message.
- `les genres de o` n'est pas une valeur : ni `Afficher`, ni un nom, ni un champ ne le reçoivent. Le champ vit dans six tournures : `gagnent`, `perdent`, `Pour chaque genre de o`, `le nombre de genres de o`, `dont … est parmi les genres` et, depuis la 3.19, `Si baroque est parmi les genres de o` (§ 13.9).
- Gagner et perdre sont des effets de bord, réservés aux actions. L'objet qui gagne doit être conservé ; l'objet gagné aussi, et hors de la corbeille. Un objet à la fois : `gagnent baroque et fugue` entrerait en conflit avec le `et` logique.
- `gagnent` et `perdent` ne sont pas réservés : `Les` en tête de phrase suffit à annoncer la tournure.
- Lecture par le champ : `Pour chaque interprète de o` (au singulier ; l'objet du tour s'appelle `interprète`, son genre se fixe au premier article), `le nombre d'interprètes de o` (au pluriel). `dont` et `, par` s'y ajoutent comme ailleurs (§ 16.4). Sans tri, l'ordre de conservation des objets.
- Lecture par l'entité : `Pour chaque genre de o`, `Pour chaque œuvre de baroque` étendent la relation inverse du § 16.10 aux champs multiples, dans les deux sens. Le champ est choisi à l'exécution selon la classe réelle de l'objet ; aucun ou plusieurs : erreur, qui dit comment préciser (« dont … est le compositeur », « dont … est parmi les interprètes », « les travaux de … »).
- Quand un nom est à la fois celui d'une entité et le singulier d'un champ multiple qui en contient les objets, le champ l'emporte : `le nombre de genres de o` lit le champ `genres` de `o`, sans ambiguïté. Si l'objet n'a pas ce champ, la lecture revient à la relation inverse.
- `parmi` : `dont baroque est parmi les genres`, `dont sacré n'est pas parmi les genres`. Il compare une valeur calculée par le programme à un champ multiple de l'entité examinée. Hors d'une condition `dont`, `parmi` est une erreur : le test d'appartenance en mémoire (`Si baroque est parmi les genres de o`) est reporté.
- Une boucle parcourt une liste figée à son début : gagner ou perdre pendant le parcours ne le perturbe pas.
- Corbeille : un objet supprimé disparaît des lectures, et ne se gagne pas ; rétabli, il retrouve ses ensembles.
- Effacer l'objet qui porte le champ efface ses liaisons. Effacer un objet encore gagné est refusé : « Ce genre est encore désigné par le champ « genres » d'une œuvre. »
- En base : une table de liaison `"m <entité>.<champ>"` par champ multiple, invisible pour le programmeur.
- Migrations : ajouter un champ multiple est toujours permis, les objets déjà conservés partent d'un ensemble vide ; le retirer n'est permis que s'il ne contient rien ; passer d'un lien simple à un champ multiple, ou l'inverse, est refusé.
- En forme compacte :

| Littéraire | Compacte |
|---|---|
| `des interprètes (personne)` | `_des interprètes (personne)` |
| `des travaux (travail) (tâche)` | `_des travaux (travail) (tâche)` |
| `Les genres de o gagnent baroque.` | `o.genres _gagne baroque` |
| `Les genres de o perdent fugue.` | `o.genres _perd fugue` |
| `Pour chaque interprète de o :` | `_pour_chaque interprète _de o` |
| `le nombre d'interprètes de o` | `_nombre_de interprète _de o` |
| `dont rauber est parmi les interprètes` | `_dont interprètes _contient rauber` |
| `dont rauber n'est pas parmi les interprètes` | `_dont _non (interprètes _contient rauber)` |


### 16.14 Règles *(implémenté le 28 septembre 2026)*

```
Chaque écriture conservée dont la comptabilisation est présente vérifie :
    la somme des débits des lignes de l'écriture = la somme des crédits des lignes de l'écriture,
    sinon « L'écriture » puis la pièce de l'écriture puis « n'est pas équilibrée. ».

Chaque ligne conservée vérifie :
    le débit de la ligne = 0 ou le crédit de la ligne = 0,
    sinon « Une ligne est au débit ou au crédit, pas aux deux. ».
```

- Une règle dit ce que chaque objet conservé d'une entité doit vérifier ; `dont` restreint les objets concernés (§ 16.4). Elle se déclare au premier niveau, dans le programme ou dans un fichier utilisé (§ 21), où elle vaut pour tout le projet.
- La condition parle de l'objet par le nom de l'entité : `le débit de la ligne`, `la somme des débits des lignes de l'écriture`. Un champ seul, sans l'objet, n'est pas reconnu. La condition peut employer sommes, nombres, chemins et calculs.
- Une règle est un calcul (§ 9.4) : elle lit la base, n'écrit rien, n'affiche rien, ne voit pas les variables du programme.
- Le message suit `sinon`, écrit comme celui de `Refuser` (§ 18.1) : des éléments reliés par `puis`.
- **Quand** : à la fin de chaque transaction, juste avant qu'elle soit validée ; pendant la transaction, les objets peuvent passer par des états intermédiaires faux (une écriture dont la seconde ligne manque encore). Concrètement : à la fin du programme, avant une question (§ 17), un formulaire (§ 19), une fiche ou un `Ouvrir` (§ 22.3), et à la fin de chaque événement d'écran. Un `Essayer` ne la déclenche pas : la règle attend la transaction, pas l'essai.
- **Si elle est violée** : la transaction échoue avec le message, comme par `Refuser`, et rien n'est écrit. Dans un événement, seul l'événement est annulé, et l'écran reste ouvert avec le message (§ 22.3).
- Une transaction qui n'a rien écrit dans la base ne revérifie aucune règle. Une règle dont aucune des entités qu'elle a lues à sa dernière vérification n'a été écrite depuis ne se revérifie pas non plus : son résultat ne peut pas avoir changé (docs/vm.md, § 3.3). Ajouter un compte ne revérifie donc pas l'équilibre des écritures ; ajouter une ligne, si. Sinon, chaque règle parcourt tous les objets qu'elle concerne : toujours juste. La première validation d'une exécution vérifie toutes les règles ; une écriture faite par un autre programme aussi. Mesure du 13 octobre 2026, 50'000 écritures, dans une même exécution : ajouter un compte coûte 0,001 s après la première validation, ajouter une écriture 0,5 s. Mesure du 28 septembre 2026, la règle d'équilibre ci-dessus, écritures à deux lignes : une transaction coûte 0,02 s sur 1'000 écritures, 0,09 s sur 5'000, 0,34 s sur 20'000, grâce à l'index de chaque colonne de lien (sans lui : 2,4 s sur 5'000). Ne revérifier que les objets touchés est reporté (charte, art. 12).
- Une règle ajoutée à une base qui la viole déjà ne dit rien avant la première transaction qui écrit : elle échoue alors, et le message désigne l'objet fautif.
- En forme compacte, une ligne : `_chaque écriture _conservé _dont comptabilisation _présent _vérifie _somme_de débit _de ligne _de écriture = … _sinon « L'écriture » ; écriture.pièce ; « n'est pas équilibrée. »`.

### 16.15 Valeurs permises

```
Une tâche, conservée, a :
    un titre (texte),
    un état (« à faire », « en cours » ou « fini »), « à faire » au départ.
```

- À la place du type, une liste de textes entre parenthèses : le champ est un `(texte)` qui n'accepte que ces valeurs. Au moins deux, séparées par des virgules, la dernière par `ou` (ou une virgule) ; ni vide, ni en double : « « a » est déjà dans la liste. »
- **Typage strict** (§ 16.2). Une écriture hors de la liste est refusée, avec la liste : « « fermé » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ». » Un texte écrit en clair se vérifie dès l'analyse (`L'état vaut « fermé ».`, `dont l'état est « fermée »`) ; une valeur calculée, à l'exécution. La comparaison est exacte : casse et accents comptent.
- **Saisie.** En console, la question montre la liste : `État (« à faire », « en cours » ou « fini ») ?`, et une réponse hors liste se redemande. Dans le navigateur et l'atelier, un menu (docs/v2.md, § 10) ; dans un écran (§ 22), la zone d'un tel champ devient un menu.
- **Migrations** (§ 16.7). Ajouter une valeur, en changer l'ordre : permis. Retirer une valeur que des objets portent encore, corbeille comprise : refusé, rien ne change : « « état » ne permet plus « fini », que 1 tâche conservée porte encore : remets « fini » dans la liste, ou change d'abord ces objets. » Passer de `(texte)` à une liste suit la même règle ; d'une liste à `(texte)`, toujours permis.
- Une liste ne se déclare que sur un champ d'entité ou d'aptitude, comme tout type ; elle n'existe que pour le texte.
- En forme compacte : `_un état (« à faire » ; « en cours » ; « fini »)`.

### 16.16 Types nommés et annotations *(2.99, 3.00)*

```
Un état est « à faire », « en cours » ou « fini ».
Une tâche, conservée, a : un titre (texte), un statut (état).
Le prochain (état) vaut « à faire ».
Le prochain devient « fini ».
Le prochain devient « fermé ».       →  « « fermé » n'est pas une valeur permise de « état » : « à faire », « en cours » ou « fini ». »
```

- **`Un état est « a », « b » ou « c ».`** déclare un type : un nom, et la liste de ses valeurs, des textes, au moins deux, séparés par des virgules et un `ou`. Au premier niveau du programme, avant son premier usage, une seule fois (« Le type « état » existe déjà. »). Les refus sont ceux des valeurs permises (§ 16.15) : une valeur vide, en double, une seule valeur.
- **Un champ** d'entité ou d'aptitude s'écrit `(état)` à la place de sa liste : c'est un champ aux valeurs permises du type, avec tout ce que dit le § 16.15 (vérification, menu de saisie, migrations). La forme canonique écrit `(état)` pour tout champ dont la liste est celle d'un type déclaré plus haut, sans couleurs.
- **Une variable** se type à sa création : `Le prochain (état) vaut « à faire ».` Chaque valeur qu'elle reçoit ensuite, par `devient` ou par `, qui donne`, doit être l'une des valeurs du type : un texte écrit en clair se vérifie dès l'analyse, une valeur calculée à l'exécution, avec le même message qu'un champ. Le type d'une variable ne change pas.
- La comparaison est exacte, casse et accents compris, comme au § 16.15. Une valeur qui n'est pas un texte est refusée.
- Un type n'est pas une valeur : son nom ne s'emploie qu'entre parenthèses, après un champ ou une variable. Il ne prend pas de place parmi les noms : une variable, un champ ou un calcul peuvent s'appeler `état` aussi.
- `Un … est « …` est une tournure nouvelle : avant la 2.99, aucune phrase ne commençait ainsi.
- **Les annotations** *(3.00, point 8 de l'audit)*. Entre parenthèses après le nom, un type nommé ou un type simple : `texte`, `nombre`, `date`, `heure`, `vrai ou faux`.
  - **Une variable** : `Le total (nombre) vaut 0.` Chaque écriture est vérifiée comme pour un type nommé : à l'analyse pour une constante, à l'exécution sinon. « « total » est déclaré (nombre) : il ne reçoit pas un texte. »
  - **Un paramètre de formule** : `Le carré d'un x (nombre) vaut x × x.`, `Pour marquer une tâche et un statut (état) :`. Un argument écrit en clair se vérifie dès l'analyse, à la ligne de l'appel ; une valeur calculée, à l'exécution, en tête de la formule, à la position du paramètre. Dans le corps, le paramètre garde son type : `Le n devient « x ».` y est refusé de même.
  - Un type inconnu : « « couleur » n'est pas un type : texte, nombre, date, heure, vrai ou faux, ou un type déclaré plus haut (§ 16.16). »
  - Sans annotation, rien ne change : une variable ou un paramètre reçoit toujours toute valeur. Les annotations sont facultatives, partout.
  - Les paramètres facultatifs (§ 9.3 bis) n'en prennent pas : leur valeur de départ dit déjà leur sorte.
  - En forme compacte : `_le total (nombre) << 0`, `_calcul _le carré(_un x (nombre))`, `(vrai_ou_faux)`.
- En forme compacte : `_type _un état « à faire » ; « en cours » ; « fini »`, `_le prochain (état) << « à faire »`, `_un statut (état)`.

### 16.17 *(sans contenu)*

Ce numéro n'a jamais servi : les paragraphes suivants gardent le leur, cité ailleurs (programmes, journal).

### 16.18 La base chiffrée *(2.37, implémenté le 21 octobre 2026)*

```
La base est chiffrée.
Changer le mot de passe de la base pour le nouveau mot de passe de l'écran, l'ancien étant le mot de passe actuel de l'écran.
```

- **La déclaration.** `La base est chiffrée.`, une fois, au premier niveau du programme principal (« … se déclare au premier niveau du programme. », « … se déclare une seule fois. »). Elle ne s'exécute pas : le module la note, et la base s'ouvre chiffrée, où que la phrase soit écrite. Une base en mémoire n'est pas concernée.
- **Le moteur.** SQLite3 Multiple Ciphers (vendor/sqlite, PROVENANCE.md), schéma ChaCha20-Poly1305 : toute la base est chiffrée, pages, index et journal compris. Rien de lisible dans le fichier.
- **La clé et ses enveloppes.** La base est chiffrée par une clé de 32 octets tirée au hasard, que personne ne tape. Elle est rangée, enveloppée, dans `base.grymd.clés`, à côté de la base : sous le mot de passe (Argon2id, 64 Mio, 3 passes ; XChaCha20-Poly1305 ; `coffre.h`). Changer le mot de passe refait l'enveloppe seulement : instantané, la base ne bouge pas. Une enveloppe de secours, ouverte par la clé du développeur, viendra (étape 3).
- **Le mot de passe, demandé par l'exécution**, avant la première lecture de la base, jamais par le programme : la phrase du thème lit déjà la base, avant tout `Ouvrir`. L'atelier et l'application fabriquée ouvrent une fenêtre, `grym servir` une page à champs masqués, `grym lancer` une saisie sans écho. La première fois (pas encore de fichier des clés), il se choisit et se confirme ; huit caractères au moins dans l'atelier et le navigateur. Il reste en mémoire, jamais écrit. Pour les essais automatiques, la variable d'environnement `GRYM_MOT_DE_PASSE_BASE` le donne.
- **Refus.** « Mot de passe faux. » ; sans mot de passe : « Cette base est chiffrée : sans son mot de passe, rien ne s'ouvre. » ; une base chiffrée lue par un programme qui ne le déclare pas : « La base « … » est chiffrée : écris « La base est chiffrée. » en tête du programme. ».
- **Une base en clair** (d'avant la déclaration) se chiffre sur place à la première ouverture, une fois, sans retour.
- **Sauvegarder** (§ 15.6 bis) une base chiffrée écrit d'office un coffre de format 2 : `GRYMCOFFRE2`, le fichier des clés, la copie chiffrée sous la clé de la base. Il s'ouvre avec le mot de passe de la base au moment de la sauvegarde. `avec le mot de passe` y est refusé : « La base est chiffrée : sa sauvegarde l'est d'office, avec ses clés. … ». Une sauvegarde emporte donc tout ce qu'il faut pour rouvrir la base sur un autre ordinateur.
- **Restaurer** accepte un coffre de format 2 (avec son mot de passe, ou celui de la séance), de format 1, ou une copie en clair. Rien n'attend en clair sur le disque : l'attente est un coffre de format 2. À la prochaine ouverture, elle prend la place de la base avec ses clés, et s'ouvre avec le mot de passe **de sa copie** ; l'ancienne base et ses clés restent à côté (« … avant restauration … »).
- **`Changer le mot de passe de la base pour n, l'ancien étant a.`** : « Donne d'abord le mot de passe actuel. », « Le mot de passe actuel est faux. », « Cette base n'est pas chiffrée : … ». Pas de contraction à écrire : `pour` et `étant` précèdent les deux valeurs.
- **Le secours** *(étape 3, 21 octobre 2026)*. Le développeur crée une fois sa clé de secours dans l'atelier (Programme, Clé de secours) : un fichier `.grymsecours` chez lui, sa clé secrète X25519 chiffrée sous un mot de passe de secours (douze caractères au moins ; Argon2id, XChaCha20-Poly1305). Il en pose la partie publique dans un projet, le fichier `clé-de-secours.pub` (64 chiffres hexadécimaux), que l'application fabriquée emporte ; la fabrication écarte toujours un `.grymsecours`, des `.clés` et des `.coffre`. À chaque ouverture d'une base chiffrée, si le dossier du programme a cette clé publique et le fichier des clés pas encore d'enveloppe de secours, elle s'ajoute : la clé de la base, enfermée pour la clé publique (une clé éphémère, BLAKE2b du secret partagé, XChaCha20-Poly1305). Les coffres de format 2 l'emportent avec les clés. La partie publique n'ouvre rien, et ne permet pas d'essayer des mots de passe.
- **Mot de passe oublié.** Dans l'atelier, « Rouvrir une base avec la clé de secours » : la base (avec son `.clés` à côté) ou un coffre de format 2, la clé de secours et son mot de passe, puis un nouveau mot de passe pour le client. Sur une base, le fichier des clés est refait, l'ancien gardé (« .clés avant secours ») ; d'un coffre, une base neuve s'écrit à côté, jamais par-dessus un fichier, avec ses clés. Refus : « Cette clé de secours n'est pas celle de cette base. », « Cette base n'a pas d'enveloppe de secours : elle a été créée sans clé de secours. », « Mot de passe de secours faux, ou clé de secours abîmée. ». Sans clé de secours, un mot de passe oublié reste perdu.
- Le client doit savoir, par écrit, que le développeur peut rouvrir sa base s'il en a le fichier en main.
- Forme compacte : `_base_chiffrée`, `_changer_mot_de_passe n _ancien a`.

### 16.19 Le journal d'une entité *(2.85, implémenté le 5 novembre 2026)*

```
Un patient, conservé, journalisé, a :
    un nom (texte), unique,
    un téléphone (texte), facultatif.
Afficher l'historique du p.
Afficher l'historique de la base.
```

- **`, journalisé,`** (`, journalisée,` pour une entité féminine) suit `conservé` (et `hors des fiches`, s'il y est), avant `anciennement`. Seule une entité tient un journal : « Seule une entité tient un journal : « Un patient, conservé, journalisé, a : ». » L'accord est vérifié.
- **Ce qui s'inscrit**, dans la table `grym_journal`, au moment UTC du changement : la création (`Conserver`), chaque champ changé avec sa valeur d'avant et d'après (par une phrase ou par un formulaire), un élément gagné ou perdu (§ 16.13), la mise à la corbeille, l'effacement définitif, le rétablissement. Une réécriture de la même valeur ne s'inscrit pas. Un mot de passe ou un secret (§ 22.17) s'inscrit « (caché) », jamais en clair ; un fichier par son nom ; un objet désigné par son premier champ unique, sinon son premier texte, sinon son numéro.
- **Dans la transaction.** Une ligne du journal part avec ce qu'elle décrit : une exécution qui échoue n'en laisse aucune, un `Essayer` rattrapé efface celles de son bloc. La table naît au premier changement ; une base sans entité journalisée ne la reçoit jamais.
- **`l'historique de x`** : le journal de l'objet x, en texte, une ligne par changement, le plus récent d'abord, 200 au plus : « 05.11.2026 09:14 · téléphone : 079 123 45 67 → 078 000 00 00 », « … · genres : + Jazz », « … · créé ». L'heure est locale ; une valeur absente s'écrit « (vide) », une valeur longue est coupée après 80 caractères (le journal la garde entière). x absent : absent. Une entité qui n'est pas journalisée : « Un genre n'a pas d'historique : écris « , journalisé, » dans la déclaration de son entité. »
- **`l'historique de la base`** : les 500 derniers changements de toutes les entités journalisées, chacun avec son entité et son objet : « 05.11.2026 09:14 · patient « Anne Rochat » · téléphone : … ».
- *(2.87)* **`Signer le journal avec t.`** : les lignes suivantes du journal portent l'auteur t (un texte), jusqu'à la prochaine signature ou la fin de l'exécution ; `Signer le journal avec absent.` les laisse sans auteur. L'historique le montre après l'heure : « 05.11.2026 09:14 (Direction) · téléphone : … ». GrymoiR ne connaît pas l'utilisateur d'un programme : c'est le programme qui dit qui travaille (un mot de passe de rôle, un choix d'utilisateur). Un journal né en 2.85 reçoit la colonne de l'auteur à sa première ligne signée ou non ; ses lignes d'avant restent sans auteur. Pas dans un calcul : « Un calcul ne signe rien : signe le journal dans une action. » Forme compacte : `_signer_journal t`.
- Pas dans un calcul : « Un calcul ne lit pas l'historique : lis-le dans une action ou un écran. » Forme compacte : `_classe _un patient _conservé _journalisé`, `_historique x`, `_historique_base`.

### 16.20 Les utilisateurs *(3.17, implémenté le 8 novembre 2026)*

```
Les utilisateurs se connectent.
Un utilisateur, conservé, a :
    un nom (texte), unique,
    un mot de passe (mot de passe),
    un rôle (texte), facultatif.

Si le rôle de l'utilisateur connecté est absent, refuser « Ton compte n'a pas encore de rôle. ».
Si le rôle de l'utilisateur connecté ≠ « direction », refuser « Réservé à la direction. ».
```

- **La phrase** `Les utilisateurs se connectent.` s'écrit au premier niveau du programme principal, une fois. À sa place, l'exécution demande un nom et un mot de passe, et les vérifie contre les utilisateurs conservés ; le programme ne va pas plus loin sans connexion. On l'écrit donc en tête, après les phrases `Utiliser` et les réglages qui ne lisent rien.
- **L'entité `utilisateur`** est celle du programme : conservée, avec `un nom (texte), unique` et `un mot de passe (mot de passe)`, rangé en empreinte (§ 16.1). Ses autres champs sont facultatifs, et elle n'hérite de rien : le premier compte se crée avec un nom et un mot de passe seulement. Sinon : « « Les utilisateurs se connectent. » lit une entité « utilisateur », conservée, avec … », « « rôle » : les autres champs d'un utilisateur sont facultatifs … ».
- **Le premier compte.** Tant qu'aucun utilisateur n'est conservé, la connexion crée le premier : un nom, un mot de passe de huit caractères au moins, confirmé. Les suivants se créent par le programme, comme tout objet : `Le mot de passe vaut …` dans le bloc d'un nouvel utilisateur.
- **Le refus** ne dit pas lequel des deux est faux : « Nom ou mot de passe faux. » Après cinq essais : « Cinq essais sans connexion : le programme s'arrête. »
- **Ce qui se voit** : rien du mot de passe. La console le lit sans écho, le navigateur dans un champ masqué, l'atelier aussi, et l'écho des réponses de l'atelier l'écrit « •••••• ».
- **`l'utilisateur connecté`** désigne l'objet, partout où une valeur s'écrit : `le rôle de l'utilisateur connecté`, `Le suivi du patient devient l'utilisateur connecté.` (un lien vers un utilisateur) Sans connexion (un programme sans la phrase, un scénario), il est `absent`.
- **Le journal** (§ 16.19) porte le nom de l'utilisateur connecté, comme après `Signer le journal avec …` ; une signature écrite ensuite le remplace.
- **Sans question** : les variables d'environnement `GRYM_UTILISATEUR` et `GRYM_MOT_DE_PASSE_UTILISATEUR` connectent directement, ou échouent sans relance ; pour les essais, et pour le serveur à venir. Comme `GRYM_MOT_DE_PASSE_BASE`, elles ne s'écrivent pas dans un programme.
- **Dans un scénario** (§ 9.7), personne n'est connecté : la connexion est sautée.
- *(3.153)* **`une langue`** : dans une application qui déclare ses langues (`L'application parle …`, § 26), un champ `langue` de l'utilisateur, texte ou valeurs permises, reconnu par son nom, donne la langue de la personne après la connexion, et le choix de langue l'écrit ; les questions et les refus de la connexion parlent la langue de départ : § 26.5.
- *(3.18)* **`le service à plusieurs postes`** vaut vrai quand le programme tourne dans une session de `grym servir --sessions` ou `--reseau` (`docs/v2.md`, § 11), faux sinon : un programme fait pour un seul poste peut refuser d'être servi à plusieurs (`Si le service à plusieurs postes et …, refuser « … ».`), ou exiger un mot de passe sur le réseau. L'aiguilleur le dit à ses sessions par la variable `GRYM_SESSION`. Forme compacte : `_plusieurs_postes`.
- **Pas encore** : changer son mot de passe par une phrase dédiée, les droits déclarés (un programme les vérifie lui-même par `Refuser`, § 18.1), plusieurs sessions à la fois (le serveur, docs/v2.md).
- **Forme compacte** : `_connexion`, `_utilisateur_connecté`.
- **Bytecode** : `CONNEXION` à la place de la phrase, `CONNECTÉ` pour l'expression, et la marque du module (`docs/vm.md`).

### 16.21 Les adjectifs définis *(3.28, implémenté le 12 novembre 2026)*
Une condition qui revient se nomme une fois, comme un adjectif de l'entité, puis s'emploie dans les recherches et dans `Si`.
```
Une facture est impayée si le payé < le montant ou le payé est absent.
Une facture est en retard si l'échéance < aujourd'hui et le payé < le montant.

Pour chaque facture conservée impayée dont le montant > 60, par échéance :
    …
Afficher le nombre de factures conservées en retard.
S'il existe une facture conservée en retard, afficher « Des retards ».
Si la facture est impayée, …
Si la facture n'est pas en retard, …
```
- **La définition** : `Un client est …` / `Une facture est … si` suivi d'une condition écrite **comme après `dont`** (§ 16.4) : des champs de l'objet (`le payé`, `le nom du client`), face à des valeurs (`aujourd'hui`, `« litige »`, un calcul) ou à d'autres champs (3.26), reliés par `et` et `ou`. L'entité est conservée et déclarée avant ; l'article s'accorde. Un adjectif par nom et par entité ; les mots du langage (`positif`, `absent`, `parmi`…) sont refusés. Une valeur de la condition se calcule à chaque emploi (`aujourd'hui` est le jour de l'emploi).
- **L'accord se déduit** de la forme écrite, accordée à l'entité : un mot prend un s au pluriel (`impayée`, `impayées`), sauf s'il finit par s, x ou z ; plusieurs mots restent invariables (`en retard`). L'analyse vérifie l'accord : « Accord : « conservées impayées ». », « Accord : « est impayée ». »
- **Dans une recherche**, l'adjectif suit `conservé` et précède `dont`, qui le complète : `les factures conservées impayées dont …`, `le nombre de …`, `la … conservée … dont …`, `Pour chaque …`, `S'il existe …` (3.27). Il vaut sa condition, mise à sa place : la base fait le travail.
- **Sur un objet**, `x est impayée`, `x n'est pas impayée` : la base cherche cet objet-là avec la même définition. **Les deux emplois répondent donc toujours de la même façon**, absents compris : un champ absent rend une comparaison fausse, dans les deux. L'objet doit être conservé (« Cette facture n'est pas conservée : un adjectif défini se vérifie dans la base. Conserve-la d'abord. ») et de l'entité (« L'adjectif se dit d'une facture : cet objet est une personne. »). Ce qu'il a reçu dans l'événement en cours compte déjà.
- **L'héritage** : un adjectif d'une entité vaut pour celles qui en héritent (`Un client est débiteur si …` sert à `les membres conservés débiteurs`).
- **Pour commencer**, l'adjectif s'emploie dans les recherches et dans `Si`, pas encore dans les règles (§ 16.14), `actif si`, `visible si`, ni dans une autre définition.
- Les refus : « « client » n'est pas une entité conservée : … » ; « Accord : « Une facture ». » ; « « impayée » est déjà défini pour une facture (ligne 10). » ; « « positive » est un mot du langage (« est positive ») : choisis un autre adjectif. »
- En forme compacte : `_adjectif _une facture impayée _si payé < montant`, `_adjectif _une facture en_retard _si …` ; `_nombre_de facture _conservé impayées`, `_pour_chaque facture _conservé impayée _dont …` ; `_si f _est impayée _alors`, `_si f _n_est_pas impayée _alors`.
- **Ailleurs** : Inform 7 (Graham Nelson) définit ses adjectifs ainsi, « Definition: a … is … if … », pour les employer dans ses descriptions ; GrymoiR en reprend l'idée et la traduit en SQL.

## 17. Questions à l'utilisateur *(v1.0)*

```
Le nom vaut la réponse à « Votre nom ? ».
L'âge vaut la réponse en nombre entier à « Âge ? ».
La naissance vaut la réponse en date à (question).
Si la réponse en vrai ou faux à « Encore ? », …
```

- `la réponse à « … »` lit une ligne tapée par l'utilisateur. C'est une valeur comme une autre : elle se range avec `vaut` ou `devient`, s'initialise dans le bloc d'un nouvel objet, se passe en argument. Aucune phrase nouvelle, donc aucune entorse au § 2.1.
- La question est un texte écrit tel quel, ou une expression entre parenthèses : `la réponse à (question)`. Sans texte ni parenthèse derrière, `la réponse` reste un nom ordinaire.
- Le type s'intercale : `en nombre`, `en nombre entier`, `en date`, `en année`, `en vrai ou faux`. Sans mention, la réponse est un texte.
- La question s'affiche telle quelle, suivie d'une espace, sans saut de ligne : le curseur attend sur la même ligne.
- Lecture : les nombres suivent le § 1.2 (virgule décimale, séparateurs de milliers), les dates le § 14.1, les années le § 14.5 ; `vrai ou faux` accepte `oui`, `non`, `vrai`, `faux`, sans tenir compte de la casse. Les espaces de début et de fin tombent.
- Relance : une réponse qui ne convient pas est annoncée, puis la question se repose. « « x » n'est pas un nombre. », « « 21.9.26 » n'est pas une date : écris jour.mois.année (21.09.2026). », « Réponds par oui ou non. » Une ligne vide convient à un texte, et relance pour les autres types. Le programme ne s'arrête pas parce que l'utilisateur a tapé de travers.
- **Annuler** : une ligne faite d'un point seul (espaces permises autour) fait échouer la question : « Saisie annulée. ». Un `Essayer` englobant la rattrape comme toute erreur (§ 18) ; sinon, le programme s'arrête. La première relance d'un programme l'annonce : « … Tape « . » seul pour annuler. ». Un texte fait d'un point seul ne peut donc pas être répondu ; `..` reste une réponse ordinaire.
- Fin de l'entrée (Ctrl+D) : erreur d'exécution, « Plus rien à lire : la réponse à « Âge ? » manque. » Ctrl+C interrompt comme partout ailleurs.
- **Une question valide ce qui la précède** : les fichiers en attente (§ 15.2) sont écrits, puis la base est validée, puis le journal se vide. Une erreur survenue plus tard n'annule que depuis la dernière question, et le dit (§ 3.3). Le verrou de la base est rendu pendant l'attente, et repris avec la réponse : un autre programme peut donc écrire entre deux questions, et les objets déjà lus gardent en mémoire les valeurs de leur lecture.
- Effet de bord, donc réservé aux actions : « Un calcul ne pose pas de question : demande dans une action. » Et interdit dans la boucle interactive, qui lit déjà sur la même entrée.
- En forme compacte : `_réponse « Nom ? »`, `_réponse (nombre_entier) « Âge ? »`, `_réponse (date) (q)`.


## 18. Reprise après erreur *(v1.0)*

```
Essayer :
    Ajouter un contact.
En cas d'échec :
    Afficher « Rien n'a été ajouté : » puis le motif de l'échec.
```

- `Essayer :` ouvre un bloc. `En cas d'échec` le suit obligatoirement, aligné sur `Essayer`, en forme courte (`En cas d'échec, afficher …`) ou en bloc. Un `Essayer` sans son bloc d'échec est une erreur d'analyse : une erreur ne passe jamais sous silence (charte, art. 8).
- Si une erreur survient dans le bloc essayé, y compris au fond d'une formule qu'il appelle, **tout ce que le bloc a fait est annulé** : noms, champs, cases locales, objets conservés, modifiés ou supprimés, fichiers prévus. Le bloc `En cas d'échec` s'exécute alors, et le programme continue après lui. Sans erreur, le bloc d'échec est sauté.
- Ce qui a été affiché reste affiché, comme pour toute exécution ratée (§ 3.3).
- `le motif de l'échec` vaut le message de l'erreur, en texte, sans sa position : « Division par zéro. ». Il n'existe que dans le bloc `En cas d'échec` ; ailleurs, les mêmes mots gardent leur sens ordinaire (un champ `motif` d'un objet `échec`), et sans un tel sens, c'est une erreur d'analyse.
- Une question (§ 17) posée dans le bloc essayé valide ce qui la précède : l'échec n'annule que depuis la dernière question.
- Une erreur dans le bloc d'échec n'est pas rattrapée par son propre `Essayer` ; un `Essayer` englobant la rattrape, sinon le programme s'arrête. Les essais s'imbriquent : un échec extérieur annule aussi ce qu'un essai intérieur réussi a gardé.
- Jamais rattrapées : l'interruption (Ctrl+C), la fin de l'entrée pendant une question, l'absence d'entrée, et une base devenue inutilisable. Rattraper la fin de l'entrée ferait tourner un menu sans fin.
- `Rendre`, `Sortir de la boucle` et `Passer au tour suivant` quittent le bloc essayé sans échec : ce qu'il a fait est gardé.
- `Essayer` s'emploie partout, calculs compris : rattraper une erreur ne rend pas un calcul impur. `essayer` ne commence pas le nom d'une action.
- Limite connue : un `Essayer` répété dans une longue boucle sans question garde au journal une entrée par tour et par nom modifié, jusqu'à la fin de l'exécution.
- En forme compacte : `_essayer` … `_échec` … `_fin`, et `_motif`.
- Une couleur d'étiquette par valeur *(2.2)* : `un état (« payée » en vert, « en retard » en rouge ou « annulée »)`. Couleurs : bleu, vert, turquoise, violet, gris, rouge, orange ; une valeur peut n'en avoir aucune. Dans une liste d'écran et dans une fiche *(2.8)*, affichée (`Afficher la fiche de c.`) ou déduite (`Ouvrir la fiche de c.`), la valeur colorée s'affiche en étiquette, un fond pâle et un texte foncé ; chaque paire dépasse 6,5:1 de contraste (le WCAG 2.1 demande 4,5:1 pour du texte normal). La couleur n'est qu'un affichage : la valeur reste le texte. Forme compacte : `« payée » _vert`.

### 18.1 Refuser *(implémenté le 27 septembre 2026)*

```
Pour comptabiliser une écriture :
    …
    Si le total des débits ≠ le total des crédits,
        refuser « Écriture déséquilibrée : débits » puis le total des débits puis « et crédits » puis le total des crédits.
    …
```

- `Refuser` suivi d'un ou plusieurs éléments reliés par `puis` arrête l'exécution par une erreur dont le message est ces éléments, écrits comme `Afficher` les écrirait (§ 4 ; nombres au style du programme, § 4.1) et séparés par une espace. Une valeur absente est l'erreur habituelle (§ 16.9).
- C'est une erreur comme une autre : elle s'affiche à la position de la phrase, annule tout ce que l'exécution, l'événement (§ 22.3) ou le bloc essayé a fait, objets conservés compris, et `Essayer` la rattrape : son message devient `le motif de l'échec`.
- Usage : protéger une règle que la base doit respecter (une écriture équilibrée, un stock positif) dans l'action qui crée ou modifie les objets concernés. La transaction garantit que rien n'est écrit si la règle est violée ; la garantie ne vaut que si les objets ne se créent que par cette action (une contrainte vérifiée par le langage lui-même, à chaque conservation, est reportée : charte, art. 12).
- Permis partout, calculs compris : échouer ne rend pas un calcul impur.
- `refuser` est un mot de construction (§ 10.7) : il ne commence pas le nom d'une action.
- En forme compacte : `_refuser « Écriture déséquilibrée : » ; d`.

### 18.2 Les sortes d'échec *(2.92)*

```
Essayer :
    La réponse vaut l'envoi au service de :
        « numéro » : le numéro du patient.
    Conserver le patient.
En cas d'échec d'unicité :
    Afficher « Ce patient existe déjà. »
En cas d'échec de réseau ou de fichier :
    Afficher « Réessaie plus tard : » puis le motif de l'échec.
En cas d'échec :
    Afficher la sorte de l'échec puis le motif de l'échec.
```

- Chaque échec a une **sorte**, un mot de la liste ci-dessous. La sorte est **promise** : elle ne change pas d'une version à l'autre (charte, art. 13.4). Le texte du motif, lui, ne l'est pas (art. 13.5) : un programme qui choisit sa conduite d'après le motif se casserait à la première reformulation, d'où les sortes.
- **Les sortes.**

| Sorte | Échecs |
|---|---|
| `division` | une division par zéro (§ 3.2) |
| `nombre` | un nombre trop grand, un exposant non entier, un rang ou un nombre de caractères qui n'est pas un entier convenable |
| `lecture` | un texte qui ne se lit pas comme un nombre, une date, une heure, une année, vrai ou faux (§ 4.5, § 15.5) |
| `absence` | une valeur absente employée (§ 16.9) |
| `clé` | une clé absente d'une table, ou déjà présente (§ 13.11) |
| `rang` | un élément ou un caractère au-delà de la fin (§ 4.6, § 13.10) |
| `texte` | un repère absent d'un texte (`après`, `avant`, § 4.6) |
| `unicité` | une valeur déjà prise par un champ `, unique` (§ 16.3) |
| `lien` | un lien vers un objet non conservé ou supprimé, une suppression définitive empêchée par un lien (§ 16.3, § 16.12) |
| `fichier` | un fichier introuvable, illisible, ou qui existe déjà (§ 15.2) |
| `réseau` | tout échec d'un envoi ou d'une lecture à un service web (§ 22.18) |
| `port` | tout échec d'un port série ou de l'écoute de WSJT-X (§ 22.25, § 22.26) |
| `saisie` | une question annulée par « . » (§ 17) |
| `refus` | un `Refuser « … ».` (§ 18.1) |
| `commande` | une commande (§ 15.10) : programme introuvable, échoué (code non nul), trop lente, sortie qui n'est pas du texte *(3.04)* |
| `conflit` | un champ écrit après une question, alors qu'un autre programme ou une autre session l'a changé dans la base pendant l'attente (§ 16.6) *(3.16)* |
| `natif` | une fonction C (§ 21.10) : code natif absent ou qui ne se charge pas, contrat d'une autre version, fonction absente, argument qui ne passe pas, échec rendu par la fonction, valeur rendue mal formée *(3.14)* |
| `langue` | `Passer l'application en …` vers une langue que l'application ne parle pas (§ 26) *(3.128)* |
| `autre` | tout le reste : en général une faute du programme plutôt qu'un aléa |

- **Les blocs.** Après le bloc `Essayer`, un ou plusieurs blocs `En cas d'échec de … :`, alignés sur lui, chacun en forme courte ou en bloc ; la sorte suit `de` ou `d'` (`d'unicité`, `d'absence`), plusieurs se séparent par `ou` (`de réseau ou de fichier`). Le premier bloc dont une sorte convient s'exécute ; les autres sont sautés. Un bloc `En cas d'échec` sans sorte prend tout ce qui reste ; il vient en dernier : « « En cas d'échec » sans sorte vient après les blocs qui en ont une. »
- **Rien n'est avalé.** Sans bloc qui convienne, l'échec **remonte** : à l'essai englobant, sinon il arrête le programme, avec son motif et sa position d'origine. Ce qu'a fait le bloc essayé reste annulé.
- `la sorte de l'échec` vaut la sorte, en texte (`« unicité »`), dans tout bloc `En cas d'échec`, comme `le motif de l'échec`. Elle se compare : `Si la sorte de l'échec est « réseau », …`.
- Les refus à l'analyse : une sorte inconnue (« « unicite » n'est pas une sorte d'échec : division, nombre, lecture, absence, clé, rang, texte, unicité, lien, fichier, réseau, port, saisie, refus, commande, natif, conflit, langue ou autre. »), une sorte nommée deux fois dans le même essai (« La sorte « réseau » a déjà son bloc, ligne 4. »).
- **Comment la machine trouve la sorte** *(3.24)*. Jamais dans les mots du motif. Les instructions dont le contexte est clair la fixent (un envoi : `réseau` ; un port : `port` ; `Refuser` : `refus` ; une commande : `commande`) ; pour les autres, la sorte se pose là où le motif s'écrit (`grym_echec` dans `src/vm.c` et `src/base.c`), et un motif qui n'en porte pas est `autre`. Un message qui nomme une valeur absente (« Opposé impossible : la valeur est absente. ») est d'`absence`. Jusqu'à la 3.23, une table cherchait des fragments dans le motif, **données du programme comprises** : `« désignation » en nombre` échouait en `lien` (le fragment « désign »), `« est unique : » en date` en `unicité`, `« absent » après « désign »` en `lien`, au lieu de `lecture`, `lecture` et `texte`. La 3.24 corrige ces écarts à la spécification (charte, art. 13.3), et classe `autre` cinq fautes du programme que le mot « désign » rangeait en `lien` (un lien demandé sans clé texte unique, deux erreurs d'un chemin de `dont`). `tests/sortes` vérifie que toute sorte écrite dans `src/` est une sorte promise ; chaque sorte garde son essai dans `test_machine`, avec des données qui piègeaient l'ancienne table.
- Un `Essayer` de la 2.91, avec son seul `En cas d'échec`, se lit et se comporte comme avant.
- En forme compacte : `_échec_de unicité`, `_échec_de réseau _ou fichier`, après le bloc essayé ; `_sorte` pour la sorte de l'échec.

## 19. Formulaire *(v1.0)*

```
Le c vaut un nouveau contact saisi.
Conserver c.
Le p vaut une nouvelle partition saisie :
    Le compositeur vaut bach.
```

- `saisi` (`saisie`, accordé avec l'entité) après `un nouveau …` demande chaque champ par une question (§ 17), puis rend l'objet. C'est une valeur, comme `la réponse à` : elle se range, s'initialise, se passe en argument. Le formulaire ne conserve rien : `Conserver` reste explicite.
- Seule une entité se saisit : ses champs ont un type. Comme toute question, le formulaire est réservé aux actions et au programme, jamais à un calcul ni à la boucle interactive.
- Ordre : les champs hérités, puis ceux des aptitudes, puis les champs propres. Un champ initialisé dans le bloc n'est pas demandé. Un champ multiple (§ 16.13) n'est jamais demandé : il reste vide.
- Libellé : le nom du champ, première lettre en capitale : « Date d'inscription ? ». Une valeur de départ (§ 16.7) s'affiche entre crochets et répond à une ligne vide : « Pays [Suisse] ? ».
- Lecture selon le type, avec la relance du § 17. Une ligne vide laisse `absent` un champ facultatif ; pour un champ obligatoire sans valeur de départ, elle relance : « Une réponse est attendue. » (un nom vide n'a jamais voulu dire quelque chose).
- Fichier ou image : la réponse est un chemin (§ 15.2) ; un fichier illisible ou qui n'est pas une image relance.
- Courriel, téléphone, adresse web *(2.11)* : demandés comme des textes, leur forme vérifiée dès la réponse (§ 22.13), puis relance : « « anne@ » n'est pas un courriel (nom@domaine.ch). ». Avant la 2.11, le formulaire les prenait pour des liens : facultatifs, il les sautait sans rien dire ; obligatoires, il refusait l'entité. Un mot de passe (§ 16.1) n'est toujours pas demandé : facultatif, il reste absent ; obligatoire, il se donne dans le bloc du nouvel objet, où il est haché.
- Lien : la réponse est la valeur du premier champ texte unique de l'entité liée, comparée exactement (§ 16.4) : « Compositeur ? Bach » retrouve le compositeur conservé dont le nom est « Bach ». Aucun : « Aucun compositeur conservé n'a « Brahms » pour nom. », puis relance. Une entité liée sans champ texte unique : un lien facultatif reste absent ; un lien obligatoire est une erreur d'exécution, qui demande de l'initialiser dans le bloc.
- Unique : la valeur se vérifie dès la réponse, corbeille comprise : « « A-1 » est déjà pris. », puis relance. `Conserver` vérifie encore, car un autre programme peut écrire entre deux questions.
- Chaque question valide ce qui la précède (§ 17) ; dans un `Essayer` (§ 18), l'échec n'annule que depuis la dernière.
- Un point seul annule le formulaire entier (§ 17) : l'objet n'est pas rendu.
- **Modifier** : `Saisir à nouveau p.` pose les mêmes questions sur un objet existant, chaque valeur actuelle entre crochets : « Titre [L'Offrande musicale] ? ». Un lien montre sa clé, un fichier son nom d'origine. Une ligne vide garde la valeur ; un tiret seul `-` vide un champ facultatif, et le libellé l'annonce : « Arrangeur [Anton Webern] (- pour vider) ? ». Un champ sans valeur se demande comme à la création.
- **Tout ou rien** : les réponses s'accumulent, et les champs ne s'écrivent qu'après la dernière, puis la base suit (§ 16.3). Annuler au milieu (`.`) ne change aucun champ. Garder sa propre valeur unique n'est pas un doublon. Un objet de la corbeille se refuse : « … est dans la corbeille : rétablis-le d'abord. ».
- `Saisir à nouveau` est une phrase, réservée aux actions et au programme ; `saisir` ne commence pas le nom d'une action.
- Reporté : choisir les champs demandés ou leur libellé, l'autocomplétion des réponses.
- En forme compacte : `_nouveau contact _saisi`, `_nouveau partition _saisi _avec`, `_saisir p`.


## 20. Les objets à l'écran *(v2)*

Trois constructions, conçues ensemble, pour montrer les objets et passer de l'un à l'autre. Un clic reste une réponse à une question : le programme mène toujours (docs/v2.md, § 7).

### 20.1 La fiche

```
Afficher la fiche de p.
Afficher la fiche du compositeur de l'œuvre.
```

- Un titre (le nom de la classe, suivi de la valeur de sa clé s'il en a une), puis chaque champ avec sa valeur, dans l'ordre des champs : hérités, aptitudes, propres.
- Chaque valeur s'écrit comme `Afficher` l'écrirait. Un lien s'écrit par la clé de l'objet lié (son premier champ texte unique, § 19), sinon « un compositeur ». Un champ multiple (§ 16.13) liste ses objets, dans l'ordre où ils ont été gagnés, corbeille exclue, ou « aucun ». Un champ sans valeur s'écrit « absent ».
- En console, les libellés s'alignent en colonne. Dans le navigateur, la fiche est un tableau, et une image s'y montre en image.
- `Afficher p.` garde son sens (« une partition ») : le changer romprait la charte, art. 13.
- `la fiche` n'est reconnue qu'en tête d'une phrase `Afficher`, et seulement si `fiche` n'est ni un nom ni un champ déclaré : un champ `fiche` garde son sens ordinaire.
- Une valeur qui n'est pas un objet : « Une fiche montre un objet : la valeur est un nombre. »
- En forme compacte : `_fiche p`.

## 21. Fichiers utilisés *(atelier, A2)*

Un projet tient dans plusieurs fichiers : les données, les écrans, les traitements. Décidé le 24 septembre 2026 (`docs/atelier.md`, § 6.2).

```
Remarque : Partothèque, le programme principal.
Utiliser « données ».
Utiliser « écrans/fiches ».

Pour recruter :
    …
```

### 21.1 La phrase

- `Utiliser « chemin ».` rend visibles, dans tout le fichier, les déclarations du fichier désigné.
- Elle se place en tête du fichier : après les remarques éventuelles, avant toute autre phrase. Plus bas : « « Utiliser » se place en tête du fichier, avant toute autre phrase. » Les dépendances d'un fichier se lisent ainsi dans ses premières lignes.
- Le chemin s'écrit entre guillemets, sans extension : `« données »` trouve `données.grym` ou `données.grymc`. Écrire l'extension est une erreur, qui propose la tournure sans elle ; `grym traduire` n'a jamais à réécrire une phrase `Utiliser`.
- Si les deux fichiers existent, le choix serait arbitraire : « « données » désigne à la fois « données.grym » et « données.grymc » : gardes-en un seul. »
- `utiliser` devient un mot de construction (§ 10.7) : il ne commence plus le nom d'une action.

### 21.2 Un fichier de déclarations

Un fichier utilisé ne contient que des déclarations : remarques, classes, entités, aptitudes, calculs, actions, et ses propres phrases `Utiliser`. Aucune phrase qui s'exécute : ni `Afficher`, ni `vaut` au premier niveau, ni `Conserver`, ni le réglage des nombres (§ 4.1). Sinon : « « exec.grym » contient une phrase qui s'exécute (ligne 2) : seul un fichier de déclarations s'utilise. »

- Seul le programme principal s'exécute. Un fichier qui contient des phrases exécutables est un programme ; il ne s'utilise pas.
- Une action d'un fichier utilisé ne voit pas les variables du programme principal : elles n'existent pas encore quand on la lit. Elle passe par ses paramètres (§ 9.4).

### 21.3 Chemins

- Le chemin part du dossier du fichier qui écrit la phrase : si `écrans/fiches.grym` utilise `« commun »`, c'est `écrans/commun.grym`.
- Dans la boucle interactive, il part du dossier courant.
- Fichier absent : « « données » introuvable : ni « données.grym » ni « données.grymc ». »

### 21.4 Une seule lecture, aucun cercle

- Un fichier utilisé plusieurs fois, directement ou par un détour, n'est lu qu'une fois par projet : deux fichiers qui utilisent tous deux `« commun »` ne le déclarent pas deux fois.
- Dans la boucle interactive, utiliser à nouveau un fichier déjà lu ne fait rien.
- Une utilisation circulaire est une erreur : « Utilisation circulaire : « x.grym » s'utilise lui-même, directement ou par un autre fichier. » De même : « Un fichier ne s'utilise pas lui-même. »

### 21.5 Visibilité et conflits

- Ce qu'un fichier déclare est visible dans tout fichier qui l'utilise, et dans ceux qui utilisent ce dernier : les déclarations se transmettent.
- Un nom reste unique dans tout le projet. Le message nomme l'autre fichier : « La classe « compositeur » existe déjà : déclarée dans « données.grym », ligne 2. »

### 21.6 Erreurs

- Une erreur dans un fichier utilisé désigne ce fichier : `données.grym:7:18 : erreur : …`, à l'analyse comme à l'exécution.
- Dans un éditeur (l'atelier, ou VS Code par `grym lsp`), le fichier ouvert porte l'erreur sur sa phrase `Utiliser` qui y mène : « « données.grym », ligne 7 : … ».

### 21.7 Bytecode et base

- `grym compiler` produit un seul `.grymb` pour tout le projet : il tourne sans les sources. Chaque formule y garde le nom de son fichier, pour les messages (`docs/vm.md`, § 11, format 25).
- La base reste celle du programme principal : `partotheque.grymd`, même si les entités sont déclarées dans `données.grym` (§ 16.5).

### 21.8 Forme compacte et outils

- En forme compacte : `_utiliser « données »`, en tête du fichier aussi.
- `grym formater` et `grym traduire` écrivent la phrase telle quelle, jamais les déclarations du fichier utilisé.
- Les suites attendues (§ 8) proposent `Utiliser` en tête du fichier seulement, et, plus bas, les noms déclarés dans les fichiers utilisés.

### 21.9 Bibliothèques *(2.61, implémenté le 26 octobre 2026)*

Une bibliothèque est un fichier de déclarations (§ 21.2) qui sert à plusieurs programmes : la QR-facture, le Tarif 590, l'envoi d'un SMS. Elle porte un nom et une version.

```
Remarque : bibliothèques/Suisse santé/bibliothèque.grym
Cette bibliothèque est « Suisse santé », version 2.
Utiliser « arrondis ».

Une chose tarifée a :
    un montant (nombre).

Le total arrondi d'un montant vaut l'arrondi du montant à 0,05.
```

```
Remarque : Praxis.grym, le programme
Utiliser la bibliothèque « Suisse santé », version 2.

Une facture, conservée, est une chose tarifée.
```

- **Où.** Une bibliothèque est un dossier de `bibliothèques/`, à côté du programme principal : `bibliothèques/Suisse santé/`. Son entrée est `bibliothèque.grym` (ou `.grymc`). Le dossier fait partie du projet : l'atelier le recopie dans l'application qu'il fabrique, et `grym compiler` l'inclut dans le `.grymb`, comme tout fichier utilisé. Il n'y a pas de registre : chaque projet garde sa copie, figée, de la version qu'il a éprouvée.
- **Le nom** s'écrit comme le dossier, sans barre oblique. Introuvable : « La bibliothèque « X » est introuvable : il manque « bibliothèques/X/bibliothèque.grym ». »
- **Sa déclaration.** L'entrée commence, après ses remarques, par `Cette bibliothèque est « Suisse santé », version 2.` Le nom y est celui du dossier ; la version est un nombre entier, à partir de 1, sans zéro en tête. Ailleurs que dans une entrée, la phrase est une erreur : un fichier ordinaire qui se déclare bibliothèque se range dans `bibliothèques/`.
- **La version demandée** est la version de la bibliothèque, exactement : « La bibliothèque « X » est en version 3 ; le programme demande la version 2 : relis ce qui a changé, puis écris « version 3 ». » Pas d'intervalle, pas de « au moins » : changer de version est une décision écrite dans le programme.
- **Une seule version par application.** Si deux fichiers, ou deux bibliothèques, demandent la même bibliothèque en deux versions : « La bibliothèque « X » est déjà utilisée en version 2 : une application n'en utilise qu'une version. »
- **Pas d'entité, pas de règle.** Une bibliothèque déclare des aptitudes, des classes, des calculs, des actions et des XML à valeurs (§ 22.19, 2.63) ; les tables restent celles du programme (charte, art. 7 et 13). « Une bibliothèque ne déclare pas d'entité (« facture », …) : déclare une aptitude, que l'entité du programme adopte. » De même pour une règle (§ 16.14).
- **Ses fichiers.** Une bibliothèque utilise d'autres fichiers par `Utiliser « … »`, dans son dossier seulement : « Une bibliothèque n'utilise que ses propres fichiers : « ../commun » sort du dossier de « X ». » Elle utilise d'autres bibliothèques, cherchées dans le même `bibliothèques/`. Un programme n'entre pas dans une bibliothèque par un chemin, ce qui sauterait sa version : « « bibliothèques/X/arrondis » appartient à une bibliothèque : écris « Utiliser la bibliothèque « … », version … ». »
- **Les fichiers internes** *(2.62)*. Un fichier d'une bibliothèque qui commence par `Ce fichier est interne à sa bibliothèque.` (après ses remarques, parmi ses phrases `Utiliser`) ne montre ses calculs et ses actions qu'aux fichiers de cette bibliothèque. Ailleurs : « « centime suisse » est interne à la bibliothèque « Suisse santé » : elle ne le montre qu'à ses propres fichiers. » La bibliothèque peut ainsi changer ses outils sans toucher les programmes qui l'utilisent, à condition de garder ce que son entrée montre.
  - Le choix se fait par fichier, comme Java, depuis sa version 9, exporte des paquets et non des classes (JSR 376, de mémoire) : une phrase en tête de fichier se lit d'un coup d'œil, et les en-têtes de formules restent ceux du § 9.
  - Un fichier interne ne déclare que des calculs et des actions (un XML en est une) : une classe ou une aptitude se voit dans les entités du programme, elle ne peut pas être cachée.
  - L'entrée d'une bibliothèque n'est jamais interne : elle est ce que la bibliothèque montre. Un fichier hors d'une bibliothèque ne se dit pas interne.
  - Un nom interne reste réservé dans tout le projet : la machine range les formules par nom (`docs/vm.md`), et un programme qui le redéclare est refusé comme au § 21.5.
  - Forme compacte : `_interne`.
- **Les noms.** Ce qu'une bibliothèque déclare est visible comme toute déclaration d'un fichier utilisé (§ 21.5) : un nom reste unique dans tout le projet, et le message d'un doublon nomme le fichier de la bibliothèque. Un programme qui déclare un calcul du même nom qu'une bibliothèque est refusé, rien n'est remplacé en silence (charte, art. 6).
- **Ouverte seule**, dans l'atelier ou par `grym lsp`, l'entrée cherche les autres bibliothèques dans le `bibliothèques/` qui la contient.
- **Forme compacte** : `_utiliser _bibliothèque « Suisse santé » 2` et `_bibliothèque « Suisse santé » 2`.
- **Pas encore** : des écrans, des parties et des documents dans une bibliothèque (un fichier utilisé n'en contient pas, § 21.2).

### 21.10 Fonctions C *(3.14, implémenté le 7 novembre 2026)*

Une bibliothèque peut écrire un calcul en C, quand GrymoiR ne sait pas le faire ou le fait trop lentement : un filtre de signal, une transformée, un format de fichier binaire.

```
Remarque : bibliothèques/Signal/bibliothèque.grym
Cette bibliothèque est « Signal », version 1.

Le rapport d'un signal et d'un plancher vaut la fonction C « signal_rapport ».
```

```c
/* bibliothèques/Signal/natif.c, compilé à part en natif.dylib, natif.so ou natif.dll */
#include "grym_natif.h"
#include <stdio.h>
#include <stdlib.h>

GRYM_EXPORTE int grym_natif_version(void) { return GRYM_NATIF_VERSION; }

GRYM_EXPORTE void signal_rapport(int nb, const grym_valeur *a, grym_resultat *r) {
    char t[64];
    if (nb != 2 || a[0].sorte != GRYM_NOMBRE || a[1].sorte != GRYM_NOMBRE) { r->echec(r, "attend deux nombres"); return; }
    snprintf(t, sizeof t, "%.2f", strtod(a[0].texte, NULL) / strtod(a[1].texte, NULL));
    r->nombre(r, t);
}
```

```
Utiliser la bibliothèque « Signal », version 1.
Afficher le rapport de 7 et de 2.                        →  3,50
```

- **La phrase.** `vaut la fonction C « nom »` est tout le corps d'un calcul d'une ligne (§ 9.1). Les paramètres du calcul passent à la fonction, dans l'ordre de l'en-tête ; l'en-tête GrymoiR reste le contrat qu'on lit, annotations comprises (§ 16.16). Le nom est celui de la fonction exportée : lettres sans accent, chiffres et `_`, sans chiffre en tête ; les noms qui commencent par `grym_natif` sont réservés.
- **Seulement dans une bibliothèque**, jamais dans un programme : le code natif est livré, versionné et figé avec elle (§ 21.9). « Une fonction C s'écrit dans une bibliothèque, qui livre son code à côté d'elle : range ce calcul dans « bibliothèques/… ». »
- **Seulement un calcul**, et tout son corps : ni dans une action, ni dans une expression (`… + 1`). « Une fonction C est tout le corps d'un calcul : … »
- **Le code natif** est une bibliothèque partagée posée dans le dossier de la bibliothèque, au nom fixe : `natif.dylib` (macOS), `natif.so` (Linux), `natif.dll` (Windows). Une bibliothèque qui sert sur trois systèmes porte les trois fichiers. GrymoiR ne compile pas le C : on le compile une fois, par exemple `cc -shared -fPIC -I<grymoir>/src -o natif.so natif.c`. La machine la charge par le système (`dlopen`, `LoadLibrary`) au premier appel, la garde jusqu'à la fin du programme, et la cherche par rapport au dossier du programme (`bibliothèques/X/`), aussi pour un `.grymb`.
- **Le contrat** est tout entier dans `src/grym_natif.h`, qu'on copie à côté de son code. La bibliothèque exporte `grym_natif_version`, qui rend `GRYM_NATIF_VERSION` (1), et une fonction `grym_fonction` par calcul. Les valeurs passent en texte, jamais en pointeur vers la machine : un nombre est un décimal exact écrit avec un point, sans exposant, ses décimales gardées (0,10 arrive « 0.10 ») ; un texte est de l'UTF-8 ; vrai ou faux est un entier ; absent n'a pas de valeur. Une date, une liste, un objet ne passent pas. La fonction rend sa valeur par exactement un des rappels de `grym_resultat` (`nombre`, `texte`, `verite`, `absent`, `echec`), qui copie ce qu'on lui donne.
- **La promesse de la fonction.** C'est un calcul (§ 9.4) : mêmes arguments, même résultat, ni fichier, ni réseau, ni état gardé d'un appel à l'autre. La machine ne peut pas le vérifier ; la bibliothèque le promet, et ses exemples (§ 9.6) le vérifient. Un plantage de la fonction est un plantage du programme : c'est le prix du C.
- **Les échecs** sont de sorte `natif` (§ 18.2) : « La bibliothèque « Signal » n'a pas de code natif pour ce système : il manque « bibliothèques/Signal/natif.so ». », « … ne se charge pas : … », « … suit le contrat natif 2 ; cette version de grym suit le contrat 1 : recompile-la avec son grym_natif.h. », « La bibliothèque « Signal » n'exporte pas la fonction C « … ». », « L'argument 1 de la fonction C « … » est une date : une fonction C reçoit un nombre, un texte, vrai ou faux, ou absent. », « La fonction C « … » n'a rien rendu. », « … a rendu plus d'une valeur. », « … a rendu « 1e5 », qui n'est pas un nombre écrit « -12.35 ». » ; un `echec` de la fonction donne « La fonction C « … » » suivi de son message.
- **Pourquoi pas plus.** Pas d'action native : un effet sur le monde passe par une commande externe (§ 15.10), dans un processus séparé qui ne peut pas faire planter l'application. Pas de pointeur ni de structure partagée : le contrat survit aux changements internes de la machine, et une bibliothèque compilée aujourd'hui se charge dans les versions 1.x suivantes tant que `GRYM_NATIF_VERSION` vaut 1 (charte, art. 13). Pas de compilation par GrymoiR : un compilateur C en dépendance contredirait l'art. 3 de la charte.
- **Sur macOS**, une application fabriquée, signée avec le *hardened runtime*, peut refuser une `natif.dylib` qui n'est pas signée par la même équipe. Non éprouvé au 7 novembre 2026 : signer la dylib avec le même certificat que l'application.
- **Le navigateur** (`grym servir`) appelle la fonction comme la console : elle tourne sur la machine qui sert la page.
- **Forme compacte** : `_calcul _le rapport(_un signal ; _un plancher) << _fonction_c(« signal_rapport »)`.
- **Bytecode** : les paramètres, puis `NATIF` (`docs/vm.md`).

## 22. Écrans *(A3 : implémenté le 25 septembre 2026)*

Conception complète et raisons : `docs/ecrans.md`. Ce paragraphe en fixe les phrases ; elles entrent dans l'analyseur tranche par tranche.

Implémenté (A3-a) : la déclaration avec liste (recherche, `dont`, `, par`), bouton, texte fixe et titre donné ; `Quand on clique sur « … »` et `Quand on choisit un … dans l'écran …` ; `Ouvrir l'écran …` (programme ou action, hors d'un événement et hors d'`Essayer`) ; `Fermer l'écran.` ; les refus d'analyse du § 22.2 ; le refus de `grym lancer` et `grym servir` ; les deux formes, l'aide à la saisie et la coloration. Implémenté (A3-b) : les zones de saisie (`un pays (texte), « Suisse » au départ, facultatif`, types des entités ; une zone liée à une entité a le menu de ses clés ; fichier et image viendront plus tard) ; `le pays de l'écran`, lu et modifié, dans un événement et dans la liste d'un écran ; `le compositeur choisi de l'écran` (la ligne sélectionnée, ou absent) ; `Quand on change le pays`, `Quand on ouvre l'écran`, `Quand on ferme l'écran`. Une zone validée est lue selon son type ; refusée (« abc » dans un nombre), l'écran le dit et aucun événement ne s'exécute. Implémenté (A3-c) : `Ouvrir la fiche de c.` (`du compositeur`, `de l'œuvre`) ouvre l'écran déduit de l'entité de `c` : un texte par champ (« Titre : Messe »), un bouton par lien (« Compositeur : Bach ») qui ouvre la fiche de l'objet désigné par-dessus, « Modifier » (le formulaire de `Saisir à nouveau`, puis la fiche relue) et « Fermer ». Un champ « plusieurs » (§ 16.13) y figure par son libellé, suivi, côte à côte, d'un bouton par élément, qui ouvre sa fiche par-dessus ; vide, il s'écrit « Genres : aucun ». `Ouvrir`, d'un écran ou d'une fiche, s'emploie aussi dans un événement : le nouvel écran s'ouvre par-dessus, et l'événement reprend à sa fermeture ; `Ouvrir` reste interdit dans `Essayer`. Implémenté (A3-d) : les colonnes choisies, `, avec le titre, le compositeur et la date de naissance du compositeur` (après `dont` et `, par`) : chaque colonne est un champ de l'entité, ou le champ d'un objet qu'elle désigne, lu de droite à gauche ; son titre est ce qu'on a écrit, sans l'article, avec une majuscule ; un lien absent laisse la case vide. Les blocs `côte à côte :` et `l'un sous l'autre :`, qui s'emboîtent et se ferment à l'élément moins indenté. Une ligne qui n'existe plus quand on la choisit ne déclenche rien. En forme compacte : `_avec titre ; compositeur.date_de_naissance`, `_côte_à_côte` … `_fin`, `_l'un_sous_l'autre` … `_fin`.

```
L'écran des compositeurs montre :
    la liste des compositeurs conservés, par nom,
    un bouton « Nouveau »,
    un bouton « Fermer ».

Quand on choisit un compositeur dans l'écran des compositeurs :
    Ouvrir la fiche du compositeur.

Quand on clique sur « Nouveau » dans l'écran des compositeurs :
    Le c vaut un nouveau compositeur saisi.
    Conserver c.

Quand on clique sur « Fermer » dans l'écran des compositeurs :
    Fermer l'écran.

Ouvrir l'écran des compositeurs.
```

### Plan du § 22 *(3.07)*

Le § 22 a grandi avec les besoins de Praxis et d'Écoutille : il traite des écrans, mais aussi de ce que fait une application autour d'eux. Ses numéros ne changent pas, puisque messages, essais et code les citent ; ce plan les range par thème.

| Thème | Sections |
|-------|----------|
| **Un écran** : le déclarer, ses éléments | 22.1 Déclaration ; 22.4 Mots et forme compacte ; 22.6 États des éléments ; 22.7 Groupes et valeurs permises ; 22.8 Images ; 22.9 Position libre ; 22.10 Onglets ; 22.11 Graphiques ; 22.12 Menus ; 22.13 Courriel, téléphone, adresse web ; 22.14 Mots de passe ; 22.16 Code QR ; 22.23 Bouton destructif ; 22.24 Agenda |
| **Son déroulement** | 22.2 Événements (minuterie comprise, 3.03) ; 22.3 Ouvrir, fermer, transactions ; 22.22 Signaler ; 22.28 L'écran d'un objet ; 22.30 Annuler un geste ; 22.31 La ligne de temps |
| **Son apparence** | 22.5 Apparence ; 22.29 Sur un téléphone |
| **Ce qu'il imprime** | 22.15 Documents |
| **Les données sensibles** | 22.17 Secrets |
| **Les échanges avec l'extérieur** | 22.18 Envoi à un service web ; 22.19 XML déclaré ; 22.27 Les courriels. Ailleurs : § 15.9 (les lignes, le JSON), § 15.10 (une commande) |
| **Le matériel et la radio** | 22.20 Écoutes ; 22.21 Les écoutes d'une entité ; 22.25 Ports série ; 22.26 Les décodages de WSJT-X |

### 22.1 Déclaration

- `le texte « Aujourd'hui », en petites capitales` *(2.20)* : un titre de section ou un surtitre, en capitales espacées, petites, en couleur secondaire. Forme compacte : `_capitales`.
- `, en cartes` *(2.19)*, après les colonnes : chaque objet devient une carte, trois par rangée. La première colonne s'y écrit en grand (une heure, un nom), les colonnes à étiquette (§ 16.15) en haut à droite, la deuxième colonne dessous, les suivantes jointes par « · ». Un clic sur une carte vaut le choix d'une ligne : `Quand on choisit …` s'exécute. Sans objet : « Rien pour l'instant. ». Pour un tableau de bord, un planning du jour ; une liste longue reste un tableau. Forme compacte : `_cartes`.
- `L'écran des compositeurs montre :`, au premier niveau, suivi de ses éléments séparés par des virgules, le dernier suivi d'un point. Un titre différent du nom se donne entre guillemets : `L'écran des compositeurs, « Nos compositeurs », montre :` ; sinon le titre vient du nom (« Compositeurs », « Accueil »).
- Éléments : `la liste des … conservés [dont …] [, par …] [, avec le …, le … et le …]` (recherche du § 16.4) ; `un bouton « … »` ; `le texte « … »` ; une zone de saisie déclarée comme un champ d'entité (`un pays (texte), « Suisse » au départ`, `, facultatif`) ; `côte à côte :` et `l'un sous l'autre :`, qui ouvrent un bloc indenté ; `le groupe « … » :` (§ 22.7) et `en position libre :` (§ 22.9), aussi.
- `, par date puis heure` *(2.66)* : une liste d'écran ou de document trie sur un second champ, croissant, à égalité du premier ; `, par date décroissant puis heure` inverse le premier seulement ; *(2.73)* `, par jour décroissant puis heure décroissant` inverse aussi le second (le plus récent d'abord, dans le jour aussi ; forme compacte `_par jour _décroissant _puis heure _décroissant`). Le second champ est, comme le premier, de texte, de nombre, de date ou vrai ou faux : « Second tri attendu sur un champ de texte, de nombre, de date ou vrai ou faux ». Les absents vont en dernier. Forme compacte : `_par date _puis heure`.
- Colonnes par défaut : les champs simples, dans l'ordre de la déclaration ; un lien montre la clé de l'objet désigné ; fichiers, images et champs « plusieurs » restent hors de la liste.
- Une zone de fichier ou d'image *(1.91)* s'écrit comme le champ qu'elle remplit : `un contrat (fichier)`, `une photo (image), facultative`. On y choisit un fichier ; sa valeur est ce fichier, avec ses octets et son nom, prête à ranger dans un champ `(fichier)` ou `(image)`. Une zone d'image refuse un fichier qui n'est pas une image (« « notes.txt » n'est pas une image (PNG, JPEG, GIF ou WebP). »). Elle n'a pas de valeur de départ écrite.
- Des choix multiples *(1.93)* s'écrivent comme le champ multiple d'une entité (§ 16.13) : `des genres (genre)`, une case par objet conservé de l'entité, désigné par sa clé. La zone se lit avec les tournures du champ multiple : `Pour chaque genre de l'écran`, `le nombre de genres de l'écran`. Elle ne se fait que parmi les objets d'une entité conservée (« Des choix multiples se font parmi les objets d'une entité conservée : « des genres (genre) » ; « couleur » n'en est pas une. »). Pour ranger les choix dans un objet : `Pour chaque genre de l'écran : Les genres de o gagnent genre.` Forme compacte : `_des genres (genre)`.
- **Le texte calculé** *(2.24)* : `le texte` suivi d'une valeur au lieu d'un texte entre guillemets, `le texte "Aujourd'hui, " suivi d'aujourd'hui en toutes lettres, en petites capitales`, `le texte "Séances de " suivi du nom de la personne ouverte`. La valeur se lit comme une condition « actif si » (§ 22.6) : zones de l'écran, variables du programme, base ; elle s'écrit comme `Afficher` l'écrit, et se relit avant chaque attente, après chaque événement, comme une liste. `suivi de` colle sans espace (§ 4.4) : l'espace d'un texte qui finit par une espace s'écrit entre `" "`. L'aperçu de l'atelier montre « … » à sa place. Une valeur qui ne se lit pas : « « le texte » attend une valeur : « le texte « Reçu de » suivi du nom de l'écran ». ». Forme compacte : `_texte_calculé « V : » _suivi _écran.ville`.
- Un écran est un objet : ses zones de saisie sont ses champs, jamais conservés.
- Une zone `(date)` a son calendrier *(19 octobre 2026, sans changement de la langue)* : dans l'atelier et l'application fabriquée, une icône au bout du champ ouvre un mois, semaine du lundi au dimanche ; le jour choisi s'écrit « 19.10.2026 », comme tapé, et `Quand on change …` s'exécute. Dans le navigateur, le champ est `type=date`, son calendrier natif ; la page le montre et le reçoit en « 2026-10-19 », la machine en « 19.10.2026 ». Le champ reste un champ de texte : on peut taper la date ou le vider. Un formulaire déduit (§ 19) a le même calendrier dans l'atelier.

### 22.2 Événements

- `Quand on ouvre l'écran X :`, `Quand on clique sur « B » dans l'écran X :`, `Quand on choisit un c dans l'écran X :`, `Quand on change la zone dans l'écran X :`, `Quand on ferme l'écran X :`, suivis d'un bloc. Ce sont des actions (§ 9).
- *(3.03)* **La minuterie** : `Toutes les 10 secondes dans l'écran de veille :`, `Toutes les secondes …`, `Toutes les minutes …`, `Toutes les 5 minutes …`, suivis d'un bloc. Tant que l'écran est ouvert et attend, son bloc s'exécute à chaque échéance, comme un événement (une transaction ; un échec s'affiche dans l'écran, qui reste ouvert). Les échéances se comptent l'une après l'autre, pas depuis le dernier geste : des clics fréquents ne la retardent pas. Une échéance ne change ni la ligne choisie d'une liste ni une saisie en cours ; elle ne vient pas pendant qu'un autre événement s'exécute, et deux échéances manquées n'en font qu'une. Une minuterie par écran (« L'écran de veille a déjà sa minuterie (ligne 3). ») ; de 1 seconde à 24 heures ; un nombre entier.
  - **Où** : dans l'atelier et l'application fabriquée, l'attente s'arrête à l'échéance. Dans le navigateur (`grym servir`), la page renvoie son formulaire à l'échéance par `grym.js` : une saisie commencée part avec lui, comme pour tout geste ; sans JavaScript, la minuterie ne bat pas. La console n'a pas d'écrans.
  - En forme compacte : `_toutes_les 10 _secondes _dans de_veille`.
- *(2.56)* **Les parties** : des éléments écrits une fois, posés dans plusieurs écrans ou documents.

```
La partie « en-tête du cabinet » montre :
    l'un sous l'autre :
        l'image de la signature du cabinet conservé, large de 220,
        le texte l'adresse professionnelle du cabinet conservé.

Le document de quittance montre :
    côte à côte :
        la partie « en-tête du cabinet »,
        le texte l'adresse du patient de la pièce en cours.
```

  `la partie « … »` s'écrit seule sur sa ligne, à la place d'un élément, avec sa virgule ou son point. Ses éléments se lisent là, dans l'écran qui l'accueille : ses zones sont les siennes, `l'écran` est le sien, et une erreur montre la ligne de la partie. La partie se déclare dans le même fichier, avant ou après ses usages ; une partie inconnue ou qui s'utilise elle-même est refusée. `grym formater` et la forme compacte (`_partie « en-tête du cabinet »`, la déclaration `_partie « … »` … `_fin`) écrivent la partie, jamais son contenu déplié.
- *(2.57)* **Une action peut rendre un objet ou une valeur** : `Rendre la q.` dans son corps. On la reçoit à l'appel : `Faire la quittance du patient et le total et le moyen, qui donne la q.` crée la variable `q`, ou la remplace si elle existe. Appelée en phrase seule, ce qu'elle rend s'oublie ; si elle finit sans rendre, elle donne absent. Un calcul, lui, ne conserve toujours rien : il peut être relu plusieurs fois, dans le texte d'un écran par exemple ; l'action qui crée, conserve et rend est la façon d'écrire une fois une création répétée. `, qui donne` sur une action qui ne rend rien : « « dire » ne rend rien : écris « Rendre … » dans l'action. » Forme compacte : `faire_la_quittance_de(p ; total ; moyen) _qui_donne _la q`.
- *(2.58)* **Une action pour plusieurs écrans** : `Pour remplir le nom avec un texte, dans l'écran d'inscription ou l'écran du patient :`. `l'écran` y désigne celui qui l'appelle. Chaque zone qu'elle lit ou écrit doit exister dans chacun des écrans nommés : « L'écran « a » n'a pas de zone « âge » : l'action y travaille aussi. » Forme compacte : `… _dans_écran d_inscription _ou du_patient`. Une action dans un seul écran est vérifiée de même.
- *(2.55)* Une action peut travailler dans un écran : `Pour remplir la fiche avec un patient, dans l'écran du patient :`. Dans son corps, `l'écran` désigne cet écran, comme dans ses événements ; elle s'appelle depuis l'un d'eux (ou depuis une action du même écran). L'écran doit être déclaré avant l'action. Forme compacte : `_action remplir_la_fiche_avec(_un patient) _dans_écran du_patient`.
- `Quand on choisit un compositeur` nomme la ligne `compositeur` dans son corps. `le compositeur choisi de l'écran` désigne la ligne sélectionnée, ou `absent`. `le pays de l'écran` lit une zone ; `Le pays de l'écran devient … .` la modifie. `de l'écran` hors d'un événement est une erreur.
- Un bouton sans événement, un événement qui cite un bouton ou une zone inexistants, deux listes de la même entité dans un écran : erreurs d'analyse. La fermeture ne se refuse pas.

- **`Faire comme un clic sur « B ».`** *(2.36)* : dans un événement d'un écran, le corps de l'événement « Quand on clique sur « B » » du même écran, déjà déclaré plus haut, s'exécute à cet endroit, dans la même transaction ; un refus plus loin annule tout. Un écran évite ainsi de recopier un événement dans un autre : « Facture ou quittance » fait d'abord ce que fait « Enregistrer ». Ailleurs qu'un événement : « « Faire comme un clic » ne vaut que dans un événement d'écran ». Forme compacte : `_comme_clic « B »`.
- **Dans le navigateur** *(2.36)* : un clic s'envoie par le rang du bouton (`clic=25`) ou par son libellé (`clic=Enregistrer`), unique dans l'écran.
- **Dans l'atelier et une application fabriquée** *(21 octobre 2026)* : un clic arrivé pendant qu'une zone envoie sa valeur (le bouton prend le focus, la zone le perd et part la première) n'est plus perdu : il suit, dès que l'écran attend de nouveau. La touche Entrée dans une zone vaut un clic sur le bouton principal de l'écran. La touche Échap *(2.67)* vaut un clic sur le bouton « Fermer » de l'écran, s'il est visible et actif, question de confirmation comprise ; un écran sans bouton de ce libellé (un accueil et son « Fermer l'application ») n'en fait rien. La croix de la fenêtre *(31 octobre 2026)* pose la même question que ce bouton « Fermer », quand il la poserait : « Annuler » laisse l'écran ouvert et sa saisie intacte ; confirmée, la croix ferme l'écran comme avant. Le navigateur, sans JavaScript, ne l'a pas.

### 22.3 Ouvrir, fermer, transactions

- `Ouvrir l'écran X.` montre l'écran et attend jusqu'à `Fermer l'écran.` ; `Ouvrir la fiche de c.` ouvre l'écran déduit de l'entité de `c`. Dans un événement, l'écran s'ouvre par-dessus ; à sa fermeture, l'événement reprend.
- `Ouvrir` valide d'abord ce qui précède ; chaque événement est ensuite sa propre transaction ; après la fermeture, la suite forme une nouvelle transaction (charte, art. 7).
- Un événement qui échoue n'écrit rien et laisse l'écran ouvert, avec le motif, **même s'il avait déjà demandé `Fermer l'écran.`** *(2.21)* : la règle violée par « Enregistrer, puis fermer » se lit sur l'écran qu'on voulait quitter. Avant le 19 octobre 2026, l'écran se fermait et le motif se perdait (l'écriture, elle, était bien annulée).
- **Les règles dans une fiche déduite** *(2.22)* : « Modifier » et « Nouvelle séance » (sous un tableau) vérifient les règles du § 16.14 avant de valider, comme la fin d'un événement. Refusée, la saisie s'annule tout entière, en base comme en mémoire ; la fiche relue montre le motif (« Le numéro GLN 123 n'a pas treize chiffres. »). Jusqu'à la 2.21, ces deux gestes validaient sans rien vérifier : une valeur qu'une règle refuse y passait. Le motif d'une saisie annulée (« . ») se montre aussi sur la fiche relue, où il se perdait.
- **Les tableaux d'une fiche** *(2.10)* : sous les champs de la fiche déduite, un tableau par lien d'une entité qui peut désigner l'objet (son entité, ou un ancêtre) : un titre au pluriel (« Séances »), la liste des objets qui le désignent, un bouton « Nouvelle séance » (« Nouveau client », « Nouvel achat »). Sans rien écrire, comme le reste de la fiche.
  - Colonnes : les champs de l'entité, sauf le lien lui-même, les champs multiples, les fichiers, images, sons et mots de passe. Tri : par la première date, la plus récente en tête ; sans date, par la clé.
  - Une ligne « Total » suit les objets quand une colonne est un `(nombre)` : la somme exacte de chacune. Un `(nombre entier)` n'est pas additionné : une année, un numéro n'ont pas de somme qui ait un sens.
  - Un double-clic sur une ligne ouvre la fiche de l'objet par-dessus ; à son retour, les tableaux se relisent. La ligne « Total » *(2.12)* se montre en gras, ne se sélectionne pas, ne mène nulle part et reste la dernière quel que soit le tri choisi à l'écran ; l'interface la reconnaît à sa première cellule, qui commence par U+001C (`src/interface.h`). « Nouvelle séance » ouvre le formulaire de l'entité, le lien vers l'objet déjà rempli, puis conserve la séance.
  - Deux liens de la même entité vers l'objet font deux tableaux, nommés par le champ : « Parrainages (parrain) », « Parrainages (filleul) ». Un lien hérité n'en fait qu'un, celui de l'entité qui le déclare.
  - Une entité `, hors des fiches,` (§ 16.1) n'a pas de tableau : des notes confidentielles ne s'affichent pas dans la fiche d'un client qu'on ouvre devant lui. Elles restent dans la fiche de l'objet qui les porte, et dans tout écran qui les cherche.
  - Pas encore : le tableau d'un champ multiple (« les œuvres d'un genre »).
- `grym lancer` refuse un programme qui ouvre des écrans, avant toute exécution : la console n'en montre pas. `grym servir` les montre dans le navigateur (`docs/web.md`, § 3 et § 5).

### 22.4 Mots et forme compacte

- `quand`, `ouvrir` et `fermer` sont des mots de construction (§ 10.7) : ils ne commencent plus le nom d'une action.
- Forme compacte : `docs/ecrans.md`, § 3.7 (`_écran des_compositeurs` … `_fin`, `_quand _clique « Nouveau » _dans des_compositeurs`, `_ouvrir`, `_fermer`, `_écran.pays`).

### 22.5 Apparence *(T3 : implémenté le 26 septembre 2026 ; thème libre, 2.13 : le 18 octobre 2026)*

```
Les écrans ont la couleur verte et le logo « logo.png ».
Les écrans ont la couleur grise.
Les écrans ont le logo « images/logo.png ».
Les écrans ont la couleur « #46433B », le fond « #E8E2D6 », la police « polices/Outfit.ttf » et le logo « logo.svg ».
```

- GrymoiR fixe les polices par défaut, les tailles, les espacements et les formes des écrans (`docs/ecrans.md`, § 5). Le programme règle cinq choses, chacune facultative, au moins une, dans cet ordre : la couleur d'accent, le fond, la police, le logo, la signature. Des virgules entre elles, `et` devant la dernière : « Le dernier réglage se relie par « et » … ». Un autre ordre : « Les réglages s'écrivent dans cet ordre : la couleur, le fond, la police, le logo … ».
- **La couleur** : nommée, `bleue` (par défaut, sans phrase), `verte`, `turquoise`, `violette`, `grise`, accordée (« Accord : « verte » (la couleur). ») ; ou libre *(2.13)*, entre guillemets, `#` et six chiffres hexadécimaux : `« #46433B »`. Mal écrite : « Couleur « 46433B » mal écrite : # et six chiffres hexadécimaux, « #46433B ». » Toute autre : « Couleur attendue : bleue, verte, turquoise, violette, grise, ou une couleur libre entre guillemets, « #46433B ». »
- **Le fond** *(2.13)* : `le fond « #E8E2D6 »`, un fond clair. Avec lui, les écrans restent clairs quel que soit le réglage du système : une image de marque se dessine dans un seul mode. Sans lui, le clair ou le sombre suit le système.
- **Sombres** *(3.85)* : `Les écrans sont sombres.`, une phrase à elle. Les écrans du programme restent sombres, quel que soit le réglage du système : un banc de montage, un pupitre de nuit, tout ce qui se regarde sans que l'écran éblouisse. Elle s'écrit avant ou après `Les écrans ont …`, ou seule ; une fois (« « Les écrans sont sombres. » se dit une seule fois. »), au premier niveau, avant le premier `Ouvrir`. Elle ne va pas avec un fond, qui est clair : « Un fond est clair : il ne va pas avec « Les écrans sont sombres. ». Garde l'un des deux. » Une autre teinte n'existe pas (`Les écrans sont clairs.`) : « Forme attendue : « Les écrans sont sombres. » … » ; sans la phrase, les écrans suivent le système, ou restent clairs avec un fond. La couleur d'accent, nommée ou libre, prend sa valeur du mode sombre. *(3.88)* Une couleur libre ne se mesure alors que sur le fond sombre, le seul que ces écrans montrent : telle quelle si elle y atteint 4,5:1, éclaircie sinon, avec le texte des boutons sombre. Le jaune de Le Clap (`« #E5B12E »`), refusé sur le fond clair, passe ainsi avec la phrase, qu'elle soit écrite avant ou après la couleur ; sans elle, la mesure sur le fond clair se fait une fois tout le programme lu. Dans l'atelier, les applications fabriquées et le navigateur (`grym servir`, le site publié) ; l'onglet Écrans de l'atelier dessine aussi son aperçu en sombre *(atelier 1.46)*. Forme compacte : `_écrans_sombres`.
- *(3.118)* **`Les boutons se déplacent.`** laisse la personne qui se sert du programme ranger les boutons à sa main : changer leur ordre, les passer d'un groupe à l'autre. Dans l'atelier et les applications fabriquées, un bouton « Arranger », sur la ligne du titre de l'écran, annonce le mode et l'ouvre *(atelier 1.115)* ; un clic droit sur un bouton propose aussi « Arranger les boutons… ». En mode « Arranger », on tire un bouton sur un autre (il se place avant lui ; après, lâché sur sa moitié droite) ou dans un groupe ; ni le clic, ni le raccourci, ni la touche d'un bouton ne le jouent. « Version d'origine » remet tout comme le programme l'a écrit ; « Terminer », ou Échap, referme le mode sans fermer l'écran. Le rangement est gardé par écran, sur l'ordinateur de la personne, et repris à chaque ouverture. Le mode refermé, un bouton déplacé fait ce qu'il faisait : l'événement, le raccourci et la touche ne changent pas. Les tuiles et les boutons « à côté du titre » restent en place. Une fois, au premier niveau du programme ; sans la phrase, les boutons restent où le programme les met. En console et dans le navigateur, elle est sans effet. Forme compacte : `_boutons_mobiles`.
- **Les couleurs dérivées** *(2.13)* : d'une couleur libre et d'un fond, GrymoiR calcule les autres jetons du thème (`src/teinte.c`) : surfaces, séparateurs, survol et enfoncé des boutons, teinte douce, texte des boutons (blanc, ou sombre si le blanc ne se lit pas), et, sans fond, une variante éclaircie pour le mode sombre. Le même calcul sert l'analyse, l'atelier et le navigateur.
- **Les contrastes** *(2.13)*, vérifiés dès l'analyse, au seuil du WCAG 2.1 : 4,5:1 pour la couleur sur le fond, le texte des boutons sur la couleur, le texte sur la teinte douce, le texte secondaire sur les surfaces ; 3:1 pour le bord des zones. Sous le seuil, refus, le rapport mesuré arrondi vers le bas : « La couleur « #E93A69 » sur le fond « #F5EFE6 » : contraste de 3,4:1, il faut au moins 4,5:1 (WCAG 2.1). » Une couleur qui ne se lit pas ne sert qu'aux images, jamais à l'accent. Avec `Les écrans sont sombres.`, seule la mesure sur le fond sombre compte *(3.88)*.
- **La signature** *(2.16)* : `et la signature « images/signature.png »`, le dernier réglage : une image (PNG, JPEG, GIF, WebP ou SVG) posée en bandeau en tête de chaque écran, sur 26 pixels de haut, un filet dessous *(2.52 : une image plus carrée qu'un nom écrit monte jusqu'à 125 pixels, pour garder environ 208 pixels de large)*, comme l'en-tête d'un site. Avec elle, le logo ne se pose plus près du titre : il reste l'icône de la fenêtre. `grym servir` la sert à `/signature`. Forme compacte : `_signature « … »`.
- **La police** *(2.13)* : un fichier TrueType ou OpenType (`.ttf`, `.otf`), relatif au dossier du programme, reconnu à son contenu dès l'analyse : « « notes.txt » n'est pas une police (TrueType ou OpenType : .ttf, .otf). » Elle remplace celle du thème pour tout le texte des écrans ; le code de l'atelier garde la sienne. `grym servir` la sert à `/police`.
- Le logo est un chemin écrit tel quel, relatif au dossier du programme. Il doit exister et être une image (PNG, JPEG, GIF, WebP, ou SVG *(2.13)*, reconnu à son texte `<svg`) dès l'analyse, pour que l'aperçu de l'atelier le montre sans exécuter le programme : « Fichier « logo.png » introuvable ou illisible. », « « notes.txt » n'est pas une image (PNG, JPEG, GIF, WebP ou SVG). »
- Forme compacte : `_écrans _couleur _verte _logo « logo.png »`, `_écrans _couleur « #46433B » _fond « #E8E2D6 » _police « … » _logo « … »`, un réglage au moins, dans l'ordre.
- Une seule fois, au premier niveau, avant le premier `Ouvrir` ; sinon, erreur d'analyse. Comme `Les nombres s'affichent …` (§ 4.1), la phrase vaut pour tout le programme.
- Le logo s'affiche à gauche du titre : grand (64 pixels) sur un écran que le programme ouvre lui-même, sans écran dessous ; petit (24 pixels) sur un écran ouvert par-dessus. Il sert aussi d'icône à la fenêtre.
- Sans écran (`grym lancer`, ou un programme qui n'en ouvre aucun), la phrase est sans effet : un programme qui ne fait qu'afficher tourne normalement. `grym servir` applique la couleur et le logo à ses écrans.
- Aide à la saisie (§ 8) : en début de phrase, `Les écrans ont` et `Les nombres s'affichent` sont proposés ; puis `la couleur`, `le fond`, `la police` ou `le logo` (les réglages qui restent possibles, dans l'ordre), puis `et le fond`, `et la police`, `et le logo`, les cinq couleurs, `et le logo`, un texte. Après `Les nombres s'affichent` : `à la suisse`, `à la française`, `sans séparateur`.
- La taille du titre d'un écran *(1.94 ; 2.17 : en grand, 40 px en gras, en petit, 15 px, mesurés sur le titre du thème et non plus sur la police de l'application, qui donnait 22 px)* : `L'écran de recherche, « Recherche » en grand, montre :`, ou sans titre donné, `L'écran de recherche, en petit, montre :`. `en petit` et `en grand` viennent du thème et valent pour tous les écrans ; sans eux, la taille du thème. Forme compacte : `_écran de_recherche « Recherche » _en_grand`.

- **Calculés** *(2.33)* : `le logo (…)` et `la signature (…)` prennent une expression entre parenthèses, lue à l'exécution, à cette phrase : une image (un champ `(image)` d'une entité, par exemple) ou rien (absente, pas de logo). `Les écrans ont la couleur « #46433B », le logo (le logo du cabinet conservé) et la signature (la signature du cabinet conservé).` La phrase se place alors après ce qui crée l'objet, toujours avant le premier `Ouvrir` ; un changement de l'image se voit au lancement suivant. L'aperçu de l'atelier, qui n'exécute rien, ne montre pas une image calculée. Forme compacte : `_logo ((_le cabinet _conservé).logo)`.
- **Le titre calculé** *(2.33)* : à la place du titre entre guillemets, une expression entre parenthèses, relue avant chaque attente comme le texte calculé (§ 22.1) : `L'écran d'accueil, (\"Bonjour \" suivi du prénom du cabinet conservé) en grand, montre :`. Il donne aussi son titre à la fenêtre. Forme compacte : `_écran d'accueil _titre (…) _en_grand`.

### 22.6 États des éléments *(implémenté le 14 octobre 2026)*

```
L'écran de saisie montre :
    un nom (texte), facultatif,
    une remarque (texte), facultative, sur plusieurs lignes,
    un total (nombre), 0 au départ, en lecture seule,
    le texte « Nom manquant », visible si le nom de l'écran est absent,
    un bouton « Valider », actif si le nom de l'écran est présent,
    un bouton « Fermer ».
```

- `sur plusieurs lignes` : une zone `(texte)` seulement ; Entrée y va à la ligne, et la zone se valide quand on la quitte (`Quand on change …`). Sur un autre type : « Seule une zone (texte) s'écrit sur plusieurs lignes. »
- `en lecture seule` : la zone se montre, se sélectionne, ne se modifie que par le programme (`Le total de l'écran devient 3.`). Un changement venu de l'interface est ignoré par la machine, et `Quand on change` ne se déclenche pas.
- `à côté du titre` *(2.17)* : un bouton sur la ligne du titre, à droite, comme l'action d'une page (« Nouvelle séance »). Pas une tuile : « Une tuile ne se met pas à côté du titre. ». Forme compacte : `_côté_titre`.
- `en tuile` *(2.15)* : un bouton en grand, comme un accueil d'application : son titre en tête, `avec la description « … »` dessous, `avec l'image « coeur.png »` en haut à droite (PNG, JPEG, GIF, WebP ou SVG, vérifiée dès l'analyse). Des tuiles qui se suivent forment une grille de quatre colonnes ; un autre élément l'arrête. Une description ou une image hors d'une tuile : « Une description ou une image va sur une tuile : … ». Une tuile principale prend la couleur d'accent. Ordre canonique : `principal`, `en tuile`, la description, l'image, puis `actif si`, `visible si`. Forme compacte : `_tuile`, `_description « … »`, `_image « … »`.
- `à confirmer par « Supprimer ce patient ? »` *(2.65)* : un bouton qui demande avant d'agir. Le clic ouvre une fenêtre avec la question, **Annuler** (le choix par défaut : Entrée annule) et un bouton au libellé du bouton ; l'événement ne part que si l'on confirme. Suivi de `en tapant « effacer »`, pour ce qui ne revient pas : la fenêtre dit que rien ne se rattrapera et le bouton reste inactif tant que le mot n'est pas tapé (espaces autour et majuscules tolérés). Dans le navigateur, sans JavaScript, la question s'affiche en haut de l'écran et le serveur vérifie la confirmation et le mot. Une confirmation par bouton : « La confirmation est déjà donnée. ». Ordre canonique : après l'image, avant `actif si`. Forme compacte : `_confirmer « … »`, `_en_tapant « … »`.
- `à confirmer par « Fermer sans enregistrer ? » si l'écran est modifié` *(2.67)* : la question ne se pose qu'après une saisie que rien n'a encore écrite dans la base. L'écran est modifié dès qu'une zone reçoit une valeur de l'utilisateur (une valeur que le programme y écrit ne compte pas) ; il ne l'est plus quand un de ses événements a écrit dans la base, à la validation de sa transaction (« Enregistrer »). Un événement qui n'écrit rien (« Voir le patient », un calcul) laisse la marque. Sans saisie en attente, le clic part sans question. L'interface reçoit la marque avec les états des éléments (`ETAT_MODIFIE`, bit 4, `src/interface.h`) et compte aussi une zone tapée qu'elle n'a pas encore envoyée ; dans le navigateur, une saisie qui arrive avec le clic pose la question. Se combine avec `en tapant « … »`, qu'elle suit. Forme compacte : `_si_modifié`.
- `au clavier « N »` *(2.68)* : le raccourci d'un bouton, Cmd+N sous macOS, Ctrl+N sous Windows et Linux, qui fait le même clic que la souris, question de confirmation comprise. Il ne part que si l'écran est dessus et le bouton visible et actif ; la zone quittée envoie sa saisie avant, comme sous la souris. Une lettre ou un chiffre, écrit en majuscule par `grym formater` ; A, C, H, J, M, Q, V, W, X et Z restent au système et à l'édition (« « C » sert déjà au système ou à l'édition… ») ; deux boutons d'un même écran n'ont pas le même (« « au clavier « N » » est déjà le raccourci de « … » dans cet écran. »). Une infobulle le montre. Dans le navigateur, c'est la touche d'accès du bouton (`accesskey`), que chaque navigateur combine à sa façon (Ctrl+Option+N dans Safari et Chrome sous macOS, Alt+N sous Windows) : Cmd+N y reste au navigateur. Forme compacte : `_clavier « N »`. *(3.94)* **Une touche seule** : `au clavier « Suppr »`, `« , »`, `« ; »` ou `« . »` se presse sans Ctrl ni Cmd, comme les raccourcis de Le Clap (Suppr enlève, la virgule et le point-virgule mènent aux repères). Elle ne part que si l'on n'écrit pas dans une zone : dans une zone, la touche s'y écrit. Suppr répond aussi au retour arrière, la touche « delete » d'un Mac. La touche se reconnaît à ce qu'elle écrit, pas à sa place : le point-virgule de Maj+virgule (clavier suisse) vaut celui d'un clavier américain. `« suppr »` s'écrit `« Suppr »`. Une autre touche : « Une lettre ou un chiffre attendu : « , au clavier « N » » (Cmd+N sous macOS, Ctrl+N ailleurs), ou une touche seule : « Suppr », « , », « ; » ou « . ». » Dans le navigateur, une touche seule n'a pas de touche d'accès. Décision du 3 décembre 2026 (« touche nommée = touche seule »).
- `qui choisit des fichiers pour le dépôt de fichiers` *(3.112)* : le clic ouvre **le sélecteur de fichiers du système**, où l'on en prend un ou plusieurs ; leurs chemins s'ajoutent à la zone nommée, un par ligne, puis l'événement du bouton se joue (`Quand on clique sur « Importer des vidéos »…` lit la zone par `les lignes de`). La fenêtre refermée sans rien choisir, rien ne se passe. La zone est une zone `(texte)`, `sur plusieurs lignes`, du même écran, celle qui reçoit déjà les fichiers glissés : « « qui choisit des fichiers pour le panier » : l'écran n'a pas de zone « panier ». », « … : il y faut une zone (texte) sur plusieurs lignes, qui reçoit un chemin par ligne : « un dépôt de fichiers (texte), facultatif, sur plusieurs lignes ». ». Une seule fois, et pas avec `qui ferme l'écran` ; mal écrite : « Forme attendue : « , qui choisit des fichiers pour le dépôt de fichiers » (une zone (texte) sur plusieurs lignes de l'écran). ». Dans le navigateur, le bouton clique sans sélecteur. Un scénario (§ 24) clique sans sélecteur non plus : il remplit la zone lui-même. Forme compacte : `_choisit « le dépôt de fichiers »`. Ajouté le 5 décembre 2026 (« il faut un bouton importer une vidéo ») ; la forme de la phrase est mon choix, la question étant restée sans réponse.
- `à la touche « S »` *(3.103)* : **une lettre ou un chiffre pressé seul**, sans Ctrl ni Cmd, clique le bouton, comme les raccourcis de Le Clap (S coupe, T écrit un titre, M coupe le son du plan, B pose un repère). En minuscule comme en majuscule ; `grym formater` écrit la majuscule. Comme une touche seule de `au clavier`, elle ne part que si l'on n'écrit pas dans une zone, l'écran dessus, le bouton visible et actif. Aucune lettre n'est réservée : le système ne prend les siennes qu'avec Ctrl ou Cmd. Un bouton peut porter les deux, `au clavier` d'abord dans la forme canonique : `un bouton « Couper », au clavier « K », à la touche « S »` ; l'infobulle dit les deux. Deux boutons d'un écran n'ont pas la même (« « à la touche « S » » est déjà la touche de « … » dans cet écran. »). Les touches nommées gardent leur seule écriture : « « Suppr » s'écrit « au clavier « Suppr » » : c'est déjà une touche seule. » ; autre chose : « Une lettre ou un chiffre attendu : « , à la touche « S » » (S pressé seul, sans Ctrl ni Cmd). ». Dans le navigateur, sans effet. Forme compacte : `_touche « S »`. Décision du 4 décembre 2026 (« à la touche », plutôt que « au clavier « S » seul »).
- `principal` *(2.14)* : un bouton, celui de l'action attendue (« Nouvelle séance », « Enregistrer ») : il prend la couleur d'accent, le texte des boutons dessus (§ 22.5). Un par écran suffit ; GrymoiR n'en impose pas le nombre. Ailleurs : « Seul un bouton est principal : … » ; « principale » : « Accord : « principal » (le bouton). ». Il s'écrit le premier de ses états : `un bouton « Enregistrer », principal, actif si …`. Forme compacte : `_principal`.
- `actif si …` : un bouton ou une zone ; faux, l'élément est grisé et un geste dessus ne compte pas. L'adjectif s'accorde avec la zone : `une remarque …, active si …` (« Accord : « active si ». »). Un texte fixe ne se clique pas : « visible si » seulement.
- `visible si …` : un bouton, un texte fixe ou une zone ; faux, l'élément disparaît, libellé compris. Une liste reste toujours visible, pour l'instant.
- La condition est une valeur vraie ou fausse (§ 5.3) : « « visible si » attend une condition : … ». Elle se lit à la fin de la déclaration et peut donc citer toute zone ou liste de l'écran, même écrite plus bas, par `de l'écran`. La machine la relit avant chaque attente, après la relecture des listes : après l'ouverture, après chaque événement, après chaque zone validée.
- Une zone vide est absente pour ce qui décrit l'écran : une condition, le `dont` d'une liste. `actif si le nom de l'écran est présent` vaut faux tant que rien n'est tapé, que la zone soit obligatoire ou non. L'obligation se vérifie quand on agit : un événement qui lit une zone obligatoire vide s'arrête, sans rien écrire, et l'écran montre « Remplis « Nom » : cette zone est obligatoire. ». C'est la pratique des formulaires HTML (`required`, vérifié à l'envoi) et d'Access (`Required`, vérifié à l'enregistrement).
- *(2.12)* Un événement qui teste lui-même la présence d'une zone (`Si le soin de l'écran est présent, …`, `est absent`) s'en charge : elle n'est pas exigée en tête de l'événement, et le test la lit vide sans s'arrêter. La lire vide ailleurs, sans test, arrête toujours l'événement avec « Remplis … ». Ainsi le prix d'une séance se propose dès que le client et le soin sont choisis, dans l'ordre qu'on veut, sans que ces zones perdent leur astérisque.
- Une case à cocher obligatoire sans valeur de départ vaut faux à l'ouverture : elle montre « non », elle vaut non. Les interfaces marquent d'un astérisque les autres zones obligatoires.
- Une condition qui échoue autrement à l'exécution arrête le programme, comme le `dont` d'une liste (§ 22.1).
- Ordre canonique (l'imprimeur le rétablit) : valeur de départ, `facultatif`, `sur plusieurs lignes`, `en lecture seule`, `actif si`, `visible si`. Chaque état une fois : « « actif si » est déjà dit pour cet élément. »
- Forme compacte : `_plusieurs_lignes`, `_lecture_seule`, `_actif_si …`, `_visible_si …` ; la condition va jusqu'au mot suivant de cette liste ou à la fin de la ligne.
- Aucun mot réservé : `sur`, `lignes`, `lecture`, `seule`, `actif`, `visible` ne comptent qu'ainsi placés, après la virgule d'un élément.
- `, en interrupteur` *(1.92)* : une zone `(vrai ou faux)` se montre en interrupteur plutôt qu'en case à cocher, `un actif (vrai ou faux), en interrupteur`. La valeur et les événements sont ceux d'une case ; seule la présentation change. Une autre zone le refuse : « Seule une zone (vrai ou faux) se montre en interrupteur. » Forme compacte : `_interrupteur`.
- `, avec l'indication « … »` *(1.95)* : une phrase sous le libellé d'une zone, qui dit quoi y écrire, `un code postal (texte), avec l'indication « 4 chiffres, sans espace »`. Toute zone la prend, cases à cocher, interrupteurs et choix multiples compris ; une seule par zone (« L'indication est déjà donnée. »). Forme compacte : `_indication « … »`.
- `, avec recherche` *(1.96)* : une zone qui désigne un objet conservé devient un champ où l'on tape, avec les objets qui contiennent la saisie pour propositions, `un membre (membre), avec recherche`. Au-delà de vingt objets, elle le devient d'elle-même, sans qu'on l'écrive ; vingt est un choix du projet, pas une norme. Une saisie qui ne désigne aucun objet est refusée. Une autre zone le refuse : « Seule une zone qui désigne un objet conservé se cherche ». *(2.40)* Les propositions ne tiennent compte ni des majuscules ni des accents, comme `contient` : « helene » propose « Hélène Rochat », et le choix remet le nom tel qu'il est écrit. Forme compacte : `_recherche`.
- **Des choix filtrés** *(2.48)* : `un patient (patient dont l'archivage est absent), avec recherche` ne propose que les objets qui remplissent la condition, écrite comme celle d'une recherche (§ 16.4). Elle s'évalue à l'ouverture de l'écran ; une saisie tapée garde le droit de désigner un autre objet, et l'événement qui la reçoit décide. Seule une zone qui désigne une entité conservée se filtre. Forme compacte : `(patient _dont archivage _absent)`.
- Les bornes d'une zone *(1.97)*, comme les intervalles des boucles (§ 9) : `, de 1 à 99`, `, au moins 16`, `, au plus 50` pour un nombre ; les mêmes suivies de `caractères` pour un texte, et `, de 4 caractères` pour une longueur exacte. Bornes comprises. Une saisie hors bornes est refusée avec la règle (« « Quantité » va de 1 à 99. », « « Code » a 4 caractères. »). Une zone d'un autre type n'en a pas. Forme compacte : `_min 1 _max 99`.
- `, en curseur` *(3.141)* : une zone de nombre bornée des deux côtés se montre en curseur, `une lumière (nombre), de −0,6 à 0,6, en curseur, par 0,01`. Les bornes viennent avant lui (« Un curseur va d'une borne à l'autre, dites avant lui : « , de 0 à 1, en curseur ». ») ; une autre zone le refuse (« Seule une zone de nombre se montre en curseur. »). `, par 0,05`, juste après, donne le pas : plus grand que 0, au plus l'écart des bornes ; sans lui, l'interface en choisit un (1 pour un nombre entier, un centième de l'écart sinon). La valeur et les événements sont ceux de la zone : dans l'atelier et les applications fabriquées, le curseur est suivi d'un champ étroit qui reste la zone, où l'on peut taper ; lâché (ou bougé au clavier), le curseur valide le champ, une fois par geste. Dans le navigateur, un curseur (`type=range`, sans nom) suit le champ par `grym.js` ; sans JavaScript, le champ seul. Forme compacte : `_curseur _pas 0,05`. Décision du 6 décembre 2026, pour les réglages de L'HyperClap.
- `, large de 12 caractères` *(2.34)* : une zone de texte (dans l'atelier, aussi une liste de choix ou d'objets) à la largeur de N caractères moyens de la police, hors d'un bloc en position libre (où `large de N` compte des pixels) ; de 1 à 200. Le mot de passe d'une connexion, un code postal : `un code (texte), masqué, large de 12 caractères`. Dans le navigateur, `size` et une largeur en `ch`. Forme compacte : `_largeur_caractères 12`.
- `, avec le choix d'un dossier` *(2.32)* : une zone (texte) au bout de laquelle une icône ouvre le sélecteur de dossiers du système ; le chemin choisi la remplit, et la zone change comme après une frappe. Dans le navigateur, il se tape. `un dossier de sauvegarde (texte), facultatif, avec le choix d'un dossier`. Autre zone : « Seule une zone (texte) se remplit par le choix d'un dossier. ». Forme compacte : `_choix_dossier`.
- `, masqué` *(1.98)*, accordé (`masquée`) : une zone de texte sur une ligne dont la frappe est cachée, un mot de passe, `un code d'accès (texte), masqué`. La valeur ne s'affiche jamais, même au retour de l'écran ; un champ masqué laissé vide ne change pas la zone. Ce n'est qu'une affaire d'affichage : conservée, la valeur l'est en clair, GrymoiR ne chiffre pas encore les mots de passe. Forme compacte : `_masqué`.
- `, avec l'unité « … »` *(2.0)*, et `devant` pour la placer avant le champ : `une remise (nombre), avec l'unité « % »`, `un montant (nombre), avec l'unité « CHF » devant`. Elle s'affiche près du champ et n'entre pas dans la valeur ; tapée avec elle (« 12 CHF »), elle est ôtée. Une zone de nombre ou de texte seulement. Forme compacte : `_unité « CHF » _devant`.
- Les zones en faute *(2.1)* : un événement vérifie d'emblée toutes les zones obligatoires qu'il lit, et s'arrête s'il en trouve de vides, en les signalant toutes à la fois (« Remplis les zones obligatoires : « Nom » et « Ville ». »). Un événement qui n'en lit aucune, comme « Fermer », n'est jamais bloqué. L'écran montre un résumé en haut (« Il y a 2 problèmes : », chaque faute un lien vers sa zone dans le navigateur) et, sous le libellé de chaque zone en faute, son propre message ; une saisie refusée à son changement (bornes, forme d'un courriel) s'y montre de même. Les messages tiennent jusqu'au geste suivant.

### 22.7 Groupes et valeurs permises *(implémenté le 14 octobre 2026)*

```
L'écran de saisie montre :
    le groupe « Statut » :
        un état (« actif », « suspendu » ou « retiré »), « actif » au départ,
        une remarque (texte), facultative,
    un bouton « OK ».
```

- `, en couleur inversée` *(2.18)*, après le titre (et la place, s'il y en a une) : `le groupe « Prix proposé », en couleur inversée :`. Le panneau prend la couleur d'accent, son titre et ses textes celle du texte des boutons ; ses zones perdent leur cadre pour un trait dessous, en grands caractères. Pour la valeur que l'écran met en avant, comme un prix. Accord : « Accord : « inversée » (la couleur). ». Forme compacte : `_groupe « Prix » _inversé`.
- `le groupe « Adresse » :` ouvre un bloc, comme `l'un sous l'autre :` (§ 22.1), que l'interface encadre et titre. Le titre est obligatoire : « Un groupe porte un titre : « le groupe « Adresse » : ». ». Un groupe contient au moins un élément, plus indenté ; les groupes s'emboîtent avec les autres blocs.
- Une zone accepte des valeurs permises, comme un champ d'entité (§ 16.15) : `un état (« actif », « suspendu » ou « retiré »)`. La zone est de type texte ; la valeur de départ en est une (« « c » n'est pas une valeur permise de « état » : « a » ou « b ». ») ; `L'état de l'écran devient « z ».` est refusé dès l'analyse, et un choix hors liste venu de l'interface est refusé à l'exécution, l'écran restant ouvert avec le message. Une zone à valeurs permises ne s'écrit pas `sur plusieurs lignes`.
- De deux à quatre valeurs, l'interface montre des boutons radio, tous visibles ; une zone facultative en reçoit un de plus, « — », pour l'absence. Au-delà de quatre, un menu. Le choix est celui de l'interface, sans phrase : on décrit ce que la zone accepte, pas son dessin (§ 3.3 de `docs/ecrans.md`).
- Forme compacte : `_groupe « Adresse »` … `_fin` ; `_un état (« actif » ; « suspendu » ; « retiré »)`.

### 22.8 Images *(implémenté le 14 octobre 2026)*

```
L'écran d'accueil montre :
    l'image « plan.png »,
    l'image « images/alerte.png », visible si le retard de l'écran est présent,
    un bouton « Fermer ».
```

- `l'image « … »` montre un fichier image (PNG, JPEG, GIF ou WebP), à sa taille, réduite s'il le faut pour tenir dans 480 × 320 pixels (la largeur de la page dans le navigateur). Le chemin est relatif au dossier du programme, comme le logo (§ 22.5).
- Le fichier existe et c'est une image dès l'analyse, pour que l'aperçu de l'atelier le montre : « Fichier « rien.png » introuvable ou illisible. », « « notes.txt » n'est pas une image (PNG, JPEG, GIF ou WebP). ». Il est relu à chaque ouverture de l'écran ; disparu depuis, l'écran ne s'ouvre pas, avec le même message.
- `visible si …` s'y applique (§ 22.6) ; une image ne se clique pas : « Une image ne se clique pas : « visible si » seulement. ».
- Dans le navigateur, l'image est servie à part (`/ecran-image/…`), la politique de sécurité de la page n'admettant que ses propres adresses.
- Forme compacte : `_image « plan.png »`.
- **Image calculée** *(implémenté le 14 octobre 2026)* : `l'image de …` montre une valeur au lieu d'un fichier écrit, le plus souvent le champ image de la ligne choisie d'une liste :

  ```
  L'écran des compositeurs montre :
      la liste des compositeurs conservés, par nom,
      l'image du portrait du compositeur choisi de l'écran, visible si le compositeur choisi de l'écran est présent,
      un bouton « Fermer ».
  ```

  - `de` se contracte comme ailleurs (§ 5.2) : `l'image du portrait …`, `l'image de la photo …`, `l'image d'une …` ; « de le » est refusé.
  - La valeur se lit à la fin de la déclaration, comme une condition (§ 22.6) : elle peut citer toute zone ou liste de l'écran, même écrite plus bas. La machine la relit avant chaque attente : choisir une autre ligne change l'image.
  - Absente (aucune ligne choisie, champ vide), l'image ne montre rien, et sa place reste. Dans cette valeur seulement, le champ d'un objet absent vaut absent au lieu d'arrêter le programme : `le portrait du compositeur choisi de l'écran` ne demande pas `est présent`, puisque l'écran s'ouvre sans ligne choisie. C'est la règle du § 22.6 pour ce qui décrit l'écran (une zone vide y est absente), étendue à l'image. Une valeur dont le type se connaît à l'analyse et n'est pas une image est refusée : « « l'image de » attend une image : « l'image de la photo du compositeur choisi de l'écran ». ». Sinon, une valeur qui n'est pas une image (PNG, JPEG, GIF ou WebP) arrête le programme à l'exécution, avec le même message.
  - Dans le navigateur, l'adresse de l'image porte un numéro de version, qui change avec ses octets : le navigateur ne montre pas l'ancienne.
  - Forme compacte : `_image_de écran.compositeur_choisi.portrait`.

### 22.9 Position libre *(implémenté le 14 octobre 2026)*

```
L'écran de saisie montre :
    en position libre :
        le texte « Nom », à 16 de la gauche et 22 du haut,
        un nom (texte), à 96 de la gauche et 16 du haut, large de 240,
        l'image « plan.png », à 360 de la gauche et 16 du haut, large de 120, haute de 80,
        un bouton « Valider », à 96 de la gauche et 72 du haut,
    un bouton « Fermer ».
```

- `en position libre :` ouvre un bloc, comme `côte à côte :` (§ 22.1), dans lequel chaque élément se place au pixel. Il se met où se met un bloc, et s'emboîte dans les autres ; il contient au moins un élément.
- Un bloc s'y place comme un élément *(1.81)* : sa place et sa taille s'écrivent entre son nom et ses deux-points, `le groupe « Adresse », à 16 de la gauche et 8 du haut, large de 320 :`, `côte à côte, à 0 de la gauche et 200 du haut :`, `en position libre, à 360 de la gauche et 0 du haut :`. À l'intérieur, le bloc garde sa règle : un groupe ou `l'un sous l'autre` empile ses éléments, `côte à côte` les range en ligne, un bloc libre les place au pixel, relativement à lui. Un groupe qui contient `en position libre :` place donc ses zones au pixel dans son cadre.
- Chaque élément du bloc dit sa place : `, à 96 de la gauche et 16 du haut`, en pixels depuis le coin en haut à gauche du bloc. Obligatoire dans le bloc (« Un élément en position libre dit sa place : « , à 16 de la gauche et 8 du haut ». »), refusée ailleurs (« « à … de la gauche » ne vaut que dans un bloc « en position libre : ». »).
- La taille est facultative : `, large de 240`, `, haut de 80`. L'adjectif s'accorde avec l'élément : `haute` pour une image, une liste ou une zone féminine (« Accord : « haute de ». »). Sans taille, l'élément a sa taille naturelle, celle qu'il aurait hors du bloc. Refusée hors d'un bloc en position libre.
- Des nombres entiers : de 0 à 4000 pour la place, de 8 à 4000 pour la taille (« La place va de 0 à 4000 pixels. », « La taille va de 8 à 4000 pixels. »). Le pixel est celui des interfaces, le même sur un écran ordinaire et sur un écran à haute densité.
- Le bloc mesure ce que ses éléments occupent ; les éléments peuvent se chevaucher, et le dernier écrit passe dessus. Des boutons qui se suivent ne se rangent plus en ligne : chacun est à sa place.
- L'ordre écrit reste l'ordre de lecture : celui de la touche Tab et des lecteurs d'écran. L'atelier écrit les éléments du bloc de haut en bas, puis de gauche à droite.
- Dans le navigateur, une fenêtre plus étroite que le bloc empile ses éléments dans l'ordre écrit : c'est le seul écart avec les places écrites, pour qu'un téléphone reste utilisable (`docs/web.md`).
- Ordre canonique (l'imprimeur le rétablit) : valeur de départ, `facultatif`, `sur plusieurs lignes`, `en lecture seule`, la place, `large de`, `haut de`, `actif si`, `visible si`. Une liste met sa place après `, par …` et `, avec …`. Un bloc la met avant ses deux-points.
- Une zone `sur plusieurs lignes` dont la hauteur est dite la prend entière : elle n'est plus limitée à huit lignes.
- Forme compacte : `_position_libre` … `_fin` ; `_place 96 16`, `_largeur 240`, `_hauteur 80` (l'accord se fait en forme littéraire) ; un bloc placé : `_groupe « Adresse » _place 16 8 _largeur 320`.
- Aucun mot réservé : `à`, `gauche`, `haut`, `large` ne comptent qu'ainsi placés, après la virgule d'un élément.
- Ce paragraphe révise `docs/ecrans.md`, § 3.3 (« jamais des pixels ») : la disposition décrite reste la règle hors du bloc.

### 22.10 Onglets *(implémenté le 14 octobre 2026)*

```
L'écran du membre montre :
    les onglets :
        l'onglet « Identité » :
            un nom (texte),
            un prénom (texte),
        l'onglet « Cotisations » :
            la liste des cotisations conservées,
    un bouton « Fermer ».
```

- `les onglets :` ouvre un bloc qui ne contient que des onglets, au moins un : « Dans « les onglets : », seulement des « l'onglet « … » : ». ». Un `l'onglet « … » :` ne se met que là : « « l'onglet » se met dans « les onglets : ». ». Un onglet porte un titre, non vide.
- Un onglet empile ses éléments, comme un groupe (§ 22.7) ; il peut contenir tout bloc, `en position libre :` compris (§ 22.9).
- `les onglets` est un bloc comme les autres : dans un bloc libre, il dit sa place et sa taille avant ses deux-points (`les onglets, à 16 de la gauche et 8 du haut, large de 480 :`). Un onglet, lui, n'a pas de place : il occupe le cadre de ses onglets.
- Le premier onglet est montré à l'ouverture. Choisir un onglet ne déclenche aucun événement ; l'écran retient le choix tant qu'il reste ouvert. Tous les éléments de tous les onglets existent : une zone d'un onglet caché garde sa valeur, et un événement la lit.
- Forme compacte : `_onglets` … `_fin` ; `_onglet « Identité »` … `_fin`.

### 22.11 Graphiques *(implémenté le 15 octobre 2026)*

```
L'écran de bord montre :
    le graphique des tâches conservées, par état,
    le graphique des tâches conservées dont le projet est le projet choisi de l'écran, par responsable, en secteurs,
    le graphique des cotisations conservées, par catégorie du membre, avec la somme du montant.
```

- Un graphique est une liste regroupée : même entête (`le graphique des … conservés`), même `dont` (§ 22.1), et des chemins de champs comme les colonnes d'une liste.
- `par …` est obligatoire (« Un graphique dit son regroupement : « le graphique des tâches conservées, par état ». ») : une barre, ou un secteur, par valeur du chemin. Les groupes suivent l'ordre des objets dans la base, celui de leur création ; un chemin vide forme le groupe « — ». La clé s'écrit sans article, comme on dit « par état ».
- Par défaut, on compte les objets de chaque groupe ; `avec la somme de …` additionne un champ nombre (`du` et `de la` se contractent comme ailleurs, § 5.2). Un champ additionné qui n'est pas un nombre arrête le programme.
- En barres par défaut ; `en secteurs` dessine un disque et sa légende. `en barres` s'écrit aussi, et l'imprimeur l'omet.
- Il se recalcule à chaque tour, comme une liste. Il ne se choisit pas : ni « Quand on choisit », ni « … choisi de l'écran ».
- Il se place, s'agrandit, se met dans un onglet comme tout élément (§ 22.9, § 22.10).
- Forme compacte : `_graphique tâche _conservé [_dont …] _par état [_somme montant] [_secteurs]`.
- Ordre canonique : `dont`, `par`, `avec la somme de`, `en secteurs`, puis la place.
- Par période *(2.4)* : `, par mois de l'échéance`, `par semaine de …` (semaine ISO 8601, celle de son jeudi), `par année de …`. Les barres suivent l'ordre du calendrier, pas celui de la base, et se lisent « octobre 2026 », « semaine 42, 2026 », « 2026 » ; les dates absentes viennent à la fin. Forme compacte : `_par _mois échéance`.

### 22.12 Menus *(implémenté le 15 octobre 2026)*

```
L'écran d'accueil montre :
    le menu « Membres » :
        un bouton « Nouveau membre »,
        un bouton « Liste des membres »,
    le menu « Comptes » :
        un bouton « Noter une écriture »,
    la liste des membres conservés, par nom.
```

- Un menu appartient à son écran, comme tout élément. Il s'écrit au premier niveau de l'écran (« Un menu s'écrit au premier niveau de l'écran, pas dans un bloc. ») et ne contient que des boutons (« Un menu ne contient que des boutons. »), au moins un.
- Un élément de menu est un bouton : il a son événement (`Quand on clique sur « Nouveau membre » dans l'écran d'accueil :`), un libellé unique dans l'écran, `actif si` et `visible si`.
- Où qu'il soit écrit, le menu se dessine en tête de l'écran : une barre de menus dans l'application, une barre de navigation dans le navigateur, sous le titre de l'écran, où chaque menu s'ouvre sans script.
- Un menu fait partie du cadre de l'écran : il ne se place pas au pixel et ne s'agrandit pas (§ 22.9) ; ses boutons non plus.
- Forme compacte : `_menu « Membres »` … `_fin`.

### 22.13 Courriel, téléphone, adresse web *(implémenté le 16 octobre 2026)*

`(courriel)`, `(téléphone)` et `(adresse web)` sont des types, partout où l'on écrit un type : un champ d'entité, une zone d'écran.

```
Un contact, conservé, a :
    un courriel (courriel), unique,
    un portable (téléphone), facultatif,
    un site (adresse web), facultatif.
```

- La valeur est un texte : elle se range, se compare, se cherche (`dont le courriel contient « tilleul »`) et s'affiche comme un texte, et un texte s'y affecte. Un courriel unique peut servir de clé.
- Sa forme se vérifie quand elle entre dans un champ ou une zone, simplement, pour attraper les fautes de frappe : un courriel a un seul `@`, quelque chose avant, un point après, pas d'espace (« « anne@ » n'est pas un courriel (nom@domaine.ch). ») ; un téléphone, des chiffres (au moins 6), des espaces, `+`, `(`, `)`, `-`, `.`, `/` ; une adresse web commence par `http://` ou `https://`. La norme des courriels (RFC 5322) admet bien plus : le projet ne prétend pas la suivre.
- Dans une zone, l'interface propose le clavier qui convient.
- Dans une fiche *(2.8)*, affichée ou déduite, un courriel est un lien d'écriture (`mailto:`, le logiciel de courriel du système), une adresse web un lien qui s'ouvre dans le navigateur, seulement si elle commence par `http://` ou `https://`. Un téléphone reste un texte. Dans une liste, ni l'un ni l'autre : un clic sur la ligne la choisit.
- Forme compacte : `(courriel)`, `(téléphone)`, `(adresse_web)`.

### 22.14 Mots de passe *(implémenté le 16 octobre 2026)*

`(mot de passe)` est un type, pour un champ d'entité comme pour une zone d'écran.

```
Un membre, conservé, a :
    un nom (texte), unique,
    un code (mot de passe).

Quand on clique sur « Entrer » dans l'écran de connexion :
    Pour chaque membre conservé dont le nom est le nom de l'écran :
        Si le code de l'écran correspond au code du membre, ouvrir l'écran d'accueil.
```

- **Il s'écrit comme un texte** (`Le code de m vaut le code de l'écran.`) et se range en **empreinte**, jamais en clair : PBKDF2-HMAC-SHA256, 600 000 itérations, un sel aléatoire de 16 octets, selon la recommandation de l'OWASP (*Password Storage Cheat Sheet*), qui place Argon2id en tête et admet PBKDF2. L'empreinte s'écrit `pbkdf2-sha256$600000$sel$clé`, l'algorithme en tête, pour en changer un jour sans perdre les anciennes. Une empreinte prend environ 0,7 seconde : c'est voulu, c'est ce qui ralentit un attaquant.
- **Il ne se lit pas** : « « code » est un mot de passe : il ne se lit pas, il se vérifie ». La fiche et les listes le montrent « •••••• » ; la saisie d'une fiche ne le propose pas en valeur actuelle.
- **Sa présence se teste** *(2.31)* : `Si le code du membre est présent` ne lit pas le mot de passe, il dit seulement s'il y en a un (avant la 2.31, ce test était refusé comme une lecture).
- **Il se vérifie** : `x correspond au code du membre` (`à`, `au`, `à la`), vrai si le texte x est le mot de passe. La comparaison prend le même temps que les clés se ressemblent ou non.
- **Une zone `(mot de passe)`** est masquée d'elle-même ; elle garde son texte en mémoire le temps de l'événement, et ne le range nulle part : c'est en l'affectant à un champ d'entité qu'il devient une empreinte.
- Forme compacte : `x _correspond membre.code`.

---

### 22.15 Documents *(2.25, implémenté le 19 octobre 2026)*

```
Le document de reçu, « Reçu », montre :
    côte à côte :
        l'image « images/coeur-encre.png », large de 40,
        le texte "Pour " suivi du nom de la personne,
    le texte « Visites », en petites capitales,
    la liste des visites conservées dont le patient = la personne, avec la date et le prix.

Ouvrir le document de reçu.
Enregistrer le document de reçu dans « recu.pdf ».
L'exemplaire de q devient le document de reçu.
```

- Un document se déclare comme un écran (§ 22.1), avec `Le document … montre :`, pour le papier : textes fixes ou calculés, images, listes, blocs `côte à côte`, `l'un sous l'autre`, groupes. Ni bouton ni zone : « Un document se lit sur papier : des textes, des images et des listes, ni bouton ni zone. ». Une taille d'image se dit partout (`, large de 40`), pas seulement en position libre.
- `le document de reçu` est une valeur, un fichier PDF (A4), calculé à l'instant où on l'écrit : ses textes, ses listes et ses images se lisent alors, une fois. Il s'enregistre avec `Enregistrer … dans « … »` (§ 15.2), se range dans un champ `(fichier)` (l'exemplaire d'une pièce, gardé tel qu'il a été remis), s'affiche avec `Afficher`.
- `Ouvrir le document de reçu.` le montre dans la visionneuse du système (Aperçu sous macOS), d'où l'on imprime.
- La page : le titre, puis les éléments dans l'ordre ; un `côte à côte` est une rangée de colonnes ; une liste, un tableau dont l'en-tête se répète à chaque page ; « page 1 / 2 » en pied, dans la langue du document (« Seite 1 / 2 », § 26.6). La mise en page vient de l'atelier ou de l'application fabriquée, comme un rapport PDF (§ 15.6) ; en console et dans le navigateur : « Un document se fabrique dans l'atelier ou dans une application fabriquée. ».
- Limites : pas de total sous une liste (un texte calculé le donne, `la somme des prix des séances conservées dont …`) ; la police du document est celle des rapports, pas encore celle des écrans.
- Forme compacte : `_document de_reçu « Reçu »` … `_fin`, `_ouvrir _document de_reçu`, `_document de_reçu` (la valeur).
- *(3.158)* **La langue d'un document** : `Ouvrir le document de reçu, dans la langue du patient.`, `L'exemplaire de q devient le document de reçu, en allemand.`, `Enregistrer le document de reçu dans « recu.pdf », en allemand.` : ses textes, libellés, valeurs permises et dates en toutes lettres dans cette langue, ses nombres à son style ; sans portée, la langue de session : § 26.6.
- **Ouvrir un fichier** *(2.26)* : `Ouvrir le justificatif du frais.`, `Ouvrir l'exemplaire de la quittance.` montre un fichier tel qu'il est rangé, sous son nom d'origine (« ticket.jpg »), dans la visionneuse du système. Autre chose qu'un fichier : « « Ouvrir » montre un fichier. » ; un fichier absent : « Rien à ouvrir : ce fichier est absent. ». En console et dans le navigateur : « Un fichier s'ouvre dans l'atelier ou dans une application fabriquée. ». Forme compacte : `_ouvrir_fichier frais.justificatif`.
- **Ouvrir une adresse web** *(2.41)* : `Ouvrir l'adresse de l'agenda du cabinet conservé.` montre une adresse `http://` ou `https://` (un champ `(adresse web)`, ou un texte) dans le navigateur du système. Un texte qui n'en est pas une : « « Ouvrir » montre une adresse web qui commence par https:// : « onedoc.ch » n'en est pas une. » ; en console et dans le navigateur de `grym` : « Une adresse web s'ouvre depuis l'atelier ou une application fabriquée. ». Autre chose qu'un fichier ou un texte : « « Ouvrir » montre un fichier ou une adresse web. ».

### 22.16 Code QR *(2.27, implémenté le 20 octobre 2026)*

```
Le q vaut le code QR de « https://nicolas-seydoux.ch ».
Le c vaut « SPC » suivi d'un saut de ligne suivi de « 0200 ».
Le paiement vaut le code QR suisse du c.
Afficher 1590 en format technique.                         →  1590
Afficher (l'arrondi de 260 à 0,01) en format technique.    →  260.00
Afficher 20.10.2026 en format technique.                   →  2026-10-20
Afficher « CH52 0483 5012 3456 7100 0 » en format technique.  →  CH5204835012345671000
```

- `le code QR de t` est une image PNG en noir et blanc, le code QR (ISO 18004) du texte `t` écrit comme `Afficher` l'écrit, en UTF-8 ; correction d'erreur M ou mieux, une zone calme de quatre modules. Elle s'affiche, s'enregistre, se range dans un champ `(image)` et se montre dans un écran ou un document (`l'image du q`).
- `le code QR suisse de t` est le Swiss QR Code des QR-factures, selon les *Swiss Implementation Guidelines for the QR-bill* de SIX (version 2.4 du 24.02.2026, § 6) : correction d'erreur M exactement, version 25 au plus (997 caractères), la croix suisse au centre, sans zone calme dans l'image (le document la laisse autour). Dans un document, `, large de 174` lui donne ses 46 mm ; il y est dessiné en traits, net à toute taille. Le texte, ses 31 lignes, est celui du tableau 8 de SIX : c'est au programme de l'écrire (Cabinet, `actions.grym`). La croix suit les proportions du drapeau suisse, pas le fichier officiel de SIX.
- Trop long : « Un code QR suisse contient au plus 997 caractères (SIX, Implementation Guidelines, § 6.2). » ; absent : « Un code QR se fait d'un texte : celui-ci est absent. ».
- `un saut de ligne` est le texte d'un retour à la ligne : il sépare les lignes d'un code QR suisse.
- `x en format technique` écrit une valeur comme une machine l'attend (code QR, XML) : un nombre sans séparateur de milliers, avec le point décimal et ses décimales (`1590.00`) ; une date en `2026-10-20` ; un texte sans ses espaces. Il se lie à la valeur juste avant lui : `(l'arrondi de x à 0,01) en format technique`.
- Forme compacte : `_code_qr t`, `_code_qr_suisse t`, `_saut_de_ligne`, `x _en_format_technique`.
- **Le texte vérifié** *(2.29)* : avant d'en faire une image ou une section paiement, la machine vérifie les lignes d'un code QR suisse (SIX IG 2.4, § 4.2.2) : au moins 31 lignes, « SPC » en tête et « EPD » à la 31ᵉ ; l'IBAN du créancier suisse ou liechtensteinois, 21 caractères sans espaces, sa clé de contrôle juste ; un QR-IBAN (IID de 30000 à 31999) seulement avec une référence QR (`QRR`), et une référence QR seulement avec lui ; *(2.84)* une référence du créancier (`SCOR`) commence par `RF`, deux chiffres de contrôle justes (ISO 11649, reste 1 modulo 97), puis 1 à 21 lettres majuscules ou chiffres ; sans référence (`NON`), la ligne de la référence reste vide ; la monnaie CHF ou EUR ; une adresse structurée (`S`) avec nom, numéro postal, localité et pays de deux lettres, une adresse combinée (`K`) avec nom et deuxième ligne ; le débiteur final entièrement vide ou complet. Chaque refus le dit : « QR-facture : « CH44 3199 … » est un QR-IBAN ; il exige une référence QR (QRR), pas « NON ». Donne l'IBAN ordinaire du compte. ». Une section paiement vide (pas d'IBAN) ne se vérifie pas.
- **`t en IBAN`** *(2.29)* : le texte sans ses espaces (ordinaires ou insécables), en capitales, s'il est un IBAN (ISO 13616) : deux lettres de pays, deux chiffres de clé, de 15 à 34 lettres et chiffres en tout, la clé vérifiée modulo 97. Sinon, une erreur rattrapable qui dit pourquoi : « « CH53 0483 … » n'est pas un IBAN : sa clé de contrôle ne correspond pas (une faute de frappe ?). ». Le pays et la longueur propres à un pays (21 pour la Suisse) restent au programme : `la longueur de (l'IBAN du cabinet en IBAN) = 21`. Écrit `IBAN`, en capitales, par la forme canonique ; compacte : `t _en_IBAN`.
- **La section paiement** *(2.28)* : dans un document, `la section paiement de la charge` met au bas de la dernière page la section paiement d'une QR-facture et son récépissé, 210 × 105 mm, au bord de la page, d'après les 31 lignes du Swiss QR Code qu'est `la charge` : « Récépissé », « Section paiement », le code de 46 mm avec sa croix, « Compte / Payable à », « Référence », « Informations supplémentaires », « Payable par » (ou un cadre à remplir), « Monnaie », « Montant », « Point de dépôt », et les lignes de découpe avec « A détacher avant le versement ». Les intitulés suivent la langue du document (§ 26.6, 3.158 : « Empfangsschein », « Zahlteil »… ; en italien, « Da staccare prima del versamento » à côté de ciseaux tracés sur chaque ligne de découpe). Intitulés et tailles : *Swiss Implementation Guidelines for the QR-bill* de SIX, version 2.4 du 24.02.2026, chapitres 3.4 à 3.7 et annexe C, tableau 23 ; les cotes fines ne viennent pas du Style Guide de SIX. Si la dernière page n'a plus ses 105 mm de bas libres, la section prend une page à elle. Une charge vide (pas d'IBAN) : rien. Dans un écran : « La section paiement d'une QR-facture va dans un document, pas dans un écran. ». Forme compacte : `_section_paiement charge`.

### 22.17 Secrets *(2.40, implémenté le 22 octobre 2026)*

`(secret)` est un type, pour un champ d'entité comme pour une zone d'écran : la clé d'un service, que le programme doit pouvoir renvoyer telle quelle.

```
La base est chiffrée.
Un cabinet, conservé, a :
    un identifiant SMS (texte), facultatif,
    une clé SMS (secret), facultative.

La clé SMS du cabinet devient la clé de l'écran.
Si la clé SMS du cabinet est présente, …
```

- **Il s'écrit comme un texte** et se range **tel quel** : à l'inverse d'un mot de passe (§ 22.14), qui devient une empreinte, un secret doit repartir. C'est pourquoi il exige une base chiffrée (§ 16.18) : « « clé SMS » est un secret : il se range dans une base chiffrée. Écris « La base est chiffrée. » dans le programme. », à l'écriture d'un objet conservé comme à `Conserver`. Un objet qui n'est pas conservé le garde en mémoire, le temps de l'exécution.
- **Il ne se lit que pour être envoyé** : « « clé SMS » est un secret : il ne se lit que pour être envoyé. ». Seul un envoi le lit (§ 22.18), dans ses valeurs. `correspond à` ne s'y applique pas : il se range en clair, il n'a pas d'empreinte.
- **Sa présence se teste**, comme celle d'un mot de passe : `Si la clé SMS du cabinet est présente`.
- **Il ne se montre jamais** : « •••••• » dans les fiches et les listes, une cellule vide dans un CSV, absent des rapports et du formulaire (§ 19). Une zone `(secret)` est masquée d'elle-même ; elle se lit dans son événement, pour être rangée dans un champ.
- Forme compacte : `(secret)`.

### 22.18 Envoi à un service web *(2.42, implémenté le 23 octobre 2026)*

```
La réponse vaut l'envoi à « https://webapi.exemple.ch/sms » de :
    « UserName » : l'identifiant SMS du cabinet,
    « Password » : la clé SMS du cabinet,
    « MessageText » : le texte du rappel.
Le numéro du rappel vaut le champ « TransactionReferenceNumber » de la réponse.

L'état vaut la lecture de « https://webapi.exemple.ch/etat » avec :
    « ref » : le numéro du rappel.
```

- **`l'envoi à « … » de :`** envoie un objet JSON par POST : une paire par ligne, `« clé » : valeur`, alignées, séparées par des virgules, la dernière finie par le point de la phrase. Un texte devient une chaîne, un nombre un nombre (`12.5`), une date une chaîne `AAAA-MM-JJ`, vrai ou faux `true` ou `false`, un absent `null`. Une clé envoyée deux fois : « La clé « a » est déjà envoyée. »
- **`la lecture de « … » avec :`** lit par GET : les paires s'ajoutent à l'adresse (`?ref=a%20b`), encodées. Sans valeurs, `la lecture de « … »` lit l'adresse telle quelle.
- **Des valeurs d'adresse dans un envoi** *(2.43)* : `avec :` met ses paires dans l'adresse, encodées, comme pour une lecture ; le corps suit, après une virgule et `et`, à la ligne, au retrait de la phrase. Un service qui demande ses identifiants dans l'adresse et une liste dans le corps (ASPSMS) :

```
La réponse vaut l'envoi à « https://webapi.aspsms.com/ASPSMSDeactivatePendingSMSWithTransactionReferenceNumber » avec :
    « Userkey » : l'identifiant SMS du cabinet,
    « Password » : la clé SMS du cabinet,
et du tableau :
    le numéro du rappel.
```

- **Le corps d'un envoi** : `de :` un objet JSON (des paires), `du tableau :` une liste JSON (une valeur par ligne), ou rien : `l'envoi à « … » avec : …` seul envoie un POST vide. Une lecture n'a que des valeurs d'adresse : « Une lecture n'a que des valeurs d'adresse : pas de « et de : ». » Après `et`, autre chose : « Après « et », « de : » (un objet) ou « du tableau : » (une liste). » Au plus 63 valeurs d'adresse et 127 valeurs de corps.
- **La réponse est un texte**, le corps renvoyé par le service. **`le champ « a.b » de r`** y lit un champ JSON : les objets par leur clé, les tableaux par leur rang, le premier étant 0 (`« Liste.1 »`). Il rend un texte (un nombre tel qu'écrit, vrai ou faux en mots, un objet en JSON), ou absent si le chemin n'existe pas ou vaut `null`. Une réponse qui n'est pas du JSON : « La réponse n'est pas du JSON : « a » ne s'y lit pas. »
- **HTTPS obligatoire** : « Un envoi passe par https:// : « http://… » enverrait en clair. » Seule exception, la machine elle-même (`http://127.0.0.1`, `http://localhost`) : un service local, les essais.
- **Un échec est une erreur rattrapable** (`Essayer`, § 22) : pas de réponse en 15 secondes, un réseau coupé, un certificat refusé, ou un statut HTTP de 400 ou plus (« Le service a répondu 401 : … », suivi du début de la réponse).
- **L'envoi valide ce qui précède**, comme `Ouvrir` : une erreur plus loin dans l'événement n'annule pas un message déjà parti, ni la trace de son départ.
- **Un secret (§ 22.17) se lit dans les valeurs d'un envoi**, et nulle part ailleurs.
- **L'atelier et les applications fabriquées** envoient (Qt Network, les certificats du système). La console et le navigateur de `grym` refusent : « Un envoi sur internet se fait dans l'atelier ou dans une application fabriquée. »
- Une adresse donnée par un nom s'écrit entre parenthèses, `l'envoi à (le service) de :`, sans quoi « service de » se lit comme un nom. En forme compacte *(2.45)* : `_la r << _envoi « … » _avec`, une paire `« clé » : valeur` par ligne, sans virgule, `_et_de` ou `_et_du_tableau` au retrait de la phrase, puis `_fin` ; `_lecture « … » _avec` ; `_envoi « … » _de`, `_envoi « … » _du_tableau` ; `_champ « a.b » r`.

- *(2.60)* **Les en-têtes** : dans le bloc `avec :` d'une lecture ou d'un envoi, une paire `l'en-tête « Authorization » : "Bearer " suivi du jeton,` part dans les en-têtes de la requête, pas dans l'adresse. Un secret s'y lit, comme dans les autres valeurs d'un envoi. Un nom d'en-tête ne porte pas de « : », une valeur pas de retour à la ligne. Forme compacte : `_entête « Authorization » : …`.
- *(2.60)* **Les listes d'une réponse** : `Pour chaque réservation du champ « collection » de la réponse :` parcourt les éléments d'une liste JSON, dans l'ordre, doublons compris ; chacun est un texte (un objet ou une liste en JSON), qu'on lit avec `le champ « … » de la réservation`. `le nombre d'éléments du champ « collection » de r` les compte. Un champ qui n'est pas une liste : « Le champ « x » n'est pas une liste. » Le nom de la boucle suit la règle des noms : pas de trait d'union (« rendez-vous » est refusé, « réservation » convient). Formes compactes : `_pour_chaque réservation _champ « collection » réponse`, `_nombre_éléments « collection » r`.
- *(2.84)* **Un fichier, un XML.** `le champ « … » de x` et `Pour chaque … du champ « … » de x` lisent aussi un fichier (`Le relevé vaut l'avis de l'écran.`, une zone `(fichier)`, ou `le fichier « avis.xml »`), et du XML : un texte ou un fichier dont le premier caractère, après une marque d'ordre et des blancs, est `<`. L'élément racine devient le document : son nom ne s'écrit pas dans le chemin (`« BkToCstmrDbtCdtNtfctn.Ntfctn.Ntry »` dans un `<Document>` ISO 20022). Les préfixes d'espace de noms sont ignorés (`ns:Amt` se lit `Amt`), les `xmlns` aussi. Un élément qui a des enfants se lit comme un objet, un élément sans enfant comme son texte, débarrassé des blancs à ses bords ; les entités (`&amp;`, `&#233;`), CDATA, commentaires et instructions de traitement sont compris. Un attribut d'un élément-texte se lit chez son parent, `« Amt@Ccy »` ; celui d'un élément qui a des enfants, `« Pmt.@Id »`. Un enfant répété est une liste, dans l'ordre (`« Ntry.1 »` le deuxième) ; lu sans rang, c'est le premier. Un élément seul se parcourt comme une liste d'un, et il est aussi son propre rang 0 : un relevé d'une seule écriture se lit comme un relevé de dix. Un élément qui a des enfants se rend en son XML tel qu'écrit, qu'on relit à son tour : `Pour chaque écriture du champ « Ntfctn.Ntry » du relevé :` puis `le champ « Amt » de l'écriture`. Les refus : « Ce n'est pas un XML lisible : « a » ne s'y lit pas. XML mal formé, ligne 3 : … » ; « Aucun élément « c » dans ce XML. » (une liste demandée sur un élément absent) ; « Ce fichier n'est ni du JSON ni du XML : … » ; autre chose qu'un texte ou un fichier : « « le champ « … » de » lit un texte (la réponse d'un envoi) ou un fichier. ». Le XML n'est pas validé contre un schéma ; une DTD est sautée, ses entités ne sont pas développées. Praxis y lit l'avis de crédit camt.054 et le relevé camt.053 de la banque (« Virements reçus »).
- *(2.60)* **Le temps universel** : `le champ « start_time » de r en date locale` convertit le champ, pas r : après « de », `le champ « … » de` ne prend que la réponse elle-même (une variable, ou une parenthèse). `t en date locale` et `t en heure locale` lisent un moment ISO 8601 avec son fuseau (« 2026-10-28T13:30:00Z », « …+01:00 », fractions de seconde admises) et le rendent dans le fuseau de l'ordinateur, heure d'été comprise : « 2026-10-28T13:30:00Z » devient 28.10.2026 et 14:30 en Suisse. `x en format universel` fait l'inverse, pour une date (à minuit, ici) ou une heure (d'aujourd'hui) : `maintenant en format universel` donne « 2026-10-25T07:42:00Z ». Un texte sans fuseau : « … n'est pas un moment avec son fuseau ». Formes compactes : `_en_date_locale`, `_en_heure_locale`, `_en_format_universel`.

### 22.19 XML déclaré *(2.46, implémenté le 23 octobre 2026)*

```
Le XML de facture, « invoice:request », montre :
    l'attribut « language » : « fr »,
    l'élément « invoice:payload » :
        l'attribut « type » : « invoice »,
        l'élément « invoice:invoice » :
            l'attribut « request_id » : le numéro du tiers payant en cours,
        l'élément « invoice:body » :
            Pour chaque séance conservée dont le décompte = le tiers payant en cours, par date :
                l'élément « invoice:service » :
                    l'attribut « code » : le chiffre du tarif de la séance,
                    le contenu : le prix de la séance.

Le fichier XML du d devient le XML de facture.
```

- **`Le XML de x, « racine », montre :`** déclare un document XML, au niveau du programme, avant son usage. **`le XML de x`** l'écrit et rend un fichier (`request.xml`, du nom de la racine sans son préfixe), en UTF-8, avec sa déclaration `<?xml version="1.0" encoding="UTF-8"?>`, indenté de deux espaces.
- Ses éléments, un par ligne, séparés par des virgules, le dernier fini par un point : **`l'attribut « nom » : valeur`** ; **`le contenu : valeur`** ; **`l'élément « nom »`** (vide) ; **`l'élément « nom » : valeur`** (avec son contenu) ; **`l'élément « nom » :`** suivi de ses enfants, indentés.
- Une phrase y écrit aussi : `Pour chaque … :`, `Si … :`, `Le x vaut …` ; leurs éléments vont où elles se trouvent.
- Une valeur s'écrit telle quelle pour un texte, en forme canonique pour un nombre (`105.6`), en `AAAA-MM-JJ` pour une date, `true` ou `false` pour vrai ou faux. Un attribut absent n'est pas écrit ; un contenu absent non plus. Le langage échappe `&`, `<`, `>` et, dans un attribut, `"` : le développeur n'écrit jamais un chevron.
- Les refus : un nom qui n'est pas un nom XML (« Un nom XML entre guillemets : une lettre d'abord, puis lettres, chiffres, « - », « _ », « . » ou « : » ») ; un attribut après le contenu ou un élément (« L'attribut « k » vient avant le contenu et les éléments de « x ». ») ; un XML inconnu ou déclaré deux fois.
- **Ses valeurs** *(2.63)*. Un XML prend des paramètres, comme un calcul (§ 9.3) : `Le XML de quittance d'une chose tarifée, « quittance », montre :`, puis `le montant de la chose` dans ses éléments ; on l'écrit avec ses valeurs, `le XML de quittance de la facture`. Ainsi un XML ne dépend que de ce qu'on lui donne : une bibliothèque peut le déclarer pour une aptitude, et chaque programme le remplit avec son entité qui l'adopte. Sans sa valeur : « Le XML de quittance attend sa valeur : « le XML de quittance de la facture ». » Formes compactes : `_xml quittance(_une chose_tarifée) « quittance »` … `_fin` ; `_xml quittance(f)` dans une expression.
- *(2.63)* Un XML déclaré dans un fichier utilisé (§ 21) se voit dans le programme qui l'utilise, comme ses calculs ; il restait jusque-là propre à son fichier.
- Le XML produit est bien formé ; sa conformité à un schéma (XSD) n'est pas vérifiée. En forme compacte *(2.48)* : `_xml facture « invoice:request »` … `_fin` ; `_attribut « n » v`, `_contenu v`, `_élément « n »`, `_élément « n » v`, `_élément « n » _enfants` … `_fin` ; `_xml facture` dans une expression.

### 22.20 Écoutes *(2.69, implémenté le 1er novembre 2026)*

Une écoute capte le son d'une entrée de l'ordinateur (un poste de radio branché en USB, une interface audio), le découpe en passages et donne chacun au programme. Écoutille (`projets/Écoutille`) en est l'application d'exemple.

```
Un passage, conservé, a :
    un poste (texte),
    un jour (date),
    une heure (heure),
    un enregistrement (son),
    une transcription (texte), facultative, transcrite de l'enregistrement.

L'écran de veille montre :
    une écoute « Stryker », coupée après 3 secondes de silence,
    une écoute « George II »,
    la liste des passages conservés, par jour puis heure.

Quand une écoute capte un son dans l'écran de veille :
    Le p vaut un nouveau passage.
    Le poste du p devient l'écoute.
    Le jour du p devient aujourd'hui.
    L'heure du p devient maintenant.
    L'enregistrement du p devient le son capté.
    Conserver le p.
```

- **`une écoute « … »`** est un élément d'écran : son nom est unique dans l'écran (« L'écoute « A » existe déjà dans cet écran. »). Elle accepte `visible si` et la position libre (§ 22.9), pas `actif si`. Un document la refuse, comme un bouton.
- **Le passage** commence quand le niveau du son dépasse le seuil, et finit après 1,5 seconde sous le seuil. `, coupée après 3 secondes de silence` change ce délai, de 1 à 60 secondes. Le passage garde les 300 ms qui précèdent la parole et 300 ms après ; moins de 300 ms de parole est un craquement, oublié ; au-delà de 5 minutes, il est coupé et un autre commence. C'est un WAV de 16 kHz mono, le format que lit le transcripteur (§ 15.8).
- **`Quand une écoute capte un son dans l'écran X :`** s'exécute pour chaque passage, dans sa transaction, comme un clic. `Quand l'écoute « Stryker » capte un son dans l'écran X :` ne vaut que pour celle-là et l'emporte sur l'événement de toutes les écoutes. Dans le corps, **`le son capté`** est le passage, un `(son)` (§ 15.7), et **`l'écoute`** son nom, un texte. Ranger le son dans un champ `transcrit de` le fait transcrire, comme partout (§ 15.8). Un écran sans écoute : « L'écran « x » n'a pas d'écoute ». Une autre tournure que `capte un son` : « « capte un son » attendu ».
- **Le bandeau de l'écoute**, dans l'atelier et les applications fabriquées : le nom, la case **En veille** (décochée la première fois : une écoute hors veille n'ouvre pas son entrée et ne donne aucun passage), le menu des entrées (chaque appareil, et chaque canal d'un appareil stéréo : « U-Phoria UM2, entrée 1 » ; deux appareils au même nom sont numérotés, « USB Audio CODEC (2) »), la barre de niveau et, juste dessous, à la même échelle et à la même largeur, le **squelch** *(2 novembre 2026)* : un grand curseur de −50 à +50, 0 au milieu, chiffré de 10 en 10, « ◀ prend plus de son, même faible » à gauche, « seulement les sons forts ▶ » à droite ; un cran vaut ½ dB, 0 vaut −35 dB (de −60 à −10 dB sur le niveau efficace, comme l'ancien curseur du seuil, dont les réglages gardent leur sens) ; quand la barre dépasse la poignée, un passage commence. Le bouton **Calibrer** écoute 5 secondes le bruit de fond, poste allumé sans émission, et place le squelch 6 dB au-dessus du 90e centile des niveaux mesurés par fenêtres de 20 ms (un claquement bref ne le fausse pas) ; pendant ce temps, rien ne devient un passage ; sans son reçu, il le dit et ne touche à rien. Puis le **gain** (de −30 à +30 dB, 0 au milieu) et la case **Filtre radio** (de 150 à 3000 Hz, deux filtres du second ordre : le ronflement du secteur, atténué de 19 dB à 50 Hz, et le souffle aigu ôtés, la voix et le morse gardés ; 150 et non 300 Hz depuis le 2 novembre 2026 : sur un passage réel, la fondamentale d'une voix d'homme, vers 190 Hz, perdait 5 dB, et la transcription était moins juste) : le son est affiné avant tout le reste, découpage, haut-parleur, transcription et morse, et borné à ±1 (un gain trop fort sature, et l'état le dit). Le bouton **Haut-parleur** rejoue l'entrée sur la sortie son de l'ordinateur ; l'état : en écoute, passage en cours, son qui sature. La veille, l'entrée, le squelch, le gain, le filtre et le haut-parleur sont retenus par nom d'écoute, d'un lancement à l'autre. Sous macOS, le système demande une fois l'accord pour le micro.
- Les passages captés pendant que la machine travaille attendent, dans l'ordre, et partent quand leur écran attend ; ceux d'un écran recouvert (§ 22.3) attendent son retour ; ceux d'un écran fermé se perdent.
- **La console et le navigateur** ne captent pas le son : ils refusent l'écran à son ouverture (« L'écoute « Stryker » capte le son de l'ordinateur : elle vit dans l'atelier et les applications fabriquées, pas dans la console ni le navigateur. »).
- L'onglet Écrans de l'atelier montre l'écoute à sa place ; son silence se règle dans le code.
- Forme compacte : `_écoute « Stryker » _silence 3` ; `_quand _capte « Stryker » _dans de_veille`, `_quand _capte _dans de_veille`.

### 22.21 Les écoutes d'une entité *(2.70, implémenté le 1er novembre 2026)*

Les postes deviennent des données : on les ajoute, les modifie ou les retire depuis l'application, sans toucher au code.

```
Un poste, conservé, a :
    un nom (texte), unique,
    une veille (vrai ou faux).

Un passage, conservé, a :
    un poste (poste),
    un enregistrement (son),
    une transcription (texte), facultative, transcrite de l'enregistrement.

L'écran de veille montre :
    les écoutes des postes conservés dont la veille est vraie, par nom, coupées après 3 secondes de silence,
    la liste des passages conservés, avec le nom du poste.

Quand un poste capte un son dans l'écran de veille :
    Le p vaut un nouveau passage.
    Le poste du p devient le poste.
    L'enregistrement du p devient le son capté.
    Conserver le p.
```

- **`les écoutes des … conservés`** se lit comme `la liste des … conservés` (§ 22.1) : mêmes `dont` et `, par …`. Chaque objet trouvé donne un bandeau (§ 22.20), nommé par la clé de l'entité, son premier champ texte unique ; sans clé : « « poste » n'a pas de champ texte unique pour nommer ses écoutes : « un nom (texte), unique ». ». Pas de colonnes (« Une écoute se nomme par la clé de son poste : pas de colonnes. »), pas `en cartes`. `, coupées après 3 secondes de silence` vaut pour toutes, de 1 à 60 secondes. Une seule fois par entité dans un écran ; un document les refuse.
- **Les écoutes se relisent avant chaque attente**, comme une liste : un poste ajouté, renommé ou mis en veille apparaît au tour suivant ; un poste qui sort de la liste perd son bandeau. Les bandeaux qui restent ne sont pas recréés et ne coupent pas leur passage en cours.
- **`Quand un poste capte un son dans l'écran X :`** reçoit l'objet lui-même, nommé comme dans `Quand on choisit un compositeur` (§ 22.2), et **`le son capté`**. Le passage garde ainsi un lien vers son poste : renommer le poste renomme tout son historique, et la fiche du poste montre ses passages (§ 22.3). Un écran sans écoutes de cette entité : « L'écran « x » n'a pas d'écoutes de « poste » … ».
- **Ce qui vit dans la base, ce qui reste à l'ordinateur.** Le poste (son nom, sa veille, tout ce que le programme déclare) est dans la base et suit la base d'un ordinateur à l'autre. Le branchement reste propre à chaque ordinateur, retenu par nom de poste : l'entrée son et son canal, le squelch, le gain, le filtre, le haut-parleur. La case « En veille » du bandeau disparaît : c'est le `dont` du programme qui décide.
- La console et le navigateur refusent l'écran, comme pour `une écoute` (§ 22.20). L'onglet Écrans de l'atelier montre l'élément ; il se modifie dans le code.
- Forme compacte : `_écoutes poste _conservé _dont veille _vrai _par nom _silence 3` ; `_quand _capte _un poste _dans de_veille`.

### 22.22 Signaler *(2.71, implémenté le 1er novembre 2026)*

Un geste qui réussit le dit, sans rien bloquer.

```
Quand on clique sur « Espèces » dans l'écran des séances :
    La s vaut la séance choisie de l'écran.
    Le paiement de la s devient « espèces ».
    Signaler « Séance de » puis le nom du patient de la s puis « payée en espèces. ».
```

- **`Signaler « … » [puis x …].`** s'écrit comme `Refuser` (§ 18.1) : des éléments reliés par `puis`, écrits comme `Afficher` les écrirait, séparés par une espace.
- **Dans un événement**, le message attend la fin de l'événement. Réussi, il se montre à la prochaine attente d'un écran, celui du dessous si l'événement a fermé le sien. Raté (un refus, une règle violée), il est oublié avec tout ce que l'événement a fait. Deux `Signaler` du même geste se montrent l'un sous l'autre.
- **Dans l'atelier et les applications fabriquées**, un bandeau à la couleur d'accent, au pied de la fenêtre, quatre secondes et une de plus par tranche de 40 caractères (dix au plus). Il ne prend ni le focus ni les clics. Un refus l'efface. **Dans le navigateur**, un paragraphe `role="status"` sous le titre, jusqu'au geste suivant.
- **Hors d'un écran** (console, programme sans écran ouvert), il s'écrit tout de suite, comme `Afficher`.
- Un calcul ne signale rien : « Un calcul ne signale rien : signale dans une action. »
- Forme compacte : `_signaler « Payé : » ; 20`.

**Copier dans le presse-papiers** *(3.73)*. `Copier t dans le presse-papiers.` met le texte `t` dans le presse-papiers de l'ordinateur, prêt à être collé ailleurs (⌘V, Ctrl+V) ; un nombre ou une date y va par son texte.

```
Quand on clique sur « Copier le texte » dans l'écran du calepin :
    Copier la parole de l'écran dans le presse-papiers.
    Signaler « Texte copié. ».
```

- Dans l'atelier et les applications fabriquées seulement. En console et dans le navigateur, il n'y a pas de presse-papiers à remplir : l'instruction échoue en le disant (« Le presse-papiers se remplit depuis l'atelier ou une application fabriquée. ») ; dans une échéance aussi (personne devant l'écran). Un scénario la joue sans rien toucher.
- Un texte absent échoue (`absence`) : « Rien à copier : ce texte est absent. » Un calcul ne copie rien.
- La phrase finit par `dans le presse-papiers` : une action à soi dont le nom commence par « Copier » (`Copier la base.`, `Pour copier la base dans un dossier :`) reste un appel d'action, comme avant.
- Forme compacte : `_copier t`. Instruction `COPIER` (156, `docs/vm.md`).
- Ce qu'un scénario a copié se lit par `le presse-papiers` (3.75, § 9.7).

### 22.23 Bouton destructif *(2.72, implémenté le 1er novembre 2026)*

`un bouton « Supprimer », destructif, à confirmer par « Supprimer ce patient ? »` : un bouton qui retire, efface ou annule se dessine en rouge (bordure et texte, fond rouge doux au survol), comme le thème réserve le rouge aux erreurs et à ce qui se perd. Il se repère d'un coup d'œil à côté du bouton principal, qui dit l'action attendue.

- Seul un bouton est destructif ; « destructive » : « Accord : « destructif » (le bouton). » ; un bouton principal ne l'est pas : « Un bouton principal n'est pas destructif : l'action attendue ne détruit rien. »
- `destructif` ne demande rien : la question reste celle de `, à confirmer par « … »` (2.65).
- Dans le navigateur : `class="destructif"`. Forme compacte : `_destructif`.

**Un bouton qui ferme son écran** *(3.22)* : `un bouton « Fermer », qui ferme l'écran, à confirmer par « Fermer sans enregistrer ? » si l'écran est modifié`. Le bouton ferme l'écran comme `Fermer l'écran.`, sans `Quand on clique sur « Fermer » dans l'écran … :` à écrire ; la confirmation, s'il en a une, se pose avant, et `Quand on ferme l'écran …` s'exécute comme d'habitude.

- Écrire aussi l'événement est refusé : « Le bouton « Fermer » de l'écran « x » ferme déjà l'écran (« qui ferme l'écran ») : retire son « Quand on clique … », ou retire « qui ferme l'écran ». »
- N'importe quel bouton peut l'être (`« Annuler »`, `« Fermer l'application »`), pas seulement « Fermer ».
- Praxis s'en sert pour 51 boutons, dont les 50 « Fermer » ; Forme compacte : `_ferme`.

### 22.24 Agenda *(2.74, implémenté le 1er novembre 2026)*

Une liste montrée en grille horaire : une colonne par jour, chaque objet à son heure et sur sa durée. Un clic le choisit ; on le glisse ailleurs à la souris.

```
La grille de l'agenda vaut « 02.11.2026|06.11.2026|1 08:00-12:00 13:30-18:00|3 08:00-12:00 ».

L'écran de l'agenda montre :
    la liste des séances conservées, par date puis heure, avec la date, l'heure, la durée et le nom du patient, en agenda selon la grille de l'agenda.

Quand on déplace une séance dans l'écran de l'agenda :
    La date de la séance devient la date d'arrivée de l'écran.
    L'heure de la séance devient l'heure d'arrivée de l'écran.
```

- **`, en agenda selon …`** suit les colonnes d'une liste, à la place de `, en cartes` (« Une liste est en cartes ou en agenda, pas les deux. »). Ses trois premières colonnes sont **la date, l'heure et la durée** en minutes (vide : 60) ; les suivantes s'écrivent dans le bloc. Un objet sans date ou sans heure ne se place pas.
- **La grille** est une valeur, relue avant chaque attente comme un texte calculé (2.24) : `premier jour|dernier jour|plages` ; chaque plage, `n hh:mm-hh:mm [hh:mm-hh:mm …]`, n de 1 (lundi) à 7 (dimanche). Un jour de la période sans plage n'est pas montré ; sans aucune plage, tous les jours le sont, sans rien griser. Hors des plages, la colonne est hachurée. Six semaines au plus. Les heures vont de 7 h à 20 h, élargies aux plages et aux objets.
- **`Quand on choisit une séance`** : un clic sur son bloc. **`Quand on déplace une séance dans l'écran X :`** : le bloc glissé puis lâché ailleurs, au quart d'heure ; dans le corps, `la date d'arrivée de l'écran` et `l'heure d'arrivée de l'écran`. Le programme décide : écrire la date et l'heure, refuser (`Refuser « … »` : le bloc revient), ou demander.
- **`Quand on choisit un créneau dans l'écran X :`** *(2.75)* : un clic dans la grille, hors des objets ; `la date d'arrivée` et `l'heure d'arrivée` de l'écran disent le jour et le quart d'heure (celui d'avant le clic). Sans paramètre. Une entité nommée « créneau » garde la forme ordinaire de `Quand on choisit un …`. Forme compacte : `_quand _choisit _un créneau _dans …`.
- Dans l'atelier et les applications fabriquées, à la souris. **Le navigateur**, sans JavaScript : la même grille en quarts d'heure ; un clic sur un quart d'heure est un créneau ; un objet a son bouton « Déplacer », qui le met de côté, et le quart d'heure cliqué ensuite le dépose (`Quand on déplace …`) ; « Annuler » le remet. L'onglet Écrans de l'atelier la montre en grille, sur une semaine de travail d'exemple.
- Forme compacte : `_liste séance _conservé _avec date ; heure ; durée _agenda grille` ; `_quand _déplace _une séance _dans de_l_agenda`.

### 22.25 Ports série *(2.82, implémenté le 3 novembre 2026)*

Un poste de radio récent se pilote par un port série : un câble USB qui apparaît comme un port COM (Windows) ou un `/dev/cu.…` (macOS). On lui pose une question en texte, il répond en texte. Écoutille (`projets/Écoutille`) y lit la fréquence et le mode des Yaesu (protocole CAT).

```
Afficher la réponse de « /dev/cu.SLAB_USBtoUART » à « FA; », à 38400 bauds.      →  FA014074000;
Le mode vaut la réponse du port CAT du poste à « MD0; », à 4800 bauds.
Pour chaque port parmi les ports série, afficher port.
```

- **`la réponse de p à q, à v bauds`** ouvre le port `p` (un texte), y écrit la question `q` telle quelle, lit la réponse et referme le port. Elle se reconnaît au mot `bauds`, sur la même ligne, après `, à`. La vitesse : 1200, 2400, 4800, 9600, 19200, 38400, 57600 ou 115200 ; autre chose : « La vitesse d'un port série : 1200, … ou 115200 bauds. ». Le format est fixe : 8 bits, sans parité, 2 bits d'arrêt, sans contrôle de flux ; un poste réglé sur 1 bit d'arrêt les accepte. Les lignes DTR et RTS sont baissées dès l'ouverture : sur le second port d'un Yaesu (« Standard »), elles passent le poste en émission. Sous macOS et Linux, l'ouverture les lève quelques instants avant qu'on les baisse : on ne parle donc qu'au port CAT d'un poste, jamais à tous.
- **La réponse** est ce qui arrive jusqu'à 100 ms de silence après le dernier octet reçu, ou rien après 1 seconde : un texte vide (un poste éteint, une vitesse fausse) n'est pas une erreur. Rien n'est propre à une marque : la question et le sens de la réponse appartiennent au programme.
- **Les refus**, rattrapables par `Essayer` : un port qui ne s'ouvre pas (« Le port « COM3 » ne s'ouvre pas : le poste est-il branché et allumé ? ») ; un port déjà ouvert par un autre programme (WSJT-X, un carnet de trafic : un port ne s'ouvre qu'une fois) ; un port absent, un port qui n'est pas un texte, une question vide.
- **`Pour chaque p parmi les ports série :`** parcourt les ports de l'ordinateur, triés, lus une fois au début : `/dev/cu.*` sous macOS, `/dev/ttyUSB*` et `/dev/ttyACM*` sous Linux, COM1 à COM256 sous Windows. Aucun port : la boucle ne tourne pas.
- Un calcul ne parle pas à un port série, ni ne les parcourt (§ 9.4) : le résultat dépendrait de l'appareil branché.
- Sous macOS, les Yaesu à puce Silicon Labs CP2105 (FT-991A, FT-710) demandent le pilote du fabricant pour que leur port apparaisse ; le son USB n'en a pas besoin.
- Forme compacte : `_réponse_port p _question « FA; » _vitesse 38400 _bauds` ; `_pour_chaque p _parmi _ports_série`.


### 22.26 Les décodages de WSJT-X *(2.88, implémenté le 6 novembre 2026)*

```
Pour chaque d parmi les décodages WSJT :
    Afficher le champ « heure » de d puis le champ « message » de d.
Pour chaque d parmi les décodages WSJT du port 2238 :
    …
```

- **`les décodages WSJT [du port p]`** : ce que WSJT-X (FT8, FT4, JT65…) a décodé depuis la dernière lecture, une liste de textes JSON qui se lisent avec `le champ « … » de d` (§ 22.18) : `heure` (« 14:30:15 », UTC, celle de WSJT-X), `mode` (« FT8 »), `fréquence` (la fréquence de cadran, en hertz, absente tant que WSJT-X n'a pas dit son état), `rapport` (dB), `décalage` (le décalage audio, Hz), `écart` (le décalage temporel, s), `message` (« CQ HB9ABC JN36 »), `douteux` (vrai ou faux). Sans port, 2237, celui de WSJT-X. Seuls les décodages nouveaux comptent, pas ceux que WSJT-X rejoue.
- **La prise UDP** s'ouvre sur 127.0.0.1 au premier appel et le reste jusqu'à la fin du programme : ce qui arrive entre deux lectures attend dans le système, rien ne se perd tant que le programme tourne ; ce qui arrive avant le premier appel est perdu. La lecture n'attend jamais : rien d'arrivé, une liste vide. Dans WSJT-X : Réglages, Rapports, « UDP Server » 127.0.0.1, port 2237. Un seul logiciel peut écouter ce port : JTAlert ou GridTracker l'occupent peut-être déjà.
- **Les refus** (rattrapables) : « Le port UDP 2237 ne s'ouvre pas : un autre logiciel l'écoute peut-être déjà (JTAlert, GridTracker). … » ; un port hors de 1 à 65535 : « Le port de WSJT-X est un nombre entier de 1 à 65535 (2237, celui de WSJT-X). » ; `WSJT-X` écrit avec son trait d'union : « « les décodages WSJT » s'écrit sans « -X » : un trait d'union est une soustraction. ». Pas dans un calcul.
- **Le format** est celui des messages UDP de WSJT-X (NetworkMessage.hpp dans ses sources), décrit ici de mémoire et vérifié seulement contre des messages fabriqués : les messages « Status » (1) donnent la fréquence et le mode, chaque « Decode » (2) un décodage ; les autres sont ignorés. Le mode d'un décodage vient du dernier Status ; sans lui, du caractère du Decode (« ~ » FT8, « + » FT4).
- Forme compacte : `_décodages_wsjt [p]`.
### 22.27 Les courriels *(2.94)*

```
La base est chiffrée.
Un cabinet, conservé, a :
    un nom (texte), unique,
    une adresse de courriel (texte),
    un serveur de courriel (texte),
    un compte de courriel (texte),
    une clé de courriel (secret).
Pour rappeler un patient :
    Envoyer un courriel à l'adresse du patient, avec l'objet « Votre séance », depuis le cabinet conservé, et le texte suivant :
        Bonjour {prénom du patient},

        Votre séance du {date de la prochaine séance du patient en toutes lettres} est confirmée.
```

- `Envoyer un courriel à A, avec l'objet O, depuis M, et le texte T.` envoie un courriel au format texte, en UTF-8. `A` est l'adresse du destinataire ; `O`, l'objet ; `T`, le contenu, en général un texte suivant (§ 4.7), qui finit alors la phrase.
- **La messagerie** `M` est un objet dont l'entité a quatre champs, reconnus par leur nom : `adresse de courriel` (texte, l'expéditeur), `serveur de courriel` (texte, `mail.infomaniak.com`), `compte de courriel` (texte, l'identifiant de connexion, souvent l'adresse elle-même) et `clé de courriel` (secret, § 22.17 : le mot de passe de la messagerie, dans une base chiffrée). La clé ne se lit nulle part ailleurs : l'instruction la lit elle-même, au moment d'envoyer.
- **Le serveur** se joint en SMTP sur TLS implicite, port 465, avec les certificats du système ; `mail.infomaniak.com:465` choisit le port. L'authentification est `AUTH PLAIN`. STARTTLS (port 587) n'est pas fait : les grands fournisseurs (Infomaniak, Gmail, Outlook) offrent le port 465 (de mémoire, à vérifier chez chacun).
- **Où.** Comme un envoi web (§ 22.18), un courriel part de l'atelier et des applications fabriquées ; la console et le navigateur refusent : « Un courriel s'envoie dans l'atelier ou dans une application fabriquée. »
- **Les refus**, tous de sorte `réseau` (§ 18.2), donc rattrapables : une adresse sans `@`, ou qui contient une espace ou un retour à la ligne ; un objet sur plusieurs lignes (« L'objet d'un courriel tient sur une ligne. ») ; une messagerie à qui il manque un champ (« La messagerie n'a pas de champ « clé de courriel ». ») ou dont la clé n'est pas un secret (« « clé de courriel » est un secret : écris « une clé de courriel (secret) ». ») ; le serveur injoignable, un certificat refusé, une authentification refusée, un destinataire refusé, chacun avec la réponse du serveur. Rien n'est réessayé en silence : `Essayer … En cas d'échec de réseau` décide.
- **Une transaction n'annule pas un courriel parti.** Un courriel envoyé dans un `Essayer` dont la suite échoue reste envoyé : comme l'envoi web, c'est un effet hors de la base. Envoyer en dernier ce qui ne doit partir qu'après réussite.
- Un calcul n'envoie rien (§ 9.4).
- `Envoyer` n'est pas un mot réservé : une action déclarée « envoyer un courriel … » l'emporte.
- En forme compacte : `_envoyer_courriel _à a _objet o _depuis m _texte t`, ou `_texte_suivant` et son bloc à la place de `_texte t`.
- *(3.158)* **La langue d'un courriel** : `…, depuis le cabinet conservé, dans la langue du patient, et le texte suivant :` (avant le texte suivant), ou `…, et le texte t, en allemand.` (à la fin) : ses dates en toutes lettres, ses nombres et les messages de son échec dans cette langue ; le texte suivant lui-même ne se traduit pas encore (étape 8 du chantier 7) : § 26.6.

### 22.28 L'écran d'un objet *(3.25, implémenté le 12 novembre 2026)*
Un écran qui montre et modifie un objet conservé le dit dans son en-tête ; ses zones se lient alors aux champs du même nom, sans recopie à écrire dans un sens ni dans l'autre.
```
L'écran du salarié, « Salarié », pour un salarié, montre :
    un nom (texte),
    un taux d'occupation (nombre), 100 au départ,
    une remarque (texte), facultative, non liée,
    un bouton « Enregistrer », qui enregistre et ferme l'écran,
    un bouton « Supprimer », visible si le salarié de l'écran est présent.

Quand on clique sur « Nouveau salarié » dans l'écran du personnel :
    Ouvrir l'écran du salarié.
Quand on choisit un salarié dans l'écran du personnel :
    Ouvrir l'écran du salarié pour le salarié choisi de l'écran.
Quand on clique sur « Supprimer » dans l'écran du salarié :
    Supprimer le salarié de l'écran.
    Fermer l'écran.
```
- **`, pour un salarié,`** se place après le titre (ou à sa place) et avant `montre :`. L'entité est conservée ; l'article s'accorde (`pour une ordonnance`). Un document ou une partie ne se déclare pas ainsi. Sans cette tournure, un écran garde son sens d'avant (charte, art. 13).
- **Le titre calculé** *(3.29)* se lit une fois la classe de l'écran née : il lit l'objet, `L'écran du barème, ("Barème " suivi de l'année du barème de l'écran), pour un barème, montre :`. Relu à chaque tour, il voit l'objet chargé ; pour un écran qui s'ouvre aussi sur un nouveau, il ne lit pas un champ d'un objet absent : l'écran montrerait « Le champ « barème » est absent : … ».
- **`le salarié de l'écran`** désigne l'objet montré : celui reçu par `Ouvrir l'écran … pour …`, ou `absent` pour un nouveau, jusqu'à ce qu'il soit enregistré. Il se lit comme une zone (`visible si le salarié de l'écran est présent`), dans les événements et les actions de l'écran. Une zone ne porte pas ce nom.
- **Une zone liée** est une zone qui porte le nom d'un champ du salarié (hérités et aptitudes compris). Elle a le type du champ, sinon l'analyse refuse (« La zone « taux » est (texte), le champ « taux » du salarié est (nombre) : … ») ; un champ facultatif demande une zone facultative. Une zone qui porte ce nom sans devoir s'y lier s'écrit **`, non liée`** (`non lié` au masculin). Les autres zones restent des zones ordinaires. Les choix multiples (`des genres (genre)`) et les zones d'une partie ne se lient pas.
- **`Ouvrir l'écran du salarié pour s.`** : après les valeurs de départ des zones et avant `Quand on ouvre`, chaque zone liée reçoit le champ de `s`. `s` se lit avant l'ouverture, là où `l'écran` désigne encore celui d'où l'on vient (`le salarié choisi de l'écran`). Un `s` absent vaut un nouveau. Le chargement ne compte pas comme une modification : `si l'écran est modifié` (§ 22.6) ne s'allume qu'après une saisie. Un écran qui ne montre pas d'objet refuse `pour` ; un écran dont le nom contient déjà « pour » garde son nom entier s'il est déclaré.
- **`Enregistrer le salarié de l'écran.`** dans un événement de l'écran : un salarié absent naît des zones liées, se conserve et devient le salarié de l'écran ; présent, il reçoit les zones liées, et ses champs sans zone ne changent pas. L'écriture est celle de l'événement : un `Refuser` écrit avant n'enregistre rien, une règle (§ 16.14) ou une unicité violée annulent tout, **le salarié posé dans l'écran compris** : après le refus, le nouveau reste nouveau, et un second enregistrement ne vise pas un objet jamais conservé. Un champ obligatoire sans zone fait échouer la conservation (« Le champ « … » n'a pas de valeur : un salarié incomplet ne se conserve pas. »).
- **Un nouveau qui reçoit son contexte** *(3.30)* : ce que l'écran ne montre pas, un nouvel objet le reçoit à l'ouverture, par le bloc de création (§ 13.2) placé après `pour` :
  ```
  Quand on clique sur « Nouvel acte » dans l'écran du soin :
      Ouvrir l'écran de l'acte pour un nouvel acte :
          Le soin vaut le soin de l'écran.
          La quantité vaut 1.
  ```
  Le bloc se lit à l'ouverture, là où `l'écran` désigne encore celui d'où l'on vient : le soin est celui de l'écran du soin, sans variable globale. L'objet n'est pas conservé : il attend, comme modèle caché de l'écran, et `l'acte de l'écran` reste absent jusqu'à l'enregistrement. Les zones liées que le bloc nomme reçoivent sa valeur (la quantité, ici) ; les autres gardent leur départ. `Enregistrer l'acte de l'écran.` part du modèle au lieu d'un objet vide, y verse les zones liées, puis le conserve ; un refus annule tout, et le modèle sert encore. L'entité du bloc est celle de l'écran, ou une héritière (« L'écran « de l'acte » montre un objet « acte » : « pour » ne reçoit pas un soin. ») ; un objet `saisi` (§ 19) n'y est pas admis. En forme compacte : `_ouvrir de_l'acte _pour _nouveau acte _avec`, puis le bloc (`soin << _écran.soin`) et `_fin`.
- **`, qui enregistre et ferme l'écran`** : le bouton fait `Enregistrer le salarié de l'écran.` puis `Fermer l'écran.`, sans événement écrit, comme `qui ferme l'écran` (3.22) ; écrire aussi l'événement est refusé.
- **Un document d'un objet** *(3.32)* : un document (§ 22.12) se déclare aussi `pour une feuille` et reçoit son objet à l'ouverture, lu là où l'on est : `Le document de feuille, pour une feuille, montre :` puis `le texte le net de la feuille de l'écran`, et `Ouvrir le document de feuille pour la feuille de l'écran.` Un document n'a pas de zone : rien ne s'y lie, rien ne s'y enregistre ; `l'écran` y désigne le document. Sans `pour`, l'objet est absent (« Le champ « feuille » est absent : … » si un texte le lit). Un document qui ne montre pas d'objet refuse `pour` (« Le document « d » ne montre pas d'objet : … »). En forme compacte : `_document de_feuille _pour _une feuille`, `_ouvrir _document de_feuille _pour _écran.feuille`. Le document comme valeur (`le document de quittance`, pour un courriel) ne reçoit pas encore d'objet.
- **Les valeurs de départ.** Pour un nouveau, chaque zone part de sa propre valeur de départ, écrite dans l'écran. Les valeurs `… au départ` d'une entité ne servent qu'à la migration (§ 16.7) : un objet neuf ne les reçoit pas.
- **Une zone obligatoire lue dans `Quand on ouvre`** est exigée à l'ouverture, comme dans tout événement : pour un nouveau, l'écran montre « Remplis « Nom » : … ». Pour afficher l'objet à l'ouverture, lire son champ, `le nom du salarié de l'écran`, pas la zone.
- **Les refus.** « Accord : « pour un salarié ». » ; « « client » n'est pas une entité conservée : … » ; « Seul un écran montre un objet : … » ; « « non lié » ne sert que dans un écran « pour un … » » ; « « non liée » : le salarié n'a pas de champ « remarque » … » ; « La zone « salarié » porte le nom de l'objet de l'écran … » ; « L'écran « x » ne montre pas d'objet : … » ; « L'écran « y » montre un objet « salarié » : « pour » ne reçoit pas une valeur (texte). » ; « « qui enregistre » demande un écran qui montre un objet : … » ; « « Enregistrer » attend l'objet de l'écran, « Enregistrer le salarié de l'écran. », ou un fichier : … ».
- **Sans instruction nouvelle** : le compilateur écrit le chargement et l'enregistrement avec les instructions existantes (`LIRE_CHAMP`, `ÉCRIRE_CHAMP`, `NOUVEAU`, `INITIALISER_CHAMP`, `CONSERVER`) ; le salarié de l'écran est un champ caché de sa classe. Le format des programmes compilés ne change pas.
- En forme compacte : `_écran du_salarié « Salarié » _pour _un salarié` ; `_une remarque (texte) _facultatif _non_lié` ; `_bouton « Enregistrer » _enregistre_ferme` ; `_ouvrir du_salarié _pour _écran.salarié_choisi` ; `_enregistrer _écran.salarié`.

### 22.29 Sur un téléphone *(3.66)*

Aucune phrase nouvelle : le développeur n'écrit rien pour le téléphone, et un même écran sert le bureau et la poche (plan : `conceptions/4-telephone.md`, voie A). Le navigateur d'un téléphone ouvre l'application servie (`grym servir --sessions --reseau`, depuis le cabinet ou par un VPN) ; la page s'y adapte d'elle-même.

- **Sous 600 pixels de large** : des marges plus étroites ; les libellés au-dessus des champs, les champs sur toute la largeur, en 16 pixels ; **une liste devient une suite de fiches**, une par ligne, chaque valeur précédée du titre de sa colonne (« Localité : Bulle ») ; le choix d'une ligne reste à droite de sa fiche ; les barres d'onglets défilent ; l'agenda défile à l'horizontale, la colonne des heures restant à gauche. `côte à côte` passe l'un sous l'autre et la position libre s'empile dans l'ordre écrit, comme avant (§ 22.9).
- **Au doigt** (un écran tactile, `pointer:coarse`) : boutons, champs et menus de 44 pixels de haut au moins, cases et boutons radio de 24 pixels (WCAG 2.2, critère 2.5.5, niveau AAA, 44 × 44 ; W3C, « Understanding Success Criterion 2.5.5: Target Size (Enhanced) »).
- **Sur l'écran d'accueil.** Derrière l'aiguilleur (`--sessions`), chaque page annonce un manifeste (`/manifeste`, W3C « Web Application Manifest ») : le nom de l'application, son départ (l'adresse à jeton, ou `/` derrière `--public`), une fenêtre sans barre d'adresse ; et le logo de l'application (`Les écrans ont … le logo …`) pour icône. Le manifeste n'est servi qu'à un visiteur qui a déjà le cookie, donc qui avait déjà le jeton. `grym servir` seul, sur 127.0.0.1, n'en annonce aucun : rien à poser sur un téléphone. Comment le poser : `docs/installation-multiposte.md`, § 7.
- **Correctif, l'agenda** (§ 22.24) : il écrivait sa grille dans des attributs `style`, que la politique de sécurité des pages (`style-src 'self'`) fait ignorer par le navigateur. Dans Chrome, le 1er décembre 2026, l'agenda tombait en une seule colonne, jours et heures empilés, depuis la 2.74. De même `large de 12 caractères` (2.34), sans effet dans un navigateur. Les deux passent par des classes de la feuille de style ; aucune page servie n'écrit plus de style (essai : 364 pages servies par `test_serveur`, aucune). L'atelier et les applications fabriquées, qui ne passent pas par le navigateur, n'étaient pas touchés.
- **Pas fait** : rien n'est éprouvé sur un vrai téléphone (iPhone, Android), seulement dans Chrome sur 390 pixels de large ; le hors-ligne ; l'application et sa base sur le téléphone (voie B du plan, qui attend un mois d'usage de celle-ci) ; la transcription au téléphone (le navigateur ne transcrit pas : une dictée arrive en son, et se transcrit plus tard, § 15.8).
- **Essais** : `tests/test_serveur.c` (aucune page servie avec un style écrit ; les classes de l'agenda et de la largeur ; la feuille du petit écran et du doigt ; le titre de colonne échappé ; le manifeste avec et sans adresse d'accueil), `tests/sessions-places` (le manifeste derrière l'aiguilleur, son départ à jeton). Le code : `feuille_de_style`, `td_colonne`, `liens_accueil`, `repondre_manifeste`, `serveur_accueil` (`src/serveur.c`) ; `GRYM_ACCUEIL` (`src/aiguilleur.c`).

### 22.30 Annuler un geste *(3.67)*

```
L'écran du montage montre :
    la liste des plans conservés, par début,
    un bouton « Couper ».

L'écran du montage permet d'annuler.
```

Avec cette phrase, l'utilisateur de l'application défait son dernier geste dans cet écran, et le refait. Sans elle, rien ne change : aucun écran n'annule de lui-même (charte, art. 13). Premier chantier de `conceptions/9-hyperclap.md`, et utile à toute application.

- **La phrase** se déclare au premier niveau, après l'écran, une fois par écran. Un écran inconnu : « « du néant » n'est pas un écran : déclare-le avant, avec « L'écran du néant montre : ». » Deux fois : « « L'écran du montage permet d'annuler. » se déclare une seule fois : c'est déjà dit, ligne 13. » Un document n'annule rien : la phrase ne vaut que pour `L'écran …`. Aucun mot réservé : `permet d'annuler` ne compte qu'ainsi placé, en fin de phrase après `L'écran X`.
- **Un geste**, c'est un événement de l'écran (un clic, un choix, une zone validée, un objet déplacé dans un agenda), de l'instant où il part jusqu'à ce que l'écran attende de nouveau. Il comprend donc ce que font les écrans qu'il ouvre : `Ouvrir` valide ce qui précède (§ 22.3), mais le geste, lui, ne se clôt qu'au retour. Un événement refusé n'écrit rien (§ 22.3) et ne compte pas.
- **Ce qui se défait** : tout ce que le geste a laissé dans la base, et rien d'autre. Les objets créés, modifiés, supprimés (ils reviennent, avec leurs liaisons), les champs multiples gagnés et perdus (§ 16.13), les fichiers et les images rangés dans la base, les lignes du journal d'une entité journalisée (§ 16.19 : l'historique ne garde aucune trace du geste défait). Les variables du programme et ce qui est tapé dans les zones ne bougent pas.
- **Ce qui ne se défait pas, et arrête la remontée.** Un geste réussi qui a écrit un fichier sur le disque (`Enregistrer`, `Exporter`, `Sauvegarder`), envoyé à un service web (§ 22.18 ; une lecture ne compte pas), envoyé un courriel (§ 22.27), lancé une commande (§ 15.10), parlé à un port série ou restauré la base ne s'annule pas : ce qui est parti est parti. La pile se vide alors ; on ne remonte pas au-delà, pour ne pas laisser dehors un document dont la base ne saurait plus rien.
- **La pile vit le temps de l'écran.** Fermé puis rouvert, l'écran n'a plus rien à défaire. Elle garde les 100 derniers gestes. Un geste nouveau efface ce qui se refaisait.
- **Plusieurs postes** (§ 16.6). Défaire, c'est remettre la base comme le geste l'avait trouvée. Si un autre poste a changé entre-temps ce que le geste avait écrit, rien n'est défait, même à moitié : « Ce geste ne s'annule plus : ce qu'il avait écrit a changé depuis. », et la pile se vide.
- **L'écran d'un objet** (§ 22.28). Défaire le geste qui a fait naître `l'œuvre de l'écran` la rend absente : l'écran est de nouveau celui d'une œuvre à naître, ses zones gardent ce qu'on y a tapé. Refait, l'objet revient et l'écran le retrouve.
- **Dans l'atelier et les applications** : Ctrl+Z défait (Cmd+Z sous macOS), la touche de « Refaire » du système refait (Ctrl+Y sous Windows, Cmd+Maj+Z sous macOS, Ctrl+Maj+Z sous Linux). Dans une zone de texte qui a le curseur, Ctrl+Z reste celui de la frappe. **Dans le navigateur** : deux boutons sur la ligne du titre, « Annuler » et « Refaire », éteints tant qu'il n'y a rien. Sans geste : « Rien à annuler. », « Rien à refaire. » Dans un écran qui ne le permet pas, rien n'est offert.
- **Dans un scénario** (§ 9.7) : `On annule dans l'écran du montage.`, `On refait dans l'écran du montage.`
- **Ce qu'il ne fait pas** : nommer les gestes (« Annuler : Couper »), garder la pile d'un jour à l'autre, annuler d'office dans tous les écrans, défaire dans la page pour apprendre (WebAssembly : SQLite y est compilé sans son relevé des changements). L'annulation s'appuie sur l'extension « session » de SQLite, compilée avec lui (`SQLITE_ENABLE_SESSION`, `SQLITE_ENABLE_PREUPDATE_HOOK`).
- En forme compacte : `_annulable du_montage`.

### 22.31 La ligne de temps *(3.69)*

Une liste montrée en pistes : chaque objet sur sa piste, à son début, sur sa durée. Le temps se compte en images, des nombres entiers. Deuxième élément du chantier 9 (`conceptions/9-hyperclap.md`) ; elle sert à tout ce qui se range dans le temps sur plusieurs lignes, un montage d'abord.

```
Un plan, conservé, a :
    un nom (texte),
    une piste (nombre entier),
    un début (nombre entier),
    une durée (nombre entier).

L'écran du montage montre :
    la liste des plans conservés, par début, avec la piste, le début, la durée et le nom, en ligne de temps.

Quand on déplace un plan dans l'écran du montage :
    Si la piste d'arrivée de l'écran > 3, refuser « Il n'y a que trois pistes. ».
    La piste du plan devient la piste d'arrivée de l'écran.
    Le début du plan devient le début d'arrivée de l'écran.

Quand on retaille un plan dans l'écran du montage :
    Le début du plan devient le début d'arrivée de l'écran.
    La durée du plan devient la durée d'arrivée de l'écran.
```

- **`, en ligne de temps`** suit les colonnes d'une liste, à la place de `, en cartes` ou de `, en agenda` : « Une liste n'a qu'une présentation : en cartes, en agenda ou en ligne de temps. » Ses trois premières colonnes sont **la piste, le début et la durée** ; les suivantes s'écrivent dans le bloc de l'objet. Moins de trois colonnes : « Une ligne de temps place par ses trois premières colonnes : la piste, le début et la durée. »
- **La piste** est un nombre entier, 1 pour la première. **Le début et la durée** sont des nombres entiers d'images. La cadence, qui fait d'un nombre d'images une durée lisible, n'est pas encore dite à la ligne de temps : elle viendra avec l'aperçu.
- **`Quand on déplace un plan dans l'écran X :`** : l'objet glissé puis lâché ailleurs. Dans le corps, `la piste d'arrivée de l'écran` et `le début d'arrivée de l'écran` disent où. C'est la phrase de l'agenda (§ 22.24), avec d'autres valeurs d'arrivée.
- **`Quand on retaille un plan dans l'écran X :`** : un bord de l'objet tiré, pour le raccourcir ou l'allonger. `le début d'arrivée de l'écran` et `la durée d'arrivée de l'écran` disent ce que le geste propose ; un bord droit tiré laisse le début où il est. Sur un écran dont aucune liste n'est en ligne de temps : « L'écran « du montage » n'a pas de ligne de temps de « plan ». »
- **`Quand on déplace une image clé d'un plan dans l'écran X :`** *(3.151)* : un losange d'image clé tiré dans l'objet, puis lâché. `l'image clé de départ de l'écran` dit la clé tirée, `l'image clé d'arrivée de l'écran` l'image où on la lâche, des nombres entiers d'images comptées depuis le début de l'objet ; l'arrivée reste dans l'objet (de 0 à sa durée). La ligne de temps de l'écran dit ses images clés (voir « Les images clés », plus bas), sinon : « L'écran « du montage » n'a pas d'images clés sur sa ligne de temps de « plan » : « …, en ligne de temps, les images clés par le relevé des clés ». » ; sans ligne de temps, le refus de `retaille`. Un seul objet : « Un seul objet : « Quand on déplace une image clé d'un plan dans … ». ». `Quand on déplace un plan` reste ce qu'il était. Forme compacte : `_quand _déplace_clé _un plan _dans du_montage`.
- **La touche tenue** *(3.146)* : dans un déplacement et une retaille, `la touche d'arrivée de l'écran` dit les touches tenues au lâcher, en texte : « Ctrl », « Maj », « Alt », jointes par « + » dans cet ordre (« Ctrl+Maj »), ou « » sans touche. Le programme en tire le geste qu'il veut : dans L'HyperClap, Alt sur un bord fait un roll, Alt en glissant un slip, Maj en glissant un slide. Sur un Mac, Ctrl est la touche Cmd. Un scénario ne tient pas de touche : la valeur y reste « ». En forme compacte : `_écran.touche_d'arrivée`.
- **`Quand on fond un plan dans l'écran X :`** *(3.124)* : une poignée de fondu de l'objet tirée, ou cliquée deux fois. `le fondu d'entrée d'arrivée de l'écran` et `le fondu de sortie d'arrivée de l'écran` disent ce que le geste propose, en images : celui de la poignée touchée a changé, l'autre est celui que l'objet avait. La ligne de temps de l'écran dit ses fondus (voir « Les fondus », plus bas), sinon : « L'écran « du montage » n'a pas de fondus sur sa ligne de temps de « plan » : « …, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir ». » ; sans ligne de temps, le refus de `retaille`. Un seul objet : « Un seul objet : « Quand on fond un plan dans … ». »
- **Le programme décide.** Le geste ne change rien de lui-même : la règle s'écrit dans l'événement, et s'exécute au lâcher, dans une transaction. Elle écrit ce qu'elle veut (le plan, ses voisins, les plans liés), refuse (`Refuser « … »` : l'objet revient) ou demande. Pendant le geste, le programme n'est pas appelé.
- Avec `L'écran du montage permet d'annuler.` (§ 22.30), un déplacement, une retaille et un fondu *(3.124)* sont des gestes qu'on défait.
- Les trois valeurs d'arrivée, et les deux des fondus *(3.124)*, sont des nombres entiers ; elles gardent leur valeur jusqu'au geste suivant.
- **Les pistes nommées** *(3.91)* : `…, en ligne de temps, les pistes nommées par le nom de la piste`. Un champ, écrit comme une colonne (un champ de l'objet, ou le champ d'un objet qu'il désigne), qui nomme la piste de chaque objet. La ligne de temps l'écrit en tête de la piste, à la place de son numéro ; le premier objet de la piste la nomme ; une piste sans objet garde son numéro. Le nom n'est pas écrit sur l'objet. Dans la console et le navigateur, où la ligne de temps est une liste, il en est la dernière colonne. Refus : un champ inconnu (« Colonne « la couleur de la piste » : un champ de « plan », ou le champ d'un objet qu'il désigne (« le nom de la piste »). »), sans `par` (« Forme attendue : « , les pistes nommées par le nom de la piste ». »), deux fois (« Les pistes se nomment une seule fois. »), sur une liste qui n'est pas en ligne de temps (« Les pistes se nomment sur une ligne de temps : … »).
- **Les couleurs** *(3.97)* : `…, en ligne de temps, les couleurs selon la nature`. Un champ à valeurs colorées (§ 16.15 : `une nature (« vidéo » en bleu, « image » en turquoise ou « carton » en violet)`), écrit comme une colonne ; chaque objet prend la couleur de sa valeur, comme Le Clap colore un plan selon ce qu'il est. Un objet sans valeur, ou dont la valeur n'a pas de couleur, garde la couleur de sa piste. Après les pistes nommées, s'il y en a : « Les pistes se nomment avant les couleurs : … ». La valeur n'est pas écrite sur l'objet ; dans la console et le navigateur, elle est la dernière colonne, en étiquette. Refus : un champ inconnu (« Colonne « la teinte » : … »), sans `selon` (« Forme attendue : « , les couleurs selon la nature ». »), deux fois (« Les couleurs se disent une seule fois. »), hors d'une ligne de temps (« Les couleurs se disent sur une ligne de temps : … »). Dans l'atelier, les sept couleurs d'étiquette prennent les teintes des plans de Le Clap.
- **Les fondus** *(3.124)* : `…, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant et le fondu sortant`. Forme : `, les fondus par <champ> et <champ>`, suivie, si l'on veut, de `, ou par <champ> et <champ>`. Chaque champ s'écrit comme une colonne (un champ de l'objet, ou le champ d'un objet qu'il désigne) et compte des images : un nombre entier. Chaque objet porte alors deux poignées, l'entrée et la sortie ; les tirer, ou les cliquer deux fois, déclenche `Quand on fond un plan`, et le programme décide. La première paire vaut pour un objet dont l'un des deux champs au moins est présent ; sinon c'est la seconde, si elle est dite ; un champ absent vaut 0. Après les pistes nommées et les couleurs, avant la coupe, une seule fois, sur une liste en ligne de temps. Refus : mal écrite (« Forme attendue : « , les fondus par l'ouverture au noir et la fermeture au noir ». », « Forme attendue : « , ou par le fondu entrant et le fondu sortant ». »), un champ inconnu (« Colonne « la teinte » : un champ de « plan », ou le champ d'un objet qu'il désigne (« le nom de la piste »). »), un champ qui n'est pas un nombre entier (« Un fondu se compte en images : « le nom » n'est pas un nombre entier. »), deux fois (« Les fondus se disent une seule fois. »), hors d'une ligne de temps (« Les fondus se disent sur une ligne de temps : « …, avec la piste, le début, la durée et le nom, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir ». »), à la mauvaise place, avant les pistes nommées ou les couleurs, ou après la coupe (« Les fondus se disent après les couleurs et avant la coupe : « …, en ligne de temps, les couleurs selon la nature, les fondus par l'ouverture au noir et la fermeture au noir, la coupe par « Couper » ». »). Les valeurs ne sont pas écrites sur l'objet ; dans la console et le navigateur, où la ligne de temps est une liste, ce sont ses deux ou quatre dernières colonnes. Dans l'atelier : deux poignées rondes en haut de chaque objet assez large, un dégradé noir sur la largeur de chaque fondu (`docs/atelier.md`, 1.118). Forme compacte : `_fondus ouverture_au_noir ; fermeture_au_noir`, puis `_ou fondu_entrant ; fondu_sortant` pour la seconde paire ; les champs s'y écrivent comme celui de `_couleurs nature` (`piste.nom` pour le champ d'un objet désigné). Décision du 6 décembre 2026 (une clause sur la liste, et un événement dont le programme écrit la règle).
- **Les images clés** *(3.151)* : `…, en ligne de temps, les images clés par le relevé des clés`. Forme : `, les images clés par <champ>`. Le champ s'écrit comme une colonne (un champ de l'objet, ou le champ d'un objet qu'il désigne) ; c'est un texte, les images où l'objet a une clé, comptées depuis son début, séparées par `;` (`« 0;45;90 »` ; une image hors de l'objet, ou qui ne se lit pas, ne se montre pas). Chaque clé se montre en losange au bas de l'objet ; le tirer dans l'objet, puis le lâcher, déclenche `Quand on déplace une image clé d'un plan` (voir plus haut), et le programme décide. Après les plans dessinés, avant la coupe, une seule fois, sur une liste en ligne de temps. Refus : mal écrite (« Forme attendue : « , les images clés par le relevé des clés ». »), un champ inconnu (« Colonne « la teinte » : un champ de « plan », ou le champ d'un objet qu'il désigne (« le nom de la piste »). »), un champ qui n'est pas un texte (« Les images clés se lisent dans un texte, des images séparées par « ; » : « la durée » n'en est pas un. »), deux fois (« Les images clés se disent une seule fois. »), hors d'une ligne de temps (« Les images clés se disent sur une ligne de temps : « …, avec la piste, le début, la durée et le nom, en ligne de temps, les images clés par le relevé des clés ». »), à la mauvaise place, avant les fondus ou les plans dessinés, ou après la coupe (« Les images clés se disent après les plans dessinés et avant la coupe : « …, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, les images clés par le relevé des clés, la coupe par « Couper » ». »). La valeur n'est pas écrite sur l'objet ; dans la console et le navigateur, c'est la dernière colonne de la liste. Dans l'atelier : `docs/atelier.md`, 1.146. Forme compacte : `_clés relevé_des_clés`. Décision du 7 décembre 2026 (les losanges sur la ligne de temps, les clés posées ailleurs par le programme).
- **Les plans dessinés** *(3.136)* : `…, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse`. Trois colonnes, écrites comme les autres (un champ de l'objet, ou le champ d'un objet qu'il désigne) : **le chemin du fichier** de l'objet (un texte, ou une vidéo, § 15.11), **son entrée** (le nombre d'images du fichier qui précèdent l'objet : un nombre entier) et **sa vitesse** (un nombre, ou un nombre entier). La ligne de temps dessine alors sur chaque objet ce que Le Clap y dessine : une image, répétée sur sa longueur ; une vidéo, ses vignettes, chacune celle du passage du fichier qu'elle couvre (l'entrée et la vitesse comptées), et, si elle a du son, sa forme d'onde dans une bande en bas ; un son, sa forme d'onde sur toute la hauteur, et l'enveloppe de ses fondus s'il y en a. Le calcul (de 2 à 16 vignettes, une toutes les 1,5 seconde environ ; une crête par centième de seconde) se fait en arrière-plan, une fois par fichier, et se garde : l'objet garde la couleur de sa piste tant qu'il n'est pas prêt, ou si son fichier manque. Sans chemin (un carton, un titre), rien ne se dessine. Il faut la cadence, que donne l'aperçu de l'écran (§ 22.32) : sans aperçu, rien ne se dessine. Un chemin relatif part du dossier du programme, `~/` du dossier de l'utilisateur. Le volume ne change pas la hauteur de l'onde, contrairement à Le Clap. Après les fondus, avant la coupe, une seule fois, sur une liste en ligne de temps. Refus : mal écrite (« Forme attendue : « , les plans dessinés d'après le chemin du média, l'entrée et la vitesse ». »), un champ inconnu (« Colonne « la teinte » : un champ de « plan », ou le champ d'un objet qu'il désigne (« le nom de la piste »). »), un chemin qui n'est ni un texte ni une vidéo (« Un plan se dessine d'après le chemin de son fichier : « le poids du média » n'est ni un texte ni une vidéo. »), une entrée qui n'est pas un nombre entier (« L'entrée se compte en images : « la vitesse » n'est pas un nombre entier. »), une vitesse qui n'est pas un nombre (« La vitesse est un nombre : « le nom » n'en est pas un. »), deux fois (« Les plans se dessinent une seule fois. »), hors d'une ligne de temps (« Les plans se dessinent sur une ligne de temps : « …, avec la piste, le début, la durée et le nom, en ligne de temps, les plans dessinés d'après le chemin du média, l'entrée et la vitesse ». »), à la mauvaise place, avant les pistes nommées, les couleurs ou les fondus, ou après la coupe (« Les plans se dessinent après les fondus et avant la coupe : « …, en ligne de temps, les fondus par l'ouverture au noir et la fermeture au noir, les plans dessinés d'après le chemin du média, l'entrée et la vitesse, la coupe par « Couper » ». »). Les trois valeurs ne sont pas écrites sur l'objet ; dans la console et le navigateur, ce sont les trois dernières colonnes de la liste. Dans l'atelier : `docs/atelier.md`, 1.121 ; le calcul : `grym-film dessiner` (`docs/film.md`, § 3 bis). Forme compacte : `_dessin média.chemin ; entrée ; vitesse`. Décision du 6 décembre 2026 (une seule clause pour les vignettes et l'onde : la ligne de temps choisit selon le fichier).
- **La coupe** *(3.106)* : `…, en ligne de temps, la coupe par « Couper »`. L'onglet de la tête de lecture, en haut de son trait, s'élargit et porte des ciseaux : cliqué sans glisser, il fait le clic du bouton « Couper » de l'écran, question de confirmation comprise ; glissé, il mène la tête comme la règle. Le programme décide de ce qui se coupe, dans l'événement du bouton. La clause vient en dernier, après les pistes nommées, les couleurs et les fondus (« La coupe se dit en dernier : … » ; des fondus dits après elle : « Les fondus se disent après les couleurs et avant la coupe : … ») et une seule fois (« La coupe se dit une seule fois. ») ; le bouton est un bouton de l'écran (« « la coupe par « Trancher » » : l'écran n'a pas de bouton « Trancher ». ») ; sans ligne de temps : « La coupe se dit sur une ligne de temps : … » ; mal écrite : « Forme attendue : « , la coupe par « Couper » » (le bouton de l'écran que clique l'onglet de la tête de lecture). ». Sans aperçu dans l'écran, la ligne de temps n'a pas de tête, donc pas d'onglet. Dans le navigateur, sans effet. Forme compacte : `_coupe « Couper »`. Décision du 4 décembre 2026 (une clause sur la liste, plutôt qu'un événement « Quand on coupe »).
- **Toutes les pistes** *(3.109)* : `…, en ligne de temps sur les pistes conservées dont le projet est le projet de l'écran, par rang, les pistes nommées par le nom de la piste`. Sans cette liste, la ligne de temps ne dessine que les pistes qui portent un objet, et une rangée vide de plus ; avec elle, chaque piste de la liste, même vide, à son rang et sous son nom, et rien de plus. `sur les …` suit `en ligne de temps` sans virgule ; c'est une recherche ordinaire (`dont …`, § 16), triée par `, par <champ>` (un champ, croissant). Ses objets sont ceux que lit la première colonne de la ligne de temps (« le rang de la piste » : des pistes) : « « sur les plans » : la première colonne de la ligne de temps, et le nom des pistes, se lisent sur un objet de cette liste (« le rang de la piste », « le nom de la piste »). ». Mal écrite : « Forme attendue : « , en ligne de temps sur les pistes conservées dont le projet est le projet de l'écran, par rang ». ». Elle se relit comme une liste, à chaque tour. Dans le navigateur, elle ne se montre pas. Forme compacte : `_ligne_de_temps _sur piste _conservé _dont projet _est _écran.projet _par rang`. Décision du 4 décembre 2026 (« une liste complète »).
- **Où.** Dans l'atelier et les applications fabriquées, la ligne de temps se dessine (2 décembre 2026, `docs/atelier.md`) : une bande par piste, plus une vide en dessous pour poser sur une nouvelle piste ; un clic choisit un objet, le glisser le dépose, un bord tiré le retaille, une poignée de fondu tirée règle son fondu *(3.124)* ; pendant le geste, l'objet s'aimante au début et aux bords des autres objets, à 8 pixels près ; Ctrl et la molette changent l'échelle. Dans la console et le navigateur, une ligne de temps se montre comme une liste ordinaire, où l'on choisit un objet ; les gestes (déplacer, retailler, fondre) se jouent dans un scénario (§ 9.7). Une liste en ligne de temps ne se publie pas (§ 24).
- Forme compacte : `_liste plan _conservé _par début _avec piste ; début ; durée ; nom _ligne_de_temps` (avec les pistes nommées : `… _ligne_de_temps _pistes piste.nom`, 3.91 ; avec les couleurs : `… _couleurs nature`, 3.97 ; avec les fondus : `… _fondus ouverture_au_noir ; fermeture_au_noir _ou fondu_entrant ; fondu_sortant`, après les couleurs, 3.124 ; la coupe, `_coupe « Couper »`, à la fin) ; `_quand _déplace _un plan _dans du_montage`, `_quand _retaille _un plan _dans du_montage`, `_quand _fond _un plan _dans du_montage` (3.124).

### 22.32 L'aperçu *(3.76)*

L'image du montage à la tête de lecture, et sa lecture. Cinquième étape du chantier 9 (`conceptions/9-hyperclap.md`, H5) ; il suit la ligne de temps de son écran.

```
Un média, conservé, a : un chemin (texte), une cadence (nombre entier).
Un plan, conservé, a :
    une piste (nombre entier), un début (nombre entier), une durée (nombre entier),
    un média, une entrée (nombre entier), une vitesse (nombre).

L'écran du montage montre :
    la liste des plans conservés, par début, avec la piste, le début et la durée, en ligne de temps,
    l'aperçu de la ligne de temps, avec le chemin du média, l'entrée, la vitesse et la cadence du média, à la tête de lecture,
    une tête de lecture (nombre entier), 0 au départ.
```

- **`l'aperçu de la ligne de temps, avec …, à …`** est un élément d'écran. Il montre la liste en ligne de temps de son écran : mêmes objets, même filtre, même tri. *(3.82)* Il s'écrit **avant ou après elle** : avant, il se montre au-dessus, comme sur un banc de montage. Sur un écran qui n'a pas de ligne de temps : « L'aperçu montre la ligne de temps de son écran : il lui en faut une, … ». Un écran n'a qu'un aperçu : « Un écran n'a qu'un aperçu. »
- **Ses champs se nomment, dans un ordre fixe** : le fichier (un texte, le chemin du média), l'entrée (un nombre entier d'images : où le plan commence dans son média), puis, s'il les faut, la vitesse (1 si on la tait) et la cadence (en images par seconde, 30 si on la tait ; « 30000/1001 » se lit aussi). De deux à quatre champs : « L'aperçu lit de deux à quatre champs de chaque plan : le fichier, l'entrée, puis la vitesse et la cadence, s'il les faut. … » Un champ s'écrit comme une colonne de liste : un champ de l'objet, ou le champ d'un objet qu'il désigne (`le chemin du média`). Un champ inconnu : « « x » : un champ de « plan », ou le champ d'un objet qu'il désigne (« le chemin du média »). » La cadence est lue sur le premier plan : un montage n'en a qu'une.
- **`à la tête de lecture`** nomme une zone de l'écran, en nombre entier : elle mène l'aperçu, et l'aperçu la mène. Taper une image dans la zone y amène l'aperçu ; lire avance la zone. Elle se lit et s'écrit dans les règles comme toute zone (`la tête de lecture de l'écran`). Une zone absente, ou qui n'est pas en nombre entier : « L'aperçu se règle sur une zone de son écran en nombre entier : « x » n'en est pas une. « une tête de lecture (nombre entier) ». »
- **Le programme n'est pas appelé.** L'aperçu ne choisit rien, ne déclenche aucun événement, et ne change pas `le plan choisi de l'écran`, qui reste celui de la ligne de temps.
- **Ce qu'il montre.** Les plans dont le fichier se lit, chaque piste par-dessus la suivante (la piste 1 en haut) ; une image fixe (PNG, JPEG) tient toute la durée de son plan. Un plan sans fichier (un titre, un carton) n'est pas rendu ; un fichier introuvable non plus, et l'aperçu en donne le compte. La vitesse se lit, mais n'est pas encore appliquée ; les fondus non plus. Le son se joue pendant la lecture.
- **Où.** Dans l'atelier et les applications fabriquées, s'ils sont construits avec GStreamer Editing Services (GES, 1.24 essayé) : l'image, et dessous la barre de transport (au début, une image avant, « Lire », une image après, à la fin) avec le temps écrit comme dans Le Clap, en minutes, secondes et images, « 0:06.20 / 0:25.08 ». *(atelier 1.40)* La ligne de temps du même écran dessine la tête de lecture, que sa règle cliquée ou parcourue déplace ; l'espace lit et arrête, les flèches avancent d'une image (d'une seconde avec Maj), Début et Fin vont aux bouts, + et - étirent ou resserrent la ligne de temps, tant qu'on n'écrit pas dans une zone. L'aperçu et la ligne de temps sont sombres quel que soit le thème, aux couleurs de Le Clap. Construits sans, l'aperçu le dit à sa place. Le navigateur (`grym servir`) écrit « Aperçu : dans l'atelier seulement. » ; la console l'ignore.
- Forme compacte : `_aperçu _avec chemin.média ; entrée _à « la tête de lecture »`.
- **L'aperçu du film** *(3.100)* : `l'aperçu du film, d'après le montage écrit du projet de l'écran, à la tête de lecture`. Il ne lit plus des champs de chaque plan : `d'après` nomme une valeur, le texte d'un montage entier (un « .clap » version 2, `docs/clap-2.md`), relue à chaque tour comme un texte calculé (§ 22.1). L'atelier la confie au moteur du film (`docs/film.md`) : ce que le film rend, l'aperçu le montre (la retouche, le placement, le fond vert, les titres, les cartons, les fondus, la vitesse, les effets du son), en 540 lignes. La valeur s'écrit comme toute valeur, un calcul le plus souvent ; un calcul ne dépend pas du jour, l'écran le lui donne (`… du projet de l'écran et d'aujourd'hui`). Tout le reste vaut pour lui comme pour l'autre : il demande la ligne de temps de son écran, avant ou après lui ; sa tête est une zone en nombre entier ; un écran n'a qu'un aperçu ; il ne déclenche rien. Un montage illisible ou vide laisse l'aperçu noir ; un média sans fichier est compté. Refus : sans `d'après` ou sans valeur, « Forme attendue : « l'aperçu du film, d'après le montage écrit du projet de l'écran, à la tête de lecture ». » ; une valeur mal écrite, « « d'après » attend une valeur, le texte d'un montage : … ». Le navigateur écrit « Aperçu : dans l'atelier seulement. », comme pour l'autre. Forme compacte : `_aperçu _film montage_écrit(_écran.projet ; _aujourd'hui) _à « la tête de lecture »`. Décision du 4 décembre 2026. *(3.141)* **Seul** : sur un écran « pour un … » qui n'a pas de ligne de temps, l'aperçu du film se pose seul ; il montre le montage à sa tête, comme l'autre, sans plans à suivre (`l'aperçu du film, d'après le montage écrit du projet de la piste du plan de l'écran et d'aujourd'hui, à la tête de lecture`). Ailleurs, sans ligne de temps : « … ; ou, seul, sur un écran « pour un … », l'aperçu du film montre le montage à sa tête. ». Décision du 6 décembre 2026, pour les réglages d'un plan de L'HyperClap.
- **La voix off** *(3.115)* : `…, à la tête de lecture, qui enregistre la voix dans la prise de voix`. La clause suit la tête, sur l'un ou l'autre aperçu, et nomme une zone `(son)` de l'écran. Dans l'atelier et les applications, un micro paraît dans la barre de lecture : un clic lance la prise et le film, **sans son** (le micro n'entend pas le film) ; un second clic arrête les deux, ramène la tête au départ de la prise, puis la zone reçoit la voix, et `Quand on change la prise de voix dans l'écran … :` se joue, la tête là où la voix commence. Zone inconnue : « l'écran n'a pas de zone « panier » » ; zone d'un autre type : « il y faut une zone (son) ». Forme compacte : `_aperçu _film … _à « la tête de lecture » _voix « la prise de voix »`.

## 23. Échéances *(3.50 : les phrases ; 3.51 : le calendrier ; 3.52 : une occurrence jouée, une fois ; 3.53 : le veilleur ; 3.54 : le dossier surveillé)*

Un programme agit quand quelqu'un clique ; une échéance le fera agir à une heure dite, sans personne. Ce chantier se livre par étapes. La 3.50 en pose la première : les phrases s'écrivent, s'analysent, se refusent, s'impriment et se compilent ; aucune échéance ne s'y exécutait. Aujourd'hui encore, ni `grym lancer`, ni `grym exemples`, ni une session de `grym servir`, ni l'atelier ne jouent leur bloc, et un programme qui en a s'y exécute exactement comme sans elles. La 3.51 ajoute le calendrier (quelle est la dernière occurrence due, quelle est la prochaine) et `grym echeances`, qui le montre (§ 23.5). La 3.52 ajoute la mémoire de ce qui a été fait, le rattrapage, l'échec écrit dans la base et montré à la prochaine ouverture, et les gestes de scénario qui font passer le temps (§ 23.6) ; seuls les scénarios y jouaient des occurrences. La 3.53 ajoute le veilleur (§ 23.7) : `grym veiller`, un processus qui joue chaque occurrence à son heure, sans personne ; `grym servir` et l'aiguilleur le lancent pour un programme qui a des échéances. La 3.54 ajoute le dossier surveillé (§ 23.8) : `Quand un fichier arrive dans « à traiter » :`, joué par le même veilleur, une fois par fichier.

```
Chaque jour ouvrable à 7:00 :
    La limite vaut la date prévue − 30.
    Pour chaque facture conservée dont l'état ≠ « réglée » et la date ≤ la limite :
        Préparer le rappel de la facture.

Toutes les 15 minutes :
    Relire les réservations.

Le 1er de chaque mois à 6:00 :
    Facturer les abonnements du mois de la date prévue.
```

### 23.1 Les tournures

Au premier niveau, suivies de `:` et d'un bloc indenté, comme un événement. Le bloc se lit comme une action sans paramètre (§ 9.2).

| Phrase | Quand | Forme compacte |
|---|---|---|
| `Chaque jour à 7:00 :` | tous les jours | `_chaque_jour 7:00` |
| `Chaque jour ouvrable à 7:00 :` | du lundi au vendredi (les fériés ne sont pas retirés, § 14.6) | `_chaque_jour_ouvrable 7:00` |
| `Chaque lundi à 8:00 :`, de `lundi` à `dimanche` | une fois par semaine | `_chaque_semaine lundi 8:00` |
| `Chaque heure :` | à chaque heure pile | `_chaque_heure` |
| `Toutes les 2 heures :` | 0:00, 2:00, 4:00… | `_toutes_les 2 _heures` |
| `Toutes les 15 minutes :`, `Toutes les minutes :` | 0:00, 0:15, 0:30… | `_toutes_les 15 _minutes`, `_toutes_les _minutes` |
| `Le 1er de chaque mois à 6:00 :`, `Le 15 …` | une fois par mois | `_chaque_mois 1 6:00` |

- **Les intervalles tombent juste** : ils partent de minuit et divisent l'heure ou le jour. Minutes : 1, 2, 3, 4, 5, 6, 10, 12, 15, 20 ou 30 ; heures : 1, 2, 3, 4, 6, 8 ou 12. La minute est la plus petite unité : une échéance n'est pas une minuterie (§ 22.2).
- **Le jour du mois** va de 1 à 31 ; le 29, le 30 et le 31 tomberont le dernier jour d'un mois plus court, selon la règle du § 14.2.
- **La forme canonique** écrit `Le 1er` (pour `Le 1 de chaque mois`), l'heure sans zéro devant (`7:00`), et `Chaque heure :` pour `Toutes les heures :` ou `Toutes les 1 heure :`, qui disent la même chose.
- **Aucun mot réservé.** `chaque`, `toutes`, `jour`, `heure`, `prévue` ne comptent qu'ainsi placés. `Chaque jour conservé vérifie :` reste une règle (§ 16.14) si `jour` est une entité conservée, puisque la règle exige `conservé` après le nom ; une variable `jour` garde son sens hors du bloc. `Toutes les 10 secondes dans l'écran de veille :` reste une minuterie (§ 22.2) : c'est `dans l'écran` qui les départage.

### 23.2 Ce que le bloc voit

- **Comme un scénario** (§ 9.7) : les déclarations du programme (entités, types, formules, écrans) et la base ; jamais les variables du programme, puisqu'une échéance sera une exécution à part. « « total » est une variable du programme : une échéance ne la voit pas. Crée-la dans le bloc, ou lis la base. » Une création dans le bloc fait un nom à lui (`Le total vaut 4.`).
- **`la date prévue`, `l'heure prévue`** : le jour et l'heure de l'occurrence jouée, qui différeront d'`aujourd'hui` et de `maintenant` quand une occurrence manquée se rattrapera. Ailleurs qu'une échéance : « « la date prévue » ne vaut que dans une échéance (« Chaque jour à 7:00 : »). » Un nom déclaré `date prévue` l'emporte, un champ aussi (`la date prévue de la visite`, `dont la date prévue = aujourd'hui`). Forme compacte : `_date_prévue`, `_heure_prévue`. L'instruction `PREVUE` (docs/vm.md) les lit ; tant qu'aucune échéance n'est jouée, elle rend le moment de l'exécution.
- **`aujourd'hui` et `maintenant`** restent l'horloge, comme partout (§ 14.3, § 14.7).
- **Ni question, ni écran** : personne ne sera devant l'écran. `la réponse à …`, `un nouveau client saisi` et `Saisir à nouveau` : « Une échéance ne pose pas de question : personne n'est devant l'écran. » ; `Ouvrir` (un écran, une fiche, un document, un fichier) : « Une échéance n'ouvre rien : personne ne le verrait. Fabrique le document et range-le : « L'exemplaire du r devient le document de rappel. » » ; `de l'écran` : le refus de tout bloc hors d'un événement (§ 22.2).

### 23.3 Les refus

- `Chaque jour :` : « Chaque jour à quelle heure ? « Chaque jour à 7:00 : ». » ; de même `Chaque jour ouvrable :`, `Chaque mardi :` (« … « Chaque mardi à 8:00 : ». ») et `Le 1er de chaque mois :` (« … « Le 1er de chaque mois à 6:00 : ». »).
- `Chaque heure à 7:00 :` : « « Chaque heure » bat à l'heure pile, sans « à » ; pour une heure fixe : « Chaque jour à 7:00 : ». »
- `Toutes les 7 minutes :` : « 7 minutes ne tombent pas juste dans une heure : 1, 2, 3, 4, 5, 6, 10, 12, 15, 20 ou 30 minutes. » ; `Toutes les 5 heures :` : « 5 heures ne tombent pas juste dans un jour : 1, 2, 3, 4, 6, 8 ou 12 heures. »
- `Toutes les 10 secondes :` sans écran : « Une échéance se compte en minutes : « Toutes les 10 secondes » ne vaut que dans un écran ouvert (« Toutes les 10 secondes dans l'écran de veille : »). »
- `Le 32 de chaque mois à 6:00 :` : « Un jour du mois va de 1 à 31 ; le 29, le 30 et le 31 tombent le dernier jour des mois plus courts. »
- Deux fois la même échéance : « « Chaque jour à 7:00 » existe déjà (ligne 1) : réunis les deux blocs. »
- Une échéance s'écrit dans le programme, pas dans un fichier utilisé (§ 21), qui ne déclare que des formules et des entités : « « autre.grym » contient une phrase qui s'exécute (ligne 1) : seul un fichier de déclarations s'utilise. »
- Sans deux-points : « « : » attendu : une échéance s'écrit en bloc. » ; dans un bloc : le refus de toute formule hors du premier niveau.

### 23.4 Ce que fait la machine aujourd'hui

- Le compilateur fait de chaque échéance une action sans paramètre, sous un nom réservé qu'aucune source ne peut écrire (`\x01échéance` suivi de sa clé, la forme canonique en minuscules, l'heure sur deux chiffres : `chaque jour à 07:00`). Le programme ne l'appelle pas. Ses erreurs de compilation se voient donc, avec `grym verifier` aussi (§ 11.3), et un hôte pourra la jouer sans recompiler.
- `grym-arbre` la montre ainsi : `(échéance «chaque jour à 07:00» (bloc …))`.
- Pas encore (3.54) : les échéances jouées par l'application ouverte (celles qui envoient un courriel, une requête, ou transcrivent), les échecs montrés dans l'atelier et le navigateur. Le dossier surveillé est au § 23.8. La mémoire de l'occurrence faite, le rattrapage, l'échec écrit et montré dans la console, et les gestes du temps sont au § 23.6 ; le veilleur, au § 23.7.

### 23.5 Le calendrier *(3.51)*

La 3.51 ajoute le calcul des occurrences, et la commande qui le montre. Rien ne s'y jouait encore : ni `grym lancer`, ni `grym servir`, ni l'atelier n'exécutaient un bloc d'échéance, et `aujourd'hui`, `maintenant`, `la date prévue` gardent le sens du § 23.2.

- **Dernière et prochaine.** Pour un moment donné, la dernière occurrence est la plus récente au plus tard à ce moment, la prochaine la première strictement après. À 7:07, `Toutes les 15 minutes` a sa dernière à 7:00 et sa prochaine à 7:15 ; à 7:15 pile, la dernière est 7:15.
- **Les sortes.** `Chaque jour ouvrable` compte du lundi au vendredi, fériés compris (§ 14.6) : un samedi, la dernière est le vendredi, la prochaine le lundi. Les intervalles partent de minuit. `Le 31 de chaque mois` tombe le 30 avril, le 28 février, le 29 février 2028 : la règle du § 14.2 (le 31.01 + 1 mois donne le 28.02).
- **L'heure locale.** Les occurrences se comptent à l'heure de l'ordinateur. Une heure qui n'existe pas (2:30 le 29.03.2026, quand 2:00 devient 3:00) se joue à la première minute qui existe ensuite, 3:00 ; plusieurs occurrences tombées dans l'heure absente (les quarts d'heure de 2:00 à 2:45) se jouent ensemble, une fois, avec celle de 3:00. Une heure qui existe deux fois (2:30 le 25.10.2026, quand 3:00 redevient 2:00) se joue au premier passage, une seule fois. L'occurrence garde son jour et son heure écrits (2:30), qui seront `la date prévue` et `l'heure prévue`.
- **`grym echeances fichier.grym`** (ou `grym échéances`) analyse et compile le programme sans l'exécuter, comme `grym verifier` (§ 11.3), puis écrit une ligne d'en-tête et une ligne par échéance, dans l'ordre du programme :

```
« cabinet.grym » : 2 échéances, le 28.03.2026 à 12:00.
Chaque jour à 2:30 : dernière le 28.03.2026 à 02:30, prochaine le 29.03.2026 à 02:30, jouée à 03:00 (cette heure n'existe pas ce jour-là).
Toutes les 15 minutes : dernière le 28.03.2026 à 12:00, prochaine le 28.03.2026 à 12:15.
```

  Sans échéance : « « fichier.grym » n'a aucune échéance. » Une faute d'analyse ou de compilation sort comme pour `grym verifier`, et la commande échoue. Elle lit aussi un bytecode (`.grymb`) : les échéances s'y trouvent par le nom des actions que le compilateur en fait (§ 23.4), sans rien de nouveau dans son format.
- **L'horloge faussée, pour les essais.** La variable d'environnement `GRYM_HORLOGE`, sous la forme `2027-03-15T06:59` (heure locale), ou `2027-03-15T06:59:57` avec les secondes *(3.53)*, donne à `grym echeances` et au veilleur (§ 23.7) le moment de départ, qui avance ensuite avec l'horloge ; une heure absente devient la première minute qui existe. Mal écrite : « GRYM_HORLOGE « demain » : une date et une heure locales, sous la forme « 2027-03-15T06:59 » (ou « 2027-03-15T06:59:57 »). » Elle ne touche que le calendrier : `aujourd'hui` et `maintenant` du programme restent l'horloge.
- **Pas encore** en 3.51 : jouer une occurrence, la retenir, la rattraper ; c'est le § 23.6.

### 23.6 Une occurrence jouée, une fois *(3.52)*

En 3.52, rien ne se jouait seul : il n'y avait ni horloge réelle ni veilleur, seuls les scénarios jouaient des occurrences, par les gestes du temps. La machine sait aussi jouer une occurrence sur une base réelle : c'est ce que fait le veilleur (§ 23.7). `grym lancer` et l'atelier ne jouent toujours aucune échéance.

- **Une occurrence** est le jour et l'heure locaux écrits (`2027-03-15T07:00`) d'une échéance, désignée par sa clé (§ 23.4). Elle se joue comme un scénario : les déclarations du programme, son état de départ, puis le bloc, dans **une** transaction. `la date prévue` et `l'heure prévue` y valent l'occurrence ; `aujourd'hui` et `maintenant`, le jour et l'heure réels. Une heure qui n'existe pas (2:30 le 29.03.2026) se joue à 3:00, et `l'heure prévue` reste 2:30.
- **Une fois.** La base retient la dernière occurrence faite de chaque échéance. La marque « faite » s'écrit d'abord, dans la transaction de l'occurrence, ouverte en écriture dès le début (`BEGIN IMMEDIATE`, § 16.6) : un second programme sur la même base attend, puis trouve la marque, et ne joue rien. Une occurrence plus ancienne que la marque ne se joue pas non plus.
- **Le rattrapage.** L'ordinateur éteint, une seule occurrence se rattrape au démarrage, la dernière due, même si dix ont sauté ; `la date prévue` dit laquelle, `aujourd'hui` dit le jour réel.
- **La naissance.** Une échéance que la base ne connaît pas encore commence maintenant, sans passé : sa dernière occurrence passée est notée faite, sans être jouée (`Le 1er de chaque mois` ajouté un 28 ne facture pas le 1er). Une marque plus d'un jour dans l'avenir (une horloge réglée trop loin, puis corrigée) est tenue pour fausse : on repart de la dernière occurrence passée, de même.
- **L'échec sans personne** (une division par zéro, `Refuser`, une règle violée à la fin du bloc, § 16.14) : tout ce que le bloc a écrit est annulé, en base comme en mémoire. Puis une seconde transaction écrit l'échec dans la base, avec l'occurrence, le motif, le fichier et la ligne, et le moment réel ; elle note l'occurrence faite, si personne ne l'a réussie entre-temps. **L'occurrence est consommée** : elle ne se retente pas, la suivante se joue à son heure. Une échéance qui échoue toujours échoue donc une fois par occurrence, jamais en boucle, et chaque échec reste écrit. Ce qui empêche l'occurrence de commencer (la base occupée par un autre programme, une migration refusée) n'est pas un échec : rien n'est écrit, elle reste à jouer.
- **Ni écran, ni question.** Une action appelée par l'échéance qui ouvre un écran, une fiche ou montre un document échoue à sa ligne : « Personne n'est devant l'écran : « Ouvrir » ne se fait pas dans une échéance. » ; une question : « Personne n'est devant l'écran : une échéance ne pose pas de question. » Fabriquer un document (`L'exemplaire du r devient le document de rappel.`) reste permis.
- **Les échecs montrés.** À l'ouverture, `grym lancer` écrit sur la sortie d'erreur, avant ce que le programme affiche, chaque échec que la base n'a pas encore montré, puis les note montrés dans la transaction du programme (s'il échoue, ils se montreront encore) : « L'échéance « chaque jour à 7:00 » du 15.03.2027 à 7:00 a échoué : Division par zéro (ligne 6). Rien n'a été écrit. » Le langage ne lit pas encore ces échecs. *(3.64)* Le navigateur (`grym servir`) et l'atelier les montrent aussi (§ 23.9).
- **La base.** Deux tables internes, nées au premier besoin, dans la transaction, comme `grym_journal` (§ 16.19) ; `BASE_FORMAT` ne change pas, et un programme qui n'a pas d'échéance n'en reçoit aucune. `grym_echeance (cle TEXT PRIMARY KEY, faite TEXT NOT NULL, poste TEXT, issue TEXT)` : la dernière occurrence faite, et comment (`faite`, `échouée`, `née`, `repartie`) ; `grym_echec (id INTEGER PRIMARY KEY AUTOINCREMENT, moment TEXT NOT NULL, cle TEXT, prevue TEXT, motif TEXT, sorte TEXT, fichier TEXT, ligne INTEGER, montre INTEGER NOT NULL DEFAULT 0)`, le moment en UTC. Un grym d'avant ne les lit pas et ouvre la base comme avant (vérifié avec la 3.49).
- **Les scénarios** jouent les occurrences sans horloge réelle ni attente, par les gestes du temps du § 9.7 : `On est le 15.03.2027 à 6:00.` (l'horloge du scénario, et la naissance de ses échéances), `On attend jusqu'au 15.03.2027 à 7:05.`, `On rallume l'ordinateur le 19.03.2027 à 9:00.`, `On voit l'échec « … ».` Dans un scénario, chaque occurrence est un essai, comme un événement : son échec n'annule qu'elle.

### 23.7 Le veilleur *(3.53)*

**`grym veiller fichier.grym`** est un processus qui dure : il joue chaque occurrence des échéances du programme à son heure, chacune comme au § 23.6 (une transaction, une fois, l'échec écrit et consommé), sans personne devant l'écran. Sans échéance : « « fichier.grym » n'a aucune échéance : rien à veiller. », et le succès. Il lit la source (`.grym` ou `.grymc`) et compile chaque échéance à part ; un bytecode est refusé.

```
grym veiller cabinet.grym [--base f.grymd] [--ecriture dossier] [--trousseau nom] [--un-tour]
grym veiller cabinet.grym … --plist | --systemd | --tache
```

- **Les options** sont celles de `grym servir` qui ont un sens sans navigateur (docs/v2.md, § 12) : `--base`, `--ecriture` (la base et le dossier d'écriture d'une application fabriquée), `--trousseau` (le mot de passe d'une base chiffrée, pris dans le trousseau du système ; ou `GRYM_MOT_DE_PASSE_BASE` ; ou tapé une fois si quelqu'un est au clavier ; sans personne et sans lui, refusé, avec la raison), `--plist`, `--systemd`, `--tache` (le fichier qui le démarre à l'ouverture de session ; son étiquette, `ch.grymoir.veilleur-cabinet.grym`, et son journal, `GrymoiR-veilleur-cabinet.grym.log`, sont les siens, à côté de ceux du service). **`--un-tour`** fait un seul tour, puis s'arrête : pour un planificateur extérieur (cron, une tâche Windows minutée) et pour les essais.
- **Le tour.** S'il relit le programme (ci-dessous), puis, pour chaque échéance : ce que la base a déjà fait ; une échéance neuve note sa dernière occurrence passée comme faite, sans la jouer (§ 23.6) ; une occurrence due se joue. Ensuite **il dort jusqu'à la prochaine occurrence**, 30 secondes au plus : après une mise en veille de l'ordinateur ou une horloge réglée, le tour suivant rattrape (une seule occurrence, la dernière due). Il ne tourne jamais à vide : il attend un signal ou la fin du délai, sans rien calculer. Le premier tour, au démarrage, fait le rattrapage de l'ordinateur éteint.
- **Le journal** : une ligne par occurrence sur sa sortie (le terminal, le journal de l'aiguilleur, `~/Library/Logs`, `journalctl`), datée à la seconde :

```
Veilleur de « cabinet.grym » : 2 échéances, base « cabinet.grymd ». Ctrl+C pour arrêter.
[15.03.2027 07:00:57] « toutes les 15 minutes » est neuve : l'occurrence du 15.03.2027 à 7:00 est notée faite, sans être jouée.
[15.03.2027 07:00:57] « chaque jour à 7:00 » du 15.03.2027 à 7:00 : rattrapée, jouée en 0,4 s.
[15.03.2027 07:15:00] « toutes les 15 minutes » du 15.03.2027 à 7:15 : jouée en 0,1 s.
[15.03.2027 07:30:00] L'échéance « toutes les 15 minutes » du 15.03.2027 à 7:30 a échoué : Division par zéro (ligne 9). Rien n'a été écrit. L'échec est écrit dans la base (en 0,0 s).
[15.03.2027 08:05:12] Le veilleur s'arrête.
```

  « rattrapée » : jouée plus de 5 secondes après son heure (le veilleur n'était pas là, ou la base était occupée). « déjà faite ailleurs » : un autre veilleur l'a jouée. Ce que le bloc affiche (`Afficher`, `Signaler`) suit sa ligne, en retrait.
- **L'arrêt** : SIGINT (Ctrl+C) ou SIGTERM ; sous Windows, Ctrl+C, la fermeture de la console, ou la demande de son hôte. Une occurrence en cours finit d'abord (sa commande, § 15.10, n'est pas interrompue), puis « Le veilleur s'arrête. », et le succès. Arrêté net (un processus tué), sa transaction inachevée s'annule, SQLite la défait, et l'occurrence reste à jouer.
- **La relecture.** À chaque tour, il compare le programme et les fichiers qu'il utilise (§ 21) à ce qu'il a lu. S'ils ont changé (une mise à jour livrée), il les relit avant de jouer : « « cabinet.grym » a changé : relu, 2 échéances. » S'ils ne se compilent plus : « « cabinet.grym » a changé mais ne se compile plus : cabinet.grym:12:5 : erreur : … Le veilleur garde la version d'avant. », une fois, et l'ancienne version continue de jouer.
- **La base occupée** par un autre programme (plus de 2 secondes, § 16.6) n'est pas un échec : rien n'est écrit, l'occurrence reste à jouer. Le veilleur le dit une fois (« … : la base est occupée (…) ; l'occurrence reste à jouer, le veilleur réessaie dans un instant. »), puis réessaie 5 secondes plus tard, puis 10, 20, et toutes les 30 secondes ; après une heure, il le redit une fois. Une migration refusée se traite de même (« … n'a pas pu commencer : … »).
- **Ce qu'il ne sait pas faire sans l'application.** `grym` seul n'envoie ni courriel (§ 22.27) ni requête sur internet (`l'envoi à …`), et ne transcrit pas (§ 15.8). Avant de jouer, le veilleur lit dans le code compilé de chaque échéance (son bloc, les actions et calculs qu'il appelle, l'état de départ) si elle en a besoin ; elle est alors **laissée à l'application**, ni jouée, ni consommée, sans échec écrit : « « chaque jour à 7:00 » attend l'application : elle envoie un courriel. Le veilleur ne la joue pas ; l'application la rattrapera à son ouverture. » (dit au démarrage et à chaque relecture). *(3.64)* L'application ouverte les joue (§ 23.9). `grym echeances` le dit aussi.
- **Un seul veilleur par base sur une machine.** Il tient le fichier « cabinet.grymd-veilleur », à côté de la base, verrouillé tant qu'il vit (le système le libère même s'il est tué). Un second veilleur pour la même base le voit : « Un veilleur tourne déjà pour la base « cabinet.grymd » (processus 4242) : celui-ci attend qu'il s'arrête pour prendre le relais. », et prend le relais quand le premier s'arrête (« Le veilleur prend le relais. ») ; avec `--un-tour`, il ne fait rien. La justesse ne dépend pas de ce verrou : deux veilleurs sur deux postes, ou par deux chemins vers la même base, jouent chaque occurrence une fois, grâce à la marque prise dans la transaction (§ 23.6) ; éprouvé sur 200 occurrences, sans double.
- **Les hôtes.** `grym servir` et l'aiguilleur (`--sessions`, `--reseau`) lancent le veilleur de leur programme, s'il a des échéances, avec la même base et le même dossier d'écriture ; ses lignes se mêlent à leur sortie. Ils l'arrêtent en s'arrêtant (SIGTERM, puis 30 secondes pour finir l'occurrence en cours, puis l'arrêt net). L'aiguilleur le relance 30 secondes après s'il meurt en échec. Un veilleur dont l'hôte disparaît sans l'arrêter s'arrête de lui-même au tour suivant. Un programme sans échéance ne lance rien : `grym servir` se comporte exactement comme avant. `grym servir` ne lance pas de veilleur depuis un bytecode, ni pour une base chiffrée dont il n'a pas le mot de passe au lancement (il le dit en une ligne ; l'aiguilleur, lui, l'a). Le démarrage automatique de `grym servir` (`--plist`, `--systemd`, `--tache`) suffit donc : le service lancé lance son veilleur. `grym veiller … --plist` sert à une application sans navigateur.
- **Ce que voit le bloc** ne change pas (§ 23.2) : les déclarations, l'état de départ, la base, jamais les variables du programme. `le service à plusieurs postes` y vaut faux, même lancé par l'aiguilleur : une échéance donne le même résultat où qu'elle tourne.
- **Le verrou d'une échéance, mesuré.** Une échéance garde la base en écriture pendant tout son bloc (une occurrence, une transaction). Mesure (28 novembre 2026, Linux, `tests/veilleur`) : un bloc qui dure 4 secondes (`la sortie de la commande « sleep »`), et un `grym lancer` qui écrit dans la même base une seconde après son début. **Avant la 3.53**, l'écrivain échouait au bout de 2,0 secondes (l'attente de SQLite, `sqlite3_busy_timeout(…, 2000)` dans `src/base.c`) : « La base « … » est utilisée par un autre programme. Exécution annulée : rien n'a été conservé dans la base. » **La parade** : pendant qu'elle tient la base, l'échéance l'annonce dans le fichier « cabinet.grymd-echeance » (sa clé, son occurrence, son début), retiré à sa fin. Un programme qui trouve la base prise et lit cette annonce attend la fin de l'échéance, 30 secondes au plus depuis son premier essai ; mesuré : l'écrivain a attendu 3 secondes, puis a écrit. Au-delà, l'échec dit la vraie cause : « La base « … » est occupée par une échéance en cours (« chaque jour à 5:00 » du 15.03.2027 à 5:00, depuis 32 s) : réessaie dans un instant. » La sémantique ne change pas : une occurrence, une transaction, une fois ; l'annonce ne décide de rien, la marque en base reste seule juge. Une annonce plus vieille qu'une heure (un veilleur arrêté net) ne compte plus. La limite qui reste : une échéance de plus de 30 secondes (un service lent) fait encore échouer les gestes des postes pendant ce temps ; le journal du veilleur donne la durée de chaque occurrence pour la voir. `GRYM_ATTENTE_ECHEANCE` (en secondes) change les 30 secondes, pour les essais.
- **Essai** : `tests/veilleur` (sh, quelques secondes d'horloge réelle, `GRYM_HORLOGE` avec ses secondes) ; sauté sous Windows. Le code Windows du veilleur (processus, événement d'arrêt, verrou) est écrit dans le style de l'aiguilleur, mais ni construit ni éprouvé au 28 novembre 2026 : aucun compilateur Windows n'était à portée.

### 23.8 Le dossier surveillé *(3.54)*

```
Une note, conservée, a : un titre (texte), une pièce (fichier), un jour (date).
Quand un fichier arrive dans « ~/Documents/Cabinet/à classer » :
    La n vaut une nouvelle note :
        Le titre vaut le nom de fichier du fichier arrivé.
        La pièce vaut le fichier arrivé.
        Le jour vaut aujourd'hui.
    Conserver la n.
```

- **La tournure.** `Quand un fichier arrive dans « dossier » :`, au premier niveau, suivie d'un bloc, comme les autres échéances (§ 23.1). Forme compacte : `_quand_arrive « à classer »`, puis le bloc et `_fin`. Refusée jusqu'à la 3.54 : aucun programme ne change de sens ; `Quand on clique …` et tous les événements d'écran gardent le leur, et `Quand un poste capte un son …` aussi.
- **Le dossier** s'écrit entre guillemets, tel quel : il est la clé de l'échéance (`quand un fichier arrive dans « à classer »`), connue à l'analyse. `« ./à classer/ »` et `« à classer »` sont le même dossier : « ./ » en tête et la barre finale tombent dans la forme canonique. `~/` en tête désigne le dossier de l'utilisateur, comme pour les fichiers (§ 15.2, 2.30). Un chemin relatif part du dossier d'écriture s'il est fixé (`--ecriture`, celui d'une application fabriquée : c'est là qu'on dépose), sinon du dossier du programme. Les sous-dossiers ne sont pas regardés.
- **Ce que le bloc voit** : comme toute échéance (§ 23.2), les déclarations et la base, jamais les variables du programme ; ni question, ni écran. Et **`le fichier arrivé`** : un fichier (§ 15.1), utilisable partout où un fichier l'est, dans un champ `(fichier)`, `(image)` ou `(son)` (un fichier qui n'est pas un son y est refusé à sa ligne, § 15.7), avec `la taille`, `le format`, `le nom de fichier` (§ 15.3). Forme compacte : `_fichier_arrivé`. Il est lu au premier usage. Ailleurs : « « le fichier arrivé » ne vaut que dans « Quand un fichier arrive dans « … » : ». » ; un nom déclaré `fichier arrivé` l'emporte, un champ aussi (`le fichier arrivé de la pièce`) : aucun mot réservé. `la date prévue` n'y a pas de sens : « Un fichier arrivé n'a pas de date prévue : « aujourd'hui » suffit. » (et pour l'heure : « … « maintenant » suffit. »).
- **Les refus** : `Quand un fichier arrive dans dossier :` ou un dossier calculé : « Le dossier s'écrit entre guillemets, tel quel : « Quand un fichier arrive dans « à traiter » : ». » ; sans `dans` : « « dans » attendu : … » ; `« »` : « Le dossier surveillé a un nom : … » ; `Quand un fichier arrivé …` : « « Quand un fichier arrive dans « à traiter » : » attendu. » ; deux fois le même dossier : « « Quand un fichier arrive dans « a » » existe déjà (ligne 1) : réunis les deux blocs. » ; sans deux-points, hors du premier niveau : les refus du § 23.3.
- **Ce qui identifie un fichier** : son nom, sa taille et sa date de modification, à la seconde, en UTC (`2027-03-15T06:00:12Z` : un changement d'heure ne fait pas une autre arrivée). Le même fichier laissé en place n'est pas repris ; le même nom avec une autre taille ou une autre date est une autre arrivée, traitée à son tour. Ce que GrymoiR ne voit pas : un fichier réécrit avec le même nom, la même taille et dans la même seconde ; et un fichier copié de nouveau par un outil qui garde sa date (le Finder) sans avoir changé.
- **Les fichiers regardés** : les fichiers ordinaires du dossier. Pas les sous-dossiers, ni les liens, ni les fichiers cachés (un point en tête, `.DS_Store` ; l'attribut caché ou système sous Windows), ni les brouillons de traitement de texte (`~$` en tête), ni les téléchargements en cours (`.part`, `.crdownload`, `.download`), ni les fichiers temporaires (`.tmp`), ni `Thumbs.db` et `desktop.ini`. Ni la base elle-même et ses fichiers voisins, si elle est dans le dossier.
- **La stabilité** : un fichier en cours de copie ne doit pas être pris à moitié. Le veilleur ne prend un fichier que si sa taille et sa date de modification n'ont pas bougé depuis 5 secondes, entre deux de ses regards ; un fichier qui grandit encore attend. Le veilleur regarde chaque dossier surveillé toutes les 5 secondes au plus, et se réveille quand un fichier vu devient stable ; il ne tourne jamais à vide. **Le délai entre le dépôt et le traitement** est donc de 5 à 10 secondes ; mesuré le 28 novembre 2026 (Linux, `tests/dossier-surveille`) : 7 à 8 secondes, et un fichier écrit en deux fois, à deux secondes d'écart, n'a été pris qu'entier. Une copie qui s'interrompt plus de 5 secondes sans rien écrire serait prise à moitié : la règle ne le voit pas. Avec `--un-tour`, le veilleur regarde, attend la stabilité s'il a vu un fichier nouveau, puis regarde encore une fois. `GRYM_STABILITE` (en secondes) change les 5 secondes, pour les essais.
- **Une arrivée se joue comme une occurrence** (§ 23.6) : les déclarations, l'état de départ, puis le bloc, dans **une** transaction ouverte en écriture dès le début. La marque « ce fichier est traité » s'écrit d'abord, dans la même transaction : un second veilleur sur la même base (un autre poste, ou l'application et le service) attend, puis trouve la marque, et ne traite rien ; éprouvé sur 60 fichiers et deux veilleurs, sans double. Le journal du veilleur : « [15.03.2027 07:00:12] L'arrivée de « entretien.wav » dans « à classer » : traitée en 0,4 s. », ou « … : déjà traitée ailleurs, rien à faire. »
- **La naissance.** Quand le veilleur rencontre l'échéance pour la première fois, les fichiers **déjà présents** dans le dossier sont **notés connus, sans être traités**, comme une échéance neuve ne rejoue pas le passé (§ 23.6) : « « quand un fichier arrive dans « à classer » » est neuve : 12 fichiers déjà présents dans « /Users/ana/Documents/Cabinet/à classer » sont notés connus, sans être traités. » **Attention** : ajouter cette phrase à un programme dont le dossier est déjà plein ne traite pas ce qui s'y trouve ; seuls les fichiers qui arrivent ensuite le sont. Pour traiter un fichier présent, déplace-le hors du dossier puis remets-le avec une autre date (le copier suffit, avec la plupart des outils), ou renomme-le. Un dossier absent à la naissance : l'échéance naît vide, et chaque fichier qui y arrivera sera traité.
- **L'échec sans personne** (§ 23.6) : tout ce que le bloc a écrit est annulé ; une seconde transaction note le fichier « échoué » et écrit l'échec dans la base (`grym_echec`, le nom du fichier à la place de l'occurrence), montré à la prochaine ouverture : « L'arrivée de « vide.wav » dans « à classer » a échoué : Division par zéro (ligne 9). Rien n'a été écrit. » **Le fichier est consommé** : il n'est pas repris à chaque tour. Pour le faire reprendre, renomme-le, ou dépose-le de nouveau, modifié (une autre taille ou une autre date). Un fichier qui a changé entre le regard du veilleur et sa lecture échoue ainsi : « Le fichier « a.wav » a changé depuis qu'il a été vu (…) : sa nouvelle version sera reprise comme une autre arrivée. » La base occupée n'est pas un échec : le fichier reste à traiter (§ 23.7).
- **Ce que GrymoiR ne fait PAS au fichier** : il ne le déplace pas, ne le renomme pas, ne l'efface pas, n'écrit rien dans le dossier surveillé (essai : la liste, les contenus et les dates du dossier sont identiques avant et après). La base se souvient de lui. Ranger le fichier ailleurs après son traitement (une clause `, rangé ensuite dans « traités »`) est reporté.
- **Un dossier absent** (ou disparu) ne fait pas échouer le veilleur : « Le dossier « … » n'existe pas : « quand un fichier arrive dans « … » » attend qu'il existe. », dit une fois ; puis « Le dossier « … » existe : … le surveille. » quand il revient.
- **Ce qu'il laisse à l'application.** Un bloc qui transcrit un son, envoie un courriel ou une requête (§ 23.7) n'est pas joué par `grym veiller` : chaque fichier stable et nouveau le dit, une fois : « L'arrivée de « entretien.wav » dans « à transcrire » attend l'application : elle transcrit un son. Le fichier reste à traiter ; l'application le prendra à son ouverture. » Il n'est **pas** noté traité. *(3.64)* L'application ouverte joue ces arrivées (§ 23.9).
- **La base.** Une table interne de plus, née au premier besoin, dans la transaction, comme celles du § 23.6 ; `BASE_FORMAT` ne change pas, et un programme qui ne surveille aucun dossier n'en reçoit aucune : `grym_arrivee (cle TEXT NOT NULL, nom TEXT NOT NULL, taille INTEGER NOT NULL, modifie TEXT NOT NULL, moment TEXT NOT NULL, issue TEXT NOT NULL, PRIMARY KEY (cle, nom, taille, modifie))`, `issue` valant `traité`, `échoué` ou `connu` (présent à la naissance), `moment` en UTC. La naissance se note aussi dans `grym_echeance` (`née`). Un grym 3.53 ouvre une telle base comme avant (vérifié), et montre ses échecs d'arrivée sous la forme « L'échéance « quand un fichier arrive dans « … » » du a.wav a échoué … ».
- **Les scénarios** : `On dépose le fichier « essais/court.wav » dans « à classer ».` joue l'arrivée tout de suite (§ 9.7).
- **`grym echeances`** liste aussi les dossiers surveillés, sans prochaine occurrence : « Quand un fichier arrive dans « à classer » : surveille le dossier « /chemin/à classer ». », avec « , qui n'existe pas encore » ou « Elle attend l'application : … ».
- **Essais** : `tests/test_analyseur.c`, `tests/test_compact.c`, `tests/test_imprimeur.c`, `tests/test_machine.c` ; `tests/dossier-surveille` (sh, de vrais dossiers et de vrais processus, une quinzaine de secondes ; sauté sous Windows). Le code Windows (la lecture du dossier par `FindFirstFileW`, `src/chemins.c`) est écrit dans le style des fichiers voisins, mais ni construit ni éprouvé au 28 novembre 2026, ni sous macOS.

---

### 23.9 L'application joue ses échéances *(3.64)*

Ce que `grym` seul ne sait pas faire (envoyer sur internet, envoyer un courriel, transcrire), l'application le fait. Dernière étape du chantier « le programme qui vit seul » (plan : `conceptions/1-programme-qui-vit-seul.md`, étape 6).

- **`grym-atelier veiller programme.grym [--base f.grymd] [--ecriture dossier] [--un-tour]`** : le veilleur de l'application. C'est celui de `grym veiller` (§ 23.7), mêmes tours, même journal, même verrou, même rattrapage, avec ce que l'atelier sait faire sans fenêtre : l'envoi à une adresse (§ 22.18), le courriel (§ 22.27), la transcription, la séparation des voix, l'allègement d'un son. Les échéances que `grym veiller` laisse à l'application, il les joue. Sans fenêtre et sans écran. `--veiller` est accepté pour `veiller`. Un programme sans échéance : « « app.grym » n'a aucune échéance : rien à veiller. », et le succès.
- **L'application fabriquée le lance** (docs/atelier.md, § 8) dès que son programme attend pour la première fois (un écran, une question) : la base est alors ouverte, et son mot de passe connu s'il est chiffré. Le veilleur reçoit le mot de passe par `GRYM_MOT_DE_PASSE_BASE`, comme les sessions de l'aiguilleur, et l'application l'efface aussitôt de sa mémoire. Il écrit son journal dans la sortie de l'application. À la fermeture, la fenêtre disparaît, le veilleur finit l'occurrence en cours (30 secondes au plus), puis s'arrête ; tuée sans prévenir, l'application laisse un veilleur qui s'arrête de lui-même au tour suivant (`GRYM_VEILLEUR_PARENT`, comme pour les autres hôtes). Un seul veilleur par base (§ 23.7) : si `grym servir` en fait déjà tourner un, celui de l'application attend son tour.
- **L'atelier ne le lance pas** quand il exécute un programme qu'on écrit : un programme qu'on essaie n'envoie pas de courriel dans le dos de qui l'écrit. `grym-atelier veiller` reste possible à la main.
- **Un envoi valide ce qui le précède** (§ 22.18), dans une échéance aussi. Une échéance qui écrit, envoie, puis échoue garde donc ce qu'elle a écrit avant l'envoi, et sa marque : l'envoi n'est pas refait. Jusqu'à la 3.63, cet échec ne s'écrivait pas dans la base (la marque était déjà prise) et le journal disait « Rien n'a été écrit », ce qui était faux. Désormais l'échec s'écrit, la marque dit `échouée`, et le texte dit ce qui est vrai : « L'échéance « chaque jour à 7:00 » du 15.03.2027 à 7:00 a échoué : Le service a répondu 500 : {} (ligne 6). Ce qu'elle avait écrit avant son envoi est resté écrit, et l'envoi n'est pas refait. » Une échéance qui échoue avant son envoi : « Rien n'a été écrit. », comme avant. De même pour une arrivée (§ 23.8).
- **Les échecs montrés** (§ 23.6), désormais partout où un programme s'ouvre : `grym lancer` sur la sortie d'erreur ; **le navigateur** (`grym servir`), en tête de la première page servie, un paragraphe d'alerte par échec, une fois (jamais sur une page publiée, § 24) ; **l'atelier et l'application**, une fenêtre « Une échéance a échoué » par échec, qui n'arrête rien : le programme continue derrière elle. Chaque échec se montre une fois, puis la base le note montré.
- **Correctif, l'atelier** : l'éditeur et une exécution analysent chacun dans leur fil, en même temps. L'état d'une analyse (le registre des sigles, les avertissements, la lecture en deux passes, les modes du compilateur) était commun aux deux, sans verrou : l'atelier pouvait planter, rarement, au moment où un programme démarrait pendant qu'on tapait (trouvé par `test_atelier`, une fois sur trois, le 30 novembre 2026 ; présent depuis la 2.21 au moins pour les sigles). Cet état est désormais à chaque fil. Rien ne change pour `grym`, qui n'a qu'un fil.
- **Correctif, le calendrier écrit** (§ 25.2) : les moments s'écrivaient dans un tampon de 20 octets, qui suffit pour une vraie date mais pas pour tout ce qu'un `struct tm` peut contenir ; gcc le signalait. 64 octets.
- **Pas fait** : le veilleur de l'application quand l'application est fermée (un démarrage automatique pour `grym-atelier veiller`, comme `--plist` pour `grym veiller`). *(3.65)* La relève du courriel est faite (§ 25.3).
- **Essais** : `tests/veilleur-application` (sh et Python, un faux service local : la naissance, l'occurrence jouée une fois, un service en panne, un échec avant l'envoi, une arrivée qui envoie puis échoue, l'application fabriquée qui lance son veilleur et qui le voit s'arrêter quand elle est tuée, les refus ; sauté sans atelier, sans python3 ou sous Windows ; la partie de l'application fabriquée, sous Linux seulement), `tests/echeances-jouees` (l'échec dans la première page du navigateur, une fois), `tests/test_atelier.cpp` (la fenêtre de l'échec, une fois ; le registre des sigles à chaque fil, et deux fils qui notent sans relâche). Le code : `veiller_application`, `Execution::lancer_veilleur` (`src/atelier/execution.cpp`), `veilleur_hote` (`src/veilleur.c`), `serveur_montrer_echec` (`src/serveur.c`), `base_echeance_echec_apres_validation` (`src/base.c`), `GRYM_PAR_FIL` (`src/texte.h`).

## 24. Le site *(3.55 : la phrase et ses refus ; 3.56 : la photographie d'un écran ; 3.57 : `grym publier`, les champs, le parcours, les adresses ; 3.58 : les fichiers, les feuilles, « Publié le » ; 3.59 : republier ; 3.60 : le service derrière un frontal, préparé ; 3.61 : la décision, le guide)*

Un site publié montrera des écrans comme des pages fixes, que n'importe quel navigateur lit sans GrymoiR. Ce chantier se livre par étapes (plan : `conceptions/3-web-public.md`). **La 3.55 pose la première : la phrase s'écrit, s'analyse, se refuse, s'imprime, et `grym verifier` dit ce qu'une page fixe ne montrerait pas. La 3.56 pose la deuxième : la photographie d'un écran (§ 24.4), la base ouverte en lecture seule, la page fixe rendue sans formulaire. La 3.57 pose la troisième : la commande `grym publier` (§ 24.5), ce que le site fait d'un champ, la page d'un objet (§ 24.6), le parcours et les adresses (§ 24.7), l'écriture du dossier (§ 24.8). La 3.58 pose la quatrième : les fichiers copiés par leur empreinte, les feuilles, « Publié le » (§ 24.9). La 3.59 pose la cinquième : republier, le site publié remplacé en entier, en trois temps, et les restes d'un arrêt brutal réglés (§ 24.10).** Pas encore : embarquer les polices de GrymoiR, servir un site en public. Les phrases du site ne font rien à l'exécution.

```
L'écran des œuvres, « Partothèque », montre :
    le texte « Œuvres du répertoire »,
    la liste des œuvres conservées, par titre, avec le titre et l'année,
    un bouton « Compositeurs ».
L'écran des compositeurs montre :
    la liste des compositeurs conservés, par nom,
    un bouton « Retour ».
Quand on clique sur « Compositeurs » dans l'écran des œuvres :
    Ouvrir l'écran des compositeurs.
Quand on clique sur « Retour » dans l'écran des compositeurs :
    Fermer l'écran.
Le site montre l'écran des œuvres.
```

### 24.1 La phrase

- **`Le site montre l'écran des œuvres.`** désigne l'écran d'accueil du site : la première page, celle d'où l'on atteint les autres. Une déclaration du **premier niveau** du programme principal, qui s'écrit n'importe où (avant ou après l'écran, entre deux autres phrases) ; **une seule** par programme. Forme compacte : `_site_montre des_œuvres`. L'aide à la saisie propose `montre l'écran` après `Le site`, puis `l'écran` ; les autres suites (`vaut`, `devient`) restent.
- **Elle ne fait rien à l'exécution.** Le compilateur n'en écrit aucune instruction : le bytecode d'un programme est le même avec et sans elle (essai : `cmp` de deux fichiers `.grymb`). `grym lancer`, `grym servir`, `grym scenarios`, `grym exemples`, le veilleur et l'atelier se comportent comme si elle n'existait pas. Le nœud de l'arbre, `P_SITE`, ne sert qu'à `grym verifier` et à ce qui viendra.
- **Aucun programme accepté ne change de sens** (charte, art. 13). `site` n'est pas un mot réservé : une variable (`Le site vaut « toucheatout.ch ».`), une entité (`Un site, conservé, a : …`), un écran (`L'écran site montre :`) ou une action (`Pour site :`) qui s'appellent ainsi gardent leur sens, y compris dans le même programme que la phrase. `Le site montre …` a toujours été une erreur (« Verbe manquant ») quand `site` est une variable : la phrase prend donc une construction que l'analyse refusait. Seule la tournure exacte `Le site montre` est la phrase ; `Le site vaut …` et `Le site devient …` restent une création et une modification.

### 24.2 Les refus de la phrase

Des erreurs, à l'analyse, avec la forme juste :

| Cas | Message |
|-----|---------|
| Un écran qui n'existe pas | « L'écran « des œuvres » n'existe pas : le site ne peut pas le montrer. » (suivi des écrans déclarés) |
| Un document à la place d'un écran | « « le document de reçu » est un document : il ne se publie pas (il s'imprime). » |
| Deux phrases | « Le site montre déjà l'écran « des œuvres » (ligne 3). » |
| Hors du premier niveau (dans un bloc, une action, un `Si`) | « « Le site montre l'écran … » se déclare au premier niveau du programme. » |
| Dans un fichier utilisé (§ 21) | « « Le site montre l'écran … » se déclare au premier niveau du programme principal : un fichier utilisé ne le dit pas. » |
| Phrase incomplète | « Écris « Le site montre l'écran des œuvres. » » |

### 24.3 Ce qui se publie, et ce qui ne se publie pas

`grym verifier` part de l'écran du site, suit les boutons dont l'événement est **exactement** `Ouvrir l'écran X.`, et lit chaque écran atteint ; un écran qu'aucun lien n'atteint n'est pas lu. Il dit, en avertissements, ce qu'une page fixe ne saurait pas faire. **Ce n'est jamais une erreur** : le programme se lance et se sert comme avant. Un écran dont un bouton ouvre un écran refusé est refusé aussi (l'accueil ne se publierait pas avec un lien cassé) ; l'avertissement le dit sur le bouton.

| Ce que l'écran contient | Publiable ? | Avertissement (le nom de l'écran, le numéro de ligne et l'élément changent) |
|---|---|---|
| Titre, texte, liste, graphique, image écrite, groupes, onglets, menu, parties, apparence | Oui | |
| Un texte, un titre, une image ou un état (`visible si`, `actif si`) calculés, qui ne lisent que des valeurs fixes (`aujourd'hui`, un calcul pur) | Oui | |
| Les mêmes, qui lisent une variable | Non | « Le texte de l'écran x (ligne 3) lit « nom », une variable du programme : sa valeur n'existe qu'en exécutant le programme, ce que la publication ne fait pas. » (le titre, le bouton « B », la liste, le graphique, l'image : même tournure) |
| … qui lisent l'utilisateur connecté | Non | « … lit « l'utilisateur connecté » : une page fixe n'a pas d'utilisateur. » ; par un calcul : « … appelle le calcul « salut », qui lit « l'utilisateur connecté » (ligne 12). » |
| … qui lisent l'écran (une zone) | Non | « … lit « l'écran » : une page fixe n'a pas de zone. » |
| Une liste ou une image qui dépend de la ligne choisie | Non | « La liste de l'écran des tâches (ligne 8) dépend du projet choisi de l'écran : une page fixe n'a pas de choix. » |
| Une zone de saisie, quelle qu'elle soit (une par avertissement, toutes citées) | Non | « L'écran de saisie ne se publie pas : « une date (date) » (ligne 4) est une zone de saisie, qu'une page fixe ne peut pas recevoir. » |
| Une liste en ligne de temps *(3.69)* | Non | « La ligne de temps de l'écran du montage (ligne 8) ne se publie pas : elle se manie à la souris. » |
| Une liste en agenda | Non (pas encore) | « L'agenda de l'écran de rendez vous (ligne 5) ne se publie pas encore : sa grille se déplace à la souris. » |
| Une écoute, ou les écoutes d'une entité | Non | « L'écran de veille capte le son d'un poste : une page fixe n'écoute rien. » |
| Une minuterie | Non | « L'écran de veille a une minuterie (ligne 3) : une page fixe ne bat pas. » |
| `Quand on ouvre l'écran …`, `Quand on ferme l'écran …` | Non | « L'écran de veille a un événement à l'ouverture (ligne 5) : il ne s'exécute pas à la publication. » ; « … à la fermeture (ligne 7) : … » |
| Un écran d'un objet (`pour un salarié`, § 22.28) | Non | « L'écran du salarié montre un objet « salarié » avec des zones liées : une page fixe ne modifie rien. » |
| Un bouton dont l'événement est exactement `Ouvrir l'écran X.` | Oui (un lien) | si X ne se publie pas : « L'écran d'accueil ne se publie pas : le bouton « Saisir » (ligne 5) ouvre l'écran de saisie, qui ne se publie pas. » |
| Un tel bouton, destructif | Non | « … le bouton « Aller » (ligne 4) est destructif et ne fait qu'ouvrir l'écran a : une page fixe ne détruit rien. » |
| Un bouton dont l'événement est exactement `Fermer l'écran.`, ou `, qui ferme l'écran` | Oui, **omis** de la page | Rien : le navigateur a son retour. |
| Un bouton, un événement de choix ou de changement qui écrit (`Conserver`, `Supprimer`, `… devient …`, `… gagnent …`, un appel d'action qui le fait, `, qui enregistre et ferme l'écran`) | Non | « L'écran des œuvres ne se publie pas : l'événement « Supprimer » (ligne 14) modifie la base, ce qu'une page fixe ne sait pas faire. » ; pour `qui enregistre et ferme` : « … le bouton « Enregistrer » (ligne 4) modifie la base, … » |
| … qui affiche, ouvre un document (§ 22.15), efface l'écran | Non | « … l'événement « Balance » (ligne 119) imprime, ce qu'une page fixe ne sait pas faire. » |
| … qui fait autre chose (un calcul, une variable) | Non | « … l'événement « Compter » (ligne 17) fait autre chose qu'ouvrir un écran, ce qu'une page fixe ne sait pas faire. » |
| `Quand on choisit une œuvre …` : `Ouvrir la fiche de l'œuvre.` seul | Oui | |
| … la fiche d'un autre objet | Non (pas encore) | « … l'événement ouvre la fiche d'un autre objet que la ligne choisie : à venir. » |
| `Quand on choisit …` autre, `Quand on change …`, `Quand on déplace …`, un créneau | Non | Comme les autres événements : « modifie la base », « imprime » ou « fait autre chose qu'ouvrir un écran », avec l'événement nommé « choix d'une ligne », « changement de … », « déplacement d'un rendez-vous » ou « choix d'un créneau ». |
| *(3.56)* Un texte, un titre, une image, un état ou une liste qui lit `maintenant`, tire au hasard, pose une question (`la réponse à …`), fait un envoi (`la lecture de …`, `l'envoi à …`), lance une commande, appelle une fonction C, interroge un port | Non | « Le texte de l'écran x (ligne 2) lit « maintenant » : une page fixe n'a pas d'heure (« aujourd'hui » se lit). » ; « … tire au hasard : une page fixe montre toujours la même chose. » ; « … pose une question : personne n'est là pour répondre. » ; « … fait un envoi : une page fixe ne lit rien sur le réseau. » ; « … lance une commande, ce que la publication ne fait pas. » ; par un calcul (un calcul ne peut que faire un envoi, appeler une fonction C ou interroger un port, l'analyse refusant le reste) : « … appelle le calcul « météo », qui fait un envoi (ligne 1). » |

- **Les calculs et les actions appelés** sont suivis (avec une garde contre la récursion) : un bouton dont l'événement appelle une action qui écrit modifie la base, celui dont l'action affiche imprime. Les variables du programme ne se lisent pas dans un calcul (§ 9.4) : un calcul n'est refusé que s'il lit l'utilisateur connecté.
- **Une seule fois par élément** : le premier ce que l'élément lit suffit à le refuser. Les avertissements sortent triés par position, avec le fichier utilisé s'il y en a un, et comptent dans le bilan de `grym verifier`.
- **Ce que l'analyse ne refuse pas** : un fichier lu (`le fichier « … »`, une image écrite), qui se lit à la publication comme au lancement. *(3.56)* Le hasard, `maintenant`, une question, un envoi, une commande, une fonction C et un port sont désormais dits par `grym verifier` (tableau ci-dessus), et refusés par la publication à leur ligne (§ 24.4).
- *(3.57)* **Un écran refusé refuse le site entier** : `grym publier` dit ces mêmes messages, en erreurs, et n'écrit rien (§ 24.5). `grym verifier`, lui, ne change pas : des avertissements, jamais des erreurs.
- **Hors de ce chapitre** (étapes suivantes du plan) : la republication, le service public. *(3.58 : les images et les fichiers copiés, § 24.9.)*
- **Essais** : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`, `tests/test_machine.c` (la phrase, ses refus, l'aller-retour, `site` dans ses autres sens) ; `tests/publier-refus` (sh : un cas par ligne du tableau, les messages mot pour mot, un écran sans aucun avertissement, un programme sans la phrase, le bytecode, et une copie de `projets/Amis du Tilleul` à qui l'on ajoute la phrase : 15 avertissements, jamais une erreur) ; `tests/balayage/site-publiable.grym` et `site-refus.grym`. Le code est dans `src/site.c` (une fonction pure : l'arbre entre, des avertissements sortent).

### 24.4 La photographie d'un écran *(3.56)*

Publier fait tourner la **vraie machine**, la même qu'au lancement, sur la base ouverte **en lecture seule**, avec une interface qui photographie l'écran au lieu d'attendre quelqu'un. Un seul langage, une seule sémantique : une liste, un texte calculé, un état se calculent à la publication exactement comme dans l'application.

- **Ce qui s'exécute** : les déclarations du programme (entités, classes, calculs, actions et événements compilés sans être appelés, l'apparence des écrans, le style des nombres, `La base est chiffrée.`), puis, pour l'écran photographié seulement, ce que son affichage demande : ses listes et leurs conditions, son titre, ses textes et ses images calculés, ses états (`visible si`, `actif si`), et les calculs qu'ils appellent. Un objet à la corbeille (§ 16.12) n'apparaît pas, comme dans l'application. `aujourd'hui` se lit.
- **Ce qui ne s'exécute pas** : aucune phrase de premier niveau (ni une création, ni `Conserver`, ni `Afficher`, ni `Ouvrir l'écran …`, ni la connexion) ; ni `Quand on ouvre l'écran …`, ni `Quand on ferme l'écran …`, ni aucun autre événement ; les valeurs de départ des zones (une page fixe n'a pas de zone) ; la vérification des règles (rien ne s'écrit). L'attente de l'écran rend la main aussitôt, sans événement, et l'écran se ferme sans rien lancer.
- **Ce qui échoue à sa ligne**, sans qu'un `Essayer` le rattrape, la photographie s'arrêtant : le hasard (« Le hasard ne se tire pas à la publication : une page fixe montre toujours la même chose. »), `maintenant` (« « maintenant » ne se lit pas à la publication : une page fixe n'a pas d'heure (« aujourd'hui » se lit). »), une question (« Une question ne se pose pas à la publication : personne n'est là pour répondre. »), un envoi (« Un envoi ne se fait pas à la publication : une page fixe ne lit rien sur le réseau. »), un courriel, une commande, une fonction C, un port, l'écriture d'un fichier ou d'une copie de la base (« Un fichier ne s'écrit pas à la publication. »), une restauration, un changement du mot de passe de la base, et toute écriture dans la base : `Conserver`, `Supprimer`, `Rétablir`, `gagnent`, `perdent` (« « Conserver » ne se fait pas à la publication : la base est ouverte en lecture seule. »), un champ d'un objet conservé qui change (« La base « x.grymd » est ouverte en lecture seule : la publication n'y écrit rien. »).
- **La base en lecture seule.** Elle s'ouvre sans pouvoir rien écrire (le système le refuse), et rien ne naît à côté d'elle : ni journal, ni clés, ni copie. Elle est refusée, intacte : absente (« La base « x.grymd » n'existe pas : lance d'abord l'application, qui la crée ; la publication ne crée rien. ») ; pas à jour pour le programme, c'est-à-dire qu'un lancement la changerait (un format plus ancien, une table, un champ, un renommage, un index à faire : « La base « x.grymd » n'est pas à jour pour ce programme : lance d'abord l'application une fois, elle la mettra à jour (« grym migration » dit ce qui changera). La publication ne l'a pas modifiée. ») ; avec une restauration en attente (« Une restauration attend de prendre la place de la base « x.grymd » : lance d'abord l'application, qui la fera ; la publication ne la fait pas. ») ; plus récente que ce `grym` (le refus de § 16.5).
- **Une base chiffrée** (§ 16.18) se publie avec son mot de passe, donné comme pour `grym servir` (`GRYM_MOT_DE_PASSE_BASE`, ou l'hôte qui le demande) ; sans lui (« Cette base est chiffrée : sans son mot de passe, rien ne s'ouvre. ») ou avec un faux (« Mot de passe faux. »), elle est refusée ; jamais elle ne reçoit de clés neuves ni ne se chiffre sur place (une base encore en clair est refusée : l'application la chiffrera).
- **Ce qui se photographie** : un écran ordinaire ; un document (« il ne se publie pas (il s'imprime) ») et un écran d'un objet (§ 22.28, « … avec des zones liées : une page fixe ne modifie rien. ») sont refusés.
- **La page fixe** est rendue comme celle de `grym servir` (le même code, `src/serveur.c`), sans rien qui poste : ni formulaire, ni champ caché, ni numéro d'attente, ni jeton, ni script, ni croix du titre, ni sélection de ligne. Un bouton devient un lien vers la page que l'étape suivante lui donnera, ou il est omis (`Fermer l'écran.`, `, qui ferme l'écran`, un bouton inactif) ; la première cellule d'une ligne (une carte) devient un lien vers la page de son objet, désigné par son identifiant et son entité ; les onglets montrent tous leurs panneaux, chacun sous son titre ; les menus s'ouvrent sans script. Les adresses (écrans, objets, feuille de style, images) sont celles que l'appelant donne : *(3.57)* `grym publier` les fixe (§ 24.7). `grym servir` rend, octet pour octet, les mêmes pages qu'avant.
- **Compatibilité** (charte, art. 13) : `grym lancer`, `grym servir`, `grym scenarios`, le veilleur et l'atelier se comportent exactement comme avant ; aucun format ne change (`BASE_FORMAT`, `.grymb`) ; l'interface des écrans (`src/interface.h`) est inchangée.
- **Essais** : `tests/test_serveur.c` (la page fixe d'un écran avec une liste d'objets conservés, un texte calculé, une image, deux états, un lien et un bouton omis ; l'objet de chaque ligne ; les autres formes ; « Quand on ouvre » et le premier niveau qui écriraient et afficheraient, sans effet ; l'objet à la corbeille absent ; la base identique octet pour octet, même date, sans fichier voisin, après chaque publication et chaque refus ; base absente non créée, champ ou entité nouveaux refusés ; écritures tentées refusées en français ; l'heure, le hasard, une question, un envoi, une commande refusés à leur ligne ; la base chiffrée avec, sans, avec un faux mot de passe) ; `tests/test_base.c` (ce que SQLite garantit en lecture seule) ; `tests/publier-refus` (les avertissements de 3.56).

### 24.5 `grym publier` et ce que le site fait d'un champ *(3.57)*

```
Le site montre l'écran des œuvres.
Le site ne montre pas le courriel du compositeur.
Le site montre le téléphone du compositeur.
```

- **`grym publier fichier.grym [--base f.grymd] [--dossier d]`** fait du programme et de sa base un dossier de pages fixes, que n'importe quel navigateur lit, ouvert depuis le disque ou déposé chez un hébergeur, à la racine d'un domaine ou dans un sous-dossier. Par défaut, la base est `fichier.grymd` et le dossier `fichier.site`, à côté du programme. La base s'ouvre **en lecture seule** (§ 24.4) : rien ne s'y écrit, rien ne naît à côté d'elle. Une base chiffrée prend son mot de passe dans `GRYM_MOT_DE_PASSE_BASE`, sinon le demande au clavier, une fois. Au bout : « « essai.grym » est publié dans « essai.site » : 8 pages. »
- **`Le site ne montre pas le courriel du compositeur.`** : le champ est omis de **toute** page (sa fiche, les colonnes des listes, titre compris, la clé qui nomme l'objet) ; un texte, un titre ou une condition qui le lirait refuse sa page à sa ligne (« « pays » ne se lit pas à la publication : le site ne montre pas ce champ de l'entité « compositeur ». »). Elle vaut aussi pour un champ ordinaire qu'on veut garder pour soi (`Le site ne montre pas le solde du membre.`). **`Le site montre le courriel du compositeur.`** le publie, en connaissance de cause. Une phrase vaut pour l'entité nommée et ses héritières.
- **Un champ courriel, téléphone, fichier, image ou son** d'une entité dont un objet se montre (une liste d'un écran atteint, ou sa fiche) **doit avoir sa phrase** ; sinon la publication est refusée, avant toute écriture : « Le compositeur a un courriel : écris « Le site ne montre pas le courriel du compositeur. » ou « Le site montre le courriel du compositeur. ». » (à la ligne du champ, un refus par champ). Un champ `(mot de passe)` ou `(secret)` n'est **jamais** publié, phrase ou non : « Le site montre le code du membre. » est refusée (« Le code du membre est un mot de passe : il n'est jamais publié, aucune phrase ne le montre. »).
- **Les phrases** : premier niveau du programme principal, n'importe où, une seule par champ ; l'entité et le champ se cherchent une fois tout lu ; la forme canonique accorde l'article et la préposition (« le courriel du compositeur », « l'adresse de la personne », « le numéro de suivi de la ligne de commande »). Forme compacte : `_site_cache compositeur.courriel`, `_site_publie compositeur.téléphone`. Sans effet à l'exécution : `grym lancer`, `grym servir`, `grym scenarios`, `grym verifier`, le veilleur et l'atelier les ignorent ; le bytecode est le même. Aucun mot réservé : `Le site ne montre pas vaut 3.` et `Le site montre vaut 3.` restent des créations de variable. `Le site montre le document de reçu.` garde son refus de la 3.55, sauf si une entité déjà déclarée a un champ `document` (`Le site montre le document du dossier.`).
- **Refus de la phrase**, à l'analyse : « L'entité « client » n'existe pas : le site ne peut rien en cacher ni en montrer. » ; « Le membre n'a pas de champ « fax ». » ; « « point » n'est pas une entité conservée : seul l'objet d'une entité paraît sur le site. » ; « Le courriel du membre a déjà sa phrase (ligne 10) : une seule par champ. » (deux phrases, contraires ou non) ; « « Le site ne montre pas le courriel du membre. » parle d'un site que rien ne déclare : écris aussi « Le site montre l'écran … ». » ; hors du premier niveau : « « Le site ne montre pas … » se déclare au premier niveau du programme. » ; incomplète : « Écris « Le site ne montre pas le courriel du membre. » ». Pas encore : une phrase pour un champ multiple (`des genres`), qui se montre toujours (il ne montre que la clé d'autres objets, sous les mêmes règles).
- **Ce qui est refusé avant d'écrire quoi que ce soit**, chaque raison sur sa ligne (`fichier:ligne:colonne : erreur : …`, les mêmes messages que `grym verifier` pour les écrans, § 24.3), puis « « x.grym » ne se publie pas : 3 raisons, rien n'est écrit. » : pas de phrase `Le site montre l'écran …` (« Ce programme ne dit pas quel écran ouvre le site. Écris par exemple : « Le site montre l'écran des œuvres. » ») ; un écran atteint qui ne se publie pas (et l'écran qui l'ouvre) ; un champ sensible sans sa phrase ; deux adresses pareilles (§ 24.7) ; un dossier qui existe et n'est pas vide (§ 24.8) ; une base absente, pas à jour, chiffrée sans son mot de passe (§ 24.4).

### 24.6 La page d'un objet *(3.57)*

- Une ligne d'une liste (ou une carte) dont l'écran a `Quand on choisit une œuvre dans l'écran … : Ouvrir la fiche de l'œuvre.` est un lien vers la page de son objet ; la page est sa **fiche déduite** (§ 22.3), rendue pour une page fixe : ses champs, dans l'ordre, sauf ceux que le site ne montre pas, les mots de passe et les secrets, **omis** (ni libellé, ni « •••••• ») ; son titre est sa clé (ou « une œuvre » sans clé). Un lien (« Compositeur : Bach ») est un lien vers la page de l'objet désigné **s'il en a une**, du texte sinon ; un champ multiple de même, objet par objet. Un objet lié à lui-même mène à sa propre page.
- **Pas sur la page** : les tableaux des objets qui le désignent (« Séances »), ni « Modifier », ni « Nouvelle … », ni « Fermer ». Ces tableaux mettraient en ligne des objets qu'aucune liste publiée ne montre ; ils sont omis, et un champ caché n'y paraît donc pas non plus.
- **Un objet à la corbeille** (§ 16.12) n'a pas de page : aucune liste ne le montre, aucun lien n'y mène.
- **Une image, un son ou un fichier** d'un champ que le site montre : *(3.58)* le fichier est copié dans le site (§ 24.9) ; une image se montre, un son se joue, un autre fichier est un lien qui le télécharge sous son nom d'origine (`<a href="../fichiers/….pdf" download="statuts.pdf">statuts.pdf</a>`). *(3.57 : la page n'en écrivait que la description, sans le fichier.)*

### 24.7 Le parcours et les adresses *(3.57)*

- **Le parcours, de proche en proche** : l'écran du site, puis chaque écran qu'un bouton visible et actif ouvre (événement exactement `Ouvrir l'écran X.`) ; chaque objet qu'une ligne mène à sa fiche ; depuis une fiche, rien de plus (une fiche n'ajoute jamais d'objet : rien ne fuit de lien en lien). Un ensemble « déjà vu » arrête les boucles (A ouvre B qui ouvre A). **Au plus 10'000 pages** : au-delà, « Le site dépasse 10000 pages, la limite de la publication : rien n'est écrit. Allège ses listes (« dont … »), ou publie-le en plusieurs sites. » (la variable `GRYM_PAGES_AU_PLUS` change la limite, pour les essais).
- **Les adresses** : `index.html` pour l'écran du site ; `ecran/<nom>.html` pour un autre écran ; `<entité>/<identifiant>.html` pour un objet, l'entité **au singulier** (le pluriel ne se devine pas) ; `style.css` ; la marque `.grym-site` ; *(3.58)* `fichiers/<empreinte>.<extension>` pour un fichier copié, `index.css` ou `ecran/<nom>.css` pour la feuille d'un écran en position libre (§ 24.9). Elles ne dépendent que du programme et des identifiants (jamais réattribués, § 16.3), jamais de l'ordre du parcours ni du moment. Les liens sont **relatifs** (`ecran/compositeurs-d-ici.html` depuis l'accueil, `../compositeur/1.html` depuis une fiche).
- **Le nom de fichier** d'un écran ou d'une entité : pour un écran, sans sa préposition de tête (`de la `, `de l'`, `des `, `du `, `de `, `d'`) ; puis les lettres en minuscules, sans accent (`é` → `e`, `œ` → `oe`, `æ` → `ae`, `ß` → `ss`), les chiffres gardés, tout le reste (espaces, apostrophes, ponctuation) en un tiret, sans tiret au bord. « des compositeurs d'ici » → `ecran/compositeurs-d-ici.html` ; « œuvre » → `oeuvre/12.html` ; « ligne de commande » → `ligne-de-commande/7.html`. Seuls `a`–`z`, `0`–`9` et `-` en sortent : jamais `/`, jamais `..`. Deux écrans (ou deux entités) qui donneraient le même nom sont refusés : « L'écran des compositeurs d'ici et l'écran des compositeurs d'içi auraient la même adresse, « ecran/compositeurs-d-ici.html » : renomme l'un des deux. » ; une entité dont le dossier serait `ecran/` aussi. Le texte d'un objet n'entre jamais dans une adresse, et s'échappe dans la page (`<script>` y devient `&lt;script&gt;`).

### 24.8 Le dossier écrit, le déterminisme *(3.57)*

- **Un dossier neuf ou vide** : s'il existe et n'est pas vide, refus sans rien y toucher ; un lien ou un fichier à sa place aussi. *(3.59)* Sauf s'il porte la marque `.grym-site` : il est alors republié (§ 24.10), et le refus d'un dossier non vide sans marque dit pourquoi (§ 24.10).
- **Tout ou rien** : les pages s'écrivent dans `<dossier>.provisoire`, à côté, renommé en `<dossier>` à la fin. *(3.58)* Les pages et les fichiers se font d'abord en mémoire, et le provisoire ne naît qu'une fois tout fait : un refus, quel qu'il soit, n'écrit rien sur le disque ; les fichiers s'écrivent dans l'ordre de leurs adresses. Une page qui échoue à sa ligne le dit (« La page « ecran/compositeurs-d-ici.html » (l'écran des compositeurs d'ici) ne se publie pas : essai.grym:21:5 : … Rien n'est écrit. »), et tout ce qui était écrit s'efface : rien ne reste qui aurait l'air d'un site complet. Un `<dossier>.provisoire` laissé par un arrêt brutal était refusé en 3.57 et 3.58, jamais effacé d'office ; *(3.59)* s'il porte la marque, il est supprimé avant de commencer, sans elle il est refusé (§ 24.10).
- **La feuille** `style.css` est celle que `grym servir` sert, avec le thème du programme (`Les écrans ont la couleur …`, § 22.5). Aucun script, aucun formulaire.
- **Le déterminisme** : deux publications de la même base par le même programme donnent des dossiers identiques, octet pour octet. `aujourd'hui` est la seule source de changement, fixée une fois au départ pour toutes les pages ; la variable `GRYM_HORLOGE` la fixe pour les essais (§ 23.7). La marque `.grym-site` ne porte pas de date. *(3.58)* « Publié le » ne se met que sur les pages qui lisent le jour (§ 24.9) ; les autres restent identiques d'un jour à l'autre.
- **Essais** : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c` (les deux phrases, leurs refus, l'aller-retour) ; `tests/publier` (sh : un site d'essai publié fichier par fichier, chaque lien résolu, les champs cachés absents de tout le dossier, le courriel publié quand la phrase le dit, le mot de passe jamais, les refus avant écriture, le dossier plein intact, une page qui échoue sans rien laisser, la limite de pages, deux adresses pareilles, le déterminisme, la base identique et rien de né à côté ; puis `exemples/partotheque-site.grym`, publié, et une copie de `projets/Amis du Tilleul`, refusée). Le code : `src/publier.c` (la commande), `src/site.c` (adresses, refus, des fonctions pures), `machine_publier_fiche` et `machine_champs_du_site` (`src/vm.c`).

### 24.9 Les fichiers, les feuilles, « Publié le » *(3.58)*

- **Les fichiers copiés.** Ce qu'une page publiée montre d'un fichier y est copié : les octets d'un champ `(image)`, `(son)` ou `(fichier)` d'une fiche, `l'image « plan.png »` d'un écran, une image calculée (`l'image de …`, § 22.8) qui ne dépend que de la base, l'image d'une tuile, le logo, la signature et la police du thème (§ 22.5). Chacun s'écrit **une fois**, sous `fichiers/<empreinte>.<extension>`, où l'empreinte est le SHA-256 de son contenu, en 64 chiffres hexadécimaux minuscules : le même contenu montré par deux objets, deux écrans ou deux pages n'a qu'une copie ; deux fichiers différents de même nom (deux « photo.png ») en ont deux. Le nom ne dépend que du contenu : il ne change pas d'une publication à l'autre. Les octets sont ceux de la base ou du disque, intacts.
- **L'extension** vient du format reconnu au contenu : `png`, `jpg`, `gif`, `webp` pour une image ; `wav`, `mp3`, `aac`, `m4a`, `ogg`, `webm`, `flac` pour un son ; `ttf`, `otf` pour une police. Pour un autre fichier, celle de son nom d'origine, en minuscules, si c'est celle d'un document courant (`pdf`, `txt`, `csv`, `tsv`, `rtf`, `odt`, `ods`, `odp`, `odg`, `doc`, `docx`, `xls`, `xlsx`, `ppt`, `pptx`, `zip`, `epub`, `ics`, `vcf`, `gpx`, et celles des images, sons et vidéos courants) ; sinon, **aucune** : un fichier `page.html`, `x.svg` ou `x.js` venu d'un champ devient `fichiers/<empreinte>`, qu'un hébergeur ne servira jamais comme une page ou un script ; le lien le télécharge sous son nom d'origine.
- **Une image SVG n'est jamais un fichier du site** (une signature, un logo, une tuile, une image d'écran) : servie seule par un hébergeur, elle jouerait ses scripts comme une page, dans le domaine du site. Elle est mise dans la page elle-même, `<img src="data:image/svg+xml;base64,…">`, où aucun navigateur ne joue de script ; ses octets sont intacts.
- **Les liens sont relatifs** : `fichiers/…` depuis `index.html`, `../fichiers/…` depuis `ecran/` et `<entité>/` ; la police, nommée par `style.css`, à la racine : `url(fichiers/….otf)`. **Aucune adresse du serveur** (`/image/…`, `/ecran-image/…`, `/ecran-style/…`, `/logo`, `/signature`, `/police`, `/style.css`) ne reste dans le site.
- **Les feuilles.** `style.css`, une fois, à la racine : la feuille que `grym servir` sert, avec le thème du programme et sa police, plus la règle du pied. Un écran en position libre (§ 22.9) a en plus sa feuille des places, à côté de sa page : `index.css` pour l'écran du site, `ecran/<nom>.css` pour un autre, liée par la page (`<link rel="stylesheet" href="../ecran/plan.css">`).
- **« Publié le 15.03.2027 »**, en pied de page (`<footer class="publie">`), au format suisse, seulement sur une page dont le contenu a lu le jour : un texte, un titre, une condition (`visible si`, `actif si`, `dont`) ou une liste qui lit `aujourd'hui` (ou `la date prévue`, ou une heure seule `en format universel`), directement ou par un calcul. Le jour est celui fixé une fois au départ (`GRYM_HORLOGE` pour les essais). Les autres pages ne portent aucune date : publiées un autre jour, elles sont identiques octet pour octet.
- **Les refus, avant d'écrire quoi que ce soit** : un fichier écrit dans le programme qui a disparu (`l'image « plan.png »`, le logo, la signature, la police) est refusé par l'analyse, à sa ligne (« Fichier « plan.png » introuvable ou illisible. ») ; un fichier d'un champ qui ne se lit plus refuse la page de son objet (« La page « membre/1.html » (l'objet n° 1, membre) ne se publie pas : Le fichier « … » du champ « document » ne se lit pas : … Rien n'est écrit. ») ; une image qui dépend de la ligne choisie reste refusée (« L'image de l'écran des membres (ligne 10) dépend du membre choisi de l'écran : une page fixe n'a pas de choix. », § 24.3). Le dossier ne naît pas.
- **Ce qui ne change pas** : `grym servir` rend les mêmes pages, octet pour octet (sauf le correctif ci-dessous) ; l'interface des écrans (`src/interface.h`) est inchangée (une fiche publiée porte le nom d'origine d'un fichier dans le champ `indication` de son élément) ; aucun format ne change.
- **Correctif** : une image calculée dont le fichier venait d'un objet relu de la base (`l'image de la photo du membre conservé dont …`) restait vide, ses octets n'étant pas lus (dans `grym servir` et l'atelier aussi) ; ils se lisent maintenant à l'affichage.
- **Pas encore** : les polices de GrymoiR embarquées (le site emploie celles du système, sauf la police du thème). *(3.59)* Republier : § 24.10.
- **Essais** : `tests/publier-fichiers` (sh : une image d'un champ, copiée une fois pour deux objets, ses octets comparés par `cmp` ; un son ; un PDF, son extension gardée ; un fichier HTML, sans extension ; l'image d'un écran montrée par deux écrans ; le logo, la signature, la police ; l'écran en position libre et sa feuille ; « Publié le » sur le seul écran qui lit `aujourd'hui`, puis par une liste et par une condition ; aucune adresse du serveur, par `grep` sur tout le dossier ; chaque lien et chaque `url()` résolu ; deux publications identiques ; deux jours, une seule page qui change ; une signature SVG mise dans la page, aucun `.svg` dans le site ; un fichier disparu, refusé sans dossier ; une image de la ligne choisie, refusée ; une image calculée, copiée) ; `tests/publier` (l'image de l'accueil copiée, « Publié le » sur l'accueil qui lit `aujourd'hui`).

### 24.10 Republier *(3.59)*

- **Un site publié par grym se reconnaît à sa marque** : le fichier `.grym-site`, à la racine du dossier, que chaque publication y écrit (depuis la 3.57, le même texte, sans date). Il doit être un vrai fichier (jamais un lien), au contenu exact ; le dossier, un vrai dossier. `grym publier` dans un dossier qui la porte **republie** : le site entier est refait (en mémoire, puis dans `<dossier>.provisoire`, comme pour un site neuf, § 24.8), puis remplace l'ancien **en entier** : un fichier ajouté à la main dans le dossier se perd (la marque le dit), une page dont l'objet a quitté la base (supprimé, à la corbeille, plus atteint par une liste) disparaît. Au bout : « « essai.grym » est republié dans « essai.site » : 8 pages, à la place du site précédent. » (un site neuf garde « « essai.grym » est publié dans « essai.site » : 8 pages. »).
- **Le remplacement, en trois temps**, seulement une fois le nouveau site écrit en entier et le dossier vérifié de nouveau (toujours un site marqué, rien de né à la place de l'ancien) : l'ancien site est renommé en `<dossier>.ancien` ; le provisoire est renommé en `<dossier>` ; l'ancien est supprimé. **Une étape qui échoue défait les précédentes** : l'ancien site revient à sa place, intact, et le provisoire s'efface : « « essai.site » ne se renomme pas en « essai.site.ancien » : rien n'est changé, l'ancien site reste en place. », « « essai.site.provisoire » ne se renomme pas en « essai.site » : rien n'est changé, l'ancien site reste en place. ». Si l'ancien ne revient pas non plus, le message dit où il est : « … et l'ancien site ne reprend pas sa place : il est dans « essai.site.ancien », à renommer en « essai.site » à la main. ».
- **Si seule la suppression de l'ancien échoue**, le nouveau site est en place : le bilan le dit, puis « Attention : l'ancien site, « essai.site.ancien », ne s'est pas supprimé : le nouveau site est en place dans « essai.site » ; efface « essai.site.ancien » à la main (la prochaine publication essaiera aussi). », et **le code de sortie est 2** (0 : publié ou republié ; 1 : rien n'est changé). Un script voit ainsi qu'un reste attend, sans prendre pour un échec un site bien en place. La suppression garde la marque jusqu'au bout : un ancien site à moitié supprimé se reconnaît encore.
- **La suppression est sûre** (`grym_supprimer_arbre`, `src/chemins.c`) : un lien symbolique dans l'ancien site (vers un dossier ou un fichier extérieur, ou cassé) est supprimé lui-même, **jamais suivi** ; elle ne sort jamais du dossier (POSIX : descente par descripteurs, `openat` avec `O_NOFOLLOW`, jamais dans un autre système de fichiers monté dedans ; Windows : un lien ou une jonction est supprimé sans être parcouru) ; une entrée qui résiste n'arrête pas les autres, et l'échec se dit.
- **Un dossier non vide sans la marque**, ou dont la marque n'est pas celle de grym (un autre contenu, un lien) : refus, rien n'est touché : « Le dossier « essai.site » existe et n'est pas vide, sans la marque « .grym-site » : ce n'est pas un site publié par grym, et la publication n'y touche pas. Choisis un autre dossier (--dossier), ou vide celui-ci. ». Un lien ou un fichier à la place du dossier : refus comme avant (§ 24.8). Un dossier vide reçoit un site neuf.
- **Les restes d'un arrêt brutal.** Tout se regarde avant de toucher à quoi que ce soit. Un `<dossier>.provisoire` ou un `<dossier>.ancien` qui existe sans la marque (ou qui est un lien, un fichier) : refus qui le nomme, rien n'est touché : « « essai.site.provisoire » existe déjà, sans la marque « .grym-site » : ce n'est pas un reste d'une publication de grym, et la publication n'y touche pas. Supprime-le ou renomme-le, puis publie de nouveau. ». Marqués, ils se règlent avant de commencer, chacun dit sur sa ligne : le provisoire est supprimé (« « essai.site.provisoire », reste d'une publication interrompue, est supprimé. ») ; **un ancien site sans dossier à côté** (arrêt entre les deux renommages) **reprend sa place d'abord** (« « essai.site.ancien », l'ancien site laissé par une publication interrompue, reprend sa place : « essai.site ». »), puis la publication continue et le republie : c'est le dernier site complet qu'on sait avoir été en place, alors qu'un provisoire peut être incomplet ; si la publication est ensuite refusée (une page qui échoue, la limite de pages), l'ancien site reste à sa place. Un ancien site à côté d'un site marqué (arrêt pendant la suppression, ou suppression refusée) est supprimé. Un ancien site à côté d'un dossier vide : refus, la publication ne choisit pas entre eux.
- **Les mêmes octets** : republier sans que rien ait changé (programme, base, jour) redonne le même dossier, octet pour octet (`diff -r` vide entre avant et après). **Les dates des fichiers, elles, changent toutes** à chaque republication, puisque chaque fichier est écrit de nouveau. Pour envoyer le site chez un hébergeur, comparer les **octets**, jamais les dates : `rsync --checksum` (ou `-c`) n'envoie que les fichiers dont le contenu a changé ; un `rsync` sans cette option, ou un client FTP qui compare les dates, renverrait tout le site à chaque fois. Un dépôt `git` du dossier ne voit, lui, que les contenus (`git diff`). Voir `web.md` § 4.3 et § 6.4.
- **Pour les essais seulement**, la variable `GRYM_PUBLIER_ECHEC` fait échouer une étape du remplacement (`renommer-ancien`, `renommer-provisoire`, `remettre-ancien`, `supprimer-ancien`, séparées par des espaces), comme `GRYM_PAGES_AU_PLUS` change la limite de pages.
- **Ce qui ne change pas** : les pages et les adresses (§ 24.5 à 24.9), le refus de tout ce qui empêche la publication avant d'écrire, la base en lecture seule, `grym servir`, aucun format.
- **Essais** : `tests/publier-republier` (sh : republier sans changement, trois fois, mêmes octets et message « republié » ; un fichier ajouté à la main, perdu ; une autre base, une page née et une page disparue, puis le retour au premier site octet pour octet ; un dossier non vide sans marque, une marque étrangère, une marque en lien : refusés mot pour mot, intacts ; un lien et un fichier à la place du dossier ; un provisoire marqué nettoyé, un provisoire sans marque ou en lien refusé ; un ancien site seul remis en place, puis republié, ou laissé en place quand la limite de pages refuse ; un ancien en trop nettoyé, un ancien sans marque refusé ; un échec injecté à chaque étape, l'ancien site intact octet pour octet et aucun reste ; la suppression qui échoue, code 2, le reste nettoyé à la publication suivante ; sauf pour root, le dossier parent en lecture seule (l'ancien site intact, aucun reste) et un sous-dossier de l'ancien site protégé (la suppression échoue pour de vrai, la marque gardée) ; des liens vers un dossier et un fichier extérieurs et un lien cassé dans l'ancien site, jamais suivis) ; `tests/publier` (le site d'essai republié à l'identique ; le refus d'un dossier plein, son nouveau message). Le code : `src/publier.c` (`dossier_pret`, `porte_la_marque`, le remplacement), `grym_supprimer_arbre` (`src/chemins.c`).

### 24.11 Le service derrière un frontal *(3.60)*

Une préparation, **sans rien exposer** : `grym` n'écoute toujours que sur 127.0.0.1, et la charte (art. 11) reste telle quelle. Ce que la 3.60 pose, c'est ce qu'il faut à l'aiguilleur (`grym servir --sessions`, `docs/v2.md`, § 11) pour tourner un jour derrière un serveur frontal, celui qui reçoit les visiteurs en HTTPS et lui transmet leurs requêtes.

```
grym servir app.grym --public nom.exemple.ch [--frontal 127.0.0.1] [--cookie-secure] [--port N]
```

- **`--public nom.exemple.ch`** : le nom sous lequel les visiteurs ouvrent le site ; il entraîne `--sessions`. C'est le **seul** hôte accepté (« Nom d'hôte inattendu. » pour tout autre, y compris `127.0.0.1:port`), écrit comme le navigateur l'envoie : minuscules, chiffres, tirets, points, sans `https://` ni port. L'écoute reste en clair sur 127.0.0.1, au port de `--port` (sans lui, le système en choisit un, que l'aiguilleur annonce). Au démarrage : « « app.grym » est servi en public, une session par navigateur, derrière un frontal : », puis l'adresse où le frontal transmet, celle que les visiteurs ouvrent, et « Aucun port n'est ouvert vers l'extérieur : grym n'écoute que sur cette machine. ». Aucun navigateur ne s'ouvre.
- **Pas de jeton d'adresse.** Un visiteur sans cookie qui demande une page (GET) reçoit sa place, son cookie (`HttpOnly`, `SameSite=Strict`) et un renvoi à `/` ; sa session ne naît qu'à la requête suivante, quand il présente le cookie : un robot qui ne garde pas les cookies ne lance aucun processus. Un envoi (POST) sans cookie est refusé. Un cookie inconnu (une place reprise) vaut un nouveau visiteur.
- **Chaque visiteur se connecte.** Le programme doit dire `Les utilisateurs se connectent.` (§ 16.20), sinon : « « app.grym » ne dit pas « Les utilisateurs se connectent. » : en public, chaque visiteur se connecte. ». Un visiteur sans compte ne voit que la page de connexion. *(3.61)* Des écrans ouverts à tous : décidé, non (§ 24.12).
- **Jamais de premier compte en public.** « Tant qu'aucun utilisateur n'est conservé, la connexion crée le premier » (§ 16.20) : sur internet, le premier venu l'aurait. L'aiguilleur lit la base, sans rien y écrire ni la créer, et refuse de démarrer : « « app.grym » n'a encore aucun utilisateur : crée le premier compte sur ce poste (« grym lancer app.grym »), puis sers-le en public. Sur internet, le premier venu deviendrait le premier compte. ». Une base qui n'est pas à jour pour le programme est refusée avec son message (§ 24.4). Si les utilisateurs disparaissent pendant que le service tourne, la session s'arrête à sa ligne : « Aucun utilisateur n'est conservé : le premier compte se crée sur le poste, pas sur un site public. ».
- **`--frontal adresse`** (IPv4, 127.0.0.1 par défaut) : l'adresse d'où le frontal se connecte. Derrière lui, toutes les requêtes ont la même adresse ; celle du visiteur se lit dans `X-Forwarded-For`, **seulement quand la requête vient du frontal déclaré** : la dernière adresse du dernier en-tête de ce nom, celle que le frontal a vue lui-même (ce qui précède, le visiteur a pu l'écrire). Venu d'ailleurs, absent ou illisible, l'en-tête est ignoré. Une adresse IPv6 se compte par réseau (ses 64 premiers bits). Tant que l'écoute est sur 127.0.0.1, seul un frontal de la même machine peut se connecter : une autre adresse de `--frontal` ne sert qu'à ne croire personne.
- **Les freins, par adresse de visiteur**, sur dix minutes : dix nouveaux visiteurs (« Trop de visites depuis cette adresse : attends dix minutes. », 429), et **dix essais de connexion refusés** (« Trop d'essais de connexion depuis cette adresse : attends dix minutes. », 429), nom inconnu ou mot de passe faux. Le second arrête tout visiteur non connecté de cette adresse, ancien ou nouveau ; un visiteur déjà connecté de la même adresse (un collègue derrière le même routeur) reste servi. Chaque session dit ses essais à l'aiguilleur sur sa sortie ; il les compte à la requête suivante, donc à un ou deux essais près quand des requêtes se croisent. La table garde 1024 adresses (64 jusqu'à la 3.59).
- **`--cookie-secure`** : le frontal fait le HTTPS. Le cookie porte `Secure` et la seule origine acceptée pour un envoi est `https://nom.exemple.ch` ; sans l'option, `http://nom.exemple.ch` (un essai en clair). Oublier l'option derrière un frontal en HTTPS ne laisse rien passer : chaque envoi est refusé (« Origine inattendue. »).
- **Le site plein.** 32 places, comme avant ; une place dont la session ne tourne plus se reprend. Quand toutes tournent, le visiteur suivant reçoit une page (503, `Retry-After: 120`) : « Le site est plein », au lieu de la ligne de texte du service ordinaire. Cette page n'a pas le thème de l'application, qu'une session seule connaît : elle a le sien, sobre, clair ou sombre selon le navigateur. *(3.61)* Le plafond reste à 32, sur mesure (§ 24.12).
- **Refus à la commande** : « --public et --reseau ne vont pas ensemble : derrière un frontal, c'est lui qui chiffre. » ; « --public attend un nom de domaine, comme « nom.exemple.ch » : « … » n'en est pas un. » ; « --frontal attend une adresse IPv4, comme « 127.0.0.1 » : « … » n'en est pas une. » ; « --frontal et --cookie-secure n'ont de sens qu'avec --public. ».
- **Ce qui ne change pas** : `grym servir`, `--sessions` et `--reseau` sans `--public` (le jeton d'adresse, les hôtes, les freins, la réponse 503 en texte), aucun format, aucune base. Les fichiers de démarrage (`--systemd`, `--plist`, `--tache`) reprennent les trois options telles quelles.
- **Pas fait, et pas prévu** *(3.61, § 24.12)* : exposer quoi que ce soit, écouter ailleurs que sur 127.0.0.1, un visiteur sans compte, un jeton par formulaire. Le mode WAL : mesuré, non posé.
- **Essais** : `tests/sessions-public` (sh et `tests/sessions/public.py`, un client qui joue le frontal : les refus de la commande mot pour mot, sans base créée ; la session publique sans utilisateur ; l'annonce ; l'entrée sans jeton, le nom public seul, les origines, un envoi sans cookie ; aucune écoute hors de 127.0.0.1 ; douze adresses qui ne se bloquent pas, une adresse freinée, la dernière adresse d'une liste et de deux en-têtes, IPv6 par réseau, un en-tête illisible, un en-tête venu d'un autre que le frontal ; dix essais de connexion, le visiteur connecté épargné ; trente-deux sessions et la page du site plein ; le cookie `Secure` et l'origine en https ; le service ordinaire inchangé). Le code : `src/aiguilleur.c` (`adresse_visiteur`, `placer`, `recopier`), `connecter` (`src/vm.c`), `public_sans_utilisateur` (`src/grym.c`), `base_nombre_conserves` (`src/base.c`).

### 24.12 Le site public est le site publié *(3.61)*

Aucune phrase nouvelle, aucun comportement changé : une décision, ses mesures, son guide.

- **La décision** (29 novembre 2026, plan `conceptions/3-web-public.md`, Q3, réponse C ; charte 1.73, art. 11) : ce qu'internet voit d'une application est son **site publié** (`grym publier`, § 24.5 à 24.10), un dossier de pages fixes chez un hébergeur. L'application, avec ses comptes et ses données, ne se montre pas à internet : au cabinet par `--reseau`, hors du cabinet par un VPN. Un site public n'a pas de visiteur connecté ; l'application n'a pas de visiteur anonyme. Aucune phrase du genre « Les visiteurs voient l'écran … sans se connecter. » n'entre dans le langage.
- **`grym servir --public`** (§ 24.11) reste ce qu'il est : une préparation, sur 127.0.0.1. Rien ne l'expose et aucun guide ne dit comment.
- **Le WAL, mesuré, n'est pas posé.** `outils/mesure-sessions` sert un petit programme à huit visiteurs qui écrivent en même temps (200 réponses chacun, trois passes, Linux x86_64, non rejoué sur un Mac). Journal par défaut de SQLite : aucune réponse en échec, délai médian 5 à 6 ms, 95e centile 82 à 83 ms, pire 0,7 à 1,4 s. La même base en WAL : médiane 6 ms, 95e centile 38 à 40 ms, pire 0,4 à 0,8 s. Le WAL raccourcit les attentes rares sans rien réparer, ajoute deux fichiers à côté de la base et ne fonctionne pas sur un système de fichiers réseau : la base garde son journal par défaut. Aucune base ne change.
- **Le plafond de 32 sessions est gardé**, sur mesure : 5 Mo de mémoire résidente pour une session d'un programme de quinze lignes, 17 Mo pour Praxis à son écran de bienvenue sur une base vide, soit de l'ordre de 550 Mo pour trente-deux sessions de Praxis. Avec une base remplie : non mesuré.
- **Le guide** : `docs/deploiement-public.md` (publier, relire, envoyer en comparant les octets, ce que disent les pages d'Infomaniak, ce qui reste à regarder sur place). Sa commande `rsync` n'est pas jouée par les essais.
- **L'outil** : `outils/mesure-sessions [visiteurs] [tours]`, un banc comme `outils/banc-de-mesure` : il mesure, ne vérifie rien, ne bloque aucune publication.

## 25. Recevoir du monde *(3.62 : lire un calendrier ; 3.63 : l'écrire ; 3.65 : relever un courriel)*

GrymoiR parlait au monde (envois, courriels, § 22.18 et 22.27) ; ce chantier lui apprend à en recevoir (plan : `conceptions/2-recevoir-du-monde.md`). **Décidé le 29 novembre 2026** (questions Q1 à Q3 du plan) : **aucune porte web**. GrymoiR n'écoute aucune adresse pour qu'un service l'appelle : cela demanderait un port joignable depuis internet, ce que la charte écarte (art. 11). Ce qui se reçoit vient d'une lecture que le programme fait lui-même : un calendrier lu (§ 25.1), puis un courriel relevé (§ 25.3). Dans l'autre sens, un calendrier s'écrit en un fichier (§ 25.2), que le programme range ou envoie comme tout fichier. Ce qu'un service enverrait de lui-même, le programme va le chercher, par un bouton ou par une échéance (§ 23).

### 25.1 Lire un calendrier *(3.62)*

```
Le relevé vaut la lecture de (l'adresse de l'agenda du cabinet conservé).
Pour chaque e du champ « VEVENT » du relevé :
    Afficher le champ « SUMMARY » de e puis le champ « DTSTART » de e en date locale puis le champ « DTSTART » de e en heure locale.
```

- **`le champ « … » de x`** et **`Pour chaque … du champ « … » de x`** (§ 22.18) lisent aussi un calendrier iCalendar (RFC 5545, IETF, 2009) : un texte ou un fichier qui commence par `BEGIN:`, après une marque d'ordre et des blancs. Les règles sont celles du XML (2.84) :
  - **le premier composant est le document** : son nom ne s'écrit pas dans les chemins (`« VEVENT »`, pas `« VCALENDAR.VEVENT »`) ;
  - **un composant** (`VEVENT`, `VTODO`, `VALARM`…) est un élément : répété, il fait une liste, dans l'ordre ; seul, une liste d'un. Lu ou parcouru, il rend sa source, telle qu'écrite, et se relit donc lui-même (`le champ « UID » de e`) ;
  - **une propriété** est un champ, sous son nom **en majuscules** (`summary:` se lit par `« SUMMARY »`) ; répétée (`ATTENDEE`), elle fait une liste, et `le champ` rend la première ;
  - **un paramètre** se lit par `« PROPRIÉTÉ@PARAMÈTRE »` (`« ATTENDEE@CN »`, `« DTSTART@VALUE »`) ; d'une propriété répétée, ceux de la première.
- **Le texte est décodé** : les lignes pliées sont dépliées (une fin de ligne suivie d'une espace ou d'une tabulation), les fins de ligne `CRLF` ou `LF` sont acceptées, et `\,` `\;` `\\` rendent leur caractère, `\n` un retour à la ligne. Une valeur de paramètre entre guillemets peut porter `:`, `;` et `,`.
- **Une propriété qui porte un fuseau** (`DTSTART;TZID=Europe/Zurich:20261128T130000`) garde ce fuseau devant sa valeur : `TZID=Europe/Zurich:20261128T130000`. Ainsi sa lecture en date ou en heure le voit, et ne prend jamais l'heure d'un autre fuseau pour celle d'ici.
- **`en date locale`, `en heure locale`** (2.60) lisent, en plus de la forme `2026-10-28T13:30:00Z` :
  - `20261128T130000Z` : un moment en temps universel, converti dans le fuseau de l'ordinateur, heure d'été comprise ;
  - `20261128T130000` : un moment sans fuseau, pris tel quel pour l'heure de l'ordinateur ;
  - `TZID=Europe/Zurich:20261128T130000` : pris tel quel **si ce fuseau est celui de l'ordinateur**. Sinon : « Le fuseau « America/New_York » n'est pas celui de l'ordinateur (« Europe/Zurich ») : GrymoiR ne le convertit pas encore. » ;
  - `20261224` : un jour entier. `en date locale` rend le jour ; `en heure locale` rend `absent` (un jour entier n'a pas d'heure).
- **Le fuseau de l'ordinateur** se connaît par la variable `TZ` quand elle nomme un fuseau, sinon par le lien `/etc/localtime` (macOS, Linux). **Sous Windows il ne se connaît pas ainsi** : une valeur à `TZID` y est refusée (« Le fuseau « Europe/Zurich » ne se compare pas à celui de l'ordinateur sur ce système : GrymoiR ne le convertit pas encore. ») ; les moments en `Z` et sans fuseau s'y lisent.
- **Un calendrier mal formé** échoue à sa ligne, avec le numéro de la ligne du calendrier : « Ce n'est pas un calendrier lisible : « VEVENT » ne s'y lit pas. Calendrier mal formé, ligne 3 : « END:VCALENDAR » ne ferme pas « VEVENT ». » ; de même « « VCALENDAR » n'est pas fermé. », « « : » attendu après le nom de la propriété. », « du contenu après la fin du calendrier. ». Un composant absent d'une boucle : « Aucun élément « VTODO » dans ce calendrier. ».
- **Ce qui n'est pas fait** : les répétitions (`RRULE`, `EXDATE`) ne sont pas développées, le champ se lit tel quel ; un fuseau étranger n'est pas converti ; les définitions `VTIMEZONE` se lisent comme des composants, sans effet sur les heures.
- **Compatibilité** : un texte qui commence par `BEGIN:` n'était ni du JSON ni du XML, et sa lecture par `le champ` échouait déjà (« La réponse n'est pas du JSON … ») ; `en date locale` refusait ces formes. Aucun programme qui tournait ne change de sens ; aucune base, aucun format.
- **Correctif, forme compacte** : un adjectif après une conversion (`« 3 » en nombre est absent`, `… en heure locale est absent`) s'écrivait `_en_nombre _absent`, que la forme compacte ne savait pas relire (« « absent » inattendu ») : `grym traduire` produisait un fichier refusé. Elle le relit. Défaut ancien, trouvé par le balayage sur un essai du calendrier.
- **Essais** : `tests/test_machine.c` (un calendrier à deux événements, lignes pliées, échappements, paramètre entre guillemets, propriété répétée, composant imbriqué, fuseau ; un composant seul ; quatre calendriers mal formés ; les quatre formes de moment, le fuseau étranger refusé, le jour entier). Le code : `json_depuis_icalendar` (`src/json.c`), `moment_de_calendrier` (`src/vm.c`), `grym_fuseau_local` (`src/chemins.c`).

### 25.2 Écrire un calendrier *(3.63)*

```
Le calendrier des séances, « Praxis », montre :
    Pour chaque séance conservée dont le statut = « prévue » et la date ≥ aujourd'hui, par date :
        l'événement :
            l'identifiant : la séance,
            le début : la date de la séance à l'heure de la séance,
            la durée : la durée de la séance,
            le titre : « Séance ».

Enregistrer le calendrier des séances dans « agenda.ics ».
```

- **`Le calendrier des séances, « Praxis », montre :`** déclare un calendrier, au niveau du programme, avant son usage, comme un XML (§ 22.19). Le mot qui lie fait partie de son nom : `des séances`, `de garde`, `du cabinet`, `d'agenda`. **`le calendrier des séances`** l'écrit et rend un fichier, `Praxis.ics`, en iCalendar (RFC 5545), UTF-8. Le texte entre guillemets nomme le calendrier et son fichier : court (60 octets au plus), sans `/`, `\`, `:` ni les autres caractères qu'un nom de fichier refuse.
- **`l'événement :`** ouvre un événement ; ses lignes viennent en dessous, indentées, séparées par des virgules, la dernière du calendrier finie par un point :
  - **`l'identifiant : v`** (obligatoire) : un **objet conservé** ou un texte. Il devient l'identifiant de l'événement (`UID`), le même d'une écriture à l'autre : pour un objet, son entité et son identifiant en base, qui n'est jamais réattribué (§ 16.3), `séance-12@grymoir`. Sans lui : « Un événement a son identifiant : sans lui, le téléphone le dédouble à chaque lecture. »
  - **`le début : d à h`** (obligatoire) : une date et une heure, **celles de l'ordinateur**, écrites en temps universel (`DTSTART:20261128T130000Z`), heure d'été comprise. **`le début : d`**, sans heure (ou avec une heure absente) : un jour entier (`DTSTART;VALUE=DATE:20261224`).
  - **`la durée : n`** : en minutes, un nombre entier supérieur à zéro ; ou **`la fin : d à h`**. Pour des jours entiers, `la fin : d` donne le **dernier jour compris** (la norme veut le lendemain dans le fichier : `le début : 24.12.2026, la fin : 26.12.2026` écrit `DTEND;VALUE=DATE:20261227`). Ni durée ni fin : un instant, ou un seul jour.
  - **`le titre : v`**, **`le lieu : v`**, **`la description : v`** : des textes (un nombre, une date, une heure s'écrivent comme `Afficher` les écrit). Une valeur absente n'est pas écrite.
- Une ligne n'est une ligne d'événement que suivie de `:` : `Le titre vaut …` reste une phrase. Une phrase y écrit aussi (`Pour chaque … :`, `Si … :`, `Le x vaut …`), comme dans un XML ; un calendrier sans événement est un calendrier.
- **Ce qui part sur un téléphone s'écrit.** Le calendrier ne montre que ses lignes ; aucun champ n'y entre de lui-même. L'exemple écrit « Séance », pas le nom du patient : c'est un choix du programme, que la grammaire rend visible.
- **Ses valeurs**, comme un XML (2.63) : `Le calendrier de garde d'un thérapeute, « Garde », montre :`, puis `le calendrier de garde du thérapeute`.
- **Le fichier** : `VERSION:2.0`, `PRODID:-//GrymoiR//<nom>//FR`, `CALSCALE:GREGORIAN`, `X-WR-CALNAME:<nom>` (le nom que les agendas affichent ; propriété d'usage, hors de la norme, citée de mémoire), puis un `VEVENT` par événement : `UID`, `DTSTAMP` (le moment de l'écriture, ajouté par la machine), `DTSTART`, `DTEND`, `SUMMARY`, `LOCATION`, `DESCRIPTION`. Lignes finies par CRLF, pliées à 75 octets sans couper un caractère, `\` `;` `,` et retours à la ligne échappés. Le fichier se relit par `le champ « … »` (§ 25.1).
- **Les refus à l'exécution**, à la ligne de l'événement : « Un événement a son début : « le début : la date à l'heure ». » ; « L'événement a déjà son titre. » (de même pour chaque ligne) ; « Un événement a sa durée ou sa fin, pas les deux. » ; « Un événement d'un jour entier n'a pas de durée : donne l'heure de son début (« le début : la date à 14:00 »), ou sa fin. » ; « Le début et la fin d'un événement vont ensemble : deux jours entiers, ou deux moments avec leur heure. » ; « La fin de l'événement précède son début. » ; « L'identifiant d'un événement est un objet conservé ou un texte. » ; « Le début d'un événement est une date, ou une date et une heure : « le début : la date à 14:00 ». » ; « La durée d'un événement est un nombre entier de minutes, supérieur à zéro. ».
- **Les refus à l'analyse** : « « le titre » s'écrit dans un événement : « l'événement : ». » ; « Un événement ne contient pas d'événement. » ; « Le calendrier de c est déjà déclaré. » ; « Le nom d'un calendrier devient un nom de fichier : un texte court, sans « / », « \ » ni « : ». ».
- **Forme compacte** : `_calendrier des_séances « Praxis »` … `_fin` (`d_agenda` pour `d'agenda`) ; `_événement` … `_fin` ; `_identifiant v`, `_début d`, `_début d _à h`, `_durée n`, `_fin_à d`, `_fin_à d _à h`, `_titre v`, `_lieu v`, `_description v` ; `_calendrier des_séances` dans une expression, `_calendrier de_garde(t)` avec ses valeurs.
- **Compatibilité** : `Le calendrier de x, « … », montre :` était refusé (« Verbe manquant … »), c'est maintenant une déclaration. `le calendrier de la saison` (un champ, une variable) garde son sens : l'expression ne désigne un calendrier déclaré que s'il l'est, sous ce nom exact. Aucune instruction nouvelle dans le bytecode : le calendrier s'écrit par celles du XML, sa « racine » marquée ; un grym plus ancien qui lirait un tel bytecode écrirait un XML sans sens au lieu de refuser. Aucune base, aucun format ne change.
- **Pas fait** : les répétitions, les rappels (`VALARM`), les fuseaux nommés à l'écriture (tout est en temps universel), publier le fichier à une adresse (aucune porte web, § 25).
- **Essais** : `tests/test_machine.c` (deux séances écrites puis relues, heure d'été et d'hiver ; un jour entier et sa fin, un titre plié, une description sur deux lignes, la taille du fichier ; un calendrier vide ; quinze refus), `tests/test_compact.c` (deux allers-retours), et le balayage (chaque programme des essais par ses trois formes). Le code : `declaration_calendrier`, `element_calendrier` (`src/analyseur.c`), `cal_poser`, `cal_fermer`, `cal_ligne_ecrire` (`src/vm.c`).

### 25.3 Relever un courriel *(3.65)*

```
La base est chiffrée.
Un cabinet, conservé, a :
    une adresse de courriel (texte),
    un serveur de courriel (texte),
    un serveur de réception (texte), facultatif,
    un compte de courriel (texte),
    une clé de courriel (secret).
Une demande, conservée, a : un objet (texte), un expéditeur (texte), un texte (texte), une date (date), des pièces (fichier).
Quand un courriel arrive dans la messagerie du cabinet conservé :
    La d vaut une nouvelle demande :
        L'objet vaut l'objet du courriel reçu.
        L'expéditeur vaut l'expéditeur annoncé du courriel reçu.
        Le texte vaut le texte du courriel reçu.
        La date vaut la date du courriel reçu.
    Conserver la d.
```

- **La tournure.** `Quand un courriel arrive dans la messagerie de M :`, au premier niveau, suivie d'un bloc : une échéance (§ 23), de la sorte 9. `de`, `du`, `de la`, `d'` se contractent comme ailleurs (`du cabinet conservé`, `de la clinique conservée`). Refusée jusqu'à la 3.65 (« « Quand on … » attendu ») : aucun programme ne change de sens.
- **La messagerie** `M` est une expression, celle de l'envoi (§ 22.27) : un objet conservé, que la relève **relit à chaque fois** (un mot de passe changé dans l'application vaut dès la relève suivante). Elle se lit dans le contexte de l'échéance : les déclarations et la base, jamais une variable du programme. Son entité a les champs `serveur de courriel`, `compte de courriel` et `clé de courriel` (un secret, donc une base chiffrée, § 22.17) ; `adresse de courriel` ne sert qu'à envoyer. **Un champ facultatif de plus, `serveur de réception`** (texte), donne le serveur IMAP quand il diffère de celui de l'envoi (`imap.gmail.com` et `smtp.gmail.com`, de mémoire) ; sans lui, ou vide, l'hôte du `serveur de courriel`, sans son port. `hôte:port` choisit le port ; sinon 993.
- **La clé de l'échéance est la messagerie en forme canonique** : `quand un courriel arrive dans la messagerie du cabinet conservé`, la même que le programme soit en forme compacte ou réécrit par `grym formater` (`dont nom = « B »` devient `dont le nom = « B »`). Deux blocs sur la même messagerie : « « Quand un courriel arrive dans la messagerie du cabinet conservé » existe déjà (ligne 8) : réunis les deux blocs. » Deux messageries (`… dont le nom = « Accueil »`, `… dont le nom = « Compta »`) : deux blocs. **Changer l'expression la fait naître de nouveau** : ce qui est alors dans la boîte est noté connu, sans être traité.
- **`le courriel reçu`** se lit par ses parties, dans ce bloc seulement :
  - **`l'expéditeur annoncé du courriel reçu`** : l'adresse de `From:`, le domaine en minuscules ; absent sans adresse lisible. **`annoncé` n'est pas décoratif** : `From:` se falsifie, et le nom le dit à qui lit le programme. `l'expéditeur du courriel reçu` : « L'expéditeur d'un courriel n'est pas prouvé : écris « l'expéditeur annoncé du courriel reçu ». » ;
  - **`l'objet`**, **`le texte`** : des textes, décodés en UTF-8 (vides s'ils manquent). Le texte est la partie texte du message ; à défaut, sa partie HTML, sans balises ;
  - **`la date`**, **`l'heure`** : le moment de `Date:`, dans le fuseau de l'ordinateur ; absents sans `Date:` lisible ;
  - **`l'identifiant`** : le `Message-ID`, sans `< >` ; absent sans lui ;
  - **`les pièces jointes`** : une liste de fichiers (§ 15.1), dans l'ordre du message, chacun sous son nom décodé (`pièce` sans nom) ; **`le nombre de pièces jointes du courriel reçu`** les compte.
  - Ailleurs : « « le courriel reçu » ne vaut que dans « Quand un courriel arrive dans … : ». » ; seul : « « le courriel reçu » se lit par ses parties : l'expéditeur annoncé, l'objet, le texte, la date, l'heure, l'identifiant, les pièces jointes. » ; `la date prévue` : « Un courriel reçu n'a pas de date prévue : « la date du courriel reçu ». ». Un nom déclaré `courriel reçu` l'emporte, un champ aussi : aucun mot réservé.
- **Le décodage** (`src/mime.c`) : RFC 5322 ; MIME (RFC 2045, 2046) : multipart à 16 niveaux au plus, base64, quoted-printable ; en-têtes encodés (RFC 2047) ; noms de fichiers (RFC 2231). Jeux de caractères lus : UTF-8, US-ASCII, ISO-8859-1, ISO-8859-15, Windows-1252 ; un autre : les octets hors ASCII deviennent U+FFFD. Ce que les messageries écrivent de travers (une frontière jamais fermée, de l'UTF-8 brut dans un en-tête) se lit de travers plutôt que d'être refusé. Seul un message vide ne se lit pas : il échoue (« Le courriel est vide. »).
- **Les refus de l'en-tête** : `Quand un courriel arrive :` : « « dans la messagerie de … » attendu : « Quand un courriel arrive dans la messagerie du cabinet conservé : ». » ; `… dans « boîte » :`, `… dans la messagerie :` : « « Quand un courriel arrive dans la messagerie du cabinet conservé : » attendu. » ; une entité à qui il manque un champ : « La messagerie n'a pas de champ « serveur de courriel ». » ; une valeur qui n'est pas un objet conservé : « La messagerie est un objet conservé, avec ses champs de courriel (§ 22.27) : « … dans la messagerie du cabinet conservé : ». » ; une variable du programme : le refus du § 23.2.
- **La relève.** Le veilleur de l'application (`grym-atelier veiller`, § 23.9) relève chaque messagerie **toutes les 5 minutes**, en IMAP (RFC 9051) sur TLS implicite, avec les certificats du système : `LOGIN` (un mot de passe accentué part en littéral), **`EXAMINE INBOX`**, la boîte de réception ouverte en lecture seule, `UID SEARCH ALL`, puis, pour chaque courriel nouveau, du plus ancien au plus récent, `UID FETCH n (UID BODY.PEEK[])`. **Rien n'est écrit dans la boîte** : ni marqué lu, ni déplacé, ni effacé ; aucune commande qui la change n'est envoyée (essai : le faux serveur n'en reçoit aucune). La base se souvient de chaque courriel. `grym veiller` seul ne relève pas (le cœur n'a pas de client TLS avec les autorités du système, plan § 8) : « « quand un courriel arrive dans la messagerie du cabinet conservé » attend l'application : elle relève une messagerie. Le veilleur ne relève pas ; les courriels restent dans la boîte, et l'application les prendra à son ouverture. »
- **Ce qui identifie un courriel** : l'UIDVALIDITY de la boîte et son UID, que le serveur ne réattribue pas tant que l'UIDVALIDITY ne change pas (RFC 9051, § 2.3.1.1, de mémoire). Un courriel noté n'est pas repris.
- **Un courriel se joue comme une arrivée** (§ 23.8) : les déclarations, l'état de départ, puis le bloc, dans une transaction où la marque « ce courriel est traité » s'écrit d'abord ; un second veilleur sur la même base la trouve, et ne fait rien. Le journal : « [15.03.2027 07:31:02] Le courriel « Rendez-vous », de renee@exemple.ch, dans la messagerie du cabinet conservé : traité en 0,2 s. »
- **La naissance** (§ 23.6, comme le dossier surveillé) : à sa première relève, les courriels **déjà dans la boîte** sont **notés connus, sans être traités** : « « quand un courriel arrive dans la messagerie du cabinet conservé » est neuve : 2 courriels déjà dans la boîte de réception sont notés connus, sans être traités. » Une boîte vide : « … la boîte de réception est vide ; chaque courriel qui y arrivera sera traité. » Une boîte refaite par son serveur (une autre UIDVALIDITY) naît de nouveau : « … trouve une boîte refaite (son UIDVALIDITY a changé) : … » ; rien n'est rejoué.
- **L'échec sans personne** : tout ce que le bloc a écrit est annulé ; le courriel est noté échoué et l'échec s'écrit dans la base, montré à la prochaine ouverture (§ 23.9) : « Le courriel « rate », de x@exemple.ch, reçu dans la messagerie du cabinet conservé, a échoué : Division par zéro (ligne 22). Rien n'a été écrit. » Il n'est **pas repris** (choix de la 3.65 : un courriel qui fait échouer le bloc le referait à chaque relève). Il reste dans la boîte. Un courriel illisible (vide) échoue ainsi, sans jouer le bloc, désigné par son numéro (« Le courriel n° 12, … »). Un envoi dans le bloc valide ce qui le précède (§ 22.18), comme ailleurs.
- **Ce qui n'échoue pas** : la messagerie illisible (un champ vide), le serveur injoignable, un compte refusé, un courriel qui ne se lit plus : le journal le dit, une fois (« « quand un courriel arrive … » : la relève de la messagerie du cabinet conservé a échoué : Le compte ou la clé de courriel est refusé : le serveur a répondu NO … Le veilleur réessaie au tour suivant. »), et la relève suivante reprend. Rien n'est noté.
- **La base.** Une table interne de plus, née au premier besoin, dans la transaction ; `BASE_FORMAT` ne change pas, et un programme sans relève n'en reçoit aucune : `grym_courriel (cle TEXT NOT NULL, uidvalidite INTEGER NOT NULL, uid INTEGER NOT NULL, moment TEXT NOT NULL, issue TEXT NOT NULL, PRIMARY KEY (cle, uidvalidite, uid))`, `issue` valant `traité`, `échoué`, `connu` ; l'UID 0, qu'IMAP n'attribue jamais, marque la naissance (`née`). Un échec s'écrit dans `grym_echec`, sa désignation (« « Rendez-vous », de renee@exemple.ch ») à la place de l'occurrence.
- **`grym echeances`** la liste : « Quand un courriel arrive dans la messagerie du cabinet conservé : relève la boîte de réception de la messagerie. Elle attend l'application : elle relève une messagerie. »
- **Forme compacte** : `_quand_courriel (_le cabinet _conservé)`, puis le bloc et `_fin` ; `(_courriel_reçu).objet`, `(_courriel_reçu).expéditeur_annoncé`, `(_courriel_reçu).pièces_jointes` ; `_nombre_de (_courriel_reçu).pièces_jointes`.
- **Le plan** (`conceptions/2-recevoir-du-monde.md`, § 3.2) prévoyait autrement trois choses, tranchées le 1er décembre 2026 : le courriel traité **reste dans la boîte** (le plan le rangeait dans un dossier « Traités par GrymoiR ») ; un courriel en échec n'est pas repris (le plan disait trois essais) ; la forme compacte suit celle du dossier surveillé (`_quand_courriel`, `_courriel_reçu`).
- **Correctif, § 22.27** : `Envoyer un courriel … depuis le cabinet conservé`, l'exemple même du § 22.27, échouait (« Le champ « adresse de courriel » de la messagerie est vide. ») quand l'objet venait d'être retrouvé dans la base : ses champs n'étaient pas encore lus. Ils le sont. Défaut présent depuis la 2.94, trouvé en écrivant la relève.
- **Pas fait** : `, relevée toutes les 2 minutes` (la cadence est fixe, 5 minutes ; `GRYM_CADENCE_RELEVE` la change, pour les essais) ; un autre dossier que la boîte de réception ; ranger ou marquer un courriel traité ; la sorte d'échec `réception` ; la relève par `grym` seul ; `OAUTH` (Gmail et Outlook demandent souvent un mot de passe d'application, de mémoire, à vérifier chez chacun) ; les scénarios (`On reçoit le courriel « essais/a.eml »`).
- **Essais** : `tests/test_analyseur.c` (la tournure, les parties, tous les refus), `tests/test_compact.c`, `tests/test_imprimeur.c`, `tests/test_echeances.c` (la clé, le texte de l'échec), `tests/test_mime.c` (le décodage, 57 essais), `tests/test_machine.c` (l'envoi depuis une messagerie retrouvée), `tests/courriel-recu` (sh, sans réseau : la messagerie et son serveur de réception, la naissance, un courriel traité une fois, un échec, un courriel vide, une boîte refaite, `grym veiller` et `grym echeances`), `tests/releve` (sh et Python, un faux serveur IMAP local en TLS : le client seul, puis `grym-atelier veiller` de la naissance à l'échec ; sauté sans atelier, sans python3 ou sans openssl). Le code : `echeance_courriel`, `courriel_recu` (`src/analyseur.c`), `machine_messagerie`, `machine_courriels_connus`, `machine_executer_courriel` (`src/vm.c`), `passage_messagerie` (`src/veilleur.c`), `grym_relever` (`src/atelier/releve.cpp`), `mime_lire` (`src/mime.c`).

## 26. Les langues de l'application *(3.128 : la déclaration, le passage, la langue de session)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, étape 1 (§ 9.6). Le programme reste écrit en français ; seule l'application, devant la personne qui s'en sert, change de langue. À cette étape, la langue de session change les dates en toutes lettres (§ 14.8), les valeurs `vrai`, `faux` et `absent` qu'`Afficher` écrit seules, et l'attribut `lang` des pages ; les textes des écrans viendront avec le catalogue (étape 2). Depuis 3.158 (règle de sûreté, § 26.6), seul un **texte montré** (`Afficher`, les textes d'un écran ou d'un document) écrit la date en toutes lettres dans la langue de session ; une clé, un chemin, une comparaison, un courriel ou un export sans portée l'écrivent en français.

```
L'application parle français et allemand.
Afficher 16.10.2026 en toutes lettres.
Passer l'application en allemand.
Afficher 16.10.2026 en toutes lettres.
Afficher la langue de l'application.
```

donne « vendredi 16 octobre 2026 », « Freitag, 16. Oktober 2026 », puis « allemand ».

- **`L'application parle français et allemand.`** : de une à quatre langues parmi `français`, `allemand`, `italien`, `anglais`, en toutes lettres (pas les codes), virgules entre elles et `et` devant la dernière. Une fois, au premier niveau. La **première** nommée est la langue de départ. Refus : « « L'application parle » attend des langues connues : « roumain » n'en est pas une (français, allemand, italien ou anglais). », « « français » est nommé deux fois. », « « L'application parle … » se dit une seule fois. », « « L'application parle … » s'écrit au premier niveau. »
- **`Passer l'application en allemand.`** change la langue de session, partout, à l'instant. Une phrase comme une autre, dans une action, un événement, un essai. Elle demande la déclaration plus haut dans le programme : « « Passer l'application » demande « L'application parle … » en tête du programme. » Le nom est celui d'une langue connue, en toutes lettres : « « klingon » n'est pas une langue connue (français, allemand, italien ou anglais). » Une langue connue que l'application ne parle pas s'analyse, et **échoue à l'exécution**, de sorte `langue` (§ 18.2) : « L'application ne parle pas italien : elle parle français et allemand. » ; `En cas d'échec de langue :` la rattrape.
- **Le passage ne se défait pas** : un échec rattrapé rend aux noms et à la base leur état d'avant l'essai (§ 18), pas la langue. `Essayer : Passer l'application en allemand. Afficher 1 / 0.` laisse l'application en allemand dans le bloc `En cas d'échec`.
- **`la langue de l'application`** : un texte, le nom de la langue de session (« allemand »). Lisible partout ; sans la déclaration, « français ». Un nom déclaré `application` l'emporte (`la langue de l'application` est alors le champ d'un objet).
- **Sans la déclaration, rien ne change** : la langue de session est le français, le programme compilé ne reçoit aucune instruction nouvelle, ce qu'il affiche ne change pas d'un octet.
- **`GRYM_LANGUE` et `grym servir --langue allemand`** choisissent la langue de départ pour un essai ou un poste : la variable (nom ou code, `allemand` ou `de`, sans égard à la casse) est lue quand l'application déclare ses langues, et prise **seulement** si elle nomme l'une d'elles ; sinon (inconnue, vide, non parlée) elle est ignorée, sans message. `grym servir --langue allemand` la pose pour sa machine (et le démarrage automatique la garde) ; pour `grym lancer`, la variable suffit : `GRYM_LANGUE=allemand grym lancer app.grym`.
- **`vrai`, `faux`, `absent` affichés seuls** : `Afficher vrai.` écrit « wahr » en allemand, « vero » en italien, « true » en anglais (`faux` : « falsch », « falso », « false » ; `absent` : « fehlt », « assente », « absent »), dans la langue de session. Cela ne vaut que pour **une valeur nue** d'`Afficher` : `suivi de`, `{…}`, `vaut`, `devient` et les clés écrivent toujours `vrai`, `faux`, `absent`, quelle que soit la langue (un texte rangé ou comparé ne change pas d'un jour à l'autre). `Afficher « x » suivi de t suivi de 21.09.2026.` donne `xvrai21.09.2026` en toute langue. Une liste, une cellule ou une zone qui contient un booléen n'est pas encore touchée (étapes 2 et 3).
- **L'attribut `lang`** des pages que sert `grym servir` (page d'un écran, page finale, page simple, manifeste) et des documents et rapports HTML est le code de la langue de session (`fr`, `de`, `it`, `en`) ; `fr` sans déclaration, comme avant, octet pour octet. La page « le site est plein » de l'aiguilleur, qui n'a pas de session, reste en `fr`.
- **Pas encore** : `Passer l'application dans la langue de l'utilisateur connecté.` (la langue retenue d'un lancement à l'autre : § 26.3) ; les messages de la connexion (étape 6). Les messages de la machine suivent la langue (§ 26.4). Le chrome des interfaces suit la langue (§ 26.3) ; celui de la connexion (étape 6) et des PDF (étape 7) reste en français. Les textes du développeur entre guillemets se traduisent déjà (§ 26.1), les libellés déduits des noms, les mots de GrymoiR et les valeurs permises aussi (§ 26.2) Le titre d'une fiche ouverte (`Ouvrir la fiche`) ou publiée, quand l'entité n'a pas de clé texte, reste en français (« une facture ») ; seule `Afficher la fiche`, dans la console, traduit le sien.
- **Forme compacte** : `_langues français allemand`, `_passer_langue allemand`, `_langue_de_application`.
- **Bytecode** : `LANGUES « fr de »` en tête du bloc principal, `PASSER_LANGUE` (docs/vm.md, 2.68).

### 26.1 Le catalogue des traductions *(3.133)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, § 3.2 et § 3.6. Les traductions des textes du développeur se donnent dans le programme, pour quelques-uns, ou dans un tableau à côté, pour tout le reste. Elles se lisent **à la compilation** et se rangent dans le programme compilé : une application fabriquée ne dépend d'aucun fichier. Le catalogue est lu, vérifié et rangé ; la machine l'applique aux textes du développeur dans la langue de session.

```
L'application parle français et allemand.
En allemand, « Facture » se dit « Rechnung ».
Les traductions se lisent dans « traductions.csv ».
```

- **`En allemand, « Facture » se dit « Rechnung ».`** : au premier niveau, après `L'application parle …`, dans une langue qu'elle parle (`allemand`, `italien`, `anglais`, en toutes lettres). La **clé** est le texte français tel qu'il est écrit entre les guillemets ; la traduction s'affichera **telle quelle** (ni capitale, ni sigles, ni élision). Refus : « « En allemand, … se dit … » demande « L'application parle … » en tête du programme. », « L'application ne parle pas italien : elle parle français et allemand. », « « klingon » n'est pas une langue connue (français, allemand, italien ou anglais). », « « En français » ne se dit pas : le texte entre guillemets est déjà le français. », « « En allemand, … se dit … » s'écrit au premier niveau. », « Traduction vide : sans traduction, le français s'affiche. »
- **`Les traductions se lisent dans « traductions.csv ».`** : une fois, au premier niveau, après la déclaration. Le chemin part du dossier du programme, comme `Utiliser` (§ 21.3), jamais du dossier courant ; il y reste (un sous-dossier est permis) : un chemin absolu, une lettre de lecteur ou un segment `..` sont refusés, « Le catalogue « ../x.csv » doit être dans le dossier du programme. » Le fichier est un tableau (§ 15.5) : UTF-8, marque d'ordre permise, `;` entre les cellules, guillemets (`"Nom; prénom"`, `""` pour un guillemet), fins de ligne CRLF ou LF, lignes vides sautées. La première ligne porte les titres, sans égard à la casse : `Français` (obligatoire, la clé), `Allemand`, `Italien`, `Anglais`, et `Où` (facultative, le contexte pour le traducteur, ignorée). La colonne d'une langue que l'application ne déclare pas est ignorée ; une colonne sans titre ou d'un autre titre (`Remarques`) aussi. Une langue déclarée sans colonne n'a simplement pas de traduction. Les textes sont lus en NFC, comme le programme : une clé écrite « e » + accent combinant est la même que « é ». Une cellule vide n'est pas une traduction : le français s'affichera. Une ligne dont la cellule `Français` est vide ne compte pas.
- **Refus du tableau** : « Le catalogue « traductions.csv » est introuvable dans le dossier du programme. », « Le catalogue « traductions.csv » n'a pas de colonne « Français » : la clé de chaque ligne est le texte français. », « Le catalogue « traductions.csv » a deux colonnes « Allemand ». », « « traductions.csv » ligne 14 : 3 cellules pour 4 colonnes. », « « traductions.csv » ligne 9 : un caractère de commande (U+001E) ne se met pas dans un texte affiché. » (U+0000 à U+001F, dans une clé ou une traduction), « « traductions.csv » ligne 1 : le texte n'est pas en UTF-8 (enregistre le tableau en « CSV UTF-8 »). », « « traductions.csv » : un guillemet n'est pas refermé. » La ligne est celle du fichier où la ligne du tableau commence.
- **Une clé, une traduction par langue** : deux sources pour un même texte français et une même langue sont refusées, avec les deux emplacements, les phrases du programme d'abord : « « Facture » est traduite deux fois en allemand : ligne 12 du programme, ligne 40 de traductions.csv. », ou « … : ligne 12 du programme, ligne 15 du programme. » Le même texte traduit dans deux langues, ici et là, est accepté.
- **Forme compacte** : `_en_allemand « Facture » « Rechnung »`, `_traductions « traductions.csv »`.
- **Ce qui se traduit** : un texte entre guillemets passé tel quel à `Afficher`, `Refuser` ou `Signaler` (`Afficher « Bonjour ».` montre « Guten Tag » en allemand ; le motif d'un `Refuser` rattrapé est la traduction, sa sorte reste `refus`) ; à l'ouverture d'un écran ou d'un document, son titre, le texte d'un bouton, d'un texte fixe, d'un onglet, d'un groupe, d'un menu, l'indication et l'unité d'une zone, la description d'une tuile, la question et le mot à taper d'un bouton à confirmer (le mot attendu est celui qui s'affiche) ; chaque morceau entre guillemets d'un texte calculé d'écran ou de document (`le texte « Total : » suivi du total`) et d'un titre calculé. Une clé absente, ou une cellule vide : le français. Une traduction s'affiche telle quelle, et toujours comme du texte (le serveur l'échappe : `<script>` reste lisible, jamais exécuté).
- **Ce qui ne se traduit pas** (règle de sûreté, conception 7, § 4.2) : un texte assemblé hors d'un écran (`Afficher « Bon » suivi de « jour ».` reste « Bonjour »), une valeur rangée (`Le t vaut « Bon ».` puis `Afficher t.`), un texte passé à `vaut`, `devient`, une clé : une clé rangée en base ne change pas quand l'employé change de langue. L'entité d'une liste non plus ; le libellé d'une zone, déduit de son nom, suit § 26.2.
- **Le nom d'un bouton reste le français** : l'identité d'un élément est son rang ; un geste qui nomme un bouton le cherche par son texte français, quelle que soit la langue affichée : `On clique sur « Enregistrer » dans l'écran x.` dans un scénario, `clic=Enregistrer` envoyé au serveur, Échap sur le bouton « Fermer » dans l'atelier, `grym-atelier --capture … --clics Enregistrer`, le lien d'un bouton publié par `grym publier` (§ 24.5), le rangement des boutons qui se déplacent (§ 22.5, 3.118). Ce rangement est gardé sous le titre **français** de l'écran, avec les noms français des boutons : le même rangement vaut dans toutes les langues, et rien de traduit ne se range dans les réglages. Deux boutons traduits par le même mot (« OK ») gardent chacun leur événement.
- **`grym textes fichier.grym`** : écrit sur la **sortie standard**, jamais dans un fichier, le tableau des textes à traduire : `Français;Allemand;Où` (une colonne par langue déclarée hors français, dans l'ordre écrit, la casse initiale en capitale), puis un texte par ligne, dans l'ordre d'apparition, sans doublon de clé (le premier emplacement gagne), avec ce que le catalogue en dit déjà et son `Où`, `fichier.grym:ligne` ; les lignes du tableau que le programme n'appelle plus viennent **en dernier**, avec `périmé` en guise d'emplacement. Les cellules s'écrivent comme l'export d'un tableau (§ 15.4) : entre guillemets si elles contiennent `;`, un guillemet, un retour à la ligne ou une espace au bord, le guillemet doublé ; fins de ligne LF, sans marque d'ordre. `grym textes a.grym > traductions-nouveau.csv && mv traductions-nouveau.csv traductions.csv` donne le fichier que `Les traductions se lisent dans « traductions.csv ».` relit (les colonnes `Où` et les langues non déclarées s'ignorent) ; `grym textes` ne réécrit jamais le tableau en place : rediriger vers le tableau que le programme lit le ferait vider par le shell avant la lecture, et toutes les traductions seraient perdues. Si la sortie standard est ce fichier même (même fichier sur le disque), `grym textes` refuse avant de compiler, sortie 1 : « « traductions.csv » est le tableau que lit le programme : écris dans un autre fichier, puis remplace-le. » (le shell l'a déjà vidé : la phrase dit ce qui vient d'arriver ; sous Windows, rien ne se vérifie). La liste est **exactement** celle que la machine cherche dans le catalogue : les prédicats `textes_litteral` et `textes_assemblage_d_ecran` (`src/textes.c`) décident, pour le compilateur comme pour la liste, quels textes se traduisent ; `tests/test_machine.c` compare la liste aux textes que la machine traduit vraiment (titre déduit du nom de l'écran compris : « des factures » donne `Factures`). Un texte calculé d'écran n'y met que ses morceaux littéraux. Sans `L'application parle …`, ou avec le seul français : « « a.grym » ne parle qu'une langue : … », sortie 1. `grym verifier` dit ceux qui manquent (§ 11.3).
- **Bytecode** : `CATALOGUE`, juste après `LANGUES`, seulement s'il y a au moins une traduction ; sa constante range `clé␟fr␟de␟it␟en` par texte (docs/vm.md, 2.73). `TRADUIRE` suit la constante d'un texte qui se traduit, seulement quand le programme a un catalogue. Sans traduction, ou sans la déclaration, rien ne change : ni le bytecode, ni l'affichage.

### 26.2 Les libellés déduits et les mots de GrymoiR *(3.138)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, § 2.2 et § 6 (étape 3). Ce que GrymoiR **déduit d'un nom** (le libellé d'une zone, le titre d'une colonne, la ligne d'une fiche, « Séances », « Nouvelle séance ») et ce qu'il **écrit lui-même** (« Total », « … : aucun », les boutons « Supprimer » et « Fermer ») s'affichent dans la langue de session.

```
L'application parle français et allemand.
En allemand, « Numéro RCC » se dit « ZSR-Nummer ».
En allemand, « Nouvelle séance » se dit « Neue Sitzung ».
Passer l'application en allemand.
```

- **La clé** est le libellé français **tel qu'il s'affiche aujourd'hui**, majuscule en tête et sigles compris (§ 2.4) : `un numéro rcc (texte)` se montre « Numéro RCC », sa clé est `Numéro RCC`. Un pluriel et un bouton de création se traduisent par **la phrase entière** (« Séances », « Nouvelle séance ») : le genre se lit dans la phrase du traducteur, jamais dans un calcul. Un tableau de fiche qui porte le nom de son lien (« Séances (patient) ») traduit « Séances », le nom du lien reste écrit.
- **L'ordre de recherche** : le catalogue du développeur (§ 26.1), puis la **table livrée** avec GrymoiR, puis le français. Le développeur remplace donc un mot livré : `En allemand, « Total » se dit « Gesamt ».` l'emporte sur « Summe ».
- **La table livrée** (`src/libelles.c`, non relue par un locuteur, conception 7, § 9.7) : « Total » (Summe, Totale, Total), « Supprimer » (Löschen, Elimina, Delete), « Fermer » (Schliessen, Chiudi, Close), « Modifier », le bouton de la fiche (Bearbeiten, Modifica, Edit), « Document » (Dokument, Documento, Document), « Affichage » (Anzeige, Visualizzazione, Display), « Nombre », la colonne d'un graphique compté (Anzahl, Numero, Count), et le gabarit d'une liste vide de la fiche, `{1} : aucun` (`{1}: keine`, `{1}: nessuno`, `{1}: none`), où `{1}` est le libellé, traduit lui-même. « Nouveau » et « Nouvelle » seuls n'y sont pas.
- **Où** : le libellé d'une zone d'écran ou de document, les titres des colonnes d'une liste (écrites ou par défaut), la fiche (`Ouvrir la fiche`, `Afficher la fiche`, la fiche publiée par `grym publier`) : ses lignes, son titre, ses tableaux (titre, colonnes, ligne « Total », bouton « Nouvelle … »), « … : aucun », ses boutons « Modifier » et « Fermer » ; les libellés du formulaire de saisie dans l'atelier et le navigateur ; le titre « Document » d'un document sans titre ; « Affichage » au-dessus de ce que le programme a affiché, dans le navigateur (catalogue, puis table livrée, comme le reste). Le texte d'un bouton, d'un texte fixe, d'un onglet, d'un groupe ou d'un menu d'écran passe aussi par la table livrée : un écran généré (`un bouton « Supprimer »`, `un bouton « Fermer »`) se montre en allemand sans catalogue ; de même, un bouton du développeur `« Modifier »` se montre « Bearbeiten » sans catalogue (son geste reste `clic=Modifier`).
- **Ce qui reste en français** : la base, `Si`, `dont`, les clés, `suivi de` ; les exports (§ 15.4, § 15.6 : titres de colonnes et ligne « Total » d'un tableau ou d'un rapport), quelle que soit la langue de session *(3.158 : seule une portée explicite, `, en allemand`, les change, § 26.6)* ; la question de la console (`Nom ?`). *(3.148)* Les messages de la machine suivent désormais la langue de session et citent le libellé **tel que la zone le montre** (« Füllen Sie „ZSR-Nummer“ aus: Dieses Feld ist obligatorisch. ») : § 26.4. Un geste vise toujours le nom français : `clic=Supprimer`, `clic=Fermer`, `clic=Nouvelle séance`, `On clique sur « Supprimer » …` jouent quelle que soit la langue affichée ; une ligne choisie ouvre sa fiche.
- **Sans la déclaration, ou en français**, rien ne change d'un octet. Une traduction s'affiche telle quelle, comme du texte.
- **Les valeurs permises** (§ 16.15, § 22.7) s'affichent traduites et **reviennent en français** : `En allemand, « à payer » se dit « zu bezahlen ».` La clé est la valeur telle qu'écrite ; la recherche suit le même ordre (catalogue, table livrée, français). Elles se montrent traduites dans les cellules d'une liste (l'étiquette colorée garde la couleur de sa valeur française), les menus et les boutons radio d'une zone, la valeur d'une zone, la fiche (affichée, déduite ou publiée), les propositions et la valeur actuelle d'un formulaire dans l'atelier et le navigateur, par `Afficher` d'un champ montré seul (`Afficher le paiement de f.` écrit « bezahlt ») et dans un texte calculé d'écran ou de document. Seule une valeur permise **de ce champ, dans l'entité de l'objet** se traduit : un champ homonyme d'une autre entité, texte libre ou à d'autres valeurs, reste tel quel. `Refuser` et `Signaler` d'un champ gardent le français : le motif de l'échec se compare et se range (`Refuser le paiement de f.` donne le motif « payée »). Choisir « bezahlt » enregistre « payée » : la valeur reçue d'une zone ou d'un formulaire est retraduite **avant** toute vérification, écriture ou calcul ; le français envoyé (un navigateur, un geste d'essai) revient tel quel. La base, `Si`, `dont`, `suivi de`, une valeur rangée dans un nom (`Le t vaut le paiement de f.` puis `Afficher t.`) et la question de la console restent en français (les messages de la machine, eux, citent les valeurs telles qu'elles s'affichent, § 26.4) : `Afficher le paiement de f suivi de « ».` écrit « payée ». Une liste triée par une valeur permise garde l'ordre du français (celui de la base), dans toutes les langues. Une valeur sans traduction s'affiche en français et revient en français. Un geste d'essai choisit une valeur par son nom français : `On choisit « payée » dans le paiement de l'écran x.` joue dans l'écran allemand.
- **Les outils** : `grym textes` (§ 26.1) liste aussi ce que GrymoiR déduit, **après** les textes écrits, famille après famille, chacune dans l'ordre du programme et sans doublon (le premier `Où` gagne) : le libellé de chaque zone d'écran, de chaque colonne écrite d'une liste et de chaque champ d'entité ou d'aptitude (`Nom;;libellé du champ « nom »`, `Numéro RCC;;libellé du champ « numéro RCC »`) ; ceux d'une classe ordinaire seulement si le programme affiche une fiche ou demande un objet ; le nom de chaque classe quand le programme écrit `Afficher la fiche de …`, qui en fait le titre (`Client;;titre de fiche de « client »`) ; pour chaque entité conservée qui désigne une autre classe, son pluriel et son bouton de création dans la fiche de celle-ci (`Patients;;titre de liste de « patient »`, `Nouveau patient;;bouton de création de « patient »`) ; enfin chaque valeur permise d'un champ ou d'une zone (`femme;;valeur permise de « genre »`). Les mots que GrymoiR écrit lui-même (« Total », « Modifier », « … : aucun ») n'y sont pas. Un texte du développeur égal à un mot de la table livrée (« Fermer ») reste listé, cellule vide : le traducteur peut le remplacer ; `grym verifier` ne le compte pas comme manquant quand la machine le cherche aussi dans la table livrée (un bouton, pas `Afficher`). Sur un programme qui montre tout ce qu'il déclare, ce qu'une session allemande cherche dans le catalogue, hors mots de GrymoiR, est exactement ce que `grym textes` liste (essai `essai_textes_visibles`) ; ailleurs, la liste peut compter un champ que rien ne montre : elle ne suit pas l'exécution. Dans l'atelier, « Traduire… » sur une zone sans texte écrit traduit son libellé déduit, et l'éditeur de données traduit le libellé d'un champ et chacune de ses valeurs permises (atelier 1.133).
- **Refus** (à la compilation, pour chaque champ à valeurs permises et chaque langue déclarée) : deux valeurs qui s'afficheraient pareil, ou une valeur dont la traduction est le français d'une autre valeur du même champ (« fini » traduit « payée » quand « payée » est aussi permise) : le retour serait ambigu. « « bar » traduit deux valeurs permises de « moyen » en allemand : « espèces » et « comptant ». » ; « « payée » traduit deux valeurs permises de « état » en allemand : « payée » et « fini ». » Le refus désigne le champ.

### 26.3 Le choix de langue, la langue retenue *(3.143)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, §§ 9.2 et 9.3 (étape 4). La personne qui se sert de l'application choisit sa langue elle-même, dans l'écran ; l'écran ouvert, et ceux qu'il recouvre, passent dans la nouvelle langue sur-le-champ ; le choix se retrouve au lancement suivant.

```
L'application parle français et allemand.
En allemand, « Enregistrer » se dit « Speichern ».
L'écran d'accueil montre :
    un choix de langue,
    un nom (texte), facultatif,
    un bouton « Enregistrer ».
```

- **`un choix de langue`** : un élément d'écran sans texte entre guillemets. Il propose les langues de `L'application parle …`, dans l'ordre déclaré, chacune **écrite dans sa propre langue** : « Français », « Deutsch », « Italiano », « English ». Il se place, se positionne et se range comme un bouton : dans un bloc, en position libre (§ 22.9), **dans un menu** (§ 22.12), `visible si`, `actif si` (§ 22.6). Il n'appelle aucun événement du programme (il n'en a pas : `Quand on …` ne le vise pas). Pas dans un document. Une zone `un choix de langue (texte)` garde son sens : la parenthèse la dit. Refus : sans la déclaration, « « un choix de langue » demande « L'application parle … » en tête du programme. » ; avec une seule langue déclarée, « « un choix de langue » n'a rien à choisir : l'application ne parle qu'une langue. »
- **Le geste** change la langue de session et **redessine sur-le-champ** tous les écrans ouverts, empilés compris : titre, textes, libellés, indications, unités, confirmations, titres de colonnes, cellules, valeurs permises, chacun retraduit **depuis son français** (jamais une traduction de traduction). Ce qui est tapé reste, comme la ligne choisie d'une liste (par son rang) et l'onglet ouvert ; l'identité d'un élément reste son rang, et un geste vise toujours le nom français. Le geste ne passe par aucune transaction du programme, ne s'annule pas par `Annuler` (§ 22.30) et n'appelle aucun événement. Choisir la langue en cours ne fait rien : ni dessin, ni écriture.
- **La langue retenue** : la machine range le choix dans une table à elle, `grym_reglage (cle TEXT PRIMARY KEY, valeur TEXT NOT NULL)`, clé `langue`, valeur le nom de la langue (`allemand`), dans la base de l'application, hors du schéma comme `grym_echeance` ; le développeur n'écrit rien. Au lancement, quand `L'application parle …` s'exécute : la langue rangée, si l'application la parle encore ; sinon (retirée de la déclaration), la langue de départ, sans message. `GRYM_LANGUE` et `grym servir --langue` l'emportent toujours (§ 26). Une base chiffrée se lit après son mot de passe : la question du mot de passe reste dans la langue de départ. `Passer l'application en allemand.` range aussi son choix, et redessine de même les écrans ouverts. Le choix se range **hors de la transaction du programme**, à la prochaine validation (une attente d'écran, une question) ou à la fin de l'exécution : comme le passage lui-même (§ 26), il ne se défait pas, ni par un `Essayer` rattrapé, ni par un événement qui échoue ensuite, ni par une exécution qui échoue. Une écriture refusée (base occupée) ne s'annonce que dans le journal de l'hôte (le terminal de `grym servir`) ; la session garde son choix. La langue du système n'est jamais lue. *(3.153)* Un utilisateur connecté dont l'entité a le champ `langue` : le choix s'écrit dans **ce champ**, et non plus dans `grym_reglage` (§ 26.5).
- **Ce qui ne se range pas** : une application sans base (sans entité conservée) garde le choix pour la session ; `grym servir --sessions` aussi, la base étant celle de tous les postes ; un scénario, sur sa base neuve, part toujours de la langue de départ ; une échéance, une arrivée, un courriel relevé (`grym veiller`, § 23), joués sans personne devant l'écran, partent de la langue de départ, ignorent la langue rangée et n'en rangent aucune ; une publication (`grym publier`) ne lit ni n'écrit le réglage, et sa page fixe ne montre pas le choix.
- **Le navigateur** : un menu `<select>` des langues ; le script l'envoie dès qu'il change, avec les zones tapées ; sans script, le bouton « OK » qui le suit. La page revient dans la nouvelle langue, son attribut `lang` compris. La console n'ouvre pas d'écran. **L'atelier et l'application fabriquée** *(atelier 1.138)* : un menu des langues, rangé comme un bouton (dans un menu, un sous-menu des langues cochées) ; le choisir envoie d'abord une zone tapée et pas encore envoyée, puis redessine l'écran ouvert et ceux qu'il recouvre sans les refaire : la saisie, la ligne choisie, l'onglet et le focus restent. L'aperçu de l'onglet Écrans a son propre choix de langue, qui ne range ni n'écrit rien (conception 7, § 9.4).
- **Dans un scénario** (§ 9.7) : `On choisit l'allemand dans le choix de langue de l'écran d'accueil.` (`On choisit le français …` pour le français) ; un essai lit l'écran dans la langue choisie, mais clique toujours un bouton par son nom français. Refus : « L'application ne parle pas italien : elle parle français et allemand. », « L'écran x n'a pas de choix de langue. » ; à l'exécution, un choix caché ou inactif : « Le choix de langue est caché dans l'écran d'accueil : le geste ne peut pas se faire. » Un fichier de scénarios séparé (`Ces scénarios éprouvent « … ».`) reçoit les langues et le catalogue du programme qu'il éprouve : `Passer l'application en …`, le geste et les textes traduits y valent comme dans le programme.
- **Forme compacte** : `_choix_langue`, `_on_choisit_langue allemand _écran d'accueil`.
- **Le chrome des interfaces** : les mots fixes que le navigateur, la console et l'atelier écrivent eux-mêmes suivent la langue de session, par une table livrée à identifiants (`src/chrome.c`, comme `src/libelles.c` pour les libellés) : « Envoyer », « Annuler », « Valider », « Valider les zones », « Fermer l'écran », « Obligatoire », « Déplacer », « Sélectionner la ligne », « (choisir) », « vider », « Annuler » et « Refaire » (avec leurs info-bulles), « Il y a un problème : » (et son pluriel), la confirmation (« Ce qui suit ne se rattrape pas… », « Le mot tapé ne correspond pas. »), « Rien pour l'instant. », « Aucune ligne. », « Aucune donnée. », le nom du menu des langues, les jours abrégés et l'invite de déplacement de l'agenda, le nom du graphique, « Application terminée. », les pages d'erreur sans connexion (« Image introuvable. »…) ; en console « (- pour vider) » et « Tape « . » seul pour annuler. » ; dans l'atelier et l'application fabriquée « Aucune valeur », « Tape pour chercher… », « Obligatoire », « Choisir un dossier », « Choisir dans le calendrier », « Écrire à », « Ouvrir », « Envoyer », « Annuler », « Arrêter », « En cours… », la confirmation d'un bouton (consigne, « Annuler », « Confirmer »), « Arranger » (bouton, info-bulle, menu du clic droit, bandeau, « Version d'origine », « Terminer »), « Choisir un fichier… », « (changer…) », « Choisir des fichiers » et « Un instant : le travail est en cours… ». Le tri des listes et le calendrier de l'atelier prennent la locale de la langue (fr_CH, de_CH, it_CH, en_GB). Le chrome change en même temps que l'écran à la bascule. En français, exactement les textes d'avant. Restent en français : le filtre des fenêtres de choix de fichier (« Images », « Vidéos, images et sons »), les PDF et la QR-facture (étape 7), les messages de la machine, la page qui refuse une connexion de l'aiguilleur (« Trop de sessions ouvertes », sans session donc sans langue). Allemand, italien et anglais : non relus par un locuteur (conception 7, § 9.7) ; l'allemand vouvoie.
- **Sans la déclaration, rien ne change** : ni bytecode, ni page, ni base.

### 26.4 Les messages de la machine *(3.148)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, § 4.4 (étape 5). Les messages que la machine adresse à la personne qui se sert de l'application s'écrivent dans la langue de session ; ceux qui sont pour le développeur restent en français. Le programme décide par la **sorte** de l'échec (§ 18.2), qui ne change jamais d'une langue à l'autre, pas par son texte.

```
L'application parle français et allemand.
Passer l'application en allemand.
Essayer :
    Afficher « abc » en nombre.
En cas d'échec de lecture, afficher la sorte de l'échec puis le motif de l'échec.
```

donne « lecture „abc“ ist keine Zahl. » ; en français, « lecture « abc » n'est pas un nombre. ». Le même bloc `En cas d'échec de lecture` rattrape la même saisie ratée dans toutes les langues.

- **Ce qui se traduit**, famille par famille : la **saisie d'une zone** ou d'une question (« Une réponse est attendue. », « Réponds par oui ou non. », une heure, une date, un nombre, un nombre entier, une année mal écrits, « Saisie annulée. », une valeur unique « déjà prise », une valeur qui n'est pas permise, les bornes d'une zone : « « Nom » a de 2 à 40 caractères. », la forme d'un courriel, d'un téléphone, d'une adresse web, d'une image, d'un son ou d'une vidéo, « Choisis un fichier. », un lien introuvable par sa clé : « Aucun client conservé n'a « Zoé » pour nom. ») ; les **zones obligatoires** (« Remplis « Nom » : cette zone est obligatoire. », sous la zone, et le résumé « Remplis les zones obligatoires : « Nom », « Ville » et « Pays ». ») ; l'**enregistrement** (un champ sans valeur, l'unicité, la suppression refusée par un lien, un lien vers un objet non conservé ou supprimé, un objet déjà conservé) ; le **fichier** introuvable ou illisible. Les messages de l'analyse, du compilateur, de la migration, de `grym` et les avertissements restent en français : ils sont pour le développeur.
- **La table livrée** (`src/messages.c`, non relue par un locuteur, conception 7, § 9.7) donne, pour chaque phrase française **exacte**, l'allemand, l'italien et l'anglais ; `{1}`, `{2}` y désignent les morceaux de la phrase française dans leur ordre (le nom d'une zone, la valeur tapée), que la traduction peut déplacer, répéter ou omettre. Les accords du français (« une autre cliente conservée ») ne passent pas : la traduction parle d'« un enregistrement » (Eintrag, elemento, record) sans nommer l'entité, jamais déclinée. La valeur tapée n'est jamais relue : « {1} » ou « % » dans une saisie restent tels quels. L'essai `tests/langues-inventaire` échoue si une phrase de la machine passée à la traduction manque à la table, si une ligne de la table n'a plus d'appel, ou si les morceaux ne correspondent pas.
- **Le nom cité** d'un champ ou d'une zone est son libellé **tel qu'il s'affiche** dans la langue de session (le catalogue du développeur, puis la table livrée, sinon le libellé français, § 26.2), entre les guillemets de la langue (« … », „…“, «…», “…”) : `En allemand, « Licence » se dit « Lizenz ».` donne « „Lizenz“ ist eindeutig: Ein anderer Eintrag hat bereits „A-1“. ». La valeur en double est citée telle qu'elle a été écrite. Les valeurs permises énumérées dans un refus s'affichent aussi traduites (« „gratuite“ ist kein erlaubter Wert für „Zahlung“: „à payer“ oder „bezahlt“. »). Ceci lève la décision du § 26.2 (3.138) : « Remplis « … » » cite le libellé traduit sur tous ses chemins à la fois (sous la zone, dans le résumé, à la lecture d'une zone vide).
- **Le motif d'un message traduit est le texte traduit** : `le motif de l'échec` rend « „abc“ ist keine Zahl. » ; il est fait pour être montré. Un programme qui doit décider lit la sorte (art. 13.4).
- **Une erreur de programmation** (« Division par zéro. », un champ qui attend un autre type, une erreur de réseau ou de commande) n'est pas traduite : on n'invente pas des centaines de traductions que personne ne lira, et on ne cache rien. Quand elle arrête le programme sans être rattrapée et que l'**interface** la montre (la page servie, l'écran de l'atelier ou de l'application fabriquée, `grym lancer`, la fenêtre d'un événement raté, les échecs d'échéances montrés à l'ouverture, § 23.6 et § 23.9), elle est **enveloppée** hors du français : « Fehler im Programm (Meldung für den Entwickler): Division par zéro. » (italien : « Errore nel programma (messaggio per lo sviluppatore): … », anglais : « Program error (message for the developer): … »). En français, rien ne l'enveloppe. **L'enveloppe n'est jamais dans le motif** : `le motif de l'échec` rend « Division par zéro. », et un motif recopié par le programme (`vaut`, `suivi de`) puis montré par `Afficher` ne l'est jamais. Un refus voulu (`Refuser « … »`, § 18.1), écrit pour la personne, ne l'est pas non plus. Le fait « traduit ou non » voyage avec l'échec comme sa sorte : un échec qu'aucun bloc ne rattrape remonte traduit (`En cas d'échec de division` ne change rien à « „abc“ ist keine Zahl. ») ; un échec d'échéance le range dans la base avec sa sorte (colonne `traduit` de la table interne `grym_echec`, ajoutée sans annonce par le **premier échec traduit** ; avant elle, un échec compte non traduit : la base d'une application sans `L'application parle …` ne change pas d'un octet), et l'enveloppe se décide à l'ouverture qui le montre, dans la langue de départ de l'application. Le terminal du développeur (`grym servir`, les lignes `fichier:ligne:colonne : erreur :`) garde le motif nu.
- **Oui ou non** : une saisie oui ou non (la console, un formulaire, une zone écrite par un geste d'essai) accepte, en plus de `oui`, `non`, `vrai`, `faux`, les mots de la langue de session, sans égard à la casse : `ja`, `nein` en allemand ; `sì`, `si`, `no` en italien ; `yes`, `no` en anglais. La valeur reste un booléen ; en français, rien ne change (`ja` y est refusé). Seul ce qu'une personne tape suit la langue : une valeur que le programme calcule n'en dépend jamais, `« ja » en vrai ou faux` échoue (sorte `lecture`, « Réponds par oui ou non. », en français) dans toutes les langues. La case à cocher du navigateur et de l'atelier n'envoie jamais de mot tapé.
- *(3.153)* Les questions et les refus de la connexion passent aussi par la table, dans la langue de départ : § 26.5.
- **Pas encore** : la question de la console reste en français (§ 26.2). `Le champ « … » attend …, pas ….` (un type de programme, groupes nominaux du français) reste une erreur de programmation, enveloppée ; seule sa variante « une année » est traduite.
- **Sans la déclaration, ou en français**, chaque message est exactement celui d'avant, octet pour octet.

### 26.5 La langue de l'utilisateur connecté *(3.153)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, § 3.3 (2) et § 9.3 (étape 6). Dans une application à connexion (§ 16.20), la langue suit la personne, pas le poste : chacun retrouve la sienne, sur n'importe quel poste.

```
L'application parle français, allemand et italien.
Les utilisateurs se connectent.
Un utilisateur, conservé, a :
    un nom (texte), unique,
    un mot de passe (mot de passe),
    une langue (« français », « allemand » ou « italien »), facultative.
```

- **Le champ** `langue` de l'entité `utilisateur` est reconnu **par son nom**, comme les champs d'une messagerie (§ 22.27) ; le développeur n'écrit rien d'autre. Son type est un texte, ou des valeurs permises ; sa valeur nomme une langue par son nom français (`allemand`) ou son code (`de`). Comme tout autre champ d'un utilisateur, il est facultatif (§ 16.20) : le premier compte se crée sans langue.
- **À la connexion** : une fois le mot de passe vérifié (jamais avant), la langue de session devient celle de l'utilisateur, si l'application la parle ; sinon (absente, inconnue, retirée de `L'application parle …`), la langue de départ, **sans refuser la connexion** : se voir refuser l'entrée pour une langue serait pire que le français. `GRYM_LANGUE` (`grym servir --langue`), si l'application la parle, l'emporte toujours (un essai). Les écrans déjà ouverts se redessinent comme au choix de langue (§ 26.3).
- **La connexion elle-même** parle la **langue de départ** (la langue rangée ou `GRYM_LANGUE` comprises, § 26.3) : on ne connaît pas encore l'utilisateur. Ses questions (« Nom d'utilisateur ? », « Mot de passe ? », « Premier compte : ton nom d'utilisateur ? », « Ton mot de passe (huit caractères au moins) ? », « Le même, encore ? ») et ses refus (« Nom ou mot de passe faux. », « Le nom est vide. », « Le mot de passe a huit caractères au moins. », « Les deux mots de passe diffèrent. », « Cinq essais sans connexion : le programme s'arrête. ») passent par la table des messages (§ 26.4) : « Benutzername? Passwort? Name oder Passwort falsch. » quand l'application part en allemand. De même la page du mot de passe d'une base chiffrée servie par `grym servir` (sa question, « Le même, encore », « Au moins huit caractères. », « Les deux saisies diffèrent. », « Donne le mot de passe. », « Retape-le aussi. ») : la base s'ouvre avant que `L'application parle …` ne s'exécute, la machine dit donc d'avance à la page la langue de départ, lue dans le programme (la première déclarée, ou `GRYM_LANGUE` si l'application la parle ; jamais la langue rangée, qui est dans la base encore fermée), et la page sort en `<html lang="de">` pour une application qui part en allemand ; une application qui part en français ne change pas d'un octet. Les pages « Accès refusé. » et « Accès refusé : ouvre l'adresse affichée dans le terminal. » de `grym servir` passent par le chrome (§ 26.3), dans la langue de session.
- **Le choix de langue** (`un choix de langue`, `Passer l'application en …`) d'un utilisateur connecté dont l'entité a le champ **écrit ce champ**, hors de la transaction du programme comme le réglage du § 26.3 (un `Essayer` rattrapé, un événement raté, une exécution qui échoue ne l'effacent pas), et n'écrit plus `grym_reglage`. Valeur écrite : pour un champ texte, le nom français de la langue (`italien`) ; pour des valeurs permises, celle qui nomme la langue, par son nom ou son code (`« fr », « de » ou « it »` reçoit `it`). Si aucune ne la nomme (`« français » ou « allemand »` et l'italien choisi), le choix vaut pour la session seulement : rien n'est écrit, rien n'est refusé, l'événement va au bout. Une écriture refusée (base occupée) va au journal de l'hôte ; la session garde son choix. Un choix fait avant la connexion suit le § 26.3.
- **Plusieurs postes** : `grym servir --sessions` écrit le champ, chaque session celui de son utilisateur ; deux personnes connectées en même temps, l'une en allemand, l'autre en italien, voient chacune sa langue, et aucune ne change celle de l'autre. Quand un autre utilisateur se connecte ensuite sur le même poste (un nouveau lancement, une nouvelle session), il retrouve la sienne : la langue du premier ne se range nulle part ailleurs que dans son champ. Ni un scénario (personne n'y est connecté), ni une publication, ni une échéance n'écrivent le champ.
- **L'écriture n'est pas une écriture du programme** : elle se fait dans une petite transaction à elle, hors de celle du programme ; elle ne s'annule pas (§ 22.30). **Elle s'inscrit au journal** si l'entité `utilisateur` est journalisée (§ 16.19), avec la valeur d'avant et d'après et la même signature qu'une phrase (« (ana) · langue : allemand → italien »), dans la même transaction que le champ : l'un ne s'écrit pas sans l'autre, et un échec du programme n'efface ni l'un ni l'autre. Un premier compte créé par une exécution qui échoue repart avec elle : son choix vaut pour la session seulement ; `la langue de l'utilisateur connecté` la lit dès qu'elle est écrite (à la prochaine attente, question, ou à la fin de l'exécution).
- **Sans le champ**, le comportement du § 26.3 : `grym_reglage`, ou la session seule avec `grym servir --sessions`. **Sans `L'application parle …`**, rien ne change, ni la connexion ni le champ : un champ `langue` n'y est qu'un champ.

### 26.6 La langue d'un document, d'un courriel, d'un export *(3.158)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, § 3.3 (3), § 3.4, § 4.2 et § 4.6 (étape 7). Un document, un courriel ou un export s'écrit dans la langue de son **destinataire**, pas dans celle de l'employé qui clique.

```
L'application parle français et allemand.
Un patient, conservé, a : un nom (texte), une langue (« français » ou « allemand »), « français » au départ.
Ouvrir le document de quittance, dans la langue du patient de la séance.
L'exemplaire de la q devient le document de quittance, en allemand.
Enregistrer le document de quittance dans « q.pdf », en allemand.
Envoyer un courriel à l'adresse du patient, avec l'objet « Votre séance », depuis le cabinet conservé,
    dans la langue du patient, et le texte suivant :
        Bonjour {prénom du patient}, …
Exporter les séances conservées dans « seances.csv », dans la langue du patient.
```

- **Où elle s'écrit**, par position (aucun mot réservé) : à la fin d'un document comme valeur (`le document de quittance, en allemand`), de `Ouvrir le document …`, de `Enregistrer le document … dans « ….pdf »` (après `, sur-le-champ` s'il y en a un), d'un courriel (avant `, et le texte suivant :` ; avec `, et le texte t`, à la fin) et d'un export (après le fichier). `Enregistrer` d'un autre fichier n'en a pas.
- **`, en allemand`** : le nom d'une langue en toutes lettres, comme `Passer l'application en …` (pas les codes) : « « klingon » n'est pas une langue connue (français, allemand, italien ou anglais). » **`, dans la langue de x`** (`du`, `d'` selon l'article) : `x` est un texte qui nomme une langue (son nom français ou son code, sans égard à la casse : `allemand`, `de`), **ou un objet qui a un champ `langue`** (`dans la langue du patient de la séance` lit le champ `langue` du patient). Les deux demandent la déclaration plus haut : « « , en allemand » demande « L'application parle … » en tête du programme. », « « , dans la langue de … » demande « L'application parle … » en tête du programme. »
- **À l'exécution**, une langue que l'application ne parle pas échoue, de sorte `langue` (§ 18.2), **avant** que rien ne se fasse : rien d'envoyé, rien d'écrit, aucun document. « L'application ne parle pas italien : elle parle français et allemand. » ; une langue inconnue, « « klingon » n'est pas une langue connue (français, allemand, italien ou anglais). » ; une langue absente (le champ du patient vide), « La langue du patient de la séance est absente. » (le français nomme ce que le programme écrit après `la langue` ; la table des messages, § 26.4, dit « Die Sprache des Empfängers fehlt. ») ; un objet sans champ `langue`, « « messagerie » n'a pas de langue : « , dans la langue de … » attend un texte ou un objet qui a une langue. » `En cas d'échec de langue :` les rattrape.
- **Dans la portée**, tout ce qui traduit suit la langue de rendu : les textes du développeur (§ 26.1), les libellés déduits, les mots de GrymoiR et les valeurs permises (§ 26.2), les messages de la machine (§ 26.4). Un export y traduit les titres de ses colonnes, sa ligne « Total » et ses valeurs permises (la base garde le français). **Sans portée, un export reste en français**, quelle que soit la langue de session : un fichier exporté se relit (un import, un autre programme) ; seule une portée explicite le change.
- **Le texte rendu** : dans une portée, seul ce que lit le destinataire prend le style de nombres et la date `en toutes lettres` de la langue : le texte d'un document (titre calculé, textes calculés, cellules de ses listes), l'objet et le texte d'un courriel, les titres et les cellules d'un export. Le reste de la phrase, même écrit dans la portée, garde ceux d'avant : l'adresse d'un courriel, le chemin d'un fichier, une clé, une comparaison. Dans le texte rendu lui-même, seule la **conversion finale** de chaque morceau du premier niveau (les côtés d'un `suivi de`, les trous `{…}` d'un texte suivant, un morceau `… en toutes lettres`) prend la langue : `le texte « Clé : » suivi de (la valeur de (« T » suivi de 1,5) dans les tarifs) suivi de « / » suivi de 1234,50` cherche la clé « T1,5 » et s'écrit « Clé :3/1'234.50 » ; un `suivi de` entre parenthèses, un argument, une clé, une comparaison sont au style français. Une portée imbriquée (`le document de b, en français` dans le texte d'un document allemand) rend la sienne, puis la langue extérieure reprend. `Exporter … dans (« e » suivi de 1,5 suivi de « - » suivi de (16.10.2026 en toutes lettres) suivi de « .csv »), en allemand.` écrit `e1,5-vendredi 16 octobre 2026.csv`, le nom que la même phrase donne sans portée ; `la valeur de (« T » suivi de 1,5) dans les tarifs` y cherche la clé « T1,5 ».
- **Le style des nombres** du texte rendu suit la langue **dans une portée explicite seulement** (source : CLDR 47, lu par Babel 2.18 le 7 décembre 2026 ; `fr_CH` regroupe par U+202F avec la virgule, `de_CH` et `it_CH` par U+2019 avec le point, `en_CH` par U+2019 avec le point). GrymoiR garde **son apostrophe droite** pour regrouper (choix du 27 septembre 2026) ; seule la marque décimale change : `1'234,50` en français, `1'234.50` en allemand, en italien et en anglais ; un export écrit `1234.50` (sans regroupement, comme avant). La règle des quatre chiffres (pas de séparateur jusqu'à 9999 sans décimales, § 4.1) vaut dans toutes les langues ; `Les nombres s'affichent à la française.` garde son regroupement, seule la marque décimale change. Les dates restent `jour.mois.année` dans les quatre langues (choix de la conception, non vérifié pour l'anglais).
- **Règle de sûreté** (conception 7, § 4.2 ; elle prime) : `suivi de`, `{…}`, `vaut`, `devient`, `=`, les clés, les chemins, les noms de fichiers et la base ne changent jamais avec la langue, ni de **session** ni de rendu : hors d'une portée explicite, le style des nombres est celui d'avant, quelle que soit la langue de session ; **hors d'une portée, un texte montré à l'utilisateur est du texte rendu dans la langue de session** : `Afficher`, le titre et les textes calculés d'un écran ou d'un document écrivent leurs morceaux `en toutes lettres` du premier niveau dans la langue de session (« Freitag, 16. Oktober 2026 » en session allemande ; leurs nombres gardent le style d'avant) ; **ailleurs, `en toutes lettres` s'écrit en français**, quelle que soit la langue de session : un courriel et un export sans portée, une clé, un chemin, une comparaison, un `suivi de` ou un `{…}` qui bâtit une clé ou un chemin, un `suivi de` entre parenthèses, un argument (`Le k vaut « K » suivi de (16.10.2026 en toutes lettres).` donne « Kvendredi 16 octobre 2026 » en session allemande) ; dans une portée, seul le texte rendu (ci-dessus) suit la langue de rendu : un texte calculé de document, « Montant : » suivi de 1234,50, s'y écrit « Montant :1'234.50 », mais la même expression dans un chemin ou une clé garde « 1'234,50 ». Ce qui se range (`L'exemplaire … devient …`) est le PDF tel qu'il a été rendu : une quittance remise reste dans sa langue ; pour la refaire dans une autre, le développeur garde la langue de remise dans la pièce (un champ de plus, à lui), et l'écrit (`dans la langue de la langue de remise de la q`) : rien ne se refait dans une autre langue sans qu'il le demande (§ 4.6 de la conception).
- **La fin de la portée** : à la fin de la phrase ou de la valeur ; à un échec rattrapé, la langue revient à celle d'avant l'essai (la langue de session quand l'essai est hors de toute portée), et l'écran ouvert ensuite est dans la langue de session ; au début de chaque événement et au début et à la fin de chaque exécution, la langue de session, sans portée. Un document allemand ouvert depuis un écran français laisse l'écran en français ; un second courriel sans portée, dans la même action, part dans la langue de session.
- **Sans portée**, la langue de session (§ 26, § 26.3, § 26.5), comme avant. **Sans `L'application parle …`**, la portée se refuse à l'analyse ; rien d'autre ne change d'un octet, ni le bytecode ni ce qui s'affiche.
- **Le document et son PDF** *(atelier 1.143)* : la page d'un document et celle d'un export `.html` écrivent `<html lang="…">` dans la langue de rendu (un document sans portée : la langue de session ; un export sans portée : `fr`) ; le pied d'un export `.html`, « Édité le », de même (« Erstellt am », « Creato il », « Created on », non relus par un locuteur). Le PDF lit cet attribut, jamais la langue de session : son pied de page (« page 1 / 2 », « Seite 1 / 2 », « pagina 1 / 2 ») et les intitulés de la section paiement d'une QR-facture (§ 22.16) sont dans la langue du document ; sans attribut, ou une langue inconnue, le français, octet pour octet comme avant. Les intitulés viennent, mot pour mot, de SIX, *Swiss Implementation Guidelines for the QR-bill*, version 2.4 du 24.02.2026 (en vigueur depuis le 14.11.2026), annexe C, tableau 23 « Multilingual headings » (p. 62) : en allemand « Empfangsschein », « Zahlteil », « Konto / Zahlbar an », « Referenz », « Zusätzliche Informationen », « Zahlbar durch », « Zahlbar durch (Name/Adresse) », « Währung », « Betrag », « Annahmestelle » ; en italien « Ricevuta », « Sezione pagamento », « Conto / Pagabile a », « Riferimento », « Informazioni supplementari », « Pagabile da », « Pagabile da (nome/indirizzo) », « Valuta », « Importo », « Punto di accettazione » ; en anglais « Receipt », « Payment part », « Account / Payable to », « Reference », « Additional information », « Payable by », « Payable by (name/address) », « Currency », « Amount », « Acceptance point ». La consigne de découpe, du même tableau : « Vor der Einzahlung abzutrennen », « Da staccare prima del versamento », « Separate before paying in » ; en italien, elle s'accompagne de ciseaux, un tracé sur chaque ligne de découpe, loin du texte (la norme permet le symbole, la mention ou les deux). Une quittance remise (son exemplaire rangé) garde la langue de sa remise.
- *(3.163)* Le texte suivant d'un courriel se traduit en gabarit : § 26.7. Le bloc `Dans la langue de x :`, la même portée autour d'une suite de phrases : § 26.8.
- **Forme compacte** : `_en allemand`, `_dans_langue x` à la fin de la valeur ou de la phrase (`_ouvrir _document de_quittance _dans_langue séance.patient`, `_envoyer_courriel … _depuis m _dans_langue p _texte_suivant`). L'imprimeur écrit toujours `, en allemand` et `, dans la langue de …`. `_dans_langue p.langue` (le texte du champ) se lit `dans la langue de la langue du p` : juste, mais `_dans_langue p` dit la même chose.
- **Bytecode** : la langue (son nom, ou `x`), `LANGUE_RENDU`, la valeur ou la phrase, `LANGUE_FIN` ; à l'intérieur, `TEXTE_RENDU 2` après chaque morceau du premier niveau d'un texte rendu, et `TEXTE_RENDU 1` … `TEXTE_RENDU 0` autour de sa conversion finale (`en toutes lettres`, `ÉCRAN_TEXTE`, les cellules) (docs/vm.md, 2.98). Hors d'une portée, dans un programme qui dit `L'application parle …`, `TEXTE_RENDU 1` … `TEXTE_RENDU 0` entoure seulement la conversion `en toutes lettres` d'un morceau du premier niveau d'un texte montré (`Afficher`, titre et textes calculés d'un écran ou d'un document) : le bytecode de ces programmes-là change, aucun autre. *(3.163, ruling 19)* Dans un programme qui dit `L'application parle …`, ces marques sont émises à chaque texte rendu (`Afficher`, écran, document, objet et texte d'un courriel), dans une portée écrite ou non, et la machine décide à l'exécution, selon qu'une portée est ouverte : une action appelée depuis une portée rend comme elle (§ 26.8). Ce qui s'écrit ne change pas hors d'une portée ouverte : le style d'avant ; les lettres d'un texte montré dans la langue de session, celles d'un courriel en français (`TEXTE_RENDU 3` … `4`).

### 26.7 Les gabarits à trous *(3.163)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, § 3.2, § 3.5, § 3.6 et § 6 (étape 7 de l'ancienne numérotation ; étape 8, § 9.6). Une phrase dont des morceaux sont calculés ne se traduit pas morceau par morceau : l'ordre des mots d'une langue n'est pas celui d'une autre. Le développeur la donne au traducteur **d'un seul tenant**, ses morceaux calculés marqués par des trous, et le traducteur les place où sa langue les veut.

```
L'application parle français et allemand.
En allemand, « , en {1}. » se dit « , Zahlung: {1}. ».
La mention du moyen d'une pièce :
    Rendre la traduction de « , en {1}. » avec le moyen de la pièce.
```

- **`la traduction de « … »`** : une valeur, un texte. Elle n'accepte qu'un texte **écrit entre guillemets** : « « la traduction de » attend un texte écrit entre guillemets : un texte calculé ne se donne pas au traducteur. » (un nom, un champ, un `suivi de`, même entre parenthèses). Ce texte est la **clé** du catalogue (§ 26.1), trous compris : `, en {1}.` se traduit dans le tableau ou par `En allemand, « , en {1}. » se dit « … ».` comme tout autre texte. `la traduction d'« Ouvrir »` s'écrit aussi. Elle n'existe que **dans une application qui déclare ses langues** (plus haut) : sans `L'application parle …`, `la traduction de` se lit comme avant, un calcul, un nom ou un champ `traduction` déclaré, sinon, suivie d'un texte entre guillemets, « « la traduction de « … » » demande « L'application parle … » en tête du programme. » *(3.168)*, et suivie d'autre chose, « « traduction de x » inconnu. » comme avant (revue finale de l'étape 8 : anti-but, charte, art. 13.2 ; un programme refusé change de message, aucun programme accepté ne change). Avec la déclaration, **`la traduction de` (ou `d'`) suivie d'un guillemet ouvrant est le gabarit**, même quand le programme déclare un champ ou un nom `traduction` (aucun champ ne se lit d'un texte écrit), **sauf si un calcul `traduction` déclaré plus haut est visible : le calcul l'emporte**, comme `arrondi` ou `reste` (§ 3 ; charte, art. 13.2) : `La traduction d'un texte vaut le texte suivi de « ! ».` puis `Afficher la traduction de « mot ».` écrit `mot!`, avec ou sans la déclaration ; le développeur qui veut le gabarit renomme son calcul. Autrement, ce champ ou ce nom se lit comme avant : `la traduction du f` reste le champ de Calepin, et le même programme peut écrire `la traduction de « {1} » avec la traduction du f`. Sans champ ni nom `traduction`, `la traduction de x` est refusée par le message du texte calculé.
- **Les trous** : `{1}`, `{2}`… (des chiffres entre accolades) ; remplis **dans l'ordre** par `avec a`, `avec a et b`, `avec a, b et c`. Ils se numérotent à partir de `{1}`, sans en sauter (l'ordre dans le français est libre : `« {2} a payé {1} »`) : « « {1} {3} » n'a pas de trou {2} : ses trous se numérotent à partir de {1}, sans en sauter. », « « {0} » écrit {0} : ses trous se numérotent à partir de {1}, sans en sauter. » ; un trou répété compte une fois. Autant de valeurs que de trous, à l'analyse : « « , en {1}. » a 1 trou : 2 valeurs sont données. », « « , en {1}. » a 1 trou : aucune valeur n'est donnée. », « « Bonjour » n'a aucun trou : 1 valeur est donnée. » Sans trou, sans `avec` : `la traduction de « Bonjour »`.
- **Les valeurs** sont des morceaux, comme ceux de `suivi de` : `avec n + 1`, `avec le moyen de la pièce` ; un `suivi de` s'écrit entre parenthèses (`avec (a suivi de b)`) ; une comparaison, `et`, `ou` ne s'y écrivent pas, comme dans un morceau de `suivi de` (`(x = y)` y est refusé) : une condition passe par un nom (`Le b vaut x = y.`, puis `avec b`) ; `suivi de` après la dernière valeur colle au texte traduit (`la traduction de « {1} » avec n suivi de « ! »`). Un gabarit à valeurs placé comme valeur d'un autre, ailleurs qu'en dernier, se met entre parenthèses (`avec (la traduction de « <{1}> » avec x) et y`) : sans elles, sa liste prendrait les valeurs suivantes ; l'imprimeur les écrit. La virgule ne continue la liste que si un `et` la termine plus loin dans la phrase, et ni un mot qui suit d'ordinaire une virgule (`sans`, `en`, `dans`, `depuis`, `avec`…), ni un verbe ou une action déclarée (la virgule qui ferme un `Si` en forme courte : `Si t = la traduction de « {1} » avec x, afficher la traduction de « {1} et {2} » avec x et y.`), ni une phrase en `vaut` ou `devient` ne vient après elle : `Afficher la traduction de « {1} » avec n, sans passer à la ligne.` garde son sens.
- **Chaque valeur s'écrit comme `suivi de` l'écrirait au même endroit** (registre de l'étape 8, ruling 5) : hors d'une portée, au style de nombres d'avant, quelle que soit la langue de session (`1'234,5`) ; dans le texte rendu d'une portée (§ 26.6 : texte d'un document, objet et texte d'un courriel), au style de la langue (`1'234.5`) ; un morceau `… en toutes lettres` d'un texte montré dans la langue de session, ailleurs en français ; `vrai`, `faux` tels quels ; une valeur absente échoue, de sorte `absence`, comme `suivi de`. **Une valeur insérée n'est traduite que si c'est un champ à valeurs permises, écrit seul** *(3.173, décision de Flaggstaff du 19 décembre 2026)* : `avec le moyen de la pièce` met « bar » dans « , Zahlung: bar. » quand `En allemand, « espèces » se dit « bar ».`, comme `Afficher le moyen de la p.` (§ 26.2, même instruction `TRADUIRE_VALEUR`, mêmes règles : la valeur permise de ce champ dans la classe de l'objet lu, sinon telle quelle) ; c'est la quittance de la conception (§ 3.4). Tout le reste ne l'est pas (point 1 du plan de l'étape 8, règle de sûreté) : un texte écrit (`avec « espèces »`), un nom, un `suivi de` entre parenthèses (`avec (le moyen de la p suivi de « »)` garde « espèces »). Le résultat d'un gabarit dépend déjà de la langue de rendu : il ne se range pas comme clé. **Où l'écrire** *(3.173)* : dans un fichier qui voit `L'application parle …`, c'est-à-dire le programme principal, après ses `Utiliser` : un fichier utilisé s'analyse aussi seul (`grym formater`, `grym traduire`, l'aide à la saisie), sans la déclaration, et l'y refuserait. Praxis range ainsi ses phrases à trous dans `Praxis.grym`. **Une valeur insérée n'est jamais relue** : un `{1}` dans une valeur reste tel quel.
- **La langue** : celle de rendu (§ 26.6) : la langue de session hors d'une portée, celle de la portée dedans. `la traduction de` est une valeur sensible à la langue, comme `en toutes lettres` : le développeur la demande explicitement, et elle suit la langue de rendu **même hors d'un texte rendu** (registre de l'étape 8, ruling 6) : une clé ou une comparaison bâtie sur une traduction varie avec la langue ; c'est son choix. Sans traduction dans cette langue (pas d'entrée, cellule vide), le français, trous remplis.
- **Le traducteur** déplace les trous (`« {1} a payé {2} francs. »` → `« {2} Franken bezahlt von {1}. »`) et peut en répéter un (`« {1}, hallo {1}! »`). Une traduction qui en oublie un, en invente un, ou en écrit un plus grand que le nombre de trous est refusée **à la compilation**, à l'emplacement du gabarit : « « , en {1}. » a 1 trou : la traduction allemande en a 2. », « … en a 0. », « « {1} et {2} » a 2 trous : la traduction allemande écrit {3}. », « « Bonjour » n'a aucun trou : la traduction allemande en a 1. » (allemande, italienne, anglaise). Un `{` qui n'ouvre pas un trou (`{abc}`) est du texte.
- **Le texte suivant d'un courriel** (§ 4.7, § 22.27), quand l'application déclare ses langues, est **un** gabarit : sa clé est son texte brut, chaque `{expression}` devenu `{1}`, `{2}`… dans l'ordre (`Bonjour {prénom du patient},` → `Bonjour {1},`) ; il se traduit d'un seul tenant, dans la langue de rendu du courriel (§ 26.6 : celle de sa portée, sinon celle de session), ses trous comme ceux de `la traduction de`, même contrôle à la compilation. Sur plusieurs lignes, il ne se traduit que dans le tableau (une phrase du programme tient sur une ligne) : la ligne d'un texte français qui a des sauts de ligne garde ceux de ses traductions (U+000A, « \r\n » lu « \n ») ; ailleurs, un saut de ligne reste un caractère de commande refusé. Son texte brut ne peut pas écrire lui-même un trou : « Le texte suivant d'un courriel se traduit d'un seul tenant, ses « {…} » devenus « {1} », « {2} »… : il ne peut pas écrire lui-même « {{1}} ». » L'objet du courriel se traduit par `la traduction de` (`avec l'objet la traduction de « Rappel {1} » avec n`). Sans `L'application parle …`, le texte suivant s'écrit comme avant, octet pour octet, bytecode compris.
- **Les outils** : `grym textes` liste chaque gabarit à sa place parmi les textes écrits, sa clé (trous compris) et, dans la colonne `Où`, la légende de ses trous, chaque valeur telle que le programme l'écrit : `, en {1}.;, Zahlung: {1}.;actions.grym:468 (1 = le moyen de la pièce)` ; un texte suivant sur deux lignes donne une cellule entre guillemets sur deux lignes, puis `;;rappel.grym:12 (1 = prénom du patient, 2 = solde du patient)` ; `grym verifier` compte ceux qui manquent ; l'essai de comparaison de l'étape 3 (`essai_textes_visibles`) les couvre. Le volet « Traduire… » de l'atelier n'en montre pas plus (les gabarits sont dans le code, pas dans un écran) ; sa colonne `Où` les connaît, comme `grym textes`.
- **Forme compacte** : `_traduction « Bonjour »`, `(_traduction « , en {1}. » _avec moyen)`, `(_traduction « {1} et {2} » _avec a ; b)`. L'imprimeur met la liste entre parenthèses (la lecture les rend sans nœud de groupe : la forme littéraire n'en a pas ; un gabarit écrit entre parenthèses en forme littéraire n'en reçoit pas une seconde paire) : sans elles, « ; » serait celui de `_afficher a ; b`. Sans parenthèses, la liste va jusqu'à la fin de l'expression, `_suivi`, `_et`, `_ou` ou une comparaison. L'imprimeur écrit toujours `la traduction de « … » avec a, b et c`.
- **Bytecode** : la clé (une constante texte), les valeurs, `GABARIT n` (docs/vm.md, 2.103) ; dans une portée, `TEXTE_RENDU 2` après chaque valeur.

### 26.8 Le bloc « Dans la langue de x : » *(3.163)*

Conception : `docs/conceptions/7-plusieurs-langues.md`, § 3.5 et § 6 (étape 7 de l'ancienne numérotation ; étape 8, § 9.6). Quand plusieurs phrases de suite s'adressent au même destinataire, la portée du § 26.6 s'écrit une fois, en bloc.

```
L'application parle français et allemand.
Pour relancer un patient :
    Dans la langue du patient :
        Enregistrer le document de rappel dans « rappel.pdf ».
        Envoyer un courriel à l'adresse du patient, avec l'objet la traduction de « Rappel {1} » avec 2, depuis m, et le texte suivant :
            Bonjour {prénom du patient}, vous devez {solde du patient} francs.
    Afficher « Rappel envoyé. ».
```

- **Ce qu'il est** : une portée de langue du § 26.6, avec **les mêmes règles** que `, dans la langue de x` (registre de l'étape 8, ruling 7), autour des phrases en retrait ; il finit par le retrait, comme les autres blocs. `x` s'écrit comme au § 26.6 (`du`, `d'`, `de` selon l'article) : un texte qui nomme une langue, ou un objet qui a un champ `langue`. Il demande la déclaration plus haut : « « Dans la langue de … » demande « L'application parle … » en tête du programme. » ; sans `:` : « « Dans la langue de x » ouvre un bloc : écris « Dans la langue du patient : », puis les phrases sur les lignes suivantes, indentées. » ; vide, le refus des autres blocs (« Bloc vide : … »). `Dans les tarifs, « a » vaut 1.` (§ 13.11) ne change pas.
- **Dans le bloc**, tout ce qui traduit suit la langue de `x` : les textes du développeur, les valeurs permises, `la traduction de`, les messages de la machine, sauf ceux d'une question ou d'un formulaire posé à l'employé (ci-dessous). Le texte rendu (§ 26.6) aussi : le texte d'un document ouvert ou rendu dedans, l'objet et le texte d'un courriel, un export, et **`Afficher`**, dont chaque valeur est un morceau seul de texte rendu (`Afficher 1234,5.` écrit `1'234.5` en allemand ; comme hors du bloc, seul un texte écrit seul se traduit, pas un morceau d'un `suivi de`). Les clés, les chemins, les comparaisons, `vaut` et `devient` restent au style français (règle de sûreté) : `Le k vaut « K » suivi de 1,5.` donne `K1,5`.
- **Ce qu'il ne change jamais** : la langue de session (`la langue de l'application` y reste celle de la session) ni l'écran ouvert (rien ne se redessine). Un écran ou une fiche **ouvert dans le bloc** est dans la langue de session, ses événements aussi (chacun part de la langue de session, § 26.6) ; à sa fermeture, la suite du bloc reprend dans la langue de `x`, de même quand un échec rattrapé laisse l'écran sans fermeture (son texte calculé échoue à l'ouverture). De même, **une question ou un formulaire posé à l'employé dans le bloc** (`la réponse à`, `la réponse en nombre à`…, `un nouveau patient saisi`, `Saisir à nouveau p.`) parle la langue de session : la question, les libellés et les refus (« « abc » n'est pas un nombre. Tape « . » seul pour annuler. ») ne mêlent pas deux langues, que le formulaire vienne du bloc ou du bouton « Modifier » d'une fiche ; la suite du bloc reprend dans la langue de `x` après la réponse, comme après une annulation (« Saisie annulée. », en langue de session) ou un échec (revue finale de l'étape 8).
- **Imbriqué**, un bloc (ou une portée `, en allemand` dedans) rend la sienne, puis la langue extérieure reprend.
- **La fin** : à la fin du bloc, et à chaque sortie anticipée (`Rendre`, `Sortir de la boucle`, `Passer au tour suivant`), la langue d'avant le bloc ; à un échec, rattrapé dans le bloc ou dehors, la langue d'avant l'essai (§ 26.6) ; au début de chaque événement et de chaque exécution, la langue de session.
- **À l'entrée**, une langue absente, non parlée ou inconnue échoue, de sorte `langue`, avant que rien ne soit rendu, avec les messages du § 26.6 (« La langue du q est absente. ») ; la langue de rendu reste celle d'avant.
- **Une action appelée** depuis le bloc (ou depuis une portée `, dans la langue de x`) rend comme le bloc lui-même (registre de l'étape 8, ruling 19) : ses traductions, et dans son texte rendu (`Afficher`, écran, document, courriel, export) le style des nombres et la date `en toutes lettres`, suivent la langue de `x` (`1'234.5` en allemand). Le compilateur marque le texte rendu de toute action d'une application qui déclare ses langues ; la machine décide à l'exécution : dans une portée ouverte, le style de la langue ; sans portée, le style d'avant, la date `en toutes lettres` d'un texte montré dans la langue de session, celle d'un courriel ou d'un export en français. Les clés, les chemins, les comparaisons et le `suivi de` qui les bâtit restent français.
- **Une échéance** (§ 23) qui envoie un courriel dans `Dans la langue du patient :` l'envoie dans la langue du patient, pas dans la langue de départ (point 4 du plan de l'étape 8).
- **Forme compacte** : `_langue_de x`, puis le bloc et `_fin` (`_langue_de p`, `_langue_de « allemand »`). L'imprimeur écrit toujours `Dans la langue de …` (`du p`, `de « allemand »`).
- **Bytecode** : comme la portée du § 26.6, `x`, `LANGUE_RENDU`, les phrases, `LANGUE_FIN` ; un `LANGUE_FIN` de plus par bloc quitté avant `RENDRE` ou le saut de `Sortir` et `Passer` ; `AFFICHER` entre `TEXTE_RENDU 1` et `TEXTE_RENDU 0`, dans toute application qui déclare ses langues ; la date `en toutes lettres` d'un courriel entre `TEXTE_RENDU 3` et `TEXTE_RENDU 4`, comptés seulement dans une portée ouverte (docs/vm.md, 2.103). Sans `L'application parle …`, rien ne change.

## Journal des révisions

| Version | Date | Changement |
|---------|------|------------|
| 1.0 | 2026-09-20 | Spécification initiale : nommer (`vaut` / `devient`), calculer (décimal exact, arrondi bancaire à 28 chiffres), afficher (style suisse par défaut) |
| 1.1 | 2026-09-21 | Puissance avant négation (`−2 ^ 2` = `−4`). Guillemets `“ ”` et tiret `–` acceptés ; trait d'union toujours opérateur. Règles des noms (mots réservés, article initial interdit). Remarques en début de ligne. Boucle interactive : point final facultatif, saisie atomique. Nouveau § 7 : suites attendues |
| 1.2 | 2026-09-21 | Arithmétique précisée : division finie exacte, zéros de fin, multiplication exacte, puissance à exposant entier (`0 ^ 0` = 1), limite de 1'000 chiffres. Afficher : séparateur espace, signe `−`. Boucle interactive : `quitter`, atomicité étendue aux erreurs de calcul. Messages d'erreur d'exécution |
| 1.3 | 2026-09-21 | Nouveau § 5 : décider (comparaisons en mots et en symboles, sens courant de positif, accords, contractions au et du, et et ou sans mélange, Si en forme courte et en bloc, portée des blocs, booléens). Noms entre crochets, mots réservés étendus, tabulations interdites en début de ligne. Renumérotation : EBNF § 6, messages § 7, suites § 8 |
| 1.4 | 2026-09-21 | Nouveau § 9 : formules. Calculs (définis comme ils s'utilisent, forme courte et bloc avec `Rendre`), actions (`Pour`), paramètres par l'article indéfini, calculs purs, récursion limitée à 1000 appels. `rendre` réservé, `d'un` réservé aux paramètres |
| 1.5 | 2026-09-21 | Nouveau § 10 : répéter. `Tant que`, `Répéter … fois`, `Pour chaque … de … à … [par pas de …]` (bornes incluses, sens automatique, pas décimaux exacts, compteur en lecture seule), `Sortir de la boucle`, `Passer au tour suivant`, `Selon` / `Cas` / `Autrement` (valeurs séparées par `ou`, intervalles, tournures, pas de chute), interruption par Ctrl+C |
| 1.6 | 2026-09-21 | Nouveaux § 11 (forme compacte : règles de lecture, table des correspondances) et § 12 (forme canonique, garanties de la traduction). `grym formater`, `grym traduire` vers la forme compacte |
| 1.7 | 2026-09-21 | § 11 : lecture de la forme compacte (réécriture en phrases littéraires, positions conservées), outils, suffixes de comparaison, instructions sur plusieurs lignes, limite des messages. § 12 : garanties vérifiées |
| 1.8 | 2026-09-21 | Nouveau § 13 : classes, création d'objets (`un nouveau`, bloc d'initialisation), champs (`le solde du client`, `devient`), identité, ramasse-miettes. Les textes deviennent des valeurs. Correspondances compactes |
| 1.9 | 2026-09-21 | § 13.5 : héritage simple (`Un membre est une personne.`, champs propres dans la phrase suivante), forme compacte `_est` |
| 1.10 | 2026-09-21 | § 13.6 : méthodes ; versions d'une formule par classe du premier paramètre, choix à l'exécution selon la classe réelle et sa lignée |
| 1.11 | 2026-09-21 | § 13.7 : aptitudes (adjectifs, formes masculines, adoption accordée, champs apportés, versions d'aptitude, ordre de choix, conflits tranchés par la classe) ; § 13.8 : suites |
| 1.12 | 2026-09-21 | Proposition soumise à relecture : § 14 dates, § 15 fichiers et images, § 16 entités (déclaration, typage strict, conserver, retrouver, base, transaction, migrations, forme compacte, écarts avec la charte) |
| 1.13 | 2026-09-21 | § 14 à 16 validés. Un calcul ne lit pas la base (§ 16.4). § 16.9 : accord avec la charte 1.9 |
| 1.14 | 2026-09-21 | § 14 implémenté ; dates dans les boucles et `Selon` ; messages d'erreur des dates |
| 1.15 | 2026-09-21 | § 15 implémenté ; chemin entre parenthèses, dossier de référence, écritures toutes ou aucune, champs des fichiers qui ne réservent rien, égalité par contenu, arrondi des tailles |
| 1.16 | 2026-09-21 | § 16.1 et 16.2 implémentés ; accord de `conservé`, types réservés aux entités et aptitudes, héritage entre entités, lien vers soi, portée de la vérification à l'analyse, `(nombre entier)` et `3,0`, forme compacte des types |
| 1.17 | 2026-09-21 | § 16.3, 16.5, 16.6 implémentés ; lien vers soi, identifiants jamais réattribués, définition changée refusée en attendant les migrations, ordre fichiers puis base, tables créées dans la transaction |
| 1.18 | 2026-09-21 | § 16.4 implémenté : champs de l'objet examiné, `est valeur`, comparaisons permises, décimal exact et ordre du dictionnaire, héritage, liste figée, chargement à la demande. § 16.8 : champs sans préfixe dans une condition compacte, `_nombre_de` |
| 1.19 | 2026-09-21 | § 3.3 : sortie d'une exécution ratée conservée, suivie d'une phrase d'annulation. § 16.7 implémenté : valeur de départ, règles et limites imposées par SQLite |
| 1.20 | 2026-09-22 | § 16.9 : champs facultatifs, valeur `absent`, tests `est absent` et `est présent`, règles en base, en recherche, en tri et en migration ; § 16.10 : ancien § 16.9 |
| 1.21 | 2026-09-22 | § 16.10 : relations inverses (`les œuvres de bach`, `dont brel est l'auteur`) ; `dont` devient réservé ; § 16.11 : ancien § 16.10 |
| 1.22 | 2026-09-22 | § 16.12 : corbeille (`Supprimer`, `définitivement`, `Rétablir`, `supprimé`) et cascade (`, et disparaît avec elle`) ; `Supprimer` met désormais dans la corbeille ; `définitivement` réservé |
| 1.23 | 2026-09-22 | § 16.13 : plusieurs vers plusieurs (`des genres (genre)`, `gagnent`, `perdent`, `Pour chaque interprète de o`, `le nombre de … de …`, `dont … est parmi les …`) ; relation inverse étendue aux champs multiples ; EBNF et messages |
| 1.24 | 2026-09-22 | § 14.5 : années (type `(année)`, valeur à part entière, sans littéral, `l'année de d`, calculs, comparaisons, boucles, base, migrations) ; une entité ne porte pas un nom de type |
| 1.25 | 2026-09-22 | § 1.2 et § 12 : grouper les chiffres par milliers est un choix d'écriture conservé ; la forme canonique n'en normalise que le style (apostrophe) |
| 1.26 | 2026-09-22 | § 10.3 et § 12 : « du … au … » de `Pour chaque` conservé par la forme canonique, même devant une valeur sans article |
| 1.27 | 2026-09-22 | § 17 : questions à l'utilisateur (`la réponse à …`, types, relance) ; § 16.6 et § 3.3 : une question valide ce qui la précède et rend le verrou |
| 1.28 | 2026-09-22 | § 4.1 : le style des nombres se déclare dans le programme ; § 4.2 : largeur (`sur 20`, `à droite`) et `, sans passer à la ligne` ; `sur` réservé |
| 1.29 | 2026-09-22 | § 4.3 : « Effacer l'écran. », sans effet hors d'un terminal ; `effacer` réservé |
| 1.30 | 2026-09-22 | En-tête et périmètre remis à jour ; § 13.8 : l'absence de valeur n'est plus à venir |
| 1.31 | 2026-09-23 | § 18 : reprise après erreur (`Essayer`, `En cas d'échec`, `le motif de l'échec`) ; `essayer` réservé aux constructions |
| 1.32 | 2026-09-23 | § 19 : formulaire (`un nouveau client saisi`) : ordre, libellés, valeurs de départ, ligne vide, liens par champ texte unique, unicité vérifiée à la réponse |
| 1.33 | 2026-09-23 | § 17 : un point seul annule une question ou un formulaire (« Saisie annulée. »), annoncé à la première relance |
| 1.34 | 2026-09-23 | § 4.4 : assembler des textes (`suivi de`), élision de `de` et `que` selon la valeur ; `suivi` réservé |
| 1.35 | 2026-09-24 | § 19 : modifier par formulaire (`Saisir à nouveau p.`), valeurs actuelles entre crochets, `-` pour vider, écriture après la dernière réponse ; `saisir` réservé aux constructions |
| 1.36 | 2026-09-24 | § 16.5 : numéro de format des bases, base plus récente refusée (charte, art. 13) |
| 1.37 | 2026-09-24 | § 20.1 : la fiche d'un objet (`Afficher la fiche de p.`) |
| 1.38 | 2026-09-24 | § 21 : fichiers utilisés (`Utiliser « données ».`), fichiers de déclarations, chemins, lecture unique, cercles refusés, erreurs par fichier ; `utiliser` devient un mot de construction (§ 10.7) |
| 1.39 | 2026-09-25 | § 22 : écrans (A3), conçus, pas encore implémentés : déclaration, événements, ouvrir et fermer, une transaction par événement |
| 1.40 | 2026-09-25 | § 22 : A3-a implémenté (déclaration, clic, choix, ouvrir, fermer) ; § 10.7 : `quand`, `ouvrir`, `fermer` deviennent des mots de construction ; un programme qui les employait comme nom d'action doit les renommer |
| 1.41 | 2026-09-25 | § 22 : A3-b implémenté (zones de saisie, « de l'écran », ligne choisie, changement, ouverture, fermeture) |
| 1.42 | 2026-09-25 | § 22 : A3-c implémenté (fiche déduite, écrans empilés) |
| 1.43 | 2026-09-25 | § 22 : A3-d implémenté (colonnes choisies, blocs de disposition) ; A3 fait |
| 1.44 | 2026-09-26 | § 22.5 : apparence des écrans (`Les écrans ont la couleur … et le logo « … ».`) |
| 1.45 | 2026-09-26 | § 22.5 : suites attendues des phrases en `Les` (apparence des écrans, style des nombres) |
| 1.46 | 2026-09-26 | § 12 : un texte vide s'écrit `« »` dans la forme canonique (et non plus `«  »`, deux espaces) |
| 1.47 | 2026-09-27 | § 18.1 : `Refuser « … » puis x.`, une erreur voulue, rattrapable, annulée par la transaction |
| 1.48 | 2026-09-27 | § 4.1 : un entier de quatre chiffres ou moins s'affiche sans séparateur (`2026`, `1020`) ; avec des décimales ou à partir de cinq chiffres, groupé |
| 1.49 | 2026-09-28 | § 16.4 : `la somme des … des … [dont …]`, additionne un champ nombre, en décimal exact |
| 1.50 | 2026-09-28 | § 16.4 : dans `dont`, un champ lu à travers un ou plusieurs liens (`la comptabilisation de l'écriture`) |
| 1.51 | 2026-09-28 | § 9.4 et § 16.4 : un calcul lit la base, jamais il n'y écrit ; l'état de la base fait partie de son entrée |
| 1.52 | 2026-09-28 | § 16.14 : règles, `Chaque … conservé [dont …] vérifie : condition, sinon « … ».`, vérifiées à la fin de chaque transaction |
| 1.53 | 2026-09-28 | § 16.14 : coût mesuré des règles |
| 1.54 | 2026-09-28 | § 22 (A3-c) : la fiche montre les champs « plusieurs », un bouton par élément |
| 1.55 | 2026-09-28 | Messages au tutoiement, comme le guide (charte, art. 8) : « écris … », « voulais-tu … ? » |
| 1.56 | 2026-09-29 | § 14.2 : mois, années et semaines (`d + 3 mois`), ramenés au dernier jour du mois ; unités dans les boucles, sans dérive ; vérifiés contre `dateutil` |
| 1.57 | 2026-09-29 | § 22.3 et § 22.5 : `grym servir` montre les écrans dans le navigateur, avec la couleur et le logo (`docs/web.md`, W1) ; seul `grym lancer` les refuse |
| 1.58 | 2026-10-12 | Nouveau § 3.4 : arrondir à un pas (`l'arrondi de x à 0,05`), moitié loin de zéro par défaut, `vers le bas`, `vers le haut`, `au pair` ; exact, vérifié contre `decimal` ; aucun mot réservé. § 3.2 : renvoi |
| 1.59 | 2026-10-12 | Nouveau § 4.5 : `la longueur de t`, `en majuscules`, `en minuscules`, conversions `en nombre`, `en date`… ; `contient`, `commence par`, `finit par`, sans accents ni casse, aussi dans `dont` ; aucun mot réservé |
| 1.60 | 2026-10-12 | § 16.4 : `la moyenne des`, `le plus grand … des`, `le plus petit … des` (erreur sur rien, jamais 0) ; `le client conservé au plus grand solde`, l'objet au champ extrême. Impression : « de le » se contracte devant une recherche (`du membre conservé`), qui sortait en « de le » |
| 1.61 | 2026-10-12 | Nouveau § 16.15 : valeurs permises d'un champ texte, `un état (« à faire », « en cours » ou « fini »)` ; vérifiées à l'analyse et à l'exécution, menu à la saisie, retrait refusé tant qu'un objet porte la valeur |
| 1.62 | 2026-10-12 | Nouveau § 3.5 : `le reste de a par b` (signe du dividende), `la partie entière de x` (vers zéro), `la valeur absolue de x` ; vérifiés contre `decimal` ; aucun mot réservé |
| 1.63 | 2026-10-12 | Nouveau § 15.4 : `Exporter les … conservés [dont …] [, par …] [, avec …] dans « f.csv ».`, un tableau CSV (UTF-8, `;`, virgule décimale), écrit comme `Enregistrer` ; aucun mot réservé |
| 1.64 | 2026-10-12 | Nouveau § 15.5 : `Pour chaque ligne du tableau « f.csv » :`, `la colonne « Nom » de la ligne` (cellule vide : absente) ; séparateur deviné, RFC 4180 ; aucun mot réservé |
| 1.65 | 2026-10-12 | § 13.8 : `comme une personne` après l'appel d'une méthode, la version d'une classe ancêtre (le `super` de Java) ; aucun mot réservé |
| 1.66 | 2026-10-12 | Nouveau § 13.9 : ensembles (`Les couleurs valent …`, `gagnent`, `perdent`, `parmi`, `Pour chaque … parmi les …`, `le nombre de`, `jointes par`), sans doublon, copiés à l'affectation ; § 4.4 : joindre ; aucun mot réservé |
| 1.67 | 2026-10-12 | Nouveau § 9.6 : `Exemple : … vaut ….`, ignorés par `grym lancer`, vérifiés par `grym exemples` (déclarations seulement, base vide en mémoire) ; aucun mot réservé |
| 1.68 | 2026-10-12 | Nouveaux § 3.6 (hasard : `un nombre au hasard de 1 à 6`, `un élément au hasard parmi les …`, actions seulement, `GRYM_HASARD`) et § 14.6 (`le nombre de mois entre d1 et d2`, unités entières, règle de `d + n mois`) ; aucun mot réservé |
| 1.69 | 2026-10-12 | Nouveau § 14.7 : heures (`14:30`, type `(heure)`, `maintenant`, `+ 15 minutes` qui tourne comme une horloge, `h2 − h1` en minutes, écarts en minutes et en heures) ; heure locale, sans fuseau |
| 1.70 | 2026-10-12 | § 1.4 : message dédié au trait d'union collé entre deux mots (`rendez-vous`), qui propose les deux mots ; la règle ne change pas |
| 1.71 | 2026-10-13 | § 16.14 : une règle dont rien de ce qu'elle a lu n'a changé ne se revérifie pas ; mesures à 50'000 écritures |
| 1.72 | 2026-10-13 | § 4 : `suivi de` écrit un nombre comme `Afficher`, séparateur de milliers compris (`P-49'999`) ; choix confirmé, essai ajouté |
| 1.73 | 2026-10-14 | Deux corrections, les règles ne changent pas : § 4.5, `t en vrai ou faux` reconnu après un nom ; § 15.5, l'imprimeur accorde au féminin ce qui suit une colonne (`la colonne « Année » de la ligne est présente`) |
| 1.74 | 2026-10-14 | Nouveau § 22.6 : états des éléments d'écran, `sur plusieurs lignes`, `en lecture seule`, `actif si …`, `visible si …` ; conditions lues en fin de déclaration |
| 1.75 | 2026-10-14 | Nouveau § 22.7 : `le groupe « … » :` et valeurs permises d'une zone d'écran (boutons radio jusqu'à quatre valeurs) |
| 1.76 | 2026-10-14 | § 22.6 : une zone vide est absente pour une condition ou un `dont` ; un événement qui lit une zone obligatoire vide s'arrête avec « Remplis « … » » ; case à cocher obligatoire à faux au départ ; astérisque des zones obligatoires |
| 1.77 | 2026-10-14 | Nouveau § 22.8 : `l'image « … »` dans un écran, vérifiée dès l'analyse, lue à l'ouverture |
| 1.78 | 2026-10-14 | Nouveau § 22.9 : `en position libre :`, la place au pixel (`à 96 de la gauche et 16 du haut`) et la taille (`large de`, `haut de`) des éléments du bloc ; révise `docs/ecrans.md`, § 3.3 |
| 1.79 | 2026-10-14 | § 22.8 : l'image calculée, `l'image de …`, relue avant chaque attente ; absente, elle ne montre rien |
| 1.80 | 2026-10-14 | § 11.4 : la traduction de la forme compacte retrouve les articles par le genre (champs, variables, entités, colonnes choisies) ; le littéral écrit sans article reste tel quel |
| 1.81 | 2026-10-14 | § 22.9 : un bloc se place et se dimensionne dans un bloc libre (`le groupe « Adresse », à 16 de la gauche et 8 du haut :`), et garde sa règle à l'intérieur ; une zone sur plusieurs lignes prend toute la hauteur dite |
| 1.82 | 2026-10-14 | Nouveau § 22.10 : `les onglets :` et `l'onglet « … » :` |
| 1.83 | 2026-10-15 | Nouveau § 22.11 : `le graphique des … conservés, par …`, `avec la somme de …`, `en secteurs` |
| 1.84 | 2026-10-15 | Nouveau § 22.12 : `le menu « … » :`, un bloc de boutons au premier niveau de l'écran, dessiné en tête |
| 1.85 | 2026-10-15 | § 8 : l'aide à la saisie dans un écran, débuts d'élément selon le bloc ouvert, suites d'une tournure commencée, états accordés, place et taille |
| 1.86 | 2026-10-15 | Une heure comme valeur de départ, d'une zone d'écran (§ 22.1) et d'un champ (§ 16.7) : « un début (heure), 08:00 au départ » |
| 1.87 | 2026-10-15 | § 11.4 : la traduction de la forme compacte rend aussi leur article aux variables créées avec un article ; un paramètre reste nu |
| 1.88 | 2026-10-15 | § 11.4 : dans un `dont`, « = » devant une constante revient en « est » à la traduction de la forme compacte |
| 1.89 | 2026-10-15 | § 11.4 : à la traduction de la forme compacte, une branche d'une seule phrase « afficher » ou « rendre » revient en forme courte (`Si`, `Sinon`, `Cas`) |
| 1.90 | 2026-10-15 | § 8 : l'aide à la saisie après une liste ou un graphique, et les champs après « par » ; en-tête daté du 15 octobre |
| 1.91 | 2026-10-15 | § 22.1 : les zones de fichier et d'image, `un contrat (fichier)`, `une photo (image)` (elles étaient refusées, « viendra plus tard ») |
| 1.92 | 2026-10-15 | § 22.6 : `, en interrupteur`, une zone (vrai ou faux) montrée en interrupteur |
| 1.93 | 2026-10-16 | § 22.1 : des choix multiples, `des genres (genre)`, lus par les tournures du champ multiple (§ 16.13) sur l'écran, en mémoire |
| 1.94 | 2026-10-16 | § 22.5 : la taille du titre d'un écran, `« Recherche » en grand`, `en petit` |
| 1.95 | 2026-10-16 | § 22.6 : `, avec l'indication « … »`, une phrase sous le libellé d'une zone |
| 1.96 | 2026-10-16 | § 22.6 : `, avec recherche`, une zone d'objet où l'on tape, d'elle-même au-delà de vingt objets |
| 1.97 | 2026-10-16 | § 22.6 : les bornes d'une zone, `de 1 à 99`, `au moins`, `au plus`, en caractères pour un texte |
| 1.98 | 2026-10-16 | § 22.6 : `, masqué`, une zone de texte à la frappe cachée (un mot de passe), sa valeur jamais réaffichée |
| 1.99 | 2026-10-16 | Nouveau § 22.13 : les types `(courriel)`, `(téléphone)`, `(adresse web)`, des textes à la forme vérifiée, pour les champs comme pour les zones |
| 2.0 | 2026-10-16 | § 22.6 : `, avec l'unité « … » [devant]`, affichée près du champ, ôtée si on la tape |
| 2.1 | 2026-10-16 | § 22.6 : les zones en faute signalées toutes à la fois, un résumé en haut, un message sous chaque zone |
| 2.2 | 2026-10-16 | § 16.15 : une couleur d'étiquette par valeur permise, `« payée » en vert`, montrée en étiquette dans les listes |
| 2.3 | 2026-10-16 | Nouveau § 22.14 : le type `(mot de passe)`, rangé en empreinte (PBKDF2-HMAC-SHA256), illisible, vérifié par `correspond à` |
| 2.4 | 2026-10-16 | § 14.8 : le mois, le jour, le jour de la semaine d'une date, `en toutes lettres` ; § 14.6 : les jours ouvrables ; § 22.11 : le graphique par mois, semaine ou année |
| 2.5 | 2026-10-16 | Nouveau § 15.6 : un rapport, par l'extension (`.html`, `.pdf`), avec le titre et le total ; dans une application fabriquée, écrit dans Documents/<Nom> |
| 2.6 | 2026-10-16 | Nouveau § 15.7 : le type `(son)`, reconnu à sa signature, écouté dans le navigateur |
| 2.7 | 2026-10-17 | Nouveau § 15.8 : `, transcrite du mémo`, le texte d'un champ (son) rangé dans un champ de texte, par le transcripteur de l'interface |
| 2.8 | 2026-10-18 | § 16.15 et § 22.13 : dans les fiches, la valeur colorée en étiquette, le courriel en lien d'écriture, l'adresse web en lien ; rien ne change dans ce qu'on écrit. § 22.11 : la forme canonique garde la période (« par mois de l'échéance ») ; le formatage l'effaçait |
| 2.9 | 2026-10-18 | § 15.7 : l'écoute et l'enregistrement au micro dans l'atelier et les applications fabriquées ; le lecteur dans la fiche déduite, partout |
| 2.10 | 2026-10-18 | § 22.3 : les tableaux de la fiche déduite, un par lien qui désigne l'objet (tri, total, fiche au double-clic, « Nouvelle … ») ; § 16.1 : `, hors des fiches,` |
| 2.11 | 2026-10-18 | § 19 : le formulaire demande le courriel, le téléphone et l'adresse web (il les prenait pour des liens, et sautait les facultatifs) |
| 2.12 | 2026-10-18 | § 22.6 : un événement qui teste la présence d'une zone ne l'exige pas d'emblée ; § 4.4 : `suivi` après `de` est un mot de nom ; § 22.3 : la ligne « Total » marquée, ni sélectionnée ni choisie |
| 2.13 | 2026-10-18 | § 22.5 : la couleur libre en hexadécimal, le fond (clair imposé), la police embarquée, le logo SVG ; les couleurs dérivées et les contrastes vérifiés à l'analyse (charte 1.60) |
| 2.14 | 2026-10-18 | § 22.6 : `, principal`, le bouton de l'action attendue, à la couleur d'accent |
| 2.15 | 2026-10-18 | § 22.6 : `, en tuile`, `, avec la description « … »`, `, avec l'image « … »` ; des tuiles qui se suivent forment une grille |
| 2.16 | 2026-10-18 | § 22.5 : `et la signature « … »`, une image en bandeau en tête de chaque écran ; le logo devient alors l'icône seule |
| 2.17 | 2026-10-18 | § 22.6 : `, à côté du titre` ; § 22.5 : « en grand » vaut 40 px en gras (il valait 22 px, calculé sur la mauvaise police) |
| 2.18 | 2026-10-18 | § 22.7 : `le groupe « … », en couleur inversée :`, un panneau à l'encre de l'accent, son texte et ses zones en clair |
| 2.19 | 2026-10-18 | § 22.1 : `, en cartes`, une liste dont chaque objet est une carte (la première colonne en grand, les étiquettes à droite, la deuxième colonne dessous, les autres jointes par « · ») ; un clic choisit la carte |
| 2.20 | 2026-10-18 | § 22.1 : `le texte « … », en petites capitales`, un surtitre ou un titre de section |
| 2.21 | 2026-10-19 | Nouveau § 2.4 : les sigles (`un numéro RCC`), insensibles à la casse comme tout nom, en capitales dans les libellés et la forme canonique, rangés dans le module (`SIGLES`) ; § 16.4 : `le cabinet conservé`, sans `dont` ; § 22.3 : un événement qui a demandé « Fermer l'écran. » puis échoue (une règle violée) laisse l'écran ouvert, avec le motif |
| 2.22 | 2026-10-19 | § 22.3 : « Modifier » et « Nouvelle … » d'une fiche déduite vérifient les règles du § 16.14 ; refusée, la saisie s'annule et la fiche relue montre le motif (corrige un contournement présent depuis l'arrivée des règles, le 28 septembre 2026) |
| 2.23 | 2026-10-19 | § 16.7 : `anciennement « … »`, le renommage d'un champ d'entité (simple, multiple, fichier) ou d'une entité, sans perte ; le refus d'un champ disparu propose la mention |
| 2.24 | 2026-10-19 | § 22.1 : le texte calculé, `le texte` suivi d'une valeur, relu avant chaque attente (instruction `ÉCRAN_TEXTE`) ; compacte `_texte_calculé` |
| 2.25 | 2026-10-19 | Nouveau § 22.15 : les documents, `Le document … montre :`, la valeur `le document de …` (un PDF), `Ouvrir le document … .` |
| 2.26 | 2026-10-19 | § 22.15 : `Ouvrir` un fichier (`Ouvrir le justificatif du frais.`), montré par le système ; opérande 2 de `DOCUMENT` |
| 2.27 | 2026-10-20 | Nouveau § 22.16 : `le code QR de t`, `le code QR suisse de t` (SIX IG 2.4), `un saut de ligne`, `x en format technique` |
| 2.28 | 2026-10-20 | § 22.16 : `la section paiement de …` dans un document : la section paiement et le récépissé d'une QR-facture, au bas de la dernière page |
| 2.29 | 2026-10-20 | Nouveau § 15.6 bis : `Sauvegarder la base dans « … ».` ; § 22.16 : `t en IBAN` (ISO 13616, mod 97) et la vérification des lignes d'un code QR suisse avant son image ou sa section paiement (SIX IG 2.4, § 4.2.2) |
| 2.30 | 2026-10-20 | § 15.6 bis : le coffre, `Sauvegarder la base dans … avec le mot de passe m.` (Argon2id, XChaCha20-Poly1305, Monocypher) ; `Restaurer la base depuis f [avec le mot de passe m].`, vérifiée, appliquée à la prochaine ouverture, l'ancienne base gardée ; `~/` et les dossiers qui manquent, pour toutes les écritures |
| 2.31 | 2026-10-20 | Trois corrections : une parenthèse qui contient un `dont` est un calcul (`(le nombre de notes conservées dont la date ≥ d) + 1` était refusé, la comparaison du `dont` la faisant prendre pour un groupe logique) ; une action dont le nom finit par `d'un` (`Pour acquitter le solde d'un relevé :`) s'appelle avec `de`, `du`, `des` ou `d'`, et s'imprime ainsi (son nom se rangeait avec l'élision, et aucun appel ne le trouvait) ; § 22.14 : `est présent`, `est absent` sur un mot de passe |
| 2.32 | 2026-10-20 | § 22.6 : `, avec le choix d'un dossier`, une zone (texte) que remplit le sélecteur de dossiers du système |
| 2.33 | 2026-10-20 | § 22.5 : le logo et la signature calculés, `le logo (…)` ; le titre d'un écran calculé, `L'écran d'accueil, (…) en grand, montre :` ; forme compacte : `(_le cabinet _conservé).logo << x` se relit (la ligne était refusée), et « du cabinet conservé » remplace « de (le cabinet conservé) » à la traduction |
| 2.34 | 2026-10-21 | § 22.6 : `, large de 12 caractères` ; forme canonique : le membre gauche d'une opération qui finit par un `dont` garde ses parenthèses (la 2.33 les retirait après `de` : « l'arrondi de (… dont …) − (…) » ne se relisait plus) ; un appel avec ses arguments, suivi d'un autre argument, garde les siennes ; la forme compacte traduite retrouve l'article des calculs et des propriétés (« la longueur du t », « le carré de 7 ») et élide devant un « h » muet (« l'heure ») |
| 2.35 | 2026-10-21 | Forme compacte sans perte : `_alors _court`, `_sinon _court` (une branche courte), `_alors _bloc` (un bloc que la règle du guide raccourcirait) ; `x _est v` (l'égalité écrite en mots ; un `=` compact reste `=`) ; `_nu x` (un nom écrit sans article qu'une variable recevrait), `_le x`, `_la x`, `_l' x` (un article écrit qu'un paramètre ne recevrait pas) ; un collage en argument garde ses parenthèses (`de ("Rappel " suivi du numéro)`) |
| 2.36 | 2026-10-21 | § 16.7 : un champ retiré sans aucune valeur présente part ; § 22.2 : `Faire comme un clic sur « B ».`, le clic par libellé dans le navigateur, le clic qui suit une zone et la touche Entrée dans l'atelier ; forme compacte : `_le patient.nom`, `_nu date.année`, `_la s.date << …`, `_absente` |
| 2.37 | 2026-10-21 | Nouveau § 16.18 : la base chiffrée, `La base est chiffrée.` (SQLite3 Multiple Ciphers, la clé enveloppée dans `base.grymd.clés`, le mot de passe demandé par l'exécution), `Changer le mot de passe de la base pour n, l'ancien étant a.` ; § 15.6 bis : le coffre de format 2 d'une base chiffrée, la restauration sans rien en clair sur le disque ; le secours : la clé de secours du développeur, `clé-de-secours.pub` dans le projet, l'enveloppe de secours, « Rouvrir une base avec la clé de secours » |
| 2.38 | 2026-10-21 | § 9.2 : un argument d'action logique entre parenthèses, `(a > 1 et b ≤ 15)`, est un groupe logique (il était refusé : la parenthèse attendait un calcul) |
| 2.39 | 2026-10-22 | § 15.8 : le modèle de transcription entre dans toute application fabriquée, qu'elle transcrive ou non (il n'entrait que dans celles qui déclarent un champ transcrit) ; `grym-atelier --transcrit` disparaît |
| 2.40 | 2026-10-22 | Nouveau § 22.17 : le type `(secret)`, rangé tel quel dans une base chiffrée, illisible sauf pour être envoyé, caché partout ; § 22.6 : les propositions d'une zone `avec recherche` sans égard aux majuscules ni aux accents |
| 2.41 | 2026-10-22 | § 22.15 : `Ouvrir` une adresse web, dans le navigateur du système (atelier, application fabriquée) |
| 2.42 | 2026-10-23 | Nouveau § 22.18 : l'envoi à un service web (POST JSON), la lecture (GET), `le champ « a.b » de r` ; un secret se lit dans un envoi ; HTTPS obligatoire, sauf vers la machine elle-même |
| 2.43 | 2026-10-23 | § 22.18 : `avec :` met des valeurs dans l'adresse d'un envoi ; `et de :` ou `et du tableau :` en donne le corps, un objet ou une liste JSON |
| 2.44 | 2026-10-23 | Correction : `suivi du nombre de séances conservées […]` se lit comme `le nombre de …` ; « du » donnait déjà l'article, et l'analyse cherchait un nom « nombre de séances conservées » |
| 2.45 | 2026-10-23 | § 22.18 : la forme compacte de l'envoi, de la lecture et du champ JSON (`_envoi`, `_lecture`, `_avec`, `_et_de`, `_et_du_tableau`, `_fin`, `_champ`) |
| 2.46 | 2026-10-23 | Nouveau § 22.19 : le XML déclaré (`Le XML de x, « racine », montre :`, éléments, attributs, contenus, boucles ; `le XML de x`, un fichier UTF-8 échappé) |
| 2.47 | 2026-10-23 | Un nom d'écran refuse le trait d'union, comme tout nom (§ 1.4) : « l'écran des rendez-vous » cassait la forme canonique et la forme compacte ; la forme canonique garde les sigles des noms d'écran et des colonnes (« l'écran des SMS », « le numéro GLN ») et l'accord écrit d'un nom au genre inconnu (« l'ordonnance ouverte est présente ») ; `tests/formes` : chaque projet du dépôt, forme canonique stable et aller-retour compact |
| 2.48 | 2026-10-23 | Les choix d'une zone se filtrent : `un patient (patient dont l'archivage est absent)`, la condition d'une recherche (§ 16.4), évaluée à l'ouverture de l'écran ; la forme compacte du XML déclaré (§ 22.19) |
| 2.49 | 2026-10-23 | Un champ d'entité s'abandonne : `un code d'accès (mot de passe), abandonné` ; il n'est plus lisible, et la migration efface ses valeurs, même conservées, en le disant (« champ « code d'accès » abandonné ; 1 valeur effacée ») ; la ligne reste, pour les bases pas encore lancées (format du bytecode 71) ; l'adresse d'un envoi s'écrit par un nom, sans parenthèses : `l'envoi au service de :`, `la lecture du service avec :` |
| 2.50 | 2026-10-23 | Correction : les colonnes d'une liste (`avec a, b et c`) s'arrêtent après la colonne qui suit « et » ; un texte calculé placé ensuite (`le texte la note`) était lu comme une colonne de plus |
| 2.51 | 2026-10-23 | Corrections trouvées par le balayage de tous les programmes des essais (tests/balayer, dans make test) : la cible d'une modification accepte un calcul à argument littéral (`L'archivage de la fiche nommée de « A » devient …`) ; la forme compacte réécrit le champ du résultat d'un calcul (`f(r).champ << v`), garde « ans » (`_écart_ans`), écrit « l'image du fichier », n'ouvre plus de colonnes vides avant `_titre`, lit une zone multiple (`_des genres (genre)`), `_gagne` sur un objet cherché, `_écran` seul, et une remarque entre deux `_cas` ; `grym-arbre` ne plante plus sur `Ouvrir le n.` |
| 2.52 | 2026-10-24 | La signature d'un écran : 26 pixels de haut en longueur, jusqu'à 125 pour une image plus carrée (un logo en lettrage), environ 208 pixels de large |
| 2.53 | 2026-10-24 | § 15.6 bis : `Sauvegarder la base dans « p », une par jour passé.` : la copie datée `p-AAAA-MM-JJ-HHMM`, et des jours passés seule la dernière de chacun reste |
| 2.54 | 2026-10-24 | § 14.7 : une heure saisie se tape aussi `13h30`, `13.30`, `1330`, `930`, `13h` |
| 2.55 | 2026-10-24 | § 22 : une action « , dans l'écran X » lit et écrit les zones de cet écran, comme ses événements |
| 2.56 | 2026-10-24 | § 22 : les parties (`La partie « X » montre :`, `la partie « X »` dans un écran ou un document) |
| 2.57 | 2026-10-24 | § 9 : une action peut rendre (`Rendre …`), reçu à l'appel par `, qui donne la q` |
| 2.58 | 2026-10-24 | § 22 : une action « , dans l'écran a ou l'écran b » ; ses zones vérifiées dans chaque écran nommé |
| 2.59 | 2026-10-25 | § 16.7 : un programme mis à jour qui va changer les tables d'une base qui a des données en fait d'abord une copie, « … avant mise à jour AAAA-MM-JJ HHMM.grymd » (et ses clés), à côté, que rien n'efface ; sans elle, rien ne change |
| 2.60 | 2026-10-25 | § 22.18 : `l'en-tête « … » :` dans un envoi ; `Pour chaque … du champ « … » de r`, `le nombre d'éléments du champ « … » de r` ; `en date locale`, `en heure locale`, `en format universel` |
| 2.61 | 2026-10-26 | Nouveau § 21.9 : les bibliothèques, `Utiliser la bibliothèque « Suisse santé », version 2.`, dans `bibliothèques/`, à côté du programme ; `Cette bibliothèque est « Suisse santé », version 2.` en tête de son entrée ; version exacte, une seule par application ; ni entité ni règle ; ses fichiers restent dans son dossier |
| 2.62 | 2026-10-26 | § 21.9 : les fichiers internes d'une bibliothèque, `Ce fichier est interne à sa bibliothèque.` (forme compacte `_interne`) ; leurs calculs et actions ne se voient que dans les fichiers de la bibliothèque, et le message le dit |
| 2.63 | 2026-10-26 | § 22.19 : le XML à valeurs, `Le XML de quittance d'une chose tarifée, « quittance », montre :` et `le XML de quittance de la facture` (formes compactes `_xml quittance(_une chose_tarifée) « … »`, `_xml quittance(f)`) ; un XML déclaré dans un fichier utilisé ou une bibliothèque se voit dans le programme ; § 21.9 : une bibliothèque déclare des XML |
| 2.64 | 2026-10-27 | § 4.5 : `t sans « . »`, chaque occurrence retirée d'un texte (instruction `RETIRER`) ; forme compacte `_sans` |
| 2.65 | 2026-10-29 | § 22.6 : `, à confirmer par « … »` [`en tapant « … »`] sur un bouton : une question avant l'événement, Annuler par défaut, un mot à taper pour l'irréversible ; forme compacte `_confirmer`, `_en_tapant` |
| 2.66 | 2026-10-31 | § 22.1 : `, par date puis heure`, un second tri dans une liste d'écran ou de document ; forme compacte `_par date _puis heure` |
| 2.67 | 2026-10-31 | § 22.6 : `, à confirmer par « … » si l'écran est modifié`, une question seulement après une saisie pas encore écrite dans la base ; forme compacte `_si_modifié` ; § 22.2 : Échap vaut un clic sur « Fermer » dans l'atelier et une application fabriquée |
| 2.68 | 2026-11-01 | § 22.6 : `, au clavier « N »` sur un bouton : Cmd+N sous macOS, Ctrl+N ailleurs, comme un clic, tant que l'écran est dessus et le bouton visible et actif ; lettres du système et de l'édition refusées, un raccourci par bouton dans un écran ; `accesskey` dans le navigateur ; forme compacte `_clavier « N »`. |
| 2.69 | 2026-11-01 | Nouveau § 22.20 : `une écoute « … »`, `, coupée après N secondes de silence`, `Quand une écoute capte un son …` et `Quand l'écoute « … » capte un son …`, avec `le son capté` et `l'écoute` ; formes compactes `_écoute`, `_silence`, `_quand _capte` |
| 2.70 | 2026-11-01 | Nouveau § 22.21 : `les écoutes des … conservés` (`dont`, `par`, `, coupées après N secondes de silence`), un bandeau par objet nommé par sa clé, relu avant chaque attente ; `Quand un poste capte un son …` avec l'objet et `le son capté` ; formes compactes `_écoutes`, `_quand _capte _un …` |
| 2.71 | 2026-11-01 | Nouveau § 22.22 : `Signaler « … » [puis x].`, un message qui ne bloque rien, montré après un événement réussi, oublié s'il échoue ; hors écran, comme `Afficher` |
| 2.72 | 2026-11-01 | Nouveau § 22.23 : `, destructif`, un bouton qui retire ou efface, dessiné en rouge ; jamais principal |
| 2.73 | 2026-11-01 | § 22.1 : `puis heure décroissant`, le second tri d'une liste à l'envers aussi |
| 2.74 | 2026-11-01 | Nouveau § 22.24 : `, en agenda selon …`, une liste en grille horaire (date, heure, durée ; la grille : jours et plages) ; `Quand on déplace un … dans l'écran …`, avec `la date d'arrivée` et `l'heure d'arrivée` de l'écran |
| 2.75 | 2026-11-01 | § 22.24 : `Quand on choisit un créneau dans l'écran …`, un clic dans un agenda hors des objets, avec la date et l'heure d'arrivée |
| 2.76 | 2026-11-01 | § 13.2 : « un nouvel » aussi devant un h muet (« un nouvel horaire »), comme l'imprimeur l'écrivait déjà ; un h aspiré garde « un nouveau » (« un nouveau hangar ») ; « un nouveau horaire » reste accepté |
| 2.77 | 2026-11-01 | § 22.24 : l'agenda dans le navigateur, sans JavaScript : la grille en quarts d'heure, un clic pour un créneau, « Déplacer » puis un quart d'heure pour déposer |
| 2.78 | 2026-11-01 | § 15.8 : `le morse de x` (le texte lu dans un son, ou absent) et `la transcription de x` (sur demande) ; le cœur lie la bibliothèque mathématique du C |
| 2.80 | 2026-11-02 | § 15.8 : `Amorcer la transcription avec t.`, le vocabulaire attendu par le transcripteur |
| 2.81 | 2026-11-02 | § 4.5 : `t en remplaçant « a » par « b »` (instruction `REMPLACER`) ; `Pour chaque mot parmi les mots de t`, `le nombre de mots de t` (instruction `MOTS`) |
| 2.82 | 2026-11-03 | Nouveau § 22.25 : `la réponse de p à q, à v bauds` (instruction `PORT_SERIE`, src/serie.c) et `Pour chaque p parmi les ports série :` (instruction `PORTS`) ; formes compactes `_réponse_port`, `_question`, `_vitesse`, `_bauds`, `_ports_série` |
| 2.83 | 2026-11-03 | § 15.2 : `t en fichier`, un texte en fichier UTF-8 à enregistrer (conversion 14) ; forme compacte `_en_fichier` |
| 2.84 | 2026-11-04 | § 22.18 : `le champ « … »` et ses listes lisent un fichier et du XML (racine omise, préfixes ignorés, `élément@attribut`, un élément seul comme une liste d'un) ; § 22.16 : la référence du créancier (SCOR, ISO 11649) vérifiée dans un code QR suisse, et la ligne de référence vide avec NON |
| 2.85 | 2026-11-05 | § 15.6 bis : `Vérifier la sauvegarde f [avec le mot de passe m].` et `la dernière sauvegarde de « p »` ; § 16.19 : l'entité journalisée (`, journalisé,`), `l'historique de x` et `l'historique de la base` |
| 2.86 | 2026-11-05 | § 15.8 : `Amorcer la transcription avec t, en toute langue.` (la langue parlée reconnue par Whisper) et `la langue reconnue de t` (sept langues, par les mots outils) |
| 2.87 | 2026-11-06 | § 16.19 : `Signer le journal avec t.`, l'auteur des lignes du journal ; l'historique le montre |
| 2.88 | 2026-11-06 | § 22.26 : `les décodages WSJT [du port p]`, les décodages de WSJT-X reçus en UDP, en textes JSON |
| 2.89 | 2026-11-06 | Nouveau § 13.10 : les listes (`Les étapes valent la liste … .`, `une liste vide`), qui gardent leurs doublons ; `gagnent` ajoute à la fin, `perdent` retire la première occurrence ; les rangs, dans une liste ou un ensemble : `le 3e élément des …`, `le 1er`, `le premier`, `le dernier`, `l'élément de rang k des …` (instructions `LISTE` et `RANG`) ; les ordinaux `1er`, `2e` au lexeur, et la bonne graphie proposée pour `3ème`, `2nd`… ; `les mots de t`, `les éléments du champ « … » de r` et `les décodages WSJT` se rangent dans une liste ; égalité des listes dans l'ordre ; correction : `les e = les f` entre deux ensembles plantait la machine. Formes compactes `_liste`, `_liste_vide`, `_élément(l ; k)`, `_premier(l)`, `_dernier(l)`, `_mots t`, `_éléments « c » r` |
| 2.90 | 2026-11-06 | Nouveau § 4.6 : découper un texte. `le 3e caractère de t`, `le premier`, `le dernier`, `le caractère de rang k de t` ; `les 5 premiers caractères de t`, `les 3 derniers` (un texte plus court se rend entier) ; `les caractères 3 à 7 de t` ; `t après « x »`, `t avant « x »` (la première occurrence ; absente, une erreur) ; `la position de « x » dans t` (0 si absente) ; `les morceaux de t séparés par « ; »`, une liste, vides compris (instruction `EXTRAIRE`). Comparaison exacte. Compatibilité (charte, art. 13.2) : `après` et `avant` suivis d'un texte, d'un nom entre crochets ou de `le`, `la`, `l'`, et `séparés par`, ferment désormais un nom, comme `sans` depuis la 2.64 ; aucun programme du dépôt n'en avait dans un nom. Formes compactes `_caractère`, `_premier_caractère`, `_dernier_caractère`, `_premiers_caractères`, `_derniers_caractères`, `_caractères`, `_après`, `_avant`, `_position`, `_morceaux` |
| 2.91 | 2026-11-06 | Nouveau § 13.11 : les tables (`la table où « a » vaut 1 et « b » vaut 2`, `une table vide`) ; `Dans les t, k vaut v.` crée une clé, `devient` la modifie, l'un refusant ce que l'autre fait ; `la valeur de k dans les t` (clé absente : erreur) ; `les clés des t`, `les valeurs des t`, des listes ; `perdent` retire une clé ; `le nombre de t`. Type de valeur `V_TABLE` ; instructions `TABLE`, `TABLE_LIRE`, `TABLE_ECRIRE`, `TABLE_LISTE`. `dans` devient un mot de construction en tête de phrase. Correction : un symbole déclaré n'initialisait pas sa marque de liste (2.89), si bien qu'un ensemble pouvait garder ses doublons selon l'état de la mémoire. Formes compactes `_table`, `_table_vide`, `_dans t k _vaut v`, `_valeur(k ; t)`, `_clés(t)`, `_valeurs(t)` |
| 2.92 | 2026-11-06 | Nouveau § 18.2 : les sortes d'échec (`division`, `nombre`, `lecture`, `absence`, `clé`, `rang`, `texte`, `unicité`, `lien`, `fichier`, `réseau`, `port`, `saisie`, `refus`, `autre`), promises, contrairement au motif ; `En cas d'échec de réseau ou de fichier :`, plusieurs blocs, le premier qui convient ; sans bloc qui convienne, l'échec remonte ; `la sorte de l'échec`. Instructions `SORTE_ECHEC` et `RELANCER`. Formes compactes `_échec_de`, `_sorte` |
| 2.93 | 2026-11-06 | Nouveau § 4.7 : le texte suivant (`Le rappel vaut le texte suivant :` puis un bloc plus indenté, texte brut, `{expression}` insérée comme par `suivi de`, `{{` et `}}` pour une accolade) ; le lexeur découpe le bloc (jetons `GABARIT_DÉBUT`, `GABARIT`, `ACC_OUV`, `ACC_FERM`, `GABARIT_FIN`), aucune instruction nouvelle. Forme compacte `_texte_suivant` |
| 2.94 | 2026-11-06 | Nouveau § 22.27 : les courriels, `Envoyer un courriel à a, avec l'objet o, depuis m, et le texte t.` ; la messagerie, un objet aux champs `adresse de courriel`, `serveur de courriel`, `compte de courriel`, `clé de courriel (secret)` ; SMTP sur TLS implicite (465), `AUTH PLAIN` ; dans l'atelier et les applications fabriquées (fonction d'interface `courriel`, `src/atelier/courriel.cpp`) ; instruction `COURRIEL` ; refus de sorte `réseau`. Forme compacte `_envoyer_courriel` |
| 2.95 | 2026-11-06 | Nouveau § 3.7 : `la racine carrée de x` (exacte si finie, sinon 28 chiffres, comparée à Python) ; `le plus grand de a et de b`, `le plus petit de …` ; sur une liste ou un ensemble, `la somme des notes`, `la moyenne des notes`, `le plus grand élément des notes`, `le plus petit élément des notes` (instruction `MATH`). Formes compactes `_racine`, `_plus_grand`, `_plus_petit`, `_somme`, `_moyenne`, `_plus_grand_élément`, `_plus_petit_élément` |
| 2.96 | 2026-11-06 | Nouveau § 13.12 : trier une liste ou un ensemble, `les notes triées`, `par ordre décroissant`, `les inscrits triés par nom [décroissant]` ; une nouvelle liste, tri stable ; les textes dans l'ordre de la base (collation `GRYM_TEXTE`, même fonction). Instruction `TRIER`. Forme compacte `_trier(l ; champ ; _décroissant)` |
| 2.97 | 2026-11-06 | § 13.12 : trier par un calcul, `les mots triés par le calcul longueur [décroissant]` ; le compilateur écrit une boucle qui appelle le calcul une fois par élément, puis `TRIER` range la liste selon ces clés (forme 4). Forme compacte `_trier(l ; _calcul c)` |
| 2.98 | 2026-11-06 | Nouveau § 9.3 bis : les paramètres facultatifs des actions, `Pour relancer un client, avec un délai de 30 :`, `Relancer le client, avec le délai de 10.` ; valeur de départ constante, recopiée à la compilation dans l'appel : la machine ne change pas. Formes compactes `_un délai << 30`, `relancer(c ; délai << 10)` |
| 2.99 | 2026-11-06 | Nouveau § 16.16 : les types nommés, `Un état est « à faire », « en cours » ou « fini ».` ; un champ `(état)` prend ses valeurs permises (§ 16.15) ; une variable `Le prochain (état) vaut …` est vérifiée à chaque écriture (`devient`, `qui donne`), à l'analyse pour un texte écrit en clair, à l'exécution sinon (instruction `PERMIS`). Formes compactes `_type _un état « a » ; « b »`, `_le p (état) << …` |
| 3.00 | 2026-11-06 | § 16.16 : les annotations (point 8 de l'audit) ; une variable ou un paramètre de formule se type, `(nombre)`, `(texte)`, `(date)`, `(heure)`, `(vrai ou faux)` ou un type nommé ; constante vérifiée à l'analyse, à la ligne de l'appel pour un argument ; le reste à l'exécution (`PERMIS`, étendu aux types simples ; en tête de formule pour un paramètre) |
| 3.01 | 2026-11-06 | Nouveau § 13.7 bis : les contrats d'aptitude, `Une chose payable doit savoir : le montant dû d'une chose payable.` ; une version abstraite, sans code ; à la fin de l'analyse, chaque classe qui adopte l'aptitude a une version concrète (la sienne, d'un ancêtre ou d'une aptitude), hors boucle interactive. Forme compacte `_contrat payable _calcul …` |
| 3.02 | 2026-11-06 | Nouveau § 15.9 (points 12 et 13 de l'audit) : `les lignes de x`, une liste, d'un texte ou d'un fichier en UTF-8 ; `le JSON de x`, une valeur écrite en JSON, récursivement (tables en objets, listes en tableaux). Instructions `LIGNES` et `JSON`. Formes compactes `_lignes x`, `_json(x)` |
| 3.03 | 2026-11-06 | § 22.2 : la minuterie (point 18 de l'audit), `Toutes les 10 secondes dans l'écran X :` ; instruction `MINUTERIE` avant `ÉCRAN_ATTENDRE`, fonction d'interface `ecran_minuterie`, événement `EVENEMENT_MINUTERIE` ; l'atelier attend à échéance, le navigateur renvoie son formulaire par `grym.js`. Forme compacte `_toutes_les 10 _secondes _dans X` |
| 3.04 | 2026-11-06 | Nouveau § 15.10 (point 17 de l'audit) : `la sortie de la commande « p » avec les arguments`, sans shell, 30 secondes au plus ; nouvelle sorte d'échec `commande` (§ 18.2). Console (Mac, Linux : fork et exec), atelier (QProcess) ; le navigateur et la console sous Windows refusent. Instruction `COMMANDE`. Forme compacte `_commande(« p » ; arguments)` |
| 3.05 | 2026-11-06 | Nouveau § 9.7 (point 20 de l'audit) : les scénarios, `Scénario « titre » :`, `Vérifier que condition.`, joués par `grym scenarios`, chacun seul sur une base neuve en mémoire, sans exécuter le programme ; sans écran pour l'instant. Instruction `VÉRIFIER`. Forme compacte `_scénario`, `_vérifier` |
| 3.06 | 2026-11-07 | Ménage (points 21 à 23 de l'audit, première part) : `vrai` et `faux` comme éléments d'un ensemble ou d'une liste (§ 13.9) ; sept fuites de mémoire préexistantes corrigées dans la machine et le serveur, que l'audit avait relevées (25 et 49 octets) : les dix programmes d'essai tournent désormais sans aucune fuite |
| 3.07 | 2026-11-07 | Plan du § 22 : ses 27 sections rangées par thème (un écran, son déroulement, son apparence, ses documents, les données sensibles, les échanges avec l'extérieur, le matériel et la radio), sans renumérotation, ses numéros étant cités par les messages, les essais et le code (point 21 de l'audit) |
| 3.08 | 2026-11-07 | § 9.7 : les gestes d'un scénario, `On écrit … dans le nom de l'écran …`, `On choisit …`, `On clique sur « B » dans l'écran …`, `On ferme l'écran …`, préparés avant `Ouvrir` et joués par un écran simulé dans la machine ; un geste impossible arrête le scénario à sa ligne. Instruction `GESTE`. Forme compacte `_on_écrit`, `_on_choisit`, `_on_clique`, `_on_ferme` |
| 3.09 | 2026-11-07 | § 9.7 : `On confirme.` et `On renonce.`, la réponse à un bouton à confirmer ; les documents dans un scénario, fabriqués sans PDF réel, et `les documents sortis` (les documents ouverts) ; la fiche reste refusée. Éprouvé sur une copie de Praxis : `régler` avec quittance immédiate. Instruction `DOCUMENTS_SORTIS` |
| 3.10 | 2026-11-07 | § 9.7 : `Ces scénarios éprouvent « Praxis ».`, un fichier de scénarios à côté du programme ; `vrai` et `faux` à l'appel d'un paramètre facultatif ; l'exemple `est parmi les documents sortis` de la 3.09 était faux (`parmi` ne vaut encore que dans `dont`), corrigé. Première suite : `projets/Praxis/Praxis/scenarios.grym`, neuf parcours d'argent |
| 3.11 | 2026-11-07 | § 9.7 : précision, un exemplaire gardé qu'on rouvre ne compte pas parmi `les documents sortis`. La suite de Praxis passe à quatorze scénarios : la facturation (une facture réunit les séances dues du patient et seulement elles ; refacturer rouvre la même), les relances numérotées, la facture au comptoir |
| 3.12 | 2026-11-07 | § 9.7 : les gestes de l'agenda, `On choisit le créneau du … à …` et `On déplace X au … à …` ; les créations de premier niveau du programme s'exécutent avant chaque scénario, son état de départ. La suite de Praxis passe à quinze scénarios : une séance prévue se déplace dans le calendrier. Formes compactes `_on_créneau`, `_on_déplace` |
| 3.13 | 2026-11-07 | § 3.1 : limites d'une expression ; plus de 1000 opérations enchaînées sont refusées (« Expression trop longue »), au lieu d'épuiser la pile du compilateur et de l'imprimeur. `grym traduire` signale que les deux formes sont désormais côte à côte |
| 3.14 | 2026-11-07 | § 21.10 : les fonctions C. Un calcul de bibliothèque s'écrit `… vaut la fonction C « f ».` ; le code natif, `natif.dylib`, `.so` ou `.dll` dans le dossier de la bibliothèque, est chargé par le système au premier appel. Contrat dans `src/grym_natif.h` (version 1) : valeurs en texte, décimaux exacts, un seul rappel. § 18.2 : nouvelle sorte d'échec `natif`. Forme compacte `_fonction_c(« f »)` |
| 3.15 | 2026-11-07 | § 16.3 : un nombre unique se compare par sa valeur, `1,0` est un doublon de `1` (la base comparait les textes). La recherche par clé passe par l'index : un nombre entier comparé à une valeur sans détour par le texte, un nombre unique avec un index unique en collation des nombres (`docs/vm.md`, § 8) ; 1 000 recherches dans 10 000 objets, de 3,7 s à 0,05 s (nombre entier) et de 2,4 s à 0,08 s (nombre) |
| 3.16 | 2026-11-07 | § 16.6 : plusieurs programmes sur une base. Un champ écrit après une question, alors qu'un autre programme l'a changé pendant l'attente, est refusé (sorte `conflit`, § 18.2), champ par champ, au lieu d'écraser l'autre écriture. Première étape du client-serveur (S1) |
| 3.17 | 2026-11-08 | § 16.20 : les utilisateurs. `Les utilisateurs se connectent.` demande un nom et un mot de passe à la place de la phrase, vérifiés contre l'entité `utilisateur` du programme ; le premier compte se crée s'il n'y en a aucun ; `l'utilisateur connecté` ; le journal porte son nom ; `GRYM_UTILISATEUR` et `GRYM_MOT_DE_PASSE_UTILISATEUR` pour connecter sans question. La console et l'atelier masquent un champ « mot de passe ». Forme compacte `_connexion`, `_utilisateur_connecté` |
| 3.18 | 2026-11-08 | § 16.20 : `le service à plusieurs postes`, vrai dans une session de l'aiguilleur. Praxis s'en sert : monoposte par défaut, le multiposte se choisit dans la fiche du cabinet |
| 3.19 | 2026-11-09 | Petits manques relevés en chemin. § 9.1 : `vrai`, `faux` et une condition entre parenthèses en argument d'un calcul. § 13.9, § 16.13 : `est parmi` hors d'un `dont` (ensemble, liste, liste calculée, champ multiple d'un objet, relation inverse). § 9.7 : `On voit l'erreur « … » dans l'écran …`, le refus attendu dans un scénario. § 16.6 : les conflits sur les champs multiples (élément par élément) et sur les suppressions ; deux `absent` sont la même valeur. Démarrage automatique : `--systemd` et `--tache` à côté de `--plist` (`docs/v2.md`, § 11) |
| 3.20 | 2026-11-10 | § 1.5 : le premier avertissement, qui n'arrête rien : collé par `suivi de`, un texte entre guillemets français qui commence par `:`, `;`, `!` ou `?` perd l'espace devant ce signe (pas un signe seul, souvent une donnée ; rien après `puis`, qui met l'espace). Dit par `grym` sur la sortie d'erreur (`fichier:ligne:colonne : avertissement : …`, une fois par commande, fichiers utilisés compris), par l'aide à la saisie (sévérité 2) et par l'éditeur de l'atelier (pointillé, message au survol). Trouvé dans Praxis, huit fois (`d97ab3d`) |
| 3.21 | 2026-11-10 | § 9.7 : `On est le 15.03.2027.` fixe la date du jour d'un scénario (geste de forme 10, sans instruction nouvelle). Les 24 scénarios de Praxis s'en servent, au 10.11.2026 ; joués aussi au 31.12.2026, 01.01.2027, 29.02.2028 et 01.03.2027 : tous justes. Analyse : un chemin de `dont` (« le nom de l'état de l'état … ») essaie au plus 20 000 découpages, au lieu d'une croissance exponentielle (24 maillons : 1,6 s, 60 : des jours) |
| 3.22 | 2026-11-11 | § 22.23 : `, qui ferme l'écran`, un bouton qui ferme son écran sans événement écrit ; l'événement écrit en plus est refusé. Compilé en un événement « Fermer l'écran. » que le programme n'écrit pas : ni instruction nouvelle, ni format changé. Praxis : 51 événements de moins par version |
| 3.23 | 2026-11-11 | Remise en ordre, sans changement du langage. § 6 : la règle `base` réparée (sa suite était tombée sous `multiple`), `heure`, `maintenant` et les listes ; un résumé des entités, écrans, événements, exemples, scénarios et gestes, renvoyant au paragraphe qui fait foi. Le § 14.8 revient avant le titre du § 15 ; le § 15.5 entre le 15.4 et le 15.6 ; le § 16.17, jamais employé, est dit tel, sans renuméroter ce qui le suit. `grym lsp` s'annonce avec la version de `grym` au lieu de « 0.4 » |
| 3.24 | 2026-11-12 | § 18.2 : la sorte d'un échec se pose là où son motif s'écrit (`grym_echec`, `src/texte.c`), au lieu d'être cherchée dans les mots du motif par une table (`SORTES`, retirée de `src/vm.c`). La table lisait aussi les données du programme : `« désignation » en nombre` échouait en `lien`, `« est unique : » en date` en `unicité`, `« absent » après « désign »` en `lien`. Cinq fautes du programme rangées en `lien` par le mot « désign » deviennent `autre`. Le refus d'une sorte inconnue énumère `natif` et `conflit`, qu'il oubliait, d'après la liste de l'analyse. Nouvel essai `tests/sortes` |
| 3.25 | 2026-11-12 | § 22.28 : l'écran d'un objet. `L'écran du salarié, pour un salarié, montre :` ; les zones qui portent le nom d'un champ s'y lient (`, non liée` pour s'en abstenir) ; `le salarié de l'écran` ; `Ouvrir l'écran du salarié pour s.` charge les zones avant `Quand on ouvre` ; `Enregistrer le salarié de l'écran.` crée et conserve un nouveau, ou écrit un ancien, dans la transaction de l'événement ; le bouton `, qui enregistre et ferme l'écran`. Sans instruction nouvelle ni format changé. Forme compacte : `_pour _un salarié`, `_non_lié`, `_enregistre_ferme`, `_ouvrir x _pour s`, `_enregistrer _écran.salarié`. Essais : `tests/ecran-objet` (neuf parcours en scénarios, forme canonique, aller-retour compact), quatorze refus dans `test_machine`, un écran servi au navigateur dans `test_serveur` |
| 3.26 | 2026-11-12 | § 16.4 : deux champs du même objet se comparent dans une condition `dont` (`dont le payé < le montant`, `dont le montant > le plafond de la catégorie`), de même type, un nombre entier face à un nombre, colonne contre colonne dans la base ; « dont le solde = le nom » est refusé pour ses types (avant : pour ses deux champs). Recherche `(op [champ] [champ2])` (vm 2.12) |
| 3.27 | 2026-11-12 | § 16.4 : `S'il existe un barème conservé dont …`, `S'il n'existe aucune facture conservée dont …`, `Sinon s'il …` : la base s'arrête au premier objet (recherche de mode `g`, vm 2.13). Forme compacte `_existe _un …`, `_aucun …` |
| 3.28 | 2026-11-12 | § 16.21 : les adjectifs définis, `Une facture est impayée si …` ; employés dans les recherches (`les factures conservées impayées dont …`) et sur un objet (`Si f est impayée`), les deux par la base et la même définition. Recherche `(S?k)` : l'objet lui-même (vm 2.14). Forme compacte `_adjectif`, `_est`, `_n_est_pas` |
| 3.29 | 2026-11-12 | § 22.28 : le titre calculé d'un écran se lit après la naissance de sa classe, et peut lire l'objet de l'écran (`("Barème " suivi de l'année du barème de l'écran)`) ; trouvé en convertissant Praxis |
| 3.30 | 2026-11-12 | § 22.28 : `Ouvrir l'écran de l'acte pour un nouvel acte :` et son bloc : un nouvel objet reçoit, à l'ouverture, ce que l'écran ne montre pas (le soin d'où l'on vient) ; modèle caché de l'écran, conservé par `Enregistrer`. Forme compacte `_pour _nouveau acte _avec` |
| 3.31 | 2026-11-12 | § 13.3 : une zone d'écran ne masque plus un calcul du même nom. « Un champ suivi de « de » l'emporte » valait aussi pour les zones : dans Praxis, la zone « période » de l'écran des prévues faisait lire `la période de l'année des comptes` comme un champ d'un nombre, au lieu du calcul `La période d'une année` ; dix ouvertures d'écran (Frais, Factures, Quittances…) échouaient à l'exécution (« « période » : la valeur n'est pas un objet »). Le calcul l'emporte désormais sur un champ qui n'existe que dans des écrans ; devant « l'écran » (`la période de l'écran`), la zone reste lue. Trouvé par les scénarios de la conversion de Praxis |
| 3.32 | 2026-11-12 | § 22.28 : un document se déclare `pour une feuille` et s'ouvre `pour` un objet (`Ouvrir le document de feuille pour la feuille de l'écran.`), comme un écran ; le dernier usage des variables « … ouvert » de Praxis qu'un écran ne couvrait pas. Forme compacte `_ouvrir _document … _pour …` |
| 3.33 | 2026-11-12 | § 16.2 : les types déduits (variables par leur création ou leur nom d'entité, champs, zones d'écran, recherches) et deux avertissements qui ne refusent rien : le champ d'une valeur, un champ hors de la famille de l'entité. Montrés par `grym`, l'aide à la saisie et l'atelier. Aucun sur les vrais programmes du dépôt ; `tests/avertissements-types` |
| 3.34 | 2026-11-12 | § 16.2 : le type rendu par un calcul ; un paramètre nommé comme un type de base ; la première valeur typée d'une variable créée absente ; les opérations. Avertissement : une comparaison toujours impossible (deux familles de types, ou un ordre entre textes, vrais ou faux, objets). Aucun sur les vrais programmes |
| 3.35 | 2026-11-15 | § 16.2 : jusqu'à trois lectures ; le type d'un paramètre par ses appels, d'une variable globale par toutes ses valeurs ; un paramètre annoté ; ce que rend une action ; chaque `Rendre` typé à sa lecture ; les champs intégrés ; le champ d'une condition `dont`, dont la comparaison garde sa propre vérification. Même programme, aucun avertissement sur les vrais programmes |
| 3.36 | 2026-11-15 | § 16.2 : avertissement, un champ intégré lu sur une valeur qui ne l'a pas (la longueur d'un nombre, l'année d'un texte, le mois d'un fichier…) |
| 3.37 | 2026-11-15 | § 16.2 : avertissement, une valeur au type déduit rangée dans un champ qui la refuserait toujours |
| 3.38 | 2026-11-15 | § 16.2 : correctif, un paramètre nommé comme une entité que ses appels contredisent n'en prend plus le type ; `(absent)` entre parenthèses ne dit rien du type |
| 3.39 | 2026-11-17 | § 15.8 : `les segments de x`, la transcription d'un son en segments horodatés, chacun dans sa langue ; le son coupé aux pauses avant Whisper. Fonction `transcrire_segments` de l'interface ; instruction `LIGNES` d'opérande 1 |
| 3.40 | 2026-11-17 | § 15.8 : `les voix de x`, `les 3 voix de x` : qui parle quand dans un son, par sherpa-onnx chargé à l'exécution (`src/atelier/voix.cpp`) ; fonction `separer_voix` de l'interface ; instruction `LIGNES` d'opérandes 2 et 3. CMake télécharge la bibliothèque et les modèles (construction/voix), embarqués par paquet-mac, paquet-linux et la fabrication |
| 3.41 | 2026-11-17 | § 15.8 : `Écouter x.`, `Écouter x, de d à f.`, `Arrêter l'écoute.` : jouer un son, ou un passage, sans attendre ; fonction `jouer` de l'interface ; instruction `ECOUTER` ; le lecteur de l'atelier (`jouer_extrait`, son.cpp) |
| 3.42 | 2026-11-18 | § 15.8 : `Amorcer la transcription avec t, en toute langue parmi « fr, tr ».` : les langues attendues ; un morceau reconnu hors d'elles est repris dans la plus probable. Instruction `AMORCER_LANGUES` d'opérande 1 ; l'amorce porte les codes entre U+001D et U+001E |
| 3.43 | 2026-11-18 | § 15.8 : `x en MP3`, un son allégé pour la parole (MP3 mono, 16 kHz, 64 kbit/s) ; conversion 15 ; fonction `compresser` de l'interface ; l'encodeur Shine embarqué (`vendor/shine`), pour l'atelier |
| 3.44 | 2026-11-28 | Deux défauts d'analyse et deux messages, trouvés par une campagne d'essais du cœur. § 3.7 : un nombre négatif s'écrit directement en argument de `la racine carrée de`, `le plus grand de`, `le plus petit de` (avant : « « − » inattendu »). § 4 : dans `Afficher`, un texte entre guillemets suivi d'une comparaison en est le membre gauche (avant : « « = » inattendu »). § 5.1 : `b = vrai` est refusé avec la tournure juste, `est vrai`. § 7 : le message de l'exposant non entier ne cite plus la v0.1. Aucun programme accepté jusque-là ne change de sens ; arbre, bytecode et forme compacte inchangés |
| 3.45 | 2026-11-28 | § 4.2 : un nombre ou une année qui ne tient pas dans la largeur de `sur` s'écrit en croisillons (`###`) au lieu d'être coupé (`12'` pour 12345 sur 3) ; un texte reste coupé. Décision de Flaggstaff, le 28 novembre 2026 |
| 3.46 | 2026-11-28 | § 3.7 : l'argument de `la racine carrée de`, `le plus grand de`, `le plus petit de` se lit comme celui d'un calcul déclaré : la puissance et la conversion en font partie. `la racine carrée de x ^ 2` change de lecture, de (√x)² à √(x²). Décision de Flaggstaff, le 28 novembre 2026 |
| 3.47 | 2026-11-28 | § 9.1 : entre parenthèses, `et de` continue les arguments d'un calcul : `(la moyenne de 4 et de 6) + 2` n'est plus pris pour une condition (défaut trouvé en éprouvant la 3.46) |
| 3.48 | 2026-11-28 | § 13.10 : les tranches d'une liste, `les 3 premiers éléments des …`, `les 2 derniers éléments des …`, `les éléments 2 à 4 des …` ; `RANG` 3, 4, 5 ; forme compacte `_premiers`, `_derniers`, `_éléments`. Insérer ou retirer à un rang reste reporté |
| 3.49 | 2026-11-28 | § 4.5 : dans `contient`, `commence par`, `finit par`, et dans `dont`, les ligatures `œ`, `æ`, `ß` comptent pour leurs deux lettres ; tri et égalité inchangés. § 11.3 : `grym verifier` |
| 3.50 | 2026-11-28 | § 23 : les échéances, première étape : `Chaque jour à 7:00 :`, `Chaque jour ouvrable à …`, `Chaque lundi à …`, `Chaque heure :`, `Toutes les 2 heures :`, `Toutes les 15 minutes :`, `Le 1er de chaque mois à 6:00 :`, suivies d'un bloc qui voit les déclarations et la base, pas les variables du programme ; `la date prévue`, `l'heure prévue` ; leurs refus ; forme compacte `_chaque_jour`, `_chaque_jour_ouvrable`, `_chaque_semaine`, `_chaque_heure`, `_toutes_les … _minutes`, `_chaque_mois`, `_date_prévue`, `_heure_prévue` ; instruction `PREVUE`. Le bloc se compile en action jamais appelée : rien ne se joue encore. Aucun mot réservé ; aucun programme accepté jusque-là ne change de sens |
| 3.51 | 2026-11-28 | § 23.5 : le calendrier des échéances, sans rien jouer : dernière occurrence due et prochaine pour chaque sorte, jours ouvrables du lundi au vendredi, intervalles partis de minuit, le 29, le 30 et le 31 ramenés au dernier jour d'un mois plus court (§ 14.2) ; heure locale : une heure absente se joue à la première minute qui existe, une heure double au premier passage, une fois. § 11.3 : `grym echeances fichier.grym`, qui les liste sans exécuter le programme ; `GRYM_HORLOGE` pour les essais. Aucun programme ne change de sens |
| 3.52 | 2026-11-28 | § 23.6 : une occurrence jouée, une fois : la marque « faite » dans la transaction de l'occurrence (`grym_echeance`), le rattrapage d'une seule occurrence, la naissance sans passé, l'échec annulé puis écrit par une seconde transaction (`grym_echec`), l'occurrence consommée, les échecs montrés une fois par `grym lancer` ; ni écran ni question dans une échéance. § 9.7 : `On est le … à …` fixe aussi l'heure ; `On attend jusqu'au … à …`, `On rallume l'ordinateur le … à …`, `On voit l'échec « … »`. Rien ne se joue seul ; aucun programme accepté ne change de sens ; `BASE_FORMAT` inchangé |
| 3.53 | 2026-11-28 | § 23.7 : le veilleur, `grym veiller` (`--base`, `--ecriture`, `--trousseau`, `--un-tour`, `--plist`, `--systemd`, `--tache`) : chaque occurrence jouée à son heure, une ligne datée au journal, le sommeil jusqu'à la prochaine (30 s au plus), le rattrapage au premier tour, la relecture du programme changé (l'ancienne version gardée s'il ne se compile plus), la base occupée réessayée et dite une fois, l'arrêt propre sur SIGINT et SIGTERM ; les échéances qui envoient ou transcrivent laissées à l'application, sans être consommées ; un seul veilleur par base sur une machine ; `grym servir` et l'aiguilleur le lancent et l'arrêtent. § 16.6 : un geste qui trouve la base tenue par une échéance attend sa fin, 30 s au plus, puis le dit. § 23.5 : `GRYM_HORLOGE` avec les secondes. § 11.3 : `grym veiller` ; `grym echeances` dit ce qui attend l'application. Correction de la 3.52 : une échéance d'un programme dont « La base est chiffrée. » ouvrait sa base comme une base en clair (refusée si elle était chiffrée, née en clair sinon) ; elle l'ouvre maintenant chiffrée |
| 3.54 | 2026-11-28 | § 23.8 : le dossier surveillé, `Quand un fichier arrive dans « dossier » :` (forme compacte `_quand_arrive « … »`) ; `le fichier arrivé` (`_fichier_arrivé`), seulement dans ce bloc ; ce qui identifie un fichier (nom, taille, date de modification à la seconde, en UTC) ; la stabilité (5 s sans bouger, un regard toutes les 5 s au plus : 5 à 10 s entre le dépôt et le traitement, 7 à 8 s mesurées) ; les fichiers cachés, temporaires, liens et sous-dossiers ignorés ; la naissance (les fichiers déjà présents notés connus, sans être traités) ; une arrivée jouée comme une occurrence, la marque dans sa transaction (`grym_arrivee`), l'échec écrit et le fichier consommé ; un bloc qui transcrit ou envoie laissé à l'application, sans noter le fichier ; un dossier absent dit une fois. GrymoiR ne déplace, ne renomme, n'efface aucun fichier et n'écrit rien dans le dossier surveillé. § 9.7 : `On dépose le fichier « … » dans « … ».` (`_on_dépose`). § 11.3 : `grym echeances` liste les dossiers surveillés. Instruction `ARRIVE`. `BASE_FORMAT` inchangé ; aucun programme accepté ne change de sens. Correction de la 3.52 : une action déclarée `Pour on attend :` ou `Pour on rallume :` ne s'appelait plus (`On attend.` était pris pour un geste et refusé hors d'un scénario) ; son appel l'emporte de nouveau, de même pour `on dépose` |
| 3.55 | 2026-11-28 | § 24 : le site, première étape. `Le site montre l'écran des œuvres.` (`_site_montre des_œuvres`), déclaration du premier niveau, une seule, que rien n'exécute ni ne compile (bytecode identique) ; refus à l'analyse (écran inconnu, document, deux phrases, hors du premier niveau, fichier utilisé), aide à la saisie. `grym verifier` signale en avertissements, jamais en erreurs, ce qu'une page fixe ne montrerait pas dans les écrans atteints depuis l'accueil (zones de saisie, événements qui écrivent ou impriment, lectures de variables, de l'utilisateur connecté, de l'écran ou d'une ligne choisie, écoutes, minuterie, agenda, écran d'objet, lien vers un écran refusé) : `src/site.c`. RIEN ne se publie encore : ni page, ni fichier, ni commande `grym publier`, ni service public ; Q2 du plan reste ouverte. `site` n'est pas un mot réservé ; aucun programme accepté ne change de sens. `BASE_FORMAT` inchangé |
| 3.56 | 2026-11-28 | § 24.4 : le site, deuxième étape, la photographie d'un écran. La vraie machine, sur la base ouverte en lecture seule (rien ne s'écrit ni ne naît à côté ; base absente, pas à jour, à restaurer, chiffrée sans son mot de passe : refusée, intacte) ; seules les lectures qu'un écran demande s'exécutent : ni phrase de premier niveau, ni `Quand on ouvre`, ni `Quand on ferme`, ni événement ; le hasard, `maintenant`, une question, un envoi, un courriel, une commande, une fonction C, un port, un fichier écrit, toute écriture dans la base échouent à leur ligne ; `aujourd'hui` se lit. La page fixe, rendue comme celle de `grym servir` sans rien qui poste, ses liens donnés par l'appelant ; `grym servir` inchangé octet pour octet. § 24.3 : `grym verifier` dit aussi l'heure, le hasard, une question, un envoi, une commande, une fonction C, un port. Rien ne se publie encore : ni commande, ni fichier |
| 3.57 | 2026-11-29 | § 24.5 à 24.8 : le site, troisième étape, `grym publier fichier.grym [--base f.grymd] [--dossier d]`. `Le site ne montre pas le courriel du membre.` (`_site_cache membre.courriel`) et `Le site montre le courriel du membre.` (`_site_publie membre.courriel`), sans effet à l'exécution ; un courriel, un téléphone, un fichier, une image ou un son sans sa phrase refuse la publication, un mot de passe ou un secret n'est jamais publié. Le parcours de proche en proche (boutons `Ouvrir l'écran X.`, lignes qui ouvrent la fiche), au plus 10'000 pages ; la page d'un objet, sa fiche sans tableaux ni boutons, ses champs cachés omis partout ; les adresses stables et relatives (`index.html`, `ecran/<nom>.html`, `<entité>/<identifiant>.html`, la règle des noms en ASCII), deux adresses pareilles refusées ; tout refus avant d'écrire, un dossier neuf ou vide, l'écriture dans un provisoire renommé à la fin ; deux publications identiques octet pour octet. Pas encore : images et fichiers copiés, « Publié le », republier. Correctif : une entité dont le texte s'arrête sur son dernier champ, sans point final, faisait lire l'analyseur après la fin de ses jetons (arrêt brutal de `grym`, défaut du 21 septembre 2026) ; elle reçoit son message d'erreur. |
| 3.58 | 2026-11-29 | § 24.9 : le site, quatrième étape. Les fichiers que les pages montrent (champs `(image)`, `(son)`, `(fichier)` d'une fiche, `l'image « … »` d'un écran, image calculée, tuile, logo, signature, police du thème) copiés une fois chacun sous `fichiers/<empreinte SHA-256>.<extension>`, l'extension tirée du format reconnu, ou, pour un autre fichier, de son nom s'il est celui d'un document courant, sinon aucune ; un fichier qui n'est ni image ni son devient un lien qui le télécharge sous son nom ; liens relatifs, aucune adresse du serveur dans le site. `style.css` avec la police du thème copiée ; la feuille d'un écran en position libre à côté de sa page (`index.css`, `ecran/<nom>.css`). « Publié le jj.mm.aaaa » en pied, seulement sur une page qui a lu le jour. Le site entier se fait en mémoire avant que le dossier ne naisse. `grym servir` inchangé octet pour octet. Correctif : une image calculée tirée d'un objet relu de la base restait vide (octets non lus), aussi dans `grym servir` et l'atelier. Pas encore : republier, polices embarquées. Une image SVG n'est jamais un fichier du site : elle est mise dans la page (`data:`), où elle ne joue aucun script. |
| 3.59 | 2026-11-29 | § 24.10 : le site, cinquième étape, republier. Un dossier qui porte la marque `.grym-site` (un vrai fichier, au contenu exact, le même depuis la 3.57) est republié : le site entier refait dans `<dossier>.provisoire`, puis l'ancien renommé en `<dossier>.ancien`, le provisoire renommé à sa place, l'ancien supprimé ; une étape qui échoue défait les précédentes, l'ancien site intact ; si seule la suppression échoue, le nouveau site est en place, un avertissement dit quoi effacer, code de sortie 2. Suppression sûre (`grym_supprimer_arbre`, POSIX et Windows) : un lien jamais suivi, jamais hors du dossier, la marque supprimée en dernier. Un dossier non vide sans marque : refus, nouveau message. Les restes d'un arrêt brutal : marqués, nettoyés avant de commencer (un ancien site sans dossier reprend sa place d'abord) ; sans marque, refus qui les nomme. Message « … est republié dans … : N pages, à la place du site précédent. ». Republier sans changement donne les mêmes octets ; les dates des fichiers changent toutes : un envoi vers un hébergeur compare les octets (`rsync --checksum`). `GRYM_PUBLIER_ECHEC`, pour les essais. Aucune page, aucune adresse, aucun format ne change ; `grym servir` inchangé. |
| 3.60 | 2026-11-29 | § 24.11 : le site, sixième étape, le service derrière un frontal, préparé sans ouvrir de port. `grym servir app.grym --public nom.exemple.ch [--frontal 127.0.0.1] [--cookie-secure]` : l'aiguilleur écoute en clair sur 127.0.0.1, n'accepte que le nom public, donne sa place au visiteur sans jeton d'adresse (la session naît à la requête suivante), lit l'adresse du visiteur dans le dernier `X-Forwarded-For` quand la requête vient du frontal déclaré seulement (IPv6 par réseau de 64 bits), pose le cookie `Secure` et l'origine `https://` à la demande. Refus de démarrer sans `Les utilisateurs se connectent.` ou sans aucun utilisateur conservé (la base lue sans rien écrire) ; dans une session publique, jamais de premier compte. Frein nouveau : dix essais de connexion refusés par adresse en dix minutes arrêtent ses visiteurs non connectés ; table des freins de 1024 adresses. Toutes les places prises : une page « Le site est plein » (503). Sans `--public`, rien ne change. Charte inchangée : rien n'est exposé. |
| 3.61 | 2026-11-29 | § 24.12 : le site, septième étape, sans code. Décision (plan du web public, Q3 : C ; charte 1.73, art. 11) : ce qu'internet voit est le site publié, l'application ne se montre pas à internet, aucun visiteur sans compte, aucune phrase nouvelle. Le WAL, mesuré par `outils/mesure-sessions` (huit visiteurs qui écrivent à la fois : aucune réponse en échec sans lui, attentes rares divisées par deux avec lui), n'est pas posé ; le plafond de 32 sessions est gardé (17 Mo par session de Praxis sur une base vide). Guide : `docs/deploiement-public.md`. Aucun comportement ne change. |
| 3.62 | 2026-11-29 | § 25 : recevoir du monde, première étape. Décision : aucune porte web (plan, Q3 : a) ; ce qui se reçoit vient d'une lecture du programme. § 25.1 : `le champ « … » de x` et ses listes lisent un calendrier iCalendar (RFC 5545) comme un XML : premier composant pour document, composant répété en liste, propriété en champ sous son nom en majuscules, paramètre en `PROPRIÉTÉ@PARAMÈTRE`, lignes dépliées, texte décodé ; une propriété à `TZID` garde son fuseau devant sa valeur. `en date locale` et `en heure locale` lisent `20261128T130000Z`, `20261128T130000`, `TZID=fuseau:…` (le fuseau de l'ordinateur seulement, un autre est refusé) et un jour entier (`20261224`, sans heure). Sous Windows, une valeur à `TZID` est refusée. Correctif : la forme compacte relit un adjectif après une conversion (`x _en_nombre _absent`). Rien de ce qui tournait ne change. |
| 3.63 | 2026-11-29 | § 25.2 : recevoir du monde, deuxième étape, écrire un calendrier. `Le calendrier des séances, « Praxis », montre :` se déclare comme un XML (paramètres compris) ; `l'événement :` et ses lignes `l'identifiant` (un objet conservé ou un texte, obligatoire), `le début : d à h` (l'heure de l'ordinateur, écrite en temps universel ; sans heure, un jour entier), `la durée` en minutes ou `la fin` (pour des jours entiers, le dernier jour compris), `le titre`, `le lieu`, `la description` ; `le calendrier des séances` rend le fichier `Praxis.ics` (RFC 5545 : CRLF, lignes pliées à 75 octets, texte échappé, `DTSTAMP` ajouté). Formes compactes `_calendrier`, `_événement`, `_identifiant`, `_début … _à …`, `_durée`, `_fin_à`, `_titre`, `_lieu`, `_description`. Aucune instruction nouvelle : celles du XML, la racine marquée. `le calendrier de x` garde son sens tant qu'aucun calendrier de ce nom n'est déclaré. |
| 3.64 | 2026-11-30 | § 23.9 : le programme qui vit seul, dernière étape. `grym-atelier veiller` joue les échéances que `grym veiller` laisse à l'application (envoyer, courriel, transcrire) ; l'application fabriquée le lance à son ouverture et l'arrête à sa fermeture ; l'atelier ne le lance pas. Les échecs d'échéances se montrent dans le navigateur (première page) et dans l'atelier (une fenêtre), une fois. Une échéance qui échoue après un envoi garde ce qu'elle avait écrit avant lui (§ 22.18) : son échec s'écrit désormais, et son texte le dit, au lieu de « Rien n'a été écrit ». Correctifs : l'état d'une analyse est à chaque fil (l'atelier pouvait planter quand l'éditeur et une exécution analysaient en même temps) ; les moments du calendrier écrit dans un tampon de 64 octets. |
| 3.65 | 2026-12-01 | § 25.3 : recevoir du monde, troisième étape, relever un courriel. `Quand un courriel arrive dans la messagerie du cabinet conservé :` (forme compacte `_quand_courriel (…)`), une échéance de la sorte 9 ; la messagerie, l'objet du § 22.27, relue à chaque relève, avec un champ facultatif `serveur de réception` ; `le courriel reçu` par ses parties : `l'expéditeur annoncé`, `l'objet`, `le texte`, `la date`, `l'heure`, `l'identifiant`, `les pièces jointes` (`(_courriel_reçu).objet`), et `le nombre de pièces jointes du courriel reçu`. Le veilleur de l'application relève toutes les 5 minutes, en IMAP sur TLS, la boîte de réception ouverte en lecture seule : rien n'y est marqué, déplacé ni effacé. La naissance note connus les courriels présents ; un courriel traité une fois ; un échec noté, pas repris ; une boîte refaite (UIDVALIDITY) naît de nouveau. `grym veiller` laisse la relève à l'application, `grym echeances` la liste. Table `grym_courriel` ; instructions `COURRIEL_REÇU` et `MESSAGERIE` ; `BASE_FORMAT` inchangé ; aucun programme accepté ne change de sens. Correctif du § 22.27 : l'envoi depuis une messagerie tout juste retrouvée dans la base la disait vide |
| 3.66 | 2026-12-01 | § 22.29 : le téléphone, voie A du plan, sans phrase nouvelle. Sous 600 pixels, une liste devient des fiches (« Colonne : valeur ») ; au doigt, des cibles de 44 pixels ; derrière l'aiguilleur, un manifeste (`/manifeste`, départ à l'adresse à jeton, logo pour icône) pour l'écran d'accueil d'un téléphone. Correctif : l'agenda (2.74) et `large de N caractères` (2.34) écrivaient des styles que la politique des pages faisait ignorer ; vu dans Chrome, l'agenda tombait en une colonne. Des classes de la feuille de style les remplacent ; aucune page n'écrit plus de style. Aucun programme ne change de sens ; aucune instruction, aucune base |
| 3.67 | 2026-12-01 | § 22.30 : annuler un geste, premier pas du chantier 9 (`conceptions/9-hyperclap.md`). `L'écran du montage permet d'annuler.` (`_annulable du_montage`), déclaration du premier niveau : chaque événement validé de l'écran devient un geste qu'on défait et qu'on refait, toutes ses écritures dans la base et rien d'autre ; un geste qui a écrit un fichier, envoyé, lancé une commande ou restauré ne s'annule pas et arrête la remontée ; la pile (100 gestes) vit le temps de l'écran ; un autre poste qui a changé ce que le geste avait écrit empêche de le défaire. Ctrl+Z et « Refaire » dans l'atelier et les applications, deux boutons dans le navigateur. § 9.7 : `On annule dans l'écran X.`, `On refait dans l'écran X.` (`_on_annule`, `_on_refait`). SQLite compilé avec son extension « session ». Correctif, trouvé par les essais par mutation : une action de plusieurs écrans (`, dans l'écran a ou l'écran b`) refusée après ses écrans laissait une fuite de mémoire dans l'analyse ; aucun effet sur un programme juste. Sans la phrase, rien ne change |
| 3.68 | 2026-12-01 | § 15.11 : le type `(vidéo)`, deuxième pas du chantier 9. Un champ ou une zone garde le chemin d'une vidéo, le fichier restant sur le disque (aucune limite de taille ; la sauvegarde ne le contient pas). MP4, MOV, MKV et WebM, reconnus à leur contenu ; un fichier présent qui n'en est pas une est refusé, un fichier absent se garde. Ses parties, lues dans l'en-tête : `durée` (en images), `largeur`, `hauteur`, `cadence` (« 30000/1001 »), `taille`, `format`, `nom de fichier` ; absentes si le fichier n'est pas là. Pour le reste, un texte. Aucune instruction nouvelle, aucun format nouveau ; aucun programme accepté ne change de sens |
| 3.69 | 2026-12-01 | § 22.31 : la ligne de temps, côté cœur (chantier 9). `, en ligne de temps` après les colonnes d'une liste (`_ligne_de_temps`) : la piste, le début et la durée, des nombres entiers d'images. `Quand on déplace un plan dans l'écran X :` y donne `la piste d'arrivée` et `le début d'arrivée` ; nouveau `Quand on retaille un plan dans l'écran X :`, `le début d'arrivée` et `la durée d'arrivée` (`_quand _retaille`). § 9.7 : `On déplace X à l'image D de la piste P dans l'écran E.`, `On retaille X à l'image D pour N images dans l'écran E.` (`_on_place`, `_on_retaille`). L'élément dessiné reste à faire : partout, une ligne de temps se montre en liste. Correctif : au retour de la forme compacte, `la date d'arrivée` et `l'heure d'arrivée` de l'agenda (2.74) perdaient leur article. Autre correctif (§ 23, le veilleur) : le retard d'une occurrence se mesurait à la fin de son exécution, si bien qu'une échéance de plus de quelques secondes, jouée à l'heure, était dite « rattrapée » au journal ; il se mesure à son départ. Aucune instruction nouvelle ; aucun programme accepté ne change de sens |
| 3.70 | 2026-12-02 | § 13.11 bis : `x en table`, `x en liste`, un JSON lu en valeurs du langage (conversions 16 et 17 de `CONVERTIR`), en profondeur : les clés d'un objet se lisent sans les connaître, et une table lue se réécrit telle quelle par `le JSON de`. `null` n'entre pas dans une table, est refusé dans une liste ; une clé répétée garde sa dernière valeur ; le XML est refusé. Forme compacte `_en_table`, `_en_liste`. Correctif : la forme littéraire écrit une conversion entre parenthèses après `de` (`le JSON de (t en table)`) ; sans elles, la conversion s'appliquait au tout au retour de la forme compacte. Aucun programme accepté ne change de sens |
| 3.71 | 2026-12-02 | § 15.7 : le son d'une vidéo. Le sélecteur d'une zone `(son)` de l'atelier et des applications propose MP4, MOV et M4V ; la piste son (AAC, passée en ADTS, ou MP3) est tirée du fichier sur le disque au moment du choix, puis allégée en MP3 ; la vidéo n'entre pas dans la base ; une vidéo illisible donne un message, la zone ne change pas (`src/atelier/video_son.cpp`). Un MP4 à images arrivé autrement dans un son passe au décodeur par sa piste son seule : correctif de l'erreur de segmentation du moteur GStreamer de Qt 6.4.2 (Linux), qui le prenait pour un M4A. Un décodeur muet trente secondes échoue. Un AAC en ADTS reçoit l'extension « aac », plus « mp3 », pour le décodeur. Le bouton du micro s'appelle « ● Dicter » (le texte disait « ● Enregistrer »). Écrit pour Calepin. Aucune instruction nouvelle ; aucun programme accepté ne change de sens |
| 3.72 | 2026-12-02 | § 13.10 : une liste rendue par une action, puis rangée par `deviennent` ou `valent` sans `en liste`, compte pour un seul élément ; l'analyse en avertit, avec le remède (`la récolte en liste`). Un avertissement, aucun refus, aucun changement de sens. Trouvé en écrivant Calepin 0.3. Essais : `tests/avertissements-listes` |
| 3.73 | 2026-12-03 | § 22.22 : `Copier t dans le presse-papiers.`, dans l'atelier et les applications fabriquées ; échoue en console, dans le navigateur, dans une échéance, sur un texte absent ; la phrase finit par « dans le presse-papiers », une action à soi nommée « Copier … » reste un appel. Forme compacte `_copier t`. Instruction `COPIER` (156) ; `src/interface.h` : `copier`. Demandé pour Calepin (« copier, et exporter », 2 décembre 2026). Aucun programme accepté ne change de sens. Essais : `tests/test_machine.c`, `test_imprimeur.c`, `test_compact.c`, `tests/test_atelier.cpp` |
| 3.75 | 2026-12-04 | § 9.7 : `le presse-papiers`, dans un scénario, le dernier texte copié (§ 22.22), ou absent ; refusé ailleurs. Forme compacte `_presse_papiers`. Instruction `PRESSE_PAPIERS` (157), machine virtuelle 2.27. Numéro pris selon la règle du 3 décembre (reste 0 : Calepin) ; l'en-tête garde le plus haut numéro publié |
| 3.78 | 2026-12-04 | § 15.6 bis : sous Windows, `~/Documents` (et ce qui suit) est le dossier Documents que Windows donne (`SHGetFolderPathW`, `CSIDL_PERSONAL`, chargée à la demande), déplacé ou non par OneDrive ; avant, `%USERPROFILE%\Documents`, un dossier que l'Explorateur ne montre pas sous ce nom quand OneDrive a déplacé Documents. Ailleurs, rien ne change. L'atelier choisit un dossier depuis le même endroit (atelier 1.33). Compilé pour Windows (MinGW, compilation croisée) ; pas éprouvé sur un Windows |
| 3.76 | 2026-12-03 | § 22.32 : l'aperçu (chantier 9, H5). `l'aperçu de la ligne de temps, avec …, à …` suit la liste en ligne de temps de son écran ; de deux à quatre champs nommés dans un ordre fixe (le fichier, l'entrée, la vitesse, la cadence) ; une zone en nombre entier pour la tête de lecture, qu'il mène et qui le mène. Refus : avant la ligne de temps, sans elle, deux aperçus, un champ de trop ou de moins, une tête absente ou qui n'est pas en nombre entier. Rendu par GES dans l'atelier et les applications fabriquées, s'ils sont construits avec ; le navigateur dit « dans l'atelier seulement ». Forme compacte `_aperçu … _avec … _à « … »`. Les numéros 3.74 et 3.75 appartiennent aux autres sessions (règle du reste par 3, 3 décembre 2026). Aucune instruction nouvelle ; aucun programme accepté ne change de sens. Essais : `tests/apercu`, `tests/test_serveur.c`, `tests/test_atelier.cpp` |
| 3.79 | 2026-12-03 | § 15.10 : dans l'atelier et l'application fabriquée, une commande part du dossier où le programme écrit ses fichiers, et un outil posé à côté de l'atelier (`grym-film`) se trouve avant le `PATH`. Aucune phrase nouvelle ; un programme qui comptait sur le dossier de travail de l'atelier lui-même (non documenté) change de comportement. Les numéros 3.77 et 3.78 appartiennent aux autres sessions. Essais : `tests/test_atelier.cpp` (le film, de bout en bout) |
| 3.82 | 2026-12-03 | § 22.32 : l'aperçu s'écrit avant ou après la ligne de temps de son écran ; écrit avant, il se montre au-dessus d'elle. Le refus « elle vient avant lui » disparaît ; sans ligne de temps : « il lui en faut une ». Aucun programme accepté ne change de sens. Les numéros 3.80 et 3.81 appartiennent aux autres sessions. Essais : `tests/apercu` |
| 3.85 | 2026-12-03 | § 22.5 : `Les écrans sont sombres.` (`_écrans_sombres`) : les écrans restent sombres quel que soit le système ; une fois, au premier niveau, avant le premier `Ouvrir`, avant ou après `Les écrans ont …` ; refusée avec un fond. Demandée pour le banc de montage (« je la veux », 3 décembre 2026). Les numéros 3.83 et 3.84 appartiennent aux autres sessions. Aucun programme accepté ne change de sens. Essais : `tests/ecrans-sombres`, `tests/test_machine.c`, `tests/test_serveur.c`, `tests/test_atelier.cpp` |
| 3.88 | 2026-12-03 | § 22.5 : avec `Les écrans sont sombres.`, une couleur libre ne se mesure plus sur le fond clair, que ces écrans ne montrent pas ; elle se lit sur le fond sombre, telle quelle ou éclaircie comme avant (décision du 3 décembre 2026, « mesurer sur le fond sombre »). Sans la phrase, la mesure sur le fond clair se fait une fois tout le programme lu, pour que la phrase puisse suivre la couleur ; l'erreur reste à la même place. Un programme refusé devient accepté (le jaune de Le Clap, `« #E5B12E »`) ; aucun programme accepté ne change de sens. Les numéros 3.86 et 3.87 appartiennent aux autres sessions. Essais : `tests/ecrans-sombres`, `tests/test_machine.c`, `tests/test_atelier.cpp` |
| 3.91 | 2026-12-03 | § 22.31 : `, les pistes nommées par le nom de la piste` après `en ligne de temps` (décision du 3 décembre 2026, « une clause sur la liste ») : un champ, écrit comme une colonne, nomme la piste de chaque objet ; la ligne de temps l'écrit en tête de la piste, une piste sans objet garde son numéro ; dernière colonne en console et dans le navigateur. Forme compacte `_pistes piste.nom`. Aucun programme accepté ne change de sens. Les numéros 3.89 et 3.90 appartiennent aux autres sessions. Essais : `tests/pistes-nommees`, `tests/test_serveur.c`, `tests/test_atelier.cpp` |
| 3.94 | 2026-12-03 | § 22.6 : `au clavier « Suppr »`, `« , »`, `« ; »`, `« . »` : une touche seule, sans Ctrl, tant qu'on n'écrit pas dans une zone (décision du 3 décembre 2026, « touche nommée = touche seule ») ; Suppr répond aussi au retour arrière ; la touche se reconnaît à ce qu'elle écrit. Une lettre ou un chiffre reste Ctrl+lettre. Un programme refusé devient accepté ; aucun programme accepté ne change de sens. Les numéros 3.92 et 3.93 appartiennent aux autres sessions. Essais : `tests/touches-seules`, `tests/test_analyseur.c`, `tests/test_atelier.cpp` |
| 3.97 | 2026-12-03 | § 22.31 : `, les couleurs selon la nature` après `en ligne de temps` et les pistes nommées : un champ à valeurs colorées (§ 16.15) donne sa couleur à chaque objet (3 décembre 2026 : « tout ce qui est dans Le Clap doit être dans L'HyperClap »). Sans valeur colorée, l'objet garde la couleur de sa piste. Forme compacte `_couleurs nature`. Aucun programme accepté ne change de sens. Les numéros 3.95 et 3.96 appartiennent aux autres sessions. Essais : `tests/couleurs-ligne-de-temps`, `tests/test_serveur.c`, `tests/test_atelier.cpp` |
| 3.100 | 2026-12-04 | § 22.32 : `l'aperçu du film, d'après …, à la tête de lecture` (décision du 4 décembre 2026) : l'aperçu reçoit le montage entier, le texte d'un « .clap », et le rend par le moteur du film ; ce que le film rend se voit. Un texte calculé de plus sur l'élément de l'aperçu : aucune instruction nouvelle, le format des programmes compilés ne change pas. Aucun programme accepté ne change de sens. Les numéros 3.98 et 3.99 appartiennent aux autres sessions. Essais : `tests/apercu` (31), `tests/test_atelier.cpp` |
| 3.103 | 2026-12-04 | § 22 : `, à la touche « S »`, la lettre ou le chiffre pressé seul qui clique un bouton (décision du 4 décembre 2026) ; `au clavier` garde son sens, un bouton peut porter les deux. `projets/Montage` : S coupe, M coupe ou remet le son du plan, T écrit un titre, B pose un repère |
| 3.106 | 2026-12-04 | § 22.31 : `, la coupe par « Couper »` après `en ligne de temps` : l'onglet de la tête de lecture clique ce bouton de l'écran (décision du 4 décembre 2026). `projets/Montage` : le bouton, la touche S et l'onglet coupent le plan choisi s'il passe sous la tête, sinon le plan de V1 qui y passe (action « Trancher ») |
| 3.109 | 2026-12-04 | § 22.31 : `, en ligne de temps sur les pistes conservées dont …, par rang` : la liste de toutes les pistes, que la ligne de temps dessine même vides (décision du 4 décembre 2026). `projets/Montage` : les cinq pistes du montage sont toujours là ; importer autre chose qu'un « .clap » dit où vont les vidéos ; un dépôt de fichiers à l'accueil et sur le banc monte des vidéos en un clic |
| 3.112 | 2026-12-05 | § 22 : `un bouton « … », qui choisit des fichiers pour le dépôt de fichiers` : le sélecteur de fichiers du système remplit une zone de texte sur plusieurs lignes, puis l'événement du bouton se joue. `projets/Montage` : « Importer des vidéos » à l'accueil, sur le banc et dans la médiathèque |
| 3.115 | 2026-12-05 | Cinq ajouts décidés le 5 décembre 2026 pour la voix off de L'HyperClap. § 15.2 : `Enregistrer … dans …, sur-le-champ.` (`_sur_le_champ`), le fichier écrit à la phrase ; `le fichier « x » existe`, `n'existe pas` (`_existe`). § 15.7 : `la durée du mémo`, la durée d'un son en millisecondes. § 9.7 : `On choisit le fichier « x » dans la zone de l'écran …` remplit une zone de fichier. § 22.32 : `l'aperçu …, à la tête de lecture, qui enregistre la voix dans la prise de voix` (`_voix « … »`). Essai : `tests/voix-langage` (27). Connu, plus ancien : `la taille du fichier « x »` revient de la forme compacte en `la taille de (le fichier « x »)`. |
| 3.118 | 2026-12-05 | § 22.5 : `Les boutons se déplacent.` (`_boutons_mobiles`), décision du 5 décembre 2026 : la personne range les boutons à sa main, par le mode « Arranger » de l'atelier et des applications, et revient à la version d'origine. Un programme le permet en le disant ; l'ordre et le groupe changent, pas la position au pixel. Essai : `tests/boutons-mobiles` (10). |
| 3.121 | 2026-12-06 | Aucune phrase nouvelle. § 15 : `la taille du fichier « x »` et les autres parties d'un fichier nommé reviennent de la forme compacte telles qu'elles y sont entrées (`(_fichier « x »).taille` rendait `la taille de (le fichier « x »)`, juste mais hors de la forme canonique) : l'imprimeur ôte les parenthèses compactes autour d'un fichier nommé, comme autour d'un objet cherché (`preposition`, `src/imprimeur.c`). § 22.5 : le mode « Arranger » s'annonce par un bouton sur la ligne du titre, se referme par Échap, et ni le raccourci ni la touche d'un bouton n'y jouent (atelier 1.115). Essais : `tests/test_compact.c` (trois allers-retours). |
| 3.124 | 2026-12-06 | § 22.31 : les poignées de fondu d'une ligne de temps (décision du 6 décembre 2026). La clause `, les fondus par l'ouverture au noir et la fermeture au noir, ou par le fondu entrant et le fondu sortant` (`_fondus … ; … _ou … ; …`), après les couleurs et avant la coupe : deux champs entiers par objet, des images, et une seconde paire pour l'objet qui n'a rien dans la première. L'événement `Quand on fond un plan dans l'écran du montage :` (`_quand _fond _un plan _dans du_montage`), avec `le fondu d'entrée d'arrivée de l'écran` et `le fondu de sortie d'arrivée de l'écran` ; le programme décide, et le geste se défait. § 9.7 : `On fond le plan de 30 images en entrée et de 0 en sortie dans l'écran du montage.` (`_on_fond plan ; 30 ; 0 _écran du_montage`). `projets/HyperClap` : la clause, l'événement et la règle « Fondre » (V1 et pistes d'images : le fondu au noir, que suit le son d'une vidéo ; pistes son : le fondu du son ; un titre refuse). Essais : `tests/fondus-ligne-de-temps` (32), `tests/test_analyseur.c` (25), `tests/test_imprimeur.c` (5), `tests/test_compact.c` (6), quatre scénarios de `projets/HyperClap/scenarios.grym`. |
| 3.128 | 2026-12-06 | § 26, nouveau : les langues de l'application (conception 7, étape 1). `L'application parle français et allemand.` (`_langues`), déjà analysée, émet désormais `LANGUES` ; `Passer l'application en allemand.` (`_passer_langue allemand`) ; `la langue de l'application` (`_langue_de_application`) ; la sorte d'échec `langue` (§ 18.2) ; `GRYM_LANGUE` et `grym servir --langue` ; les dates en toutes lettres, `vrai`/`faux`/`absent` affichés seuls et l'attribut `lang` des pages suivent la langue de session (`suivi de`, `{…}`, `vaut`, `devient` et les clés n'en dépendent pas). Le passage ne se défait pas sur un échec rattrapé. Sans la déclaration, rien ne change. Le refus d'une sorte inconnue (§ 18.2) nomme `langue` parmi les sortes. Les numéros 3.119 à 3.127 appartiennent aux autres sessions. Essais : `tests/langues`, `tests/test_machine.c`, `tests/test_analyseur.c`, `tests/test_compact.c`, `tests/test_imprimeur.c`, `tests/sortes` |
| 3.133 | 2026-12-06 | § 26.1, nouveau : le catalogue des traductions (conception 7, étape 2). `En allemand, « Facture » se dit « Rechnung ».` (`_en_allemand « Facture » « Rechnung »`) et `Les traductions se lisent dans « traductions.csv ».` (`_traductions « traductions.csv »`), lus à la compilation, le tableau du dossier du programme (marque d'ordre, CRLF, guillemets acceptés ; titres sans égard à la casse ; `Où`, les autres titres et les langues non déclarées ignorés ; clés en NFC ; le tableau reste dans le dossier du programme) ; une clé traduite deux fois dans une langue est refusée avec ses deux emplacements ; un caractère de commande ou un tableau qui n'est pas en UTF-8 aussi. Instruction `CATALOGUE` (docs/vm.md, 2.73), émise seulement s'il y a une traduction. La machine traduit les textes du développeur dans la langue de session : `Afficher`, `Refuser`, `Signaler` d'un texte entre guillemets ; titre, boutons, textes fixes, onglets, groupes, menus, indications, unités, confirmations des écrans et documents à leur ouverture ; morceaux entre guillemets des textes calculés (`TRADUIRE`). Un texte assemblé hors écran, une valeur rangée, `vaut`, `devient` et les clés ne se traduisent pas. Les gestes (scénario, `clic=`, Échap et `--clics` de l'atelier, rangement des boutons) visent un bouton par son nom français ; le rangement des boutons est gardé sous le titre français de l'écran. `grym textes` écrit le tableau à traduire sur la sortie standard (`Français;Allemand;Où`, lignes périmées en dernier) et `grym verifier` dit les textes sans traduction par langue, `--langues-completes` sortant 1 s'il en manque (§ 11.3, § 26.1). Les numéros 3.129 à 3.132 appartiennent aux autres sessions. Essais : `tests/langues-catalogue`, `tests/test_analyseur.c`, `tests/test_compact.c`, `tests/test_imprimeur.c`, `tests/test_machine.c`, `tests/test_serveur.c`, `tests/test_atelier.cpp`, `tests/langues-atelier` |
| 3.136 | 2026-12-06 | § 22.31 : `…, les plans dessinés d'après le chemin du média, l'entrée et la vitesse`, trois colonnes de fin après les fondus ; la ligne de temps dessine sur chaque objet les vignettes et la forme d'onde de son fichier, comme Le Clap (décision du 6 décembre 2026 : une seule clause, la ligne de temps choisit selon le fichier). Forme compacte : `_dessin média.chemin ; entrée ; vitesse`. Essais : `tests/test_analyseur.c` (14), `tests/test_imprimeur.c` (4), `tests/test_compact.c` (3), `tests/film-dessin` (40), `test_atelier` (`essai_du_dessin`, GRYM_ESSAI_SEUL=dessin). Le numéro 3.125 appartient aux autres sessions. |
| 3.138 | 2026-12-07 | § 26.2, nouveau : les libellés déduits et les mots de GrymoiR dans la langue de session (conception 7, étape 3). Le libellé d'une zone, les colonnes d'une liste, la fiche (lignes, titre, tableaux, « Nouvelle … », « Total », « … : aucun », « Modifier », « Fermer »), le formulaire d'une interface, « Document », « Affichage » et la colonne « Nombre » d'un graphique passent par le catalogue du développeur, puis par une table livrée (`src/libelles.c` : « Total », « Supprimer », « Fermer », « Modifier », « Document », « Affichage », « Nombre », `{1} : aucun`), puis restent en français ; les textes des éléments d'écran aussi (un écran généré montre « Löschen », « Schließen » sans catalogue, la fiche « Bearbeiten »). Un bouton, un aperçu ou une coupe se lie à sa zone par le libellé français : deux zones traduites par le même mot gardent chacune son lien. Le titre d'une fiche ouverte sans clé texte reste en français (« Pas encore », § 26). Clé : le libellé tel qu'il s'affiche, sigles compris ; la phrase entière pour un pluriel et un bouton de création. Les exports, la question de la console et les messages de la machine (libellé de zone compris) restent en français ; un geste vise le nom français. Les valeurs permises s'affichent traduites (cellules, étiquettes, menus, valeur d'une zone, fiche, formulaire, `Afficher` d'un champ montré seul) et reviennent en français avant toute écriture ; un tri garde l'ordre du français ; un geste d'essai choisit par le français ; `Refuser` et `Signaler` gardent le français ; instruction `TRADUIRE_VALEUR` (docs/vm.md 2.78) ; deux valeurs d'un champ qui s'afficheraient pareil, ou une traduction égale au français d'une autre valeur, sont refusées à la compilation. Sans la déclaration, rien ne change. `grym textes` liste aussi les libellés déduits (`libellé du champ « … »`), les titres de fiche affichée (`titre de fiche de « … »`), les phrases de la fiche (`titre de liste de « … »`, `bouton de création de « … »`) et les valeurs permises (`valeur permise de « … »`), après les textes écrits ; `grym verifier` les compte, sauf ce que la table livrée traduit là où la machine la consulte (`textes_traduit`) ; libellé, pluriel et bouton de création se calculent à un seul endroit (`libelle_capitale`, `libelle_pluriel`, `libelle_de_creation`, `src/libelles.c`) pour la machine et les outils. Les numéros 3.134, 3.135 et 3.137 appartiennent aux autres sessions. Essais : `tests/test_langues.c`, `tests/test_machine.c` (dont `essai_textes_visibles`), `tests/test_serveur.c`, `tests/langues-catalogue`, `tests/test_atelier.cpp` |
| 3.141 | 2026-12-06 | § 22.6 : `, en curseur` et `, par 0,05`, une zone de nombre bornée montrée en curseur (décision du 6 décembre 2026). § 22.32 : l'aperçu du film, seul, sur un écran « pour un … » sans ligne de temps. L'atelier : une saisie refusée à son changement arrête le clic qui la suivait. Les numéros 3.137 à 3.140 appartiennent aux autres sessions. |
| 3.143 | 2026-12-07 | § 26.3, nouveau : le choix de langue et la langue retenue (conception 7, étape 4, §§ 9.2 et 9.3). `un choix de langue` (`_choix_langue`), un élément d'écran qui propose les langues déclarées, chacune dans sa langue, rangé comme un bouton (aussi dans un menu, `visible si`, `actif si`) ; refus sans déclaration ou avec une seule langue. Le geste change la langue de session et redessine sur-le-champ tous les écrans ouverts, retraduits depuis leur français, saisies, ligne choisie et onglet gardés ; sans transaction, sans annulation, sans événement ; la langue en cours ne fait rien. La langue se range dans `grym_reglage` (clé `langue`), se relit au lancement si l'application la parle encore (sinon la langue de départ), après le mot de passe d'une base chiffrée ; `GRYM_LANGUE` l'emporte ; `Passer l'application en …` la range aussi et redessine ; rien ne se range sans base, avec `grym servir --sessions`, dans un scénario ou une publication ; le réglage s'écrit hors de la transaction du programme (un `Essayer` rattrapé, un événement raté ne l'effacent pas) ; `grym veiller` joue dans la langue de départ. `grym textes` et `grym verifier` : le libellé d'une colonne écrite (`avec le numéro et l'état`) ne porte plus son chemin collé (« Numéro␝numéro », défaut de 3.138). Geste de scénario `On choisit l'allemand dans le choix de langue de l'écran X.` (`_on_choisit_langue allemand _écran X`) ; un fichier de scénarios séparé reçoit les langues et le catalogue du programme éprouvé. Navigateur : un `<select>` envoyé au changement. Machine : docs/vm.md 2.83. Les numéros 3.139 à 3.142 appartiennent aux autres sessions. Chrome des interfaces (§ 26.3) : `src/chrome.c`, table à identifiants, navigateur, console, atelier et application fabriquée dans la langue de session, tri et calendrier par locale ; connexion et PDF restent en français. Essais : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`, `tests/test_machine.c`, `tests/test_serveur.c`, `tests/test_langues.c`, `tests/test_atelier.cpp`, `tests/langues` |
| 3.146 | 2026-12-07 | § 22.31 : `la touche d'arrivée de l'écran`, les touches tenues au lâcher d'un déplacement ou d'une retaille (« Ctrl », « Maj », « Alt », jointes par « + »), pour les rognages de L'HyperClap (roll, slip, slide ; décision du 7 décembre 2026 : la touche tenue et les outils, les deux). Aucune instruction nouvelle : un champ de plus dans la classe de l'écran, que la machine écrit. Forme compacte : `_écran.touche_d'arrivée`. Essais : `test_compact` (aller-retour), l'essai de la ligne de temps dans `test_atelier` |
| 3.148 | 2026-12-07 | § 26.4, nouveau : les messages de la machine dans la langue de session (conception 7, étape 5). `grym_dire` et `grym_echec_dire` (`src/messages.c`, table livrée allemand, italien, anglais, non relue) remplacent `grym_formater` et `grym_echec` sur les sites des familles : saisie (`lire_reponse`, valeur permise, année, bornes d'une zone, « Saisie annulée. », « déjà pris »), zones obligatoires (le résumé construit par `%s et %s`), enregistrement (`base.c` : unicité, lien, champ sans valeur ; objet déjà conservé ; champ vide), fichier introuvable. Le nom cité passe par `grym_nom` (le libellé affiché : catalogue, table livrée, français ; `base_parler` le donne à la base) : « Remplis « … » » cite le libellé traduit sur tous ses chemins (lève la décision de 3.138). Une erreur de programmation reste en français et s'affiche enveloppée hors du français, à l'affichage seulement (`machine_motif_affiche`, `message_pour_affichage` : page servie, `grym lancer`, fenêtre de l'atelier, événement raté, échecs d'échéances à l'ouverture) ; « traduit » voyage avec l'échec comme la sorte (`RELANCER`, colonne `traduit` de `grym_echec`, née avec le premier échec traduit) ; un `Refuser` voulu n'est jamais enveloppé. Correctif de revue : oui ou non dans la langue de session (`ja`/`nein`, `sì`/`si`/`no`, `yes`/`no`) ; les relances de forme (courriel, téléphone, adresse web, image, son, vidéo, « Choisis un fichier. ») et de lien introuvable (« Aucun … conservé n'a … pour … ») passent par la table. La sorte ne dépend jamais de la langue. Sans la déclaration ou en français, rien ne change d'un octet. Les numéros 3.144 à 3.147 appartiennent aux autres sessions. Essais : `tests/test_machine.c` (`essais_messages_de_la_machine`), `tests/test_serveur.c`, `tests/test_atelier.cpp`, `tests/langues-inventaire` |
| 3.151 | 2026-12-07 | § 22.31 : les images clés d'une ligne de temps (chantier 9, après les rognages). `, les images clés par le relevé des clés` : un champ texte, les images des clés de chaque objet (« 0;45;90 »), montrées en losanges ; `Quand on déplace une image clé d'un plan dans l'écran X :`, avec `l'image clé de départ de l'écran` et `l'image clé d'arrivée de l'écran` ; dans un scénario, `On déplace X de l'image clé 12 à l'image clé 40 dans l'écran E.` (§ 9.7). § 16.1 : un pluriel irrégulier de plusieurs mots, `Une image clé (images clés), conservée, a :`, que la forme canonique écrivait sans pouvoir le relire. Aucune instruction nouvelle. Forme compacte : `_clés relevé_des_clés`, `_quand _déplace_clé _un plan _dans du_montage`, `_on_déplace_clé plan ; 12 ; 40 _écran du_montage`. Décision du 7 décembre 2026 : les losanges sur la ligne de temps ; poser et enlever une clé se fait dans les réglages du plan, par le programme. Essais : `tests/cles-ligne-de-temps` (32), `test_analyseur` (le pluriel), l'essai de la ligne de temps dans `test_atelier` |
| 3.153 | 2026-12-07 | § 26.5, nouveau : la langue de l'utilisateur connecté (conception 7, étape 6, § 3.3 (2), § 9.3). Le champ `langue` de l'entité `utilisateur` (texte ou valeurs permises, nom français ou code), reconnu par son nom, donne la langue de session après la connexion, lu après le mot de passe vérifié ; absente, inconnue ou non parlée : la langue de départ, connexion acceptée ; `GRYM_LANGUE` l'emporte. Le choix de langue et `Passer l'application en …` d'un utilisateur connecté qui a le champ écrivent ce champ hors de la transaction du programme (valeur permise qui nomme la langue, sinon la session seulement, sans refus), et n'écrivent plus `grym_reglage` ; l'écriture s'inscrit au journal d'un utilisateur journalisé (§ 16.19), dans sa propre petite transaction ; `grym servir --sessions` l'écrit aussi, chaque session son utilisateur. La connexion parle la langue de départ : ses questions et ses refus par `grym_dire` (`src/messages.c`) ; la page du mot de passe d'une base chiffrée aussi, la machine disant la langue de départ à l'hôte avant d'ouvrir la base ; les pages « Accès refusé » par le chrome (`src/chrome.c`), dans la langue de session. § 16.20 renvoie au § 26.5 ; § 26.3 et § 26.4 retirent la connexion de ce qui reste en français. Sans la déclaration, rien ne change ; sans le champ, le § 26.3. Machine : docs/vm.md 2.93. Les numéros 3.149 à 3.152 appartiennent aux autres sessions. Essais : `tests/connexion`, `tests/test_serveur.c`, `tests/test_langues.c`, `tests/langues-inventaire` |
| 3.158 | 2026-12-08 | § 26.6, nouveau : la langue d'un document, d'un courriel, d'un export (conception 7, étape 7, § 3.3 (3), § 4.2). `, en allemand` et `, dans la langue de x` à la fin d'un document (valeur, `Ouvrir`, `Enregistrer`), d'un courriel (avant `, et le texte suivant :`) et d'un export ; `x` un texte qui nomme une langue ou un objet qui a un champ `langue` ; une langue non parlée, inconnue ou absente échoue, sorte `langue`, avant que rien ne se fasse (« La langue %s est absente. » dans la table des messages). Tout ce qui traduit lit la langue de rendu, celle de session hors d'une portée ; dans une portée, le style des nombres du texte rendu suit la langue (`1'234.50` en allemand, CLDR 47 lu par Babel 2.18 ; GrymoiR garde son apostrophe), dates en toutes lettres comprises ; la portée se ferme à la fin de la phrase, à un échec rattrapé, au début d'un événement et d'une exécution. Dans une portée, un export traduit ses titres, sa ligne « Total » et ses valeurs permises ; sans portée, il reste en français, quelle que soit la langue de session (§ 15.4, § 26.2). Règle de sûreté : dans une portée, seul le texte rendu (document, objet et texte d'un courriel, titres et cellules d'un export) prend le style de nombres et les lettres de la langue ; `suivi de`, `{…}`, les clés, `=`, les chemins et les noms de fichiers gardent ceux d'avant (`TEXTE_RENDU`). § 15.4, § 22.15, § 22.27 y renvoient. Forme compacte `_en allemand`, `_dans_langue x`. Sans la déclaration, rien ne change, bytecode compris. Machine : docs/vm.md 2.98. Les numéros 3.154 à 3.157 appartiennent aux autres sessions. Essais : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`, `tests/test_machine.c`, `tests/langues`, `tests/courriel` (`tests/faux_smtp.py`). Le document et son PDF dans la langue du destinataire (atelier 1.143) : `lang` de la page et de l'export `.html`, « Édité le », pied de page et intitulés de la QR-facture (SIX, IG QR-bill 2.4 du 24.02.2026, annexe C, tableau 23) ; essais `tests/test_machine.c`, `tests/langues`, `tests/test_langues.c`, `tests/test_atelier.cpp` (GRYM_ESSAI_SEUL=qr), `tests/praxis-langue`. Revue finale (ruling 27, précisé) : `en toutes lettres` suit la langue de session dans un texte montré (`Afficher`, écran, document) et s'écrit en français partout ailleurs hors portée (courriel, export, clé, chemin, comparaison) (§ 26, § 26.6, règle de sûreté) ; la consigne de découpe italienne « Da staccare prima del versamento » (IG 2.4, tableau 23) |
| 3.163 | 2026-12-08 | § 26.7, nouveau : les gabarits à trous (conception 7, étape 8, § 3.2, § 3.5, § 3.6). `la traduction de « … »` (un texte écrit entre guillemets, seul ; la clé du catalogue, trous compris) `avec a, b et c` : les trous `{1}`, `{2}`… numérotés sans en sauter, autant de valeurs que de trous (refus à l'analyse, textes exacts du § 26.7) ; demande `L'application parle …` ; suivie d'un guillemet ouvrant (`de « `, `d'« `), toujours le gabarit, même avec un champ `traduction` (Calepin), qui se lit autrement comme avant (revue : la virgule d'un `Si` en forme courte ferme la liste ; un gabarit à valeurs, valeur non dernière d'un autre, s'imprime entre parenthèses). Traduite dans la langue de rendu, même hors d'un texte rendu (ruling 6) ; sans traduction, le français, trous remplis ; chaque valeur écrite comme `suivi de` l'écrirait au même endroit (ruling 5), jamais traduite (une valeur permise reste en français : point 1), jamais relue. La traduction peut déplacer et répéter les trous ; en oublier, en inventer ou en écrire un trop grand est refusé à la compilation. Le texte suivant d'un courriel, avec la déclaration, est un gabarit (ses `{expression}` deviennent `{1}`, `{2}`… dans la clé) traduit dans la langue de rendu du courriel ; le tableau des traductions garde les sauts de ligne d'un texte sur plusieurs lignes ; un texte brut qui écrit lui-même `{{1}}` est refusé. `grym textes` liste les gabarits et la légende de leurs trous dans `Où` (`(1 = le moyen de la pièce)`), `grym verifier` les compte. Forme compacte `_traduction « … » _avec a ; b`, entre parenthèses quand il y a des valeurs. Instruction `GABARIT` (vm 2.103). Les numéros 3.159 à 3.162 appartiennent aux autres sessions. Essais : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`, `tests/test_machine.c` (`essais_gabarits`, `essai_textes_visibles`), `tests/langues-catalogue` (14), `tests/courriel` (`tests/test_courriel.cpp`, mode `gabarit`, `tests/faux_smtp.py`). § 26.8, nouveau : le bloc `Dans la langue de x :` (`_langue_de x` … `_fin`), une portée du § 26.6 autour d'une suite de phrases (ruling 7) ; `Afficher` y est du texte rendu ; `LANGUE_FIN` à chaque sortie (fin, `Rendre`, `Sortir de la boucle`, `Passer au tour suivant`), la remise à zéro de l'étape 7 à un échec ; ni la langue de session ni l'écran ouvert ne changent ; un écran ou une fiche ouvert dans le bloc est dans la langue de session, et le bloc reprend à sa fermeture ; une échéance y envoie son courriel dans la langue du patient. Revue (ruling 19) : dans une application qui déclare ses langues, le texte rendu se marque partout (`TEXTE_RENDU 3` … `4` pour les lettres d'un courriel) et la machine décide à l'exécution : une action appelée depuis un bloc rend comme lui ; un échec rattrapé qui laisse un écran ouvert dans le bloc rend les portées mises de côté. Essais : `tests/test_analyseur.c`, `tests/test_imprimeur.c`, `tests/test_compact.c`, `tests/test_machine.c` (`essais_bloc_langue`), `tests/courriel` (l'échéance de `grym-atelier veiller`). Revue finale : `la traduction de` n'existe que dans une application qui déclare ses langues (sans elle, tout se lit comme avant), et un calcul `traduction` visible l'emporte sur le gabarit (charte, art. 13.2) ; une question, `la réponse à` ou une saisie posée à l'employé dans le bloc parle la langue de session (`test_analyseur`, `test_machine` : `essais_gabarits`, `essais_bloc_langue`) |
| 3.168 | 2026-12-08 | § 26.7 : deux petits défauts du chantier 7. (1) Sans `L'application parle …`, `la traduction de « … »` qu'aucun calcul, nom ni champ `traduction` ne lit est refusée par « « la traduction de « … » » demande « L'application parle … » en tête du programme. », au lieu de « « traduction de » inconnu. » ; un programme accepté compile à l'identique. (2) Dans `avec a, b et c`, une virgule suivie d'un article ne ferme la liste que si le nom **entier** d'une action déclarée la suit : `Pour le saluer :` ne coupe plus `avec le total, le reste et la date` après « le total ». Une action dont le nom ne commence pas par un article ferme la liste dès son premier mot, comme avant. Les numéros 3.164 à 3.167 appartiennent aux autres sessions. Essais : `tests/test_analyseur.c` |
| 3.173 | 2026-12-19 | Praxis en allemand (conception 7, application pilote choisie par Flaggstaff le 19 décembre 2026). § 26.7 : un champ à valeurs permises inséré seul dans un gabarit se traduit (`TRADUIRE_VALEUR`, comme `Afficher le moyen de la p.`) : « , Zahlung: bar. » ; un texte écrit, un nom, un `suivi de` restent tels quels. § 26.7 : un gabarit s'écrit dans un fichier qui voit la déclaration, le programme principal (un fichier utilisé s'analyse aussi seul) ; Praxis y range ses quatre phrases à trous, venues d'`actions.grym`. § 9.7 : `les documents sortis` gardent le titre français d'un document traduit. Tables livrées : l'allemand suit l'usage suisse, ss au lieu de ß (« Schliessen », « Bildschirm schliessen », « Sie können diesen Tab schliessen. », « Übermittlung zu gross. ») ; le vouvoiement (« Sie ») est confirmé. `projets/Praxis/Praxis` déclare `L'application parle français et allemand.`, un champ `langue` au patient, facultatif (dans l'écran du patient ; facultatif, parce qu'une valeur de départ ne sert qu'aux objets déjà conservés, § 16.7, et qu'un patient créé par le code ou le site n'en aurait pas : il ne se conserverait plus), la quittance, la facture, le rappel et l'attestation `, dans la langue de la correspondance du patient …` (un calcul : sa langue, sinon le français), recopiés dans les quatre versions de Praxis par `outils/praxis-propager`, qui copie désormais `traductions.csv`, `traductions.csv` (43 textes que lit le patient, allemand de Claude, **non relu** par un locuteur) ; l'équipe garde l'interface en français. Machine : docs/vm.md 2.108. Les numéros 3.169 à 3.172 appartiennent aux autres sessions. Essais : `tests/test_machine.c` (`essais_gabarits`), `tests/langues-catalogue`, `tests/praxis-langue` (le projet livré, quittance et facture allemandes), `tests/test_langues.c`, `tests/test_serveur.c`, `tests/test_atelier.cpp` |
