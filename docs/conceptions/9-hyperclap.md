# Chantier 9 : L'HyperClap, le montage vidéo

Conception du 1er décembre 2026. Rien n'est modifié dans le dépôt, hors ce fichier et l'index. Référence : charte 1.73,
grammaire 3.66. Tout ce qui est marqué « vérifié » a été lu dans le code ou dans la grammaire ; « non vérifié » veut
dire ce que le mot dit. Écrit par Claude Fable, après une réflexion menée le même jour avec le mainteneur.

---

## 1. Thèse

Le Clap est le logiciel de montage vidéo du mainteneur : un seul fichier HTML, dans le navigateur, fait pour la classe.
Un monteur indépendant s'en sert pour son métier (montages de streams : captation d'écran, vidéo externe incrustée) et
en a atteint les bords : une seule piste son lue par fichier, des rushes de plusieurs heures qui ne tiennent pas dans
la page, un export qui exige l'onglet ouvert. L'HyperClap est la version native et professionnelle : la logique de
montage du Clap, gardée telle quelle parce qu'elle plaît (une piste principale aimantée, des plans liés à elle), sur un
moteur de rendu libre, avec le plus possible écrit en GrymoiR.

Le chantier donne trois choses au langage, qui servent à toute application : un type `(vidéo)`, deux présentations
d'écran (`, en ligne de temps` et l'aperçu), et l'annulation par l'utilisateur d'une application. Le moteur de rendu
reste sous le langage, en C++, comme la transcription et la séparation des voix.

Recommandation : commencer par l'éprouvette (§ 6, H1), qui dit en quelques jours si le moteur choisi tient. Rien du
langage ne bouge avant qu'elle ait répondu.

## 2. Ce qui existe déjà

### 2.1 Dans GrymoiR (vérifié)

