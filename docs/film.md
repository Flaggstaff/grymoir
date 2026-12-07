# grym-film : le moteur du film

Version 0.1, rédigée le 3 décembre 2026. Chantier 9 (`docs/conceptions/9-hyperclap.md`).
Toute modification passe par une révision numérotée.

`grym-film` mesure un média et rend un montage en film. C'est le moteur de l'éprouvette
(`outils/eprouvette-montage`, étape H1), devenu celui de l'application : GES (GStreamer Editing Services) derrière
notre propre couche (`src/atelier/moteur_film.cpp`), et une ligne de commande (`src/atelier/grym-film.cpp`). Il se
construit avec l'atelier quand GES est là, et se pose à côté de lui.

Un programme GrymoiR l'appelle par une phrase qui existe déjà, `la sortie de la commande « grym-film » avec les
arguments` (grammaire, § 15.10). Aucune phrase nouvelle : le langage ne sait rien du film.

## 1. Mesurer

```
grym-film mesurer fichier [cadence]
```

Rend sur une ligne un JSON : `genre` (« vidéo », « image » ou « son »), `images` (la durée, comptée à la cadence
donnée, « 30 » ou « 30000/1001 » ; 30 sans elle ; 0 pour une image), `millisecondes`, `largeur`, `hauteur`, `cadence`
(celle du fichier), `pistes_son`, `codec_image`, `codec_son`, `taille` (octets), `nom`.

Tout ce que GStreamer lit se mesure : c'est plus large que le type `(vidéo)` du langage (§ 15.11), qui ne connaît que
MP4, MOV, MKV et WebM. La durée est celle du fichier entier : si son son dépasse ses images de quelques
millisecondes, elle les compte.

Un fichier absent : « « x.mp4 » est introuvable. » Un fichier qui n'est pas un média : « « note.txt » n'est ni une
vidéo, ni une image, ni un son que GStreamer sache lire. » Code de sortie 1.

## 2. Les sorties

```
grym-film sorties
```

Liste, un par ligne, les formats dont cet ordinateur a les encodeurs.

| Format | Fichier | Images | Son |
|---|---|---|---|
| MP4 H.264 | .mp4 | H.264 | AAC |
| MP4 H.265 | .mp4 | H.265 (HEVC) | AAC |
| MP4 AV1 | .mp4 | AV1 | AAC |
| MOV ProRes | .mov | Apple ProRes | PCM 16 bits |
| WebM VP9 | .webm | VP9 | Opus |
| WAV | .wav | (son seul) | PCM 16 bits |
| MP3 | .mp3 | (son seul) | MP3 |
| FLAC | .flac | (son seul) | FLAC |

**Les réglages** s'écrivent en mots, séparés par des virgules : le format, puis au choix les lignes (`1080p`, de 120 à
4320 ; `4K` vaut `2160p`), la qualité (`légère`, `standard`, `haute`, `maître`) et `logiciel`. Sans eux :
`MP4 H.264, 1080p, standard`. Exemples : `MOV ProRes, 2160p`, `MP4 H.265, 1440p, haute`, `WAV`.

- **Les lignes** sont celles du petit côté du film ; l'autre côté suit le format du projet (16:9 ou 9:16). La cadence
  est celle du projet.
- **La qualité** règle le débit des images. `standard`, en H.264 jusqu'à 30 images par seconde : 2,5 Mbit/s à 480
  lignes, 5 à 720, 8 à 1080, 16 à 1440, 40 au-delà ; une fois et demie au-dessus de 30 images par seconde. `légère` :
  0,6 fois ; `haute` : 2 fois ; `maître` : 4 fois. H.265 et VP9 : 0,7 fois ces débits ; AV1 : 0,6 fois. Les valeurs de
  `standard` sont celles que YouTube recommande pour un envoi (aide de YouTube, « paramètres d'encodage recommandés »),
  **citées de mémoire, non revérifiées le 3 décembre 2026**. Le ProRes n'a pas de débit réglable ici : la qualité n'y
  change rien.
- **L'encodeur** : celui de la carte graphique d'abord, s'il existe (NVIDIA `nvh264enc`, AMD `amfh264enc`, Intel
  `qsvh264enc`, puis `vah264enc`), sinon le logiciel (`x264enc`). `logiciel` écarte la carte graphique. La fenêtre du
  rendu nomme l'encodeur employé. **Aucun encodeur de carte graphique n'a été éprouvé** : la machine d'essai n'en a
  pas.

## 3. Rendre

```
grym-film rendre montage.clap sortie « réglages » [--attendre] [--feuille]
```

- `montage.clap` est un `.clap` **version 2** (`docs/clap-2.md`), celui qu'écrit `projets/HyperClap/export.grym`. Une
  version 1 est refusée : l'application l'importe d'abord.
- Chaque média porte son `chemin`. Un chemin relatif part du dossier de travail ; `~/` du dossier de l'utilisateur. Un
  média employé sans chemin, ou dont le fichier manque, arrête tout : « Des médias sont à relier, leur fichier
  manque : a.mp4, b.wav. »
- `sortie` est le nom du film. L'extension suit le format : `film`, `film.mp4` et `film.mov` rendus en WebM donnent
  `film.webm`. **Un film n'est jamais écrasé** : `film (2).mp4`. Le film s'écrit sous un nom provisoire
  (`.partiel`), et ne prend le sien qu'une fois entier ; un rendu arrêté ne laisse rien.
- Sans option, la commande vérifie tout, lance le rendu **dans sa propre fenêtre**, aux couleurs du banc de montage (l'avancement, le temps restant,
  « Annuler », puis « Ouvrir le dossier ») et rend la main : la commande d'un programme GrymoiR a trente secondes
  (§ 15.10), un film en demande davantage, et le montage reste libre pendant ce temps.
- `--attendre` rend sans fenêtre et ne revient qu'à la fin (les essais, un script).
- `--feuille` : `montage.clap` est une feuille de rendu que l'application **va** écrire. `Enregistrer` (§ 15.2)
  n'écrit qu'à la fin de l'événement, donc après la commande : celle-ci ôte une feuille qui traînerait d'un rendu
  d'avant, la fenêtre attend la nouvelle (vingt secondes au plus), la lit et la retire. Les refus qui demandent le
  montage se disent alors dans la fenêtre, pas dans l'application.

`grym-film verifier montage.clap` lit et place le montage sans rien rendre : chaque plan, sa piste, son début et sa
durée en images.

**La sonie** *(0.16)*. `grym-film sonie fichier` mesure la sonie intégrée d'un son, d'une vidéo, ou d'un montage entier
(`.clap` : son son est d'abord rendu en WAV, dans un dossier provisoire), et écrit `{"crete":-20.01,"lufs":-20.02}` :
la sonie en LUFS selon UIT-R BS.1770-4 (le son mis à 48 kHz en stéréo, pondération K, blocs de 400 ms qui se recouvrent
aux trois quarts, porte absolue à −70 LUFS, porte relative à −10 LU), `null` pour un silence ; la crête, la plus grande
valeur d'un échantillon, en dBFS (pas la crête vraie, entre les échantillons). Dans les réglages d'un rendu,
`sonie -14` (de −40 à 0 LUFS ; refus : « La sonie visée va de −40 à 0 LUFS : « sonie -60 » n'y est pas. ») mesure
d'abord le montage, puis le rend avec le gain qui l'amène à cette sonie, sur tout son son ; le gain s'arrête là où la
crête atteindrait −1 dBFS (il n'y a pas de limiteur), et le compte rendu le dit : « Sonie mesurée : −20,0 LUFS, crête
−20,0 dBFS ; gain de + 6,0 dB, vers −14,0 LUFS. ». La fenêtre du rendu dit « Mesure de la sonie du montage… » le temps
de la mesure (elle ne répond pas pendant ce temps-là), puis la même phrase à la fin.

## 3 bis. Dessiner

```
grym-film dessiner fichier dossier
```

Ce que la ligne de temps dessine sur un plan (grammaire 3.136, § 22.31), calculé comme Le Clap le fait (`vignettes()`,
`cretes()`) et écrit dans `dossier`, créé s'il manque :

- **Une vidéo** : N vignettes, N = durée ÷ 1,5 s arrondi, borné de 2 à 16 ; la vignette i est l'image à i × pas + pas ÷ 2
  (pas = durée ÷ N), au plus 0,05 s avant la fin, cherchée exactement ; 64 points de haut, la largeur du rapport de
  l'image (au moins 24). Elles vont côte à côte dans `vignettes.png`.
- **Une image** : une vignette, l'image même, à la même hauteur.
- **Un son, ou une vidéo qui en a** : une crête par centième de seconde, la plus grande valeur absolue des
  échantillons sur tous les canaux, de 0 à 1, rendue en octet (× 255), dans `cretes.bin`. Le son est lu en entier, sans
  les images, aussi vite que la machine décode ; un rush de plusieurs heures prend le temps de son décodage.
  Le Clap ne lit qu'un échantillon sur deux de chaque canal ; ici, tous.
- `dessin.json`, écrit en dernier, dit ce qui a été fait ; la commande l'écrit aussi sur sa sortie :
  `{"cretes":603,"genre":"vidéo","hauteur":64,"largeur":114,"pas":1505,"son":true,"vignettes":4}` (`pas` en
  millisecondes). Un second calcul dans le même dossier remplace le premier.
- Un fichier absent, illisible, ou dont les images ne se lisent pas : rien n'est écrit d'utile, la commande le dit et
  rend 1.
- Sans plate-forme graphique (`QT_QPA_PLATFORM` vide) : la commande n'en a pas besoin, les vignettes s'assemblent
  sans `QPainter`.

L'atelier lance cette commande en arrière-plan, un fichier à la fois, et garde le dossier dans le cache de
l'utilisateur (`src/atelier/dessins.cpp`), sous une clé faite du chemin, de la taille et de la date du fichier.

## 4. Ce qui est rendu

Le placement est celui de `projets/HyperClap` (« disposer », `règles.grym`), refait ici en images : la piste principale
aimantée, les transitions, les décalages, les plans liés.

Rendus : les plans de la piste principale (deux plans qui se chevauchent s'enchaînent en fondu) ; les pistes d'images
en incrustation (`echelle`, `px`, `py`) ; le cadre `remplir` ; les images fixes ; les titres (texte, seconde ligne,
encre, taille, position haut, centre ou bas, fondu) ; les cartons (texte, fond uni) ; la vitesse d'un plan, son
compris, à hauteur constante ; les sons, le volume du plan et de la piste, les coupures ; les fondus du son ;
l'ouverture et la fermeture au noir ; la piste des titres cachée.

Rendus depuis le 4 décembre 2026, calculés comme Le Clap les dessine (`cssEffets`, `dessinerBrut`, `detourer`) :

- **la retouche** : la lumière, le contraste et la saturation, avec la part de ces trois réglages dans chaque filtre
  (« vif », « délavé », « noir et blanc », « dramatique » en entier), composés en un seul `videobalance` ; le flou
  (`gaussianblur`, 24 points pour une image large de 1280) ;
- **le placement** : le zoom et le décalage, autour du centre, sur la piste principale comme en incrustation ; la
  rotation (`rotate`) ;
- **le fond vert** (`alpha`) : tout ce qui est, en couleur, à moins de 8 + tolérance × 110 de la clé disparaît.

- **les effets du son** (`chaineEffets`) : le gain en décibels (`audioamplify`), la hauteur en demi-tons sans changer la
  durée (`pitch`), l'effet radio (un passe-bande de 1 000 à 2 890 Hz, puis × 2,2), l'écho (`audioecho`) ;
- **les transitions de V1** (`dessinerV1`), depuis le 6 décembre 2026 (film 0.12) : le plan qui entre et celui qui sort
  se chevauchent le temps de la transition, k allant de 0 à 1. « fondu » : le second s'allume de k sur le premier, qui
  ne s'éteint pas (le `CROSSFADE` de GES assombrissait le milieu : il passe à `FADE_IN`) ; « noir » : le premier
  s'éteint en une demi-transition, le second s'allume dans l'autre ; « balayage » : le second se découvre de gauche à
  droite ; « volet » : de haut en bas ; « glisser » : il entre par la droite ; « pousser » : de même, et il pousse le
  premier vers la gauche ; « zoom » : il grandit de 0,55 à 1 autour du centre en s'allumant ; « iris » : il s'ouvre du
  centre ; « flou » : il s'allume en sortant d'un flou de 22 points, le premier entre dans le même flou. Les
  mouvements passent par des images clés sur la place et la taille du plan, douze par transition ;
- **les animations d'un titre** (`etatAnim`), depuis le 6 décembre 2026 (film 0.13) : à l'entrée et à la sortie, sur la
  durée de l'animation (`duree_animation`, 0,6 seconde sans elle, au plus la moitié du titre). Fondu ; glisse à gauche
  ou à droite (40 % de la largeur) ; monte ou descend (20 % de la hauteur) ; zoom (de 0,3 à 1) ; rebond (qui dépasse sa
  taille avant de s'y poser) ; machine à écrire (les lettres l'une après l'autre, le bandeau entier). L'échelle se prend
  autour du centre du bandeau. Les mouvements passent par des images clés sur l'image du titre, une par image du film ;
  la machine à écrire pose une image par nombre de lettres. Un titre animé ignore son fondu, comme dans Le Clap ;
- **le reste de la retouche** (`dessinerExtrait`), depuis le 6 décembre 2026 (film 0.14), par un petit élément de
  GStreamer que le moteur enregistre lui-même, `grymvoile` (aucun greffon à livrer) : le sépia des filtres (`sepia()` de
  CSS : « chaud » 0,22, « sépia » 0,85, « vieux film » 0,55), leur voile de couleur (« chaud », « froid », « nuit »,
  « rêve » : chaque point vers la couleur, de sa part), la température (un voile orangé ou bleuté de |temp| × 0,24),
  la mosaïque (des carreaux de (4 + m × 44) points pour 1280 de large, de la couleur moyenne), la vignette (un dégradé
  radial vers 35 % + v × 60 % de noir ; « vieux film » : 0,55) ;
- **le zoom lent d'une image** (« zoom », `dessinerBrut`) : × (1 + 0,12 p) sur le plan, décalée de 3 % de la largeur
  (vers la droite ou la gauche selon la première lettre de la clé du plan) et de 2 % de la hauteur vers le haut ;
- **le zoom sur un point** (`progresZoomPoint`) : le point vient au centre en grandissant jusqu'à z, en douceur
  (3p² − 2p³), sur la montée, puis tient, puis revient s'il le faut ;
- **les cartons, dessinés** (`dessinerCarton`) : le fond, le motif (« degrade », « cadre »), le texte de 78 unités et la
  seconde ligne de 34, comme les titres : par Qt, posés comme une image fixe, opaque ;
- **les titres, dessinés** (`dessinerTitre`) : le texte de 54 unités et la seconde ligne de 28 (une unité : le petit côté
  ÷ 720), à leur position (haut, centre, tiers, libre, sinon bas), sur leur bandeau ou leur ombre. Qt dessine l'image du
  titre, transparente autour, et le moteur la pose comme une image fixe. Il faut pour cela que Qt puisse écrire : la
  fenêtre du rendu, ou `QT_QPA_PLATFORM=offscreen` avec `--attendre` ; sinon le titre de GES, à la taille approchée.

**Approchés** : le sépia vient après la lumière, le contraste et la saturation, chez Le Clap avant eux (quelques
niveaux d'écart) ; la mosaïque et la vignette se calculent sur l'image du média, pas sur l'écran : pour une image qui
ne le remplit pas, les carreaux partent de son coin, et la vignette suit son cadre ; l'iris s'ouvre en rectangle, pas en cercle ; le balayage et le volet découpent le plan dans son propre
cadre, qui n'est l'écran que s'il le remplit ; le flou d'une transition s'arrête à 20 points comme les autres ; une
transition sur un plan accéléré ou ralenti n'est pas vérifiée par un essai. Une image tournée tourne dans son cadre, ses coins y sont coupés, et ce qui se découvre est noir ; la
douceur du fond vert suit un angle autour de la teinte de la clé, pas une distance, et son rayon s'arrête à 64 ; un flou
s'arrête à 20 points ; les polices de Le Clap ne sont pas embarquées (une police sans empattement, grasse), et l'ombre d'un
titre n'a pas son flou ; l'effet radio est un filtre de Tchebychev, pas le filtre de Le Clap. La hauteur du son n'est pas
vérifiée par un essai.

**Refusé** : un titre qui commence en même temps qu'un autre sur la même piste (« Plan refusé »).

**Pas encore rendus**, comptés et nommés à la fin de chaque rendu : le reflet vert des bords d'un fond vert, la
distorsion du son ; un zoom lent ou un zoom sur un point d'un média dont la taille est inconnue ; un
genre de transition que le moteur ne connaît pas est rendu en fondu enchaîné, et nommé à la fin du rendu ; une
animation de titre inconnue n'anime rien, et elle est nommée de même. Sans Qt pour dessiner (le titre de GES), un
titre n'est pas animé.

La taille et la place des cartons sont **approchées** (un corps de 9 % du petit côté, police « Sans » grasse). L'aperçu de l'atelier a deux formes (grammaire, § 22.32) : `l'aperçu de la ligne de temps, avec …` ne lit que le fichier,
l'entrée, la vitesse et la cadence de chaque plan ; `l'aperçu du film, d'après …` (3.100) passe par ce moteur, et montre
ce qu'il rend.

