# Les vidéos des essais

De vrais fichiers, minuscules (un fond gris, quelques images), fabriqués le 1er décembre 2026 par ffmpeg 6.1.1. Ils
servent à `tests/test_video.c` et à `tests/video` ; les mesures attendues sont celles que ffprobe en lit.

| Fichier | Ce qu'il porte | Commande (après `ffmpeg -bitexact -fflags +bitexact`) |
|---|---|---|
| `a25.mp4` | 50 images, 32 × 18, 25 images par seconde, une piste son | `-f lavfi -i color=c=gray:s=32x18:r=25 -f lavfi -i anullsrc=r=8000:cl=mono -t 2 -c:v libx264 -preset ultrafast -pix_fmt yuv420p -c:a aac -b:a 8k -shortest` |
| `b2997.mov` | 30 images à 30000/1001 | `-f lavfi -i color=c=gray:s=32x18:r=30000/1001 -frames:v 30 -c:v libx264 … -an` |
| `c60.mkv` | 60 images à 60, deux pistes son | deux `anullsrc`, `-map 0 -map 1 -map 2 -t 1 -c:a libopus -b:a 6k` |
| `d24.webm` | 12 images, 48 × 32, 24 images par seconde (VP8) | `-c:v libvpx -b:v 20k -an` |
| `e50-fragments.mp4` | 25 images à 50, en cinq fragments de 5 images | `-g 5 -movflags +frag_keyframe+empty_moov+default_base_moof` |
| `f-debut.mp4` | 10 images à 25, l'en-tête avant les images | `-movflags +faststart` |
| `i-saute.mp4` | 75 images pour 1,98 seconde à 50 : une image sur deux manque dans la seconde moitié | `-t 2 -vf "select='lt(n,50)+not(mod(n,2))*gte(n,50)'" -fps_mode vfr -g 50` |
| `g-son-seul.m4a` | un son seul, dans un conteneur MP4 : refusé | `-c:a aac -b:a 8k` |
| `h-son-seul.webm` | un son seul, dans un conteneur WebM : refusé | `-c:a libopus -b:a 6k` |