- Le type `(son)` (grammaire, § 15.7) : un fichier reconnu par sa signature. Il n'existe pas de type `(vidéo)`.
- `, en agenda selon …` (§ 22.24) : une liste montrée autrement qu'en lignes, où l'on glisse un objet à la souris, avec
  son événement (`Quand on déplace une séance dans l'écran de l'agenda :`) et ses valeurs d'arrivée (`la date
  d'arrivée de l'écran`). C'est le précédent exact de la ligne de temps : une présentation de liste, un geste, un
  événement, des valeurs d'arrivée.
- Une transaction par événement d'écran (`docs/ecrans.md`, A3-a ; grammaire, § 16.6 et § 22.3) : le journal de la
  machine restaure la mémoire, SQLite restaure la base. L'annulation s'appuiera dessus.
- « Annuler le dernier geste » n'existe que dans l'atelier (`docs/atelier.md`), pas dans une application.
- Les nombres sont des décimaux exacts (charte, art. 7, révision 1.9) : un compte d'images en nombre entier ne dérive
  jamais.
- Les bibliothèques natives en C (§ 21.10, `src/grym_natif.h`) : des calculs purs, valeurs passées en texte, sans état,
  sans fichier ni réseau. **Un moteur de rendu ne peut pas en être une** : il garde un état, lit des fichiers, tient
  une fenêtre. Il vit donc dans l'atelier, comme Whisper et sherpa-onnx.
- L'atelier se construit avec Qt 6 (6.4 au moins), composants Widgets, Svg, Multimedia, Network (`CMakeLists.txt`).
- Sous Windows, les trois chaînes de fabrication (`.github/workflows/`) passent par MSYS2, environnement UCRT64, gcc.
- Le JSON se lit dans le langage (§ 15.9) : un `.clap`, qui est du JSON, se lit donc en GrymoiR.

### 2.2 Dans Le Clap 1.0 (vérifié, fichier lu en entier le 1er décembre 2026)

- Le modèle : un projet `P`, cinq pistes fixes `v`, `w`, `t`, `m`, `x` ; `disposer()` calcule les positions (la piste
  V1 est aimantée, un plan peut porter un décalage, un élément des autres pistes peut être lié à un plan de V1).
- Le rendu d'une image : `dessinerImage(g, W, H, t, src)`, fonction du temps seul. 9 transitions, 11 filtres (des
  filtres CSS), fond vert, écran partagé, 9 animations de titre.
- Le son : un graphe Web Audio ; au-delà de 20 minutes, décodage par blocs de 30 secondes.
- L'export : WebCodecs et un multiplexeur MP4 écrit à la main ; les sources jouent en vrais éléments `<video>`.
- Le fichier `.clap` : `{ app: 'le-clap', version: 1, projet, medias }`. **À l'ouverture, seuls `app` et `projet` sont
  vérifiés, jamais `version`.** Un `.clap` d'une version 2 s'ouvrirait et casserait sans rien dire.
- `demuxMp4()` s'arrête à la première piste son. Un enregistrement à plusieurs pistes n'en donne qu'une.
- Le temps est en secondes à virgule flottante ; les cadences proposées sont 25 et 30 images par seconde.

### 2.3 Le moteur de rendu (lu dans la documentation, rien d'essayé)

- GES (GStreamer Editing Services), licence LGPL. MSYS2 le fournit pour UCRT64
  (`mingw-w64-ucrt-x86_64-gst-editing-services`, LGPL-2.1-or-later) : une ligne de plus dans les chaînes existantes.
- GES range des plans dans des couches où ils ne se chevauchent pas ; ses modes d'édition (ripple, roll, trim, slide)
  ne font pas le magnétisme du Clap : ripple décale tout ce qui suit, sur toutes les couches.
- Faiblesse connue : Pitivi, l'éditeur bâti sur GES, n'a rien publié depuis 2023.03. Le repli est MLT (LGPL 2.1), que
  Kdenlive et Shotcut éprouvent chaque jour.
- Non vérifié : la présence du greffon nvcodec (NVIDIA) dans le GStreamer de MSYS2 ; l'affichage d'une image de GES
  dans une fenêtre Qt Widgets ; la vitesse.

## 3. Le langage

Tout ce paragraphe est une proposition, confirmée dans son principe par les réponses du § 7. Rien n'entre dans la
grammaire avant d'être implémenté.

### 3.1 Le type `(vidéo)`

```
Un média, conservé, a :
    un nom (texte),
    un fichier (vidéo).
```

**Fait (grammaire 3.68, § 15.11), avec un écart sur la proposition.** Un `(son)` range son contenu dans la base,
1 Go au plus ; un rush de stream pèse 10 à 50 Go. Décision du 1er décembre 2026 : un champ `(vidéo)` garde le
**chemin**, le fichier reste sur le disque. Ses parties (`durée` en images, `largeur`, `hauteur`, `cadence`, `taille`,
`format`, `nom de fichier`) se lisent dans l'en-tête à chaque demande et ne sont pas rangées dans la base : le
programme qui veut les garder après le départ du fichier les copie dans ses propres champs. Un fichier présent qui
n'est pas une vidéo est refusé ; un fichier absent se garde, ses parties sont absentes (un média à relier).
`le nombre de pistes son` attend H8.

### 3.2 Le temps : des images, pas des secondes

Un moment d'un montage est un nombre entier d'images ; la cadence est un champ du projet, écrite en fraction
(« 30000/1001 »). Aucun type nouveau : un nombre entier. Les secondes ne servent qu'à l'affichage (`12 images en
durée` donnerait « 00:00:00:12 »). Un `.clap` version 1 se convertit à la lecture, à l'image la plus proche.

### 3.3 La ligne de temps : une présentation de liste

```
L'écran du montage montre :
    la liste des plans du projet, par début, avec la piste, le début, la durée et le nom, en ligne de temps.

Quand on déplace un plan dans l'écran du montage :
    …
Quand on raccourcit un plan dans l'écran du montage :
    …
