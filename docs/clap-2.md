# Le fichier « .clap », version 2

Version 0.6, rédigée le 1er décembre 2026, révisée le 7. Chantier 9, étape H2 (`docs/conceptions/9-hyperclap.md`).
Toute modification passe par une révision numérotée.

Un `.clap` garde un montage de Le Clap : le montage seul, jamais les vidéos. C'est un JSON en UTF-8. La version 1 est
celle qu'écrit Le Clap 1.0 (toucheatout.ch/logiciels/le-clap/). La version 2 est celle de L'HyperClap.

**État.** Le programme `projets/HyperClap/convertir.grym` lit la version 1 et écrit la version 2 (`tests/clap-conversion`) ;
`projets/HyperClap/import.grym` relit la version 2 (et la version 1, convertie en passant) dans les entités de
l'application, et `projets/HyperClap/export.grym` l'écrit depuis elles (§ 9 ; `tests/montage`). Ce document peut
changer tant que L'HyperClap n'existe pas. Aucun
`.clap` exporté par Le Clap n'a encore été converti : l'exemple des essais est écrit à la main d'après son code.

## 1. Ce qui change de la version 1 à la version 2

1. **Le temps se compte en images**, des nombres entiers, à la cadence du projet. La version 1 compte en secondes à
   virgule : à 30000/1001 images par seconde, des secondes arrondies dérivent. Chaque durée, chaque instant d'un montage
   et chaque point d'entrée dans un média est converti à l'image la plus proche (la moitié monte : 25,5 donne 26).
2. **La cadence est un texte**, une fraction réduite : `"30"`, `"25"`, `"30000/1001"`. La version 1 ne connaît que les
   entiers 25 et 30.
3. **Les pistes sont une liste.** La version 1 a cinq pistes fixes, `v`, `w`, `t`, `m`, `x`. La version 2 les range
   dans `pistes`, chacune avec son `genre` : on en ajoutera sans changer de format.
4. **Les propriétés s'écrivent en toutes lettres** : `fondu_son_entree` pour `fIn`, `entree` pour `in`.
5. **Un média peut garder son chemin** (`chemin`), en plus de son nom. La version 1 ne garde que le nom : tous ses
   médias sont à relier.

## 2. L'enveloppe

```
{ "app": "le-clap", "version": 2, "enregistre": "2026-12-01T16:00:00.000Z",
  "avertissement": "Ce fichier contient le montage, pas les vidéos. Garde tes fichiers d'origine.",
  "projet": { … } }
```

- `app` vaut toujours `"le-clap"`. Un autre fichier n'est pas un montage.
- `version` est un nombre entier. **Qui lit un `.clap` refuse une version qu'il ne connaît pas**, par une phrase. Le
  Clap 1.0 ne le fait pas : il ne regarde que `app` et `projet`, et ouvrirait une version 2 sans la comprendre. Sa
  correction (étape H0 du plan) doit être en ligne avant que des fichiers en version 2 circulent.
- `enregistre` : le moment de l'enregistrement, ISO 8601, repris tel quel de la version 1.

## 3. Le projet

| Propriété | Valeur |
|---|---|
| `nom` | texte |
| `format` | texte : `"16:9"` ou `"9:16"`, comme en version 1 |
| `cadence` | texte : les images par seconde (version 1 : `fps`, un nombre ; absent : 30) |
| `medias` | liste des médias (§ 4) |
| `pistes` | liste des pistes (§ 5) |
| `polices` | liste : `id`, `nom`, `taille` (octets) |
| `marqueurs` | liste : `id`, `image` (version 1 : `t`, en secondes), `nom` |

## 4. Un média

