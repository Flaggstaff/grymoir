// GrymoiR : le moteur du film (chantier 9 ; docs/film.md). Il lit un « .clap » version 2 (docs/clap-2.md), place ses plans
// comme projets/HyperClap (« disposer »), les confie à GES (GStreamer Editing Services) et rend le film dans le format
// demandé. Il mesure aussi un média (vidéo, image, son). C'est le moteur de l'éprouvette (outils/eprouvette-montage),
// devenu celui de l'application ; grym-film (src/atelier/grym-film.cpp) est sa ligne de commande.
#ifndef GRYMOIR_MOTEUR_FILM_H
#define GRYMOIR_MOTEUR_FILM_H

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QStringList>

namespace Film {

void initialiser();   // GStreamer et GES, une fois ; à appeler après la création de l'application Qt

// Un média mesuré par GStreamer : tout ce qu'il sait lire.
struct Mesures {
    QString genre;              // « vidéo », « image » ou « son »
    qint64 millisecondes = 0;   // 0 pour une image
    int largeur = 0, hauteur = 0;
    QString cadence;            // « 30 », « 30000/1001 » ; vide pour un son
    int pistes_son = 0;
    QString codec_image, codec_son;
    qint64 taille = 0;          // octets
};
bool mesurer(const QString &fichier, Mesures *m, QString *erreur);
// L'arrêt sur image : l'image `image` d'une vidéo (comptée à la cadence écrite « 30 » ou « 30000/1001 »), écrite en PNG à
// côté du fichier, « arret-<nom>-<image>.png » ; *sortie reçoit son chemin. Une image, un son, un fichier absent, une
// image après la fin : faux, et la phrase qui le dit.
bool figer(const QString &fichier, qint64 image, const QString &cadence, QString *sortie, QString *erreur);
// Le son d'un média de l'image `entree` à l'image `sortie` (à la cadence dite), en WAV mono à 16 kHz, pour la
// transcription (les sous-titres, film 0.14) : un fichier neuf du dossier temporaire, dont `chemin` reçoit le nom.
bool extraire_son(const QString &fichier, qint64 entree, qint64 sortie, const QString &cadence, QString *chemin, QString *erreur);
// La capture : l'image `image` du montage entier (le texte d'un « .clap » version 2, ses chemins relatifs à `dossier`), telle
// que le film la rend, titres et retouches compris, en `lignes` lignes de haut. Une image hors du montage, un montage
// illisible : faux, et la phrase qui le dit. Il faut une QGuiApplication pour que les titres soient dessinés.
bool image_du_montage(const QByteArray &clap, const QString &dossier, qint64 image, int lignes, QImage *vue, QString *erreur);
// Ce que la ligne de temps dessine sur un plan (grammaire 3.136, film 0.11), calculé comme Le Clap (vignettes(),
// cretes()) : pour une vidéo, de 2 à 16 vignettes (une toutes les 1,5 seconde environ, chacune prise au milieu de son
// intervalle), 64 points de haut ; pour une image, une vignette ; pour un son, ou une vidéo qui en a, une crête par
// centième de seconde, la plus grande valeur absolue du son sur tous ses canaux. Écrit dans `dossier` (créé s'il manque) :
// « vignettes.png » (les vignettes côte à côte), « cretes.bin » (un octet par crête, 0 à 255) et « dessin.json », ce que
// *dessin dit aussi. Un fichier absent ou illisible : faux, et la phrase qui le dit.
struct Dessin {
    QString genre;          // « vidéo », « image » ou « son »
    int vignettes = 0;
    qint64 pas = 0;         // millisecondes entre deux vignettes
    int largeur = 0, hauteur = 64;   // d'une vignette
    bool son = false;
    int cretes = 0;
};
bool dessiner(const QString &fichier, const QString &dossier, Dessin *dessin, QString *erreur);
QByteArray dessin_en_json(const Dessin &d);

// La durée comptée en images à une cadence écrite « 30 » ou « 30000/1001 » ; la moitié monte.
qint64 en_images(qint64 millisecondes, const QString &cadence);

// Les réglages d'une sortie, écrits en mots : « MP4 H.264, 1080p, haute », « WAV », « MOV ProRes, 2160p, maître, logiciel ».
struct Reglages {
    QString format = QStringLiteral("MP4 H.264");
    int hauteur = 1080;                             // le petit côté du film, en lignes
    QString qualite = QStringLiteral("standard");   // légère, standard, haute, maître
    bool logiciel = false;                          // sans l'encodeur de la carte graphique
};
QStringList formats();             // tous les formats connus
QStringList formats_possibles();   // ceux dont les encodeurs sont sur cette machine
QString encodeur_de(const QString &format, bool logiciel);   // l'encodeur d'images qui servirait ; vide : aucun, ou son seul
bool lire_reglages(const QString &texte, Reglages *r, QString *erreur);
QString extension(const QString &format);

// Combien de titres le moteur a dessinés depuis le départ : un titre déjà dessiné à la même taille est repris tel quel
// (l'aperçu remonte le film à chaque geste du banc). Pour les essais.
int titres_dessines();

struct PlanPlace {
    QString cle, piste;
    qint64 debut = 0, duree = 0;
};

struct Bilan {
    QString nom;
    int plans = 0, medias = 0, rendus = 0;
    QString cadence;
    int largeur = 0, hauteur = 0;
    qint64 images = 0;                 // la durée du film
    QList<PlanPlace> places;
    QStringList medias_a_relier;       // un média sans chemin, ou dont le fichier manque
    QStringList refuses;               // les plans que GES n'a pas pris
    QStringList pas_rendus;            // ce que le moteur ne rend pas encore, compté
    QString encodeur, fichier;         // remplis au rendu
};

// Un rendu : préparé (le montage lu, placé, confié à GES), démarré, puis mené pas à pas jusqu'au bout.
class Rendu {
public:
    Rendu();
    ~Rendu();
    Rendu(const Rendu &) = delete;
    Rendu &operator=(const Rendu &) = delete;
    // Le montage : le texte d'un « .clap » version 2 ; `dossier` est celui d'où partent les chemins relatifs des médias.
    // `hauteur` 0 : celle des réglages par défaut. `son_seul` : sans piste d'images.
    bool lire(const QByteArray &clap, const QString &dossier, QString *erreur);
    const Bilan &bilan() const;
    // Confie le montage à GES et prépare la sortie. Le fichier n'écrase jamais : « film (2).mp4 ».
    bool preparer(const QString &sortie, const Reglages &r, QString *erreur);
    // Pour l'aperçu du film (grammaire 3.100) : le montage lu, confié à GES en `lignes` lignes ; rend une GESTimeline*,
    // à qui l'appelle de la garder puis de la rendre (les titres dessinés, eux, vivent autant que le programme).
    void *monter(int lignes);
    int cadence_num() const;
    int cadence_den() const;
    bool demarrer(QString *erreur);
    enum Etat { EN_COURS, FINI, ERREUR };
    Etat avancer(int attente_ms);   // attend au plus ce temps un message du tuyau
    double part() const;            // de 0 à 1
    QString erreur() const;
    void arreter();                 // arrête, et retire le fichier inachevé
    struct Prive;
private:
    Prive *p_;
};

}   // namespace Film

#endif