## 5. Dans une application

`projets/HyperClap/film.grym` : `Mesurer` appelle `grym-film mesurer`, `Ranger le fichier` en fait un média ; l'écran
du film compose les réglages et appelle `grym-film rendre … --feuille`. L'atelier lance la commande depuis le dossier
où le programme écrit ses fichiers, et cherche `grym-film` à côté de lui avant le `PATH` (atelier 1.37).

## 6. GStreamer embarqué (Windows)

`outils/windows/embarquer-gstreamer` pose à côté de l'exécutable `grym-film.exe`, `gst-plugin-scanner.exe` et, dans
`lib/gstreamer-1.0`, tous les greffons de GStreamer installés dans MSYS2 ; `./paquet-windows` et `outils/fabriquer-ci`
l'appellent, puis recopient les bibliothèques dont ces greffons dépendent. Au démarrage, l'atelier et `grym-film`
dirigent GStreamer vers ce dossier (`src/atelier/gst_environnement.h`) ; son registre va dans le cache de
l'utilisateur. Sans ce dossier (Linux, macOS), GStreamer du système sert.

**Rien de cela n'a tourné sous Windows** au 3 décembre 2026 : écrit d'après la disposition des paquets de MSYS2, à
éprouver par l'intégration continue puis sur une vraie machine. macOS et Linux n'embarquent pas GStreamer : l'AppImage
et le `.dmg` d'une application n'ont ni aperçu ni film.