Le fichier d'origine, désigné, jamais contenu.

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `id` | `id` | texte |
| `nom` | `nom` | texte |
| `taille` | `taille` | nombre |
| `type_mime` | `type` | texte |
| `duree` | `dur` | images (secondes en v1) |
| `largeur` | `w` | nombre |
| `hauteur` | `h` | nombre |
| `son` | `son` | vrai ou faux |
| `long` | `long` | vrai ou faux |
| `extrait_entree` | `selIn` | images (secondes en v1) |
| `extrait_sortie` | `selOut` | images (secondes en v1) |
| `genre` | `kind` | texte : `"vidéo"`, `"image"`, `"son"` (version 1 : `video`, `image`, `audio`) |
| `chemin` | (rien) | texte : le chemin du fichier. Écrit par `projets/HyperClap` pour un média entré depuis le disque ou relié (`film.grym`) ; `grym-film` (`docs/film.md`) en a besoin pour rendre. Absent : un média à relier. |
| `pistes_son` | (rien) | nombre entier : les pistes son du fichier. **Pas encore écrit.** |

`duree` d'un média est comptée à la cadence du projet, pas à celle du fichier.

## 5. Une piste

| Propriété | Valeur |
|---|---|
| `id` | texte : `v`, `w`, `t`, `m`, `x` pour un montage venu de la version 1 |
| `genre` | texte : `"principale"`, `"images"`, `"titres"`, `"sons"` |
| `muet`, `volume` | vrai ou faux, nombre (version 1 : `pistes.v.muet`, `pistes.v.vol`) |
| `cache` | vrai ou faux : la piste des titres |
| `plans` | liste des plans, ou des titres |

**La piste principale** (`v` en version 1) porte le montage : ses plans se suivent dans l'ordre de la liste, aimantés,
et n'ont pas de `debut`. Un plan y glisse par `decalage` (négatif : il passe sur la fin du précédent ; positif : un
noir avant lui) et s'enchaîne par `transition`. Les plans des autres pistes ont un `debut`, et peuvent être liés à un
plan de la principale (`lien`), qu'ils suivent.

## 6. Un plan

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `id` | `id` | texte |
| `type` | `type` | texte |
| `media` | `mid` | texte |
| `debut` | `debut` | images (secondes en v1) |
| `entree` | `in` | images (secondes en v1) |
| `sortie` | `out` | images (secondes en v1) |
| `duree` | `dur` | images (secondes en v1) |
| `vitesse` | `vitesse` | nombre |
| `volume` | `vol` | nombre |
| `muet` | `muet` | vrai ou faux |
| `fondu_son_entree` | `fIn` | images (secondes en v1) |
| `fondu_son_sortie` | `fOut` | images (secondes en v1) |
| `fondu_noir_entree` | `nIn` | images (secondes en v1) |
| `fondu_noir_sortie` | `nOut` | images (secondes en v1) |
| `transition` | `trans` | images (secondes en v1) |
| `genre_transition` | `transType` | texte |
| `decalage` | `decal` | images (secondes en v1) |
| `cadre` | `cadre` | texte |
| `zoom` | `zoom` | vrai ou faux |
| `echelle` | `echelle` | nombre |
| `px` | `px` | nombre |
| `py` | `py` | nombre |
| `piste_son` | (rien) | nombre entier : la piste son du média jouée par ce plan. **Pas encore écrit.** |
| `images_cles` | (rien) | liste : `propriete`, `image`, `valeur`, `courbe` (voir plus bas) |