```

Comme l'agenda : les trois premières colonnes placent l'objet (la piste, le début, la durée, en images) ; le geste
donne un événement et des valeurs d'arrivée (`la piste d'arrivée`, `le début d'arrivée`, `la durée d'arrivée`). **La
règle de montage s'écrit dans l'événement, en GrymoiR**, et s'exécute au lâcher, dans une transaction. Pendant le
geste, l'élément montre seul le fantôme du plan et l'aimant ; la machine n'est pas appelée à chaque mouvement de
souris.

### 3.4 L'aperçu

```
    l'aperçu du projet, à la tête de l'écran.
```

Écrit en 3.76 (§ 22.32 de la grammaire), après la décision du 3 décembre 2026 (« l'aperçu nomme ses champs ») :

```
    l'aperçu de la ligne de temps, avec le chemin du média, l'entrée, la vitesse et la cadence du projet de la piste, à la tête de lecture,
```

Un élément qui montre l'image du montage à un moment (`la tête de l'écran`, une zone en images) et la joue. Ce que
l'aperçu rend se déduit des plans conservés : le programme ne décrit pas le rendu, il décrit le montage.

### 3.5 L'annulation

```
L'écran du montage permet d'annuler.
```

Avec cette phrase, chaque événement validé de l'écran devient un geste qu'on défait (Ctrl+Z) et qu'on refait. Sans
elle, rien ne change : aucun programme accepté ne change de sens (charte, art. 13).

## 4. L'architecture

- **Le modèle, dans la base.** Projet, médias, pistes, plans, titres, marqueurs : des entités conservées. La base
  remplace IndexedDB ; la sauvegarde chiffrée, l'historique et la recherche viennent avec.
- **Les règles, dans le programme.** L'aimant de V1, le décalage, les liens, couper, dupliquer, détacher le son : des
  événements et des actions GrymoiR.
- **Le moteur, dans l'atelier.** Un dossier `src/atelier/montage/` : une interface à nous (charger un montage, rendre
  l'image N, jouer, exporter), et derrière elle GES. Changer de moteur ne touche que ce dossier. Le moteur reçoit des
  positions absolues, déjà calculées par les règles : il ne décide de rien.
- **Le choix du matériel, par système**, derrière la même interface : Direct3D et nvcodec sous Windows, VideoToolbox
  sous macOS, VA-API et nvcodec sous Linux ; partout un chemin par le processeur.
- **Le cœur `grym` (C99) ne reçoit rien du rendu** : le type, la présentation et l'annulation seulement. En console et
  dans le navigateur, une ligne de temps s'affiche comme une liste, un aperçu comme une phrase (« aperçu : atelier
  seulement »), à la façon de l'agenda.
- **Le `.clap` version 2** : un JSON, lu et écrit par le programme GrymoiR (§ 15.9). Pistes en liste, temps en images,
  plusieurs pistes son par média, chemin du média à côté de son nom, images clés.

## 5. Sécurité et compatibilité

- **Charte, art. 13.** Trois ajouts, aucune tournure existante changée. `en ligne de temps` rejoint « en cartes ou en
  agenda, pas les deux ».
- **Licences.** GES et GStreamer : LGPL, liés dynamiquement, mention et texte joints au dossier « Licences » des
  applications fabriquées, comme Shine. À trancher avant la première publication : l'encodeur H.264 par le processeur
  (x264 est sous GPL, de mémoire ; OpenH264 ne l'est pas) et les brevets H.264, dont aucune licence libre ne couvre
  les redevances.
- **L'application n'est pas dans ce dépôt.** Le dépôt est public, sous EUPL. Le moteur et les ajouts au langage y sont,
  libres. L'application « L'HyperClap » (ses écrans, ses activités, ses fiches) reste au mainteneur : elle vit dans un
  dépôt à part, privé. Un petit projet de démonstration, `projets/HyperClap`, sert d'essai.
- **Un `.clap` vient d'ailleurs** : tailles bornées, chemins de médias jamais suivis hors du dossier choisi par
  l'utilisateur.
- **Le poids.** GStreamer et ses greffons s'ajoutent à chaque application fabriquée. Proposition : seulement à celles
  dont le programme emploie `(vidéo)`, `en ligne de temps` ou l'aperçu (non mesuré).

## 6. Les étapes

| Étape | Contenu | Se vérifie |
|-------|---------|------------|
| H0 | Dans Le Clap du site : refuser un `.clap` d'une version inconnue. Hors de ce dépôt. | Dans le navigateur |
| H1 | **L'éprouvette** : `outils/eprouvette-montage/`, un programme C seul. Il lit un `.clap` version 1, le rend par GES, l'exporte en MP4. **Écrite le 3 décembre 2026** (`outils/eprouvette-montage/LISEZMOI.md`) et éprouvée sous Linux sans carte graphique : l'exemple se place comme Le Clap, se rend en 1080p plus vite que le film, se joue sans image sautée (`tests/eprouvette`). Reste l'essai qui compte : un vrai montage, sur la machine du monteur. | Sur la machine du monteur (Windows 11, RTX 5060 Ti) |
| H2 | Le `.clap` version 2, écrit dans `docs/` ; un programme GrymoiR qui lit la version 1 et écrit la version 2. **Fait le 1er décembre 2026, sans rien changer au langage : `docs/clap-2.md`, `projets/HyperClap`, `tests/clap-conversion`.** Reste : le convertir sur de vrais montages (l'exemple est écrit à la main d'après le code de Le Clap 1.0), et H0 avant qu'une version 2 circule. | Ici, par des essais |
| H3 | Le type `(vidéo)` et ses parties. **Fait : grammaire 3.68, § 15.11.** Le champ garde le chemin, pas le contenu (décision du 1er décembre 2026 : un rush dépasse la limite de 1 Go d'un fichier en base). Reste : `le nombre de pistes son`, avec H8 ; le bouton qui parcourt le disque, avec H5. | Ici |
| H4 | L'annulation. **Fait : grammaire 3.67, § 22.30.** | Ici (cœur et atelier sans écran) |
| H5 | L'aperçu ; le moteur derrière son interface. **Fait : grammaire 3.76, § 22.32 ; atelier 1.34.** Décision du 3 décembre 2026 : l'aperçu nomme ses champs (le fichier, l'entrée, la vitesse, la cadence). Reste : la vitesse appliquée, les fondus, les titres, l'essai à l'œil sur la machine du monteur. | Atelier ; à l'œil sur une vraie machine |
| H6 | `, en ligne de temps` et ses événements. **Le cœur est fait : grammaire 3.69, § 22.31** (la présentation, `Quand on déplace`, `Quand on retaille`, les valeurs d'arrivée, les gestes de scénario). `retaille` remplace le `raccourcit` de la proposition : un bord tiré allonge aussi. L'élément dessiné est écrit le 2 décembre 2026 (`src/atelier/ligne_temps.cpp`, `docs/atelier.md` 1.29), compilé et essayé le 3 avec Qt 6.4.2 sans écran (1.31), vu en capture ; reste à le voir et à le manier sur une vraie machine. Les repères et la tête de lecture n'y sont pas encore dessinés. | Atelier ; à l'œil |
| H7 | `projets/HyperClap`, puis l'application, dans son dépôt. **`projets/HyperClap` est une application GrymoiR depuis le 2 décembre 2026** (§ 6.1) : les entités d'un montage, l'écran du montage en ligne de temps qui permet d'annuler, les règles de Le Clap dans les deux événements ; l'import d'un `.clap` (version 2, ou version 1 convertie en passant) et son export, le même jour ; 60 scénarios (`tests/montage`). Reste : l'application dans son dépôt. | Ici, par des scénarios ; avec le monteur |
| H5 bis | **Le film** (3 décembre 2026, pour l'essai du monteur) : les fichiers du disque entrent dans la médiathèque (glissés, mesurés par `grym-film`), un montage importé se relie à ses fichiers, et le film sort en huit formats au choix (`docs/film.md`). Sans phrase nouvelle : `la sortie de la commande`. **Fait : atelier 1.37, grammaire 3.79 (§ 15.10).** Reste : ce que le moteur ne rend pas encore (`docs/film.md`, § 4), l'aperçu à hauteur du film, Windows éprouvé. | Ici, par des essais ; sur la machine du monteur |
| H8 | Les streams : pistes son multiples, longs rushes, calage par le son, correction de dérive. | Avec ses rushes |
| H9 | macOS et Linux. | Sur chaque système |

### 6.1 `projets/HyperClap` (H7, 2 décembre 2026)

Trois fichiers GrymoiR, sans rien changer au langage ni au cœur :

- `règles.grym`, des déclarations : six entités (`projet`, `média`, `piste`, `plan`, `titre`, `marqueur`), et les
  règles, en actions. `HyperClap.grym`, le programme : la liste des montages, l'écran du montage (`, en ligne de temps`,
  `permet d'annuler`) et ses deux événements, qui appellent `Déplacer` et `Retailler`. `import.grym` : l'import d'un `.clap` (§ 6.2) ; `export.grym` : son export (§ 6.3). `scenarios.grym` : 60 scénarios.
  Le convertisseur du `.clap` (H2) devient `convertir.grym`, toujours en console.
- **Le modèle.** Un projet a sa cadence (`« 30 »`, `« 30000/1001 »`) et ses pistes, rangées de 1 (en haut) à 5 : les
  titres, V2, V1 (la piste principale), A1 Musique, A2 Voix, comme Le Clap les montre. Un plan est tout ce qui se pose
  sur une piste : un média, un carton ou un titre (le texte d'un carton et d'un titre est un objet `titre`). La ligne
  de temps montre les plans du projet de l'écran, avec `le rang de la piste` pour première colonne.
- **Les règles, lues dans Le Clap 1.0** (`disposer()`, les gestes de la ligne de temps, `versV1()`, `versV2()`,
  `lier()`), en images : V1 aimantée (chaque plan part à la fin la plus tardive des plans d'avant, moins sa transition,
  plus son décalage, jamais avant le début du précédent plus 0,1 seconde) ; le décalage (glisser à droite : un noir ;
  à gauche : par-dessus le précédent ; avant le début du précédent : le plan change de place) ; les transitions (au
  plus la moitié du plus court des deux plans, annulées par un décalage positif) ; les plans liés, qui suivent leur
  plan de V1 à leur écart ; V1 vers V2 (la suite garde sa place) et V2 vers V1 (le trou se comble, la suite ne bouge
  que si le plan déborde) ; les bornes d'une retaille (le rush, 0,1 seconde, 0,2 seconde, une heure).
- **Les secondes de Le Clap** (0,1 s, 0,2 s, 3 s, 4 s, 3600 s) deviennent des images à la cadence du projet, à
  l'image la plus proche (`le compte d'images`). Une demi-durée de transition se compte en partie entière.
- **Écarts voulus avec Le Clap** (choix du 2 décembre 2026, à confirmer) : (1) un plan lâché sur une piste d'un autre
  genre est refusé, avec une phrase ; Le Clap ignore la piste et ne garde que le temps. (2) Le changement de place se
  décide sur le début lâché ; Le Clap regarde la position du pointeur, que la ligne de temps ne donne pas au programme.
  (3) Le seuil « avant le début du précédent » est strict, sans la tolérance de 0,05 seconde de Le Clap. (4) Une
  retaille qui change le début tire le bord gauche. (5) Un carton s'ajoute au bout de V1 ; Le Clap le place à la tête
  de lecture.
- **Contre-vérifié** par `tests/montage-reference.js` : il lit `disposer()`, `versV1()`, `versV2()` et `lier()` dans
  le fichier de Le Clap, à l'exécution (rien n'en est recopié dans ce dépôt), et rejoue les montages des scénarios :
  mêmes positions, image pour image (43 situations, et les fondus, les repères et la médiathèque des commandes). Les gestes à la souris de Le Clap vivent dans ses événements, pas dans
  des fonctions : pour eux, la référence vérifie la disposition de l'état écrit par la règle, pas la décision du
  geste. `tests/montage` le lance si `GRYM_LE_CLAP` désigne le fichier.
- **Les commandes** (2 décembre 2026), lues dans `couper()`, `supprimer()`, `dupliquer()` et `detacherSon()` de Le Clap :
  `Couper le plan et l'instant.`, `Dupliquer le plan.`, `Enlever le plan.`, `Détacher le son du plan.` ; à l'écran du
  montage, quatre boutons sur le plan choisi, et une zone « tête de lecture » (une image) pour la coupe, en attendant
  l'aperçu (H5). Couper sur V1 : la seconde moitié suit la première, la suite ne bouge pas, un plan lié au-delà de la
  coupe passe à la seconde moitié ; les fondus de la coupe tombent. Dupliquer : sur V1, la copie se range juste après,
  sans transition ni décalage ; ailleurs, elle part à la fin de l'original. Enlever : le plan va dans la corbeille, un
  plan qui le suivait perd son lien et reste où il est. Détacher : un son sur la dernière piste son, lié au plan s'il
  est sur V1 ; la vidéo devient muette ; un passage déjà détaché ne l'est pas deux fois. `tests/montage-reference.js`
  joue les quatre fonctions de Le Clap sur les mêmes montages.
- **Écarts voulus** (2 décembre 2026, à confirmer) : (6) Le Clap coupe à plus de 0,04 seconde des bords ; ici, à une
  image au moins. (7) Le Clap, sans plan choisi sous la tête, cherche un plan sous la tête de lecture ; ici, le plan est
  celui que l'on choisit. (8) « Déjà détaché » se juge à une image près ; Le Clap, à 0,05 seconde. (9) Un média dont on
  ne sait pas s'il a du son (`son` absent) se détache ; Le Clap le sait, il l'a décodé. (10) Le son détaché va sur la
  piste son au plus grand rang ; Le Clap, toujours sur A2 Voix.
- **Les fondus et les repères** (2 décembre 2026), lus dans `fonduEnchaine()`, `fonduNoir()` et les commandes
  `marqueur`, `marqPrec`, `marqSuiv` de Le Clap : `Enchaîner le plan.` pose une seconde de transition sur un plan de
  V1 qui a un précédent, ou l'ôte ; `Assombrir le montage.` ouvre le premier plan de V1 au noir en une seconde et
  ferme le dernier en une seconde et demie, le son au moins autant, ou ôte les deux noirs s'ils y étaient déjà (le
  son garde ses fondus) ; `Repérer le montage et l'instant.` pose « Repère n » (n : le nombre de repères plus un),
  `Ôter le repère.` l'enlève, `le repère avant` et `le repère après` d'une image mènent la tête de lecture. Cinq
  boutons de plus à l'écran du montage.
