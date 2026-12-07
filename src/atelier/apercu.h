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
#include <QVector>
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
    // L'aperçu du film (grammaire 3.100) : le montage entier, le texte d'un « .clap » version 2, rendu par le moteur du
    // film (moteur_film) ; une fois reçu, les lignes ne comptent plus.
    void donner_film(const QString &clap);
    bool du_film() const { return film_; }
    void aller_a(long image);          // la tête de lecture, en images du montage
    long position() const;             // la tête, en images
    bool en_lecture() const { return lecture_; }
    int cadence_num() const { return num_; }
    int cadence_den() const { return den_; }
    long fin() const { return fin_; }  // la dernière image du montage
    QString temps_ecrit() const;       // ce que montre la barre : « 0:06.20 / 0:25.08 »
    void pas(long images);             // avance ou recule la tête, à l'arrêt, et le dit (les flèches)
    bool moteur() const;               // vrai si l'atelier a été construit avec GES
    int plans_rendus() const { return rendus_; }
    int fichiers_introuvables() const { return introuvables_; }
    QImage image() const { return image_; }   // la dernière image reçue (pour les essais)
    // atelier 1.151 : les vumètres. Pendant la lecture, la crête du son de chaque voie (gauche, droite), en décibels sous
    // le plein niveau (0 dBFS), relevée toutes les 50 ms ; vide à l'arrêt. Ils se dessinent au bord droit de l'image.
    QVector<double> niveaux() const { return niveaux_; }
    // atelier 1.100 : l'aperçu en plein écran, la touche F de Le Clap : l'image remplit l'écran, sur fond noir ; F, Échap ou
    // un double clic en sortent. Les touches de l'aperçu (espace, flèches) y marchent.
    void plein_ecran(bool oui);
    bool en_plein_ecran() const { return plein_ != nullptr; }
    // atelier 1.103 : la capture de Le Clap. L'image du montage sous la tête, rendue en 1080 lignes, écrite en PNG dans le
    // dossier des images de la personne, « <montage>-<temps>.png » ; rend son chemin, vide si rien ne s'est écrit.
    QString capturer();
    // atelier 1.109, grammaire 3.115 : la voix off. Le bouton du micro paraît dans la barre ; il ne fait que demander
    // (voix_voulue) : la fenêtre mène la prise, la lecture en muet et le retour de la tête.
    void permettre_voix();
    // atelier 1.115 : le bouton « Tout voir » de la barre, montré quand une ligne de temps suit cet aperçu
    void permettre_tout_voir();
    void muet(bool oui);               // la lecture sans son, le temps d'une prise : le micro n'entend pas le film
    bool est_muet() const { return muet_; }
    void montrer_prise(bool en_cours); // le bouton dit « ■ » pendant la prise
    static bool plein_ecran_quitte_a_l_instant();   // moins de 400 ms : le même appui d'Échap ne ferme pas aussi l'écran
    QSize sizeHint() const override { return QSize(640, 400); }

public slots:
    void lire();
    void arreter();

signals:
    void tete_changee(long image);     // à l'arrêt de la lecture, ou sur un pas : la zone de la tête suit
    void tete_montree(long image);     // à chaque image montrée, lecture comprise : la ligne de temps suit
    void capture_dite(const QString &message, bool reussie);
    void voix_voulue();                // le micro de la barre : commencer la prise, ou l'arrêter   // ce que l'écran signale après une capture
    void tout_voir_voulu();            // « Tout voir » : la ligne de temps montre le montage entier
    void zoom_voulu(bool plus);        // les touches + et - : la ligne de temps se resserre ou s'étire

protected:
    void paintEvent(QPaintEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;   // les raccourcis de Le Clap : espace, flèches, début, fin

private:
    struct Moteur;
    Moteur *m_ = nullptr;
    QImage image_;
    QWidget *plein_ = nullptr;   // la fenêtre du plein écran, quand elle est là
    QPushButton *bouton_ = nullptr;
    QPushButton *tout_voir_ = nullptr;   // caché tant qu'aucune ligne de temps n'est reliée
    QPushButton *voix_ = nullptr;   // le micro de la voix off, caché tant que l'écran ne le demande pas
    bool muet_ = false;
    QVector<double> niveaux_;   // atelier 1.151
    void lire_niveaux();        // les messages « level » du tuyau
    QLabel *temps_ = nullptr;
    QTimer *horloge_ = nullptr;
    QString signature_;
    bool film_ = false;        // 3.100 : il reçoit un montage entier, plus des lignes
    void reconstruire_film(const QString &clap);
    void brancher();           // le tuyau d'aperçu de la ligne de temps du moteur, en pause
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