**`images_cles`** (0.6) : une clé par réglage et par image. `propriete` : `"px"` et `"py"` (le centre d'une incrustation, en parts du film), `"echelle"` (sa taille), `"opacite"` (de 0 à 1), `"volume"` (il remplace celui du plan). `image` : un nombre entier d'images, depuis le début du plan. `valeur` : un nombre. `courbe` : `"lineaire"` ou `"adoucie"`, la façon d'aller de cette clé à la suivante du même réglage (absente : en ligne droite). Avant la première clé, la valeur est celle de la première ; après la dernière, celle de la dernière. Un lecteur garde telle quelle une liste qu'il ne comprend pas.

`entree` et `sortie` sont des images du média, comptées à la cadence du projet. `type` vaut `"media"` ou `"carton"`.
`vitesse` reste un nombre (1,5 : une fois et demie plus vite) : la durée du plan dans le montage est
(`sortie` − `entree`) ÷ `vitesse`.

Un plan porte au besoin ces groupes, chacun un objet :

**`retouche`** (version 1 : `fx`), l'image :

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `filtre` | `filtre` | texte |
| `lum` | `lum` | nombre |
| `con` | `con` | nombre |
| `sat` | `sat` | nombre |
| `temp` | `temp` | nombre |
| `flou` | `flou` | nombre |
| `mosaique` | `mosaique` | nombre |
| `vignette` | `vignette` | nombre |

**`placement`** (version 1 : `tf`) :

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `zoom` | `zoom` | nombre |
| `x` | `x` | nombre |
| `y` | `y` | nombre |
| `rot` | `rot` | nombre |

**`zoom_point`** (version 1 : `zp`), le zoom sur un point :

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `actif` | `on` | vrai ou faux |
| `x` | `x` | nombre |
| `y` | `y` | nombre |
| `z` | `z` | nombre |
| `debut` | `debut` | images (secondes en v1) |
| `montee` | `monte` | images (secondes en v1) |
| `tenue` | `tient` | images (secondes en v1) |
| `retour` | `retour` | vrai ou faux |

**`incrustation`** (version 1 : `ck`), le fond vert :

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `actif` | `on` | vrai ou faux |
| `couleur` | `couleur` | texte |
| `tolerance` | `tol` | nombre |
| `douceur` | `doux` | nombre |
| `debordement` | `debord` | nombre |

**`effets_son`** (version 1 : `afx`) :

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `gain` | `gain` | nombre |
| `hauteur` | `hauteur` | nombre |
| `sat` | `sat` | nombre |
| `echo` | `echo` | nombre |
| `echo_secondes` | `echoT` | nombre |
| `radio` | `radio` | vrai ou faux |

`echo_secondes` reste en secondes : c'est le réglage d'un effet, pas un instant du montage.

**`carton`** (un plan de `type` `"carton"`) :

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `texte` | `texte` | texte |
| `sous` | `sous` | texte |
| `fond` | `fond` | texte |
| `encre` | `encre` | texte |
| `police` | `police` | texte |
| `taille` | `taille` | nombre |
| `motif` | `motif` | texte |

**`lien`** :

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `plan` | `id` | texte |
| `decalage` | `dec` | images (secondes en v1) |

## 7. Un titre

| Version 2 | Version 1 | Valeur |
|---|---|---|
| `id` | `id` | texte |
| `debut` | `debut` | images (secondes en v1) |
| `duree` | `dur` | images (secondes en v1) |
| `texte` | `texte` | texte |
| `sous` | `sous` | texte |
| `position` | `pos` | texte |
| `taille` | `taille` | nombre |
| `encre` | `encre` | texte |
| `bandeau` | `bandeau` | vrai ou faux |
| `fond_bandeau` | `fondBandeau` | texte |
| `fondu` | `fondu` | images (secondes en v1) |
| `police` | `police` | texte |
| `animation_entree` | `animE` | texte |
| `animation_sortie` | `animS` | texte |
| `duree_animation` | `animD` | images (secondes en v1) |

Un titre peut porter un `lien`, comme un plan.

## 8. Ce que la conversion ne fait pas

- **Une propriété que ce document ne nomme pas est perdue.** La liste vient de la lecture du code de Le Clap 1.0 ;
  une propriété oubliée, ou ajoutée par une version plus récente de Le Clap, ne passe pas, et le programme ne le dit
  pas : elle n'a pas de nom en version 2, ni d'unité connue (secondes ou images ?). À vérifier sur de vrais montages.
  L'import d'une version 2, lui, garde tout (§ 9).
- Un nombre écrit en puissance de dix (`5e-7`, que JavaScript écrit pour une valeur presque nulle) compte pour zéro.
- Un instant converti à l'image la plus proche perd ce qui dépasse : au plus une demi-image.
- Le fichier d'origine n'est jamais modifié, et un fichier converti n'est jamais écrasé (`montage.clap` donne
  `montage.v2.clap`).

