// GrymoiR : l'atelier, l'aperçu (grammaire 3.76, § 22.32 ; chantier 9, étape H5, 3 décembre 2026) : l'image du
// montage à la tête de lecture, et sa lecture. Il reçoit les plans de la ligne de temps de son écran, chacun avec ce
// que l'aperçu nomme : la piste, le début, la durée (en images du montage), le fichier, l'entrée (en images du
// montage), puis la vitesse et la cadence (« 30 », « 30000/1001 ») s'il les nomme. Le moteur est GES (GStreamer
// Editing Services), derrière cette classe seule : changer de moteur ne touche qu'elle (plan, § 4).
//
// La piste 1 est dessus, comme dans la ligne de temps. Un plan sans fichier (un titre, un carton) n'est pas rendu ;
// ni la vitesse, ni les transitions, ni les filtres : l'aperçu montre les plans à leur place, l'export fera le reste.
// Construit sans GES, il le dit dans son cadre.
#ifndef GRYM_ATELIER_APERCU_H
#define GRYM_ATELIER_APERCU_H

#include <QImage>
#include <QStringList>
#include <QWidget>

class QLabel;
class QPushButton;
class QTimer;

class Apercu : public QWidget {
    Q_OBJECT
public:
    explicit Apercu(QWidget *parent = nullptr);
    ~Apercu() override;
    void donner_lignes(const QStringList &cellules, int nb_lignes, int nb_colonnes);
    void aller_a(long image);          // la tête de lecture, en images du montage
    long position() const;             // la tête, en images
    bool en_lecture() const { return lecture_; }
    bool moteur() const;               // vrai si l'atelier a été construit avec GES
    int plans_rendus() const { return rendus_; }
    int fichiers_introuvables() const { return introuvables_; }
    QImage image() const { return image_; }   // la dernière image reçue (pour les essais)
    QSize sizeHint() const override { return QSize(640, 400); }

public slots:
    void lire();
    void arreter();

signals:
    void tete_changee(long image);     // à l'arrêt de la lecture : la zone de la tête suit

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    struct Moteur;
    Moteur *m_ = nullptr;
    QImage image_;
    QPushButton *bouton_ = nullptr;
    QLabel *temps_ = nullptr;
    QTimer *horloge_ = nullptr;
    QString signature_;
    long tete_ = 0;
    int num_ = 30, den_ = 1;           // la cadence
    long fin_ = 0;                     // la dernière image occupée
    int rendus_ = 0, introuvables_ = 0;
    bool lecture_ = false;
    bool recherche_ = false;           // une recherche attend que le tuyau soit en pause
    int attente_ = 0;                  // les tours d'horloge qui attendent l'image d'une tête
    void reconstruire(const QStringList &cellules, int nb_lignes, int nb_colonnes);
    void tic();
    void chercher();                   // la recherche à la tête, tuyau en pause
    void ecrire_temps();
};

#endif