- **La médiathèque** (2 décembre 2026), lue dans `ajouterAuMontage()` et `retirerMedia()` de Le Clap : un écran des
  médias du montage, ouvert par le bouton « Médiathèque ». « Ajouter au montage » pose le média entier : une vidéo
  au bout de V1, une image aussi, pour 4 secondes, animée (le zoom), un son au bout de la piste Musique, à 60 %, une
  seconde de fondu entrant et deux de fondu sortant (jusqu'ici, `Ajouter au montage` refusait un son : écart corrigé).
  « Retirer », après confirmation, ôte le média et chaque plan qui s'en sert, pistes verrouillées comprises ; un plan
  qui suivait l'un d'eux perd son lien et reste où il est.
- **Pas encore** : faire entrer un fichier dans la médiathèque depuis l'écran (un champ `(vidéo)` à choisir : un
  scénario ne remplit pas une zone de fichier, et l'atelier n'est pas essayé ici) ; l'extrait choisi dans la
  médiathèque (touches I et O de Le Clap) ; le son glissé sur A2 Voix d'après son nom (mode complet de Le Clap) ; les
  repères dessinés sur la ligne de temps (atelier, H6) ; ôter un repère à l'écran (Le Clap : double-clic).
  Partout, la ligne de temps se montre encore en liste (H6).