## 7. Essais

`tests/film` (63 essais sur une machine qui a tous les encodeurs logiciels ; dans `make test` quand `construction/grym-film` existe, sauté sinon) : mesurer, les sorties, le placement
(les mêmes places que l'éprouvette et que `projets/HyperClap`), les refus, le rendu en MP4 H.264 relu en entier, le film
jamais écrasé, le WAV, puis chaque autre format offert par la machine, la feuille de rendu. `tests/test_atelier.cpp` :
`projets/HyperClap` de bout en bout dans l'atelier, du fichier glissé au film écrit, deux fois.

`tests/film-son` (15 essais) : le gain, l'effet radio et l'écho, sur le niveau du son rendu ; `grym-film son`, le son d'un passage en WAV.

`tests/film-sonie` (13 essais) : la sonie d'un sinus de 1 kHz à −20 et à −6 dBFS, d'un montage, avec le volume d'un plan ;
un rendu à −14 LUFS mesuré après coup ; la crête qui borne le gain ; les refus.

`tests/film-dessin` (40 essais, dans `make test` aux mêmes conditions) : les vignettes et les crêtes d'une vidéo rouge puis
bleue dont le son est un silence puis un la, d'une vidéo muette, d'un son et d'une image ; les refus.

`tests/film-transitions` (30 essais, dans `make test` aux mêmes conditions) : les neuf transitions sur deux images
unies, vérifiées sur des points de l'image calculée à la moitié de la transition, puis aux trois dixièmes ; un genre
inconnu, rendu et nommé dans le bilan.

`tests/film-titres-animes` (23 essais, dans `make test` aux mêmes conditions) : chaque animation sur un titre vert posé
sur du rouge, mesurée par l'étendue du bandeau (une ligne ou une colonne de l'image) à un instant choisi de l'animation,
comparée au titre en place ; la machine à écrire par le compte des points blancs ; le fondu ignoré d'un titre animé ;
la durée par défaut ; une animation inconnue.

