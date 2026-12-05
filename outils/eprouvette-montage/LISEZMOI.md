# L'éprouvette du montage

Chantier 9, étape H1 (`docs/conceptions/9-hyperclap.md`, § 6). Un programme C seul, hors du langage, qui dit si GES
(GStreamer Editing Services) tient : il lit un `.clap` version 1 de Le Clap, place ses plans comme Le Clap
(`disposer()`), les confie à GES et rend le film en MP4.

## Construire

Il faut GES et les greffons de GStreamer.

- **Windows** (MSYS2, environnement UCRT64, comme l'atelier) :
  `pacman -S mingw-w64-ucrt-x86_64-gst-editing-services mingw-w64-ucrt-x86_64-gst-plugins-good mingw-w64-ucrt-x86_64-gst-plugins-bad mingw-w64-ucrt-x86_64-gst-plugins-ugly mingw-w64-ucrt-x86_64-gst-libav mingw-w64-ucrt-x86_64-pkgconf`
- **Ubuntu, Debian** : `sudo apt install libges-1.0-dev gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-plugins-ugly gstreamer1.0-libav gstreamer1.0-tools`

Puis, à la racine du dépôt : `outils/eprouvette-montage/construire`, qui fait `outils/eprouvette-montage/eprouvette`.

## Lancer

```
outils/eprouvette-montage/eprouvette montage.clap dossier-des-rushes                 vérifier : chaque média trouvé, chaque plan placé
outils/eprouvette-montage/eprouvette montage.clap dossier-des-rushes --plan          et la place de chaque plan, en secondes et en images
outils/eprouvette-montage/eprouvette montage.clap dossier-des-rushes film.mp4        rendre ; l'encodeur NVIDIA d'abord, s'il est là
outils/eprouvette-montage/eprouvette montage.clap dossier-des-rushes --lecture       jouer à sa vitesse, sans fenêtre, et compter les images sautées
```

Le dossier contient les médias sous le nom que Le Clap a gardé (la version 1 ne garde pas le chemin). `--encodeur
x264enc` force un encodeur ; `--hauteur 720` rend plus petit (1080 par défaut).

Ce que dit la sortie, critère par critère (§ 6 du plan) :

| Critère | La ligne qui répond |
|---|---|
| Un `.clap` réel rendu sans plan manquant | `Placés dans GES : n plans sur n (0 manquant(s), 0 refusé(s))` |
| Deux pistes vidéo en 1080p à 60 images par seconde lues sans image sautée | `Lecture : … 0 image(s) sautée(s)` (avec `--lecture`, sur un montage à 60 images par seconde qui a des plans sur V2) |
| Un export plus rapide que la durée du film | `Rendu : … fois plus vite que le film` |
| L'encodeur NVIDIA employé, ou la preuve qu'il est absent | `Encodeur : nvh264enc (NVIDIA)`, ou un autre nom ; `gst-inspect-1.0 nvh264enc` dit s'il existe |
| L'image montrée dans une fenêtre Qt | Pas ici : l'aperçu (H5) |

Le code de sortie : 0 tout va, 1 un plan manquant ou refusé ou une erreur, 3 un rendu plus lent que le film, 4 des
images sautées à la lecture.

## Ce qui n'est pas rendu

Une éprouvette mesure le moteur, pas la fidélité. Sont placés et rendus : les plans de V1 (deux qui se chevauchent
s'enchaînent en fondu), ceux de V2 en incrustation (`echelle`, `px`, `py`), les titres, les cartons (texte et fond uni),
les sons et leur volume. Le reste est compté et listé à la fin (`Pas rendu : …`) : la vitesse, les filtres, les
transformations, le zoom ciblé, le fond vert et l'écran partagé, les effets du son, les animations de titre, les fondus
au noir et du son, les transitions autres qu'un fondu, le zoom lent d'une image, les images clés, le motif d'un carton.

## Éprouvé

Le 3 décembre 2026, sous Linux (GStreamer 1.24.2, sans carte graphique, encodeur x264enc) : l'exemple
`tests/clap/exemple-1.clap`, avec des médias fabriqués (une vidéo de 1920x1080, puis de 320x180), se place comme
dans Le Clap et `projets/HyperClap`, se rend en 1080p de 1,1 à 1,2 fois plus vite que le film (25,3 s en 21 à 23 s) et
se joue en 1080p sans image sautée ; `tests/eprouvette` le refait à
chaque `make test` où GES est installé. **Pas éprouvé** : Windows, la carte NVIDIA, un vrai montage, 60 images par
seconde.