### 6.2 L'import d'un `.clap` (H7, 2 décembre 2026)

- `Importer le fichier « bobine.clap », qui donne le projet.` ; à l'écran, la zone « fichier clap » et le bouton
  « Importer » de la liste des montages. La version 2 se lit telle quelle, la version 1 passe d'abord par le
  convertisseur (`clap.grym`), une autre version est refusée par une phrase.
- **Le modèle s'étend** à tout ce que `docs/clap-2.md` nomme : la clé (`id`) de chaque objet, les réglages d'un média,
  d'une piste, d'un plan, l'apparence d'un carton et d'un titre, les fontes (entité `fonte`). Ces champs sont
  facultatifs : absents, ils valent ce que Le Clap prend par défaut. Les groupes que seul le rendu lira (`retouche`,
  `placement`, `zoom_point`, `incrustation`, `effets_son`, `images_cles`) gardent leur JSON, octet pour octet.
- **Les pistes** se rangent les titres en haut, puis les images, la principale, les sons, chaque genre dans l'ordre de
  la liste ; une piste venue de Le Clap prend son nom (« V1 Vidéo »…). Une seule piste principale, sinon refus.
- **Les liens** se posent quand tous les plans existent. Un lien vers un plan absent se perd, comme dans Le Clap ; un
  plan lié retrouve sa place par son lien, pas par son `debut` : c'est ce que fait Le Clap à l'ouverture (il n'écrit
  jamais `_ld` dans un fichier). Dans `tests/clap/exemple-1.clap`, écrit à la main, le plan c4 est à 151 images mais
  son lien le met à 136 : l'import et Le Clap le mettent tous deux à 136 (`tests/montage-reference.js`).