`tests/film-effets` (18 essais, dans `make test` aux mêmes conditions) : le sépia et le voile des filtres, la
température, la vignette, la mosaïque, le zoom lent, le zoom sur un point, les motifs d'un carton, sur des points
calculés d'après Le Clap.

`tests/film-image` (32 essais, dans `make test` aux mêmes conditions) : la retouche, le placement, le fond vert et les titres dessinés, vérifiés sur les
points du film rendu, à partir d'images unies.

## Journal

| Version | Date | Changement |
|---|---|---|
| 0.1 | 2026-12-03 | Première rédaction, avec `grym-film`, `projets/Montage/film.grym` et leurs essais |
| 0.2 | 2026-12-04 | Le film rend la retouche (lumière, contraste, saturation, flou, la part des filtres qui s'y ramène), le placement (zoom, décalage, rotation) et le fond vert ; `tests/film-image` |
| 0.3 | 2026-12-04 | Les effets du son (gain, hauteur, radio, écho) ; les titres dessinés comme dans Le Clap, bandeau compris ; `tests/film-son` |
| 0.4 | 2026-12-04 | `Rendu::monter` : le montage confié à GES sert aussi à l'aperçu du film (grammaire 3.100) |
| 0.5 | 2026-12-04 | Les titres dessinés se gardent d'un montage à l'autre (`Film::titres_dessines`, pour les essais) |
| 0.6 | 2026-12-04 | L'arrêt sur image : `grym-film figer film.mp4 image cadence` écrit « arret-<nom>-<image>.png » à côté de la vidéo et dit son chemin (`Film::figer` : `playbin`, saut exact, l'image du puits) ; refus dits pour un fichier absent, une image après la fin, un fichier qui n'est pas une vidéo ; `tests/film-arret` |
| 0.7 | 2026-12-05 | `grym-film image montage.clap image lignes sortie.png` : la capture d'une image du montage entier. `GRYM_FILM_JOURNAL=fichier` : le rendu lancé à part y écrit ses sorties. Sous macOS (GStreamer 1.28), le rendu dans sa fenêtre n'aboutit pas encore : `tests/film` l'affiche en avertissement, avec le journal |
| 0.8 | 2026-12-05 | `grym-film` recompose les accents de ses arguments : macOS les passe décomposés d'un programme à l'autre, et « légère » devenait un « format de sortie inconnu » ; c'est ce qui empêchait le rendu dans sa fenêtre sous macOS (le journal de la fenêtre l'a dit). L'avertissement propre à macOS de `tests/film` est retiré : l'essai y compte de nouveau |
| 0.9 | 2026-12-05 | `grym-film` lit « ~/ » en tête d'un argument comme le dossier de l'utilisateur, ainsi que le font un programme GrymoiR et un « .clap » : la voix off que L'HyperClap garde dans « ~/HyperClap/Voix » se mesure par ce chemin. Essai : `tests/film-arret` (16). |
| 0.10 | 2026-12-06 | `tests/film-image` échouait par moments (trois fois sur huit le 5 décembre, une fois sur huit le 6), sans que le film y soit pour rien : c'est le décodeur de l'essai, `avdec_h264` (gst-libav), qui s'arrêtait sur une assertion (`gst_ffmpegviddec_video_frame: assertion failed: vmeta->width == GST_VIDEO_INFO_WIDTH (info)`) en relisant le film rendu, environ une relecture sur quarante (4 sur 150, mesuré sous Linux avec GStreamer 1.24.2 ; l'essai relit quatorze films). Avec `direct-rendering=false` : 0 arrêt sur 150 relectures, et `tests/film-image` réussit seize fois sur seize. Les trois essais qui relisent un film (`tests/film-image`, `tests/film`, `tests/eprouvette`) portent ce réglage. Le moteur n'est pas changé. Non mesuré : la même relecture sous macOS, et si un film de L'HyperClap lu par ce décodeur dans l'application peut s'arrêter de même. |
| 0.11 | 2026-12-06 | `grym-film dessiner fichier dossier` (§ 3 bis) : les vignettes et les crêtes d'un média, pour la ligne de temps (grammaire 3.136). `Film::dessiner`, `vignettes_video`, `cretes_du_son` (un `playbin` qui ne lit que le son ; sa sortie d'images reçoit un `fakesink` : laissé à lui-même, il en choisissait une, et sous Linux la sortie DirectFB tombait, comme noté dans `video_son.h`). Essai : `tests/film-dessin` (40). |
| 0.12 | 2026-12-06 | Les transitions de V1, calculées comme `dessinerV1` de Le Clap (§ 4). `Plan` garde la durée, le genre et le plan d'avant ; `Anime` et `animer` posent les images clés (alpha, posx, posy, width, height) et le sigma d'un `gaussianblur` ; la transition de GES reçoit son `vtype` (`FADE_IN`, ou un volet SMPTE pour le balayage et le volet, bord nul). Essai : `tests/film-transitions` (30). Non vu : le rendu sous macOS et Windows. |
| 0.13 | 2026-12-06 | Les animations d'un titre, calculées comme `etatAnim` et `dessinerTitre` de Le Clap (§ 4). `dessiner_titre` écrit une partie des lettres et rend le centre du bandeau ; `etat_anim` ; le titre animé reçoit ses images clés (alpha, posx, posy, width, height), ou une image par nombre de lettres. Le `.clap` version 2 gagne `duree_animation` (`docs/clap-2.md`). Essai : `tests/film-titres-animes` (23). Non vu : le rendu sous macOS et Windows. |
| 0.14 | 2026-12-06 | Le reste de la retouche (sépia et voile des filtres, température, mosaïque, vignette) par l'élément `grymvoile`, enregistré par le moteur ; le zoom lent d'une image et le zoom sur un point, par images clés ; les cartons dessinés par Qt, motifs compris (opaques : un PNG RGBA arrêtait le rendu en ProRes) ; des tailles paires dans les images clés. `grym-film son fichier entrée sortie cadence` (le son d'un passage pour les sous-titres) ; `grym-film image` prend le dossier des chemins relatifs en cinquième argument (la capture de l'atelier passe par lui). `image_du_montage` attend la fin du saut avant d'arrêter son tuyau. Essais : `tests/film-effets` (18), `tests/film-son` (15). Non vu : le rendu sous macOS et Windows. |
| 0.15 | 2026-12-07 | Les images clés d'un plan (`images_cles`, `docs/clap-2.md` 0.6) : la place de l'incrustation (`px`, `py`), son échelle, l'opacité et le volume. `Anime` garde les clés par réglage ; `valeur_cle` interpole, en ligne droite ou adoucie (3q² − 2q³, 12 pas par pente : GES relie les points en ligne droite) ; une place animée se recalcule comme une incrustation, sur toute piste d'images, aux valeurs de l'instant ; l'opacité multiplie le noir et les transitions ; le volume remplace celui du plan, multiplié par celui de la piste et par les fondus du son. Une clé d'un réglage inconnu est comptée. Essai : `tests/film-images-cles` (20). Non vu : le rendu sous macOS et Windows |
| 0.16 | 2026-12-07 | La sonie (§ 3) : `grym-film sonie fichier` (un son, une vidéo, un montage), en LUFS selon BS.1770-4 (`CompteurSonie`), et sa crête ; `sonie -14` dans les réglages d'un rendu, qui mesure le montage puis applique à tout son son le gain qui l'y amène, borné pour que la crête ne dépasse pas −1 dBFS (`Reglages::sonie`, `gain_db`, `gain_vise`). Essai : `tests/film-sonie` (13). Non vu : sous macOS et Windows ; la crête vraie n'est pas mesurée |