## 9. L'export de l'application

`projets/HyperClap/export.grym` écrit un projet en version 2, que `import.grym` relit sans perte de ce que ce document
nomme. Comparé au fichier d'origine, un export importé puis réécrit diffère ainsi, et seulement ainsi
(`tests/clap/attendu-2.clap`, vérifié le 2 décembre 2026) :

- `enregistre` est le jour de l'export, en date seule (`"2026-12-02"`), et non un instant à la milliseconde.
- Les pistes sont dans l'ordre de l'écran (titres, images, principale, sons), pas dans celui du fichier lu.
- `duree` est toujours écrite : pour une vidéo ou un son, la durée calculée ((`sortie` − `entree`) ÷ `vitesse`) ; une
  lecture n'en tient pas compte, comme Le Clap.
- `decalage` et `transition` sont toujours écrits sur la piste principale (0 par défaut), `vitesse` sur tout plan d'un
  média (1 par défaut), `type` (`"media"`) aussi sur un plan d'une piste son.
- Un plan lié est écrit à la place que lui donne son lien (`debut`), celle que Le Clap lui donne à l'ouverture.
- Un texte vide (`"sous": ""`) n'est pas écrit.
- Une propriété que ce document ne nomme pas, sur le fichier, le projet, un média, une piste, un plan, un titre, un
  carton, un marqueur ou une fonte, repart telle quelle, après celles qu'il nomme (une clé à `null` excepté : rien ne
  la distingue d'une clé absente). Un groupe du rendu (`retouche`, `placement`, `zoom_point`, `incrustation`,
  `effets_son`, `images_cles`) repart tel qu'il est entré, ses clés dans leur ordre, imbriqués compris : seuls
  l'espacement et l'écriture des nombres changent (`5e-7` devient `0.0000005`). Ce que le lien d'un plan porte en
  plus de `plan` et `decalage` se perd. Grammaire 3.70, `en table` (vérifié le 2 décembre 2026, essai
  `tests/montage`, « rien ne se perd »).
- Un objet créé dans l'application reçoit une clé à son premier export (`m1`, `c1`, `p1`, `k1`, `f1`, la première
  libre) ; une clé donnée ne change plus. Les pistes d'un projet créé dans l'application ont les clés de Le Clap
  (`t`, `w`, `v`, `m`, `x`).

## Journal

| Version | Date | Changement |
|---|---|---|
| 0.1 | 2026-12-01 | Première rédaction, avec le programme `projets/Montage` et son essai |
| 0.2 | 2026-12-02 | État : `projets/Montage/import.grym` relit la version 2. Le format ne change pas |
| 0.3 | 2026-12-02 | § 9 : l'export de l'application et ses écarts avec le fichier lu. Le format ne change pas |
| 0.4 | 2026-12-02 | § 8, § 9 : l'import d'une version 2 garde les propriétés que ce document ne nomme pas, et l'export les réécrit ; les groupes du rendu repartent tels qu'ils sont entrés (grammaire 3.70). Le format ne change pas |
| 0.5 | 2026-12-03 | § 4 : `chemin` est écrit pour un média entré depuis le disque ou relié ; `grym-film` le lit. Le format ne change pas |
| 0.6 | 2026-12-07 | § 6 : `images_cles` est écrit par L'HyperClap et rendu par `grym-film` : `propriete` (`px`, `py`, `echelle`, `opacite`, `volume`), `image`, `valeur`, et `courbe` (`lineaire` ou `adoucie`), nouvelle. Le format ne change pas de version : la liste était annoncée |