- **Refus**, chacun par une phrase : un fichier d'une autre application, un montage sans projet ou sans nom, une
  version inconnue, aucune ou deux pistes principales, une piste d'un genre inconnu, un plan dont le média manque, un
  nom de montage déjà pris.
- **Limites** : depuis la grammaire 3.70, une propriété que `docs/clap-2.md` ne nomme pas est gardée et réécrite
  (§ 6.3) ; seul le convertisseur de la version 1 la perd ;
  un scénario ne sait pas remplir une zone `(fichier)` : le bouton « Importer » n'est éprouvé que vide.

### 6.3 L'export d'un `.clap` (H7, 2 décembre 2026)

- `Exporter le projet, qui donne le texte.` rend le `.clap` version 2 ; à l'écran du montage, le bouton « Exporter »
  l'écrit dans « <nom du montage>.clap » (les caractères `/ \ : * ? " < > |` remplacés par `-`), jamais par-dessus un
  fichier, et le signale.
- Un objet sans clé en reçoit une, la première libre (`m1`, `c1`…), écrite dans la base : un plan lié désigne son plan
  par elle. Un projet créé dans l'application a des pistes aux clés de Le Clap (`t`, `w`, `v`, `m`, `x`).
- **L'aller-retour** : un montage exporté puis réimporté a les mêmes plans, aux mêmes places, avec les mêmes réglages
  (scénario « exporter puis réimporter »). Ce qui change par rapport au fichier d'origine est écrit au § 9 de
  `docs/clap-2.md`.
