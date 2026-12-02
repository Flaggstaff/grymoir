#pragma once
// Le son d'une vidéo (grammaire § 15.7, 3.71) : une zone (son) accepte une vidéo MP4, MOV ou M4V ; son son en est tiré au
// moment du choix, lu sur le disque piste par piste, sans charger les images, puis allégé en MP3 (§ 15.8, « en MP3 »).
// Seule la piste son passe par le décodeur de Qt : sous Linux, le moteur GStreamer de Qt 6.4.2 tombe (erreur de
// segmentation, dans libfusion, la sortie DirectFB) quand on lui donne un MP4 qui porte aussi des images (vu le 2 décembre
// 2026, tests/videos/a25.mp4 et une vidéo de 5 secondes), alors qu'un M4A sans image passe.
#include <QByteArray>
#include <QString>
#include <functional>

class QIODevice;

// Une vidéo du conteneur ISO (MP4, MOV, M4V) qui porte des images : sa marque « ftyp » ou « moov », et une piste « vide ».
bool conteneur_iso(const QByteArray &debut);
bool porte_des_images(QIODevice *d);

// La piste son d'un conteneur ISO, rendue en un flux que le décodeur lit seul : AAC en ADTS (« .aac »), ou MP3 tel quel.
// Vide en cas d'échec, `erreur` dit pourquoi en français (« Cette vidéo n'a pas de son. »).
// `secondes`, s'il est donné, reçoit la durée de la piste ; `lu` la part lue (0 à 1), et rendre faux arrête (« Annulé. »).
QByteArray piste_son(QIODevice *d, QString *erreur, double *secondes = nullptr, const std::function<bool(double)> &lu = {});

// Le son d'une vidéo, choisie dans une zone (son) : la piste son, décodée, puis encodée en MP3 (64 kbit/s, mono, 16 kHz).
// Vide en cas d'échec, `erreur` dit pourquoi. Le fichier est lu sur place : rien n'en est chargé que la piste son.
// `avance` reçoit l'étape (« Lecture de la vidéo… ») et la part faite du tout (0 à 1) ; rendre faux arrête (« Annulé. »).
QByteArray son_d_une_video(const QString &chemin, QString *erreur,
                           const std::function<bool(const QString &, double)> &avance = {});

// Les extensions qu'une zone (son) accepte en plus des sons : « mp4 », « mov », « m4v ».
bool extension_video(const QString &chemin);

// Ce qu'une zone (son) reçoit d'un fichier choisi : un son, tel quel ; une vidéo, son son en MP3, nommé comme elle avec
// « .mp3 » (« réunion.mov » donne « réunion.mp3 »). Faux, avec `erreur`, si rien ne s'en tire : la zone ne change pas.
// Une vidéo montre une fenêtre d'avancement (atelier 1.30), avec « Annuler » : annulée, la zone ne change pas non plus.
bool lire_son_choisi(const QString &chemin, QByteArray *octets, QString *nom, QString *erreur);

// Le filtre du sélecteur d'une zone (son) : les sons, et les vidéos dont on tire le son.
QString filtre_sons();