- Rien ne se perd entre l'import et l'export d'une version 2 : les groupes du rendu repartent tels qu'ils sont entrés,
  et chaque objet garde dans son « surplus » les propriétés que `docs/clap-2.md` ne nomme pas. La question de langage
  est réglée par la grammaire 3.70 : `x en table`, `x en liste` lisent un JSON en valeurs, dont on parcourt les clés,
  et que `le JSON de` réécrit (§ 13.11 bis).


**Critères de l'éprouvette (H1), fixés avant de la lancer.** Un `.clap` réel du monteur rendu sans plan manquant ;
deux pistes vidéo en 1080p à 60 images par seconde lues sans image sautée ; un export plus rapide que la durée du
film ; l'encodeur NVIDIA employé (ou la preuve qu'il est absent de MSYS2) ; l'image montrée dans une fenêtre Qt. Un
critère manqué sans remède : on refait l'éprouvette avec MLT avant toute autre étape.

**Ce que l'environnement de Claude ne peut pas éprouver** : une carte graphique, Windows, un vrai rush. H1, H5, H6 et
H8 demandent chaque fois un essai sur une vraie machine, et le plan ne les dira faits qu'après.

H3, H4, H5 et H6 touchent `src/atelier/` ; H7 touche `projets/`. La règle « ne touche à rien sous `projets/`,
`vendor/` ni `src/atelier/` » est levée pour ce chantier (1er décembre 2026) ; `vendor/` reste intouché.

## 7. Les questions qui changent la logique du langage

**Toutes tranchées le 1er décembre 2026 : la proposition de chaque question est retenue** (`LISEZMOI.md`).

- **Q1. L'annulation se déclare-t-elle ?** Proposition : oui, par écran (`L'écran X permet d'annuler.`). Autre voie :
  toute application annule, sans phrase ; mais un bouton « Envoyer la facture » défait par Ctrl+Z surprendrait, et un
  envoi ne se défait pas.
- **Q2. Qu'est-ce qu'un geste annulé défait ?** Proposition : toutes les écritures d'un événement dans la base, et
  rien d'autre. Un événement qui a envoyé, imprimé ou écrit un fichier ne s'annule pas, et vide la pile (on ne
  remonte pas au-delà).
- **Q3. La pile d'annulation survit-elle à la fermeture ?** Proposition : non. Elle vit le temps de l'écran ouvert.
- **Q4. Le temps en images** (§ 3.2) plutôt qu'un type « durée » : c'est la décision du 29 septembre 2026 (« 3 mois »
  est une tournure, pas une valeur), appliquée au montage. À confirmer.
- **Q5. La règle au lâcher** (§ 3.3) : pendant le geste, l'élément montre un aimant simple (bords des plans, tête de
  lecture) sans consulter le programme. L'aimant montré peut donc différer d'un cheveu de la règle appliquée. Autre
  voie : la règle déclarée dans l'écran, que l'élément applique lui-même ; plus exact, plus de langage.
- **Q6. L'aperçu se déduit des plans** (§ 3.4) : il faut que GrymoiR sache quelles entités sont « le montage ».
  Proposition : la liste de la ligne de temps du même écran le dit ; l'aperçu sans ligne de temps est refusé. **Décidé le 3 décembre 2026** : l'aperçu suit la ligne de temps de son écran et nomme ses champs (3.76).

## 8. Hors du chantier, et pourquoi

- **L'étalonnage, les oscilloscopes, le multicam, les sous-titres** : après la première version, qui fait ce que Le
  Clap fait, plus les streams (H8).
- **La passerelle vers d'autres logiciels de montage** (OpenTimelineIO) : une sortie de plus du lecteur de H2, à
  décider quand il existera.
- **Le montage dans le navigateur** (`grym servir`) : Le Clap existe déjà pour cela.
- **La capture en direct et la diffusion** : GStreamer les permet ; aucun besoin dit.
- **Le nom** : « L'HyperClap » reste à vérifier auprès de l'IPI (Swissreg) et de l'EUIPO avant publication.
- **Le mode classe** (activités, fiches enseignant) : il est dans Le Clap et y reste ; l'application le reprendra dans
  son dépôt.
