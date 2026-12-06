// GrymoiR : l'atelier, la liste en ligne de temps (grammaire 3.69, § 22.31 ; chantier 9, étape H6, 2 décembre 2026) :
// une bande par piste, chaque objet à son début, sur sa durée, en images. Un clic choisit un objet ; le glisser le
// dépose ailleurs (une autre piste, un autre début) et la fenêtre envoie « Quand on déplace … » ; un bord tiré le
// retaille et elle envoie « Quand on retaille … ». Pendant le geste, l'objet s'aimante au début de la ligne de temps et
// aux bords des autres objets ; au lâcher, la règle du programme décide (§ 22.31, « Le programme décide »).
// Les trois premières colonnes de la liste sont la piste (1 pour la première), le début et la durée ; les suivantes
// s'écrivent dans l'objet.
#ifndef GRYM_ATELIER_LIGNE_TEMPS_H
#define GRYM_ATELIER_LIGNE_TEMPS_H

#include <QColor>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <QWidget>

class LigneDeTemps : public QWidget {
    Q_OBJECT
public:
    explicit LigneDeTemps(QWidget *parent = nullptr);
    void donner_lignes(const QStringList &cellules, int nb_lignes, int nb_colonnes);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    // pour les essais : la place d'un objet, le point d'une piste à une image, le nombre de pistes montrées
    QRect place(int rang) const;
    QPoint point_de(int piste, int image) const;
    int pistes() const { return pistes_; }
    double echelle() const { return ppi_; }     // pixels par image : la molette, + et − la changent
    double pixels_par_image() const { return ppi_; }
    int choisi() const { return choisi_; }
    // la tête de lecture (atelier 1.40) : dessinée si elle est donnée ; un clic ou un glisser sur la règle la demande
    void placer_tete(long image);
    long tete() const { return tete_; }
    void donner_cadence(int num, int den);   // la règle compte alors en secondes, comme Le Clap
    void zoomer(bool plus);                  // les touches + et -
    void tout_voir();                        // atelier 1.115 : le montage entier dans le cadre, depuis son début
    int fin() const { return fin_; }         // la dernière image occupée
    int x_de_image(int image) const { return x_de(image); }
    // les pistes nommées (grammaire 3.91) : la dernière colonne de chaque ligne nomme sa piste, et n'est pas un texte du plan
    void nommer_pistes(bool oui) { nommees_ = oui; }
    // les couleurs selon un champ (grammaire 3.97) : la toute dernière colonne, à valeurs colorées, colore chaque objet
    void colorer_selon(bool oui) { colorees_ = oui; }
    // 3.106 : l'onglet de la tête de lecture devient un bouton, marqué de ciseaux ; cliqué sans glisser, il demande la coupe
    void permettre_coupe(bool oui) { coupe_ = oui; update(); }
    // 3.109 : toutes les pistes, « rang, nom » par ligne ; la ligne de temps les dessine même vides, sans rangée de plus
    void donner_pistes(const QStringList &cellules, int nb_lignes, int nb_colonnes);
    bool coupe_permise() const { return coupe_; }
    QRect onglet() const;                       // la place de l'onglet de la tête ; vide sans tête
    QColor couleur_de(int rang) const;          // la couleur d'un objet : celle de sa valeur, sinon celle de sa piste
    QColor couleur_de_piste(int piste) const;
    QString nom_de_piste(int piste) const;      // le nom écrit en tête de la piste : son nom donné, sinon son numéro
    QStringList textes_de(int rang) const;      // pour les essais : ce qu'un objet écrit sur lui

signals:
    void choisir(int rang);
    void deplacer(int rang, const QString &arrivee);   // « piste|début »
    void retailler(int rang, const QString &arrivee);  // « début|durée »
    void coupe_voulue();                               // l'onglet de la tête cliqué (3.106)
    void tete_voulue(long image);                      // la règle cliquée ou parcourue

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    struct Bloc { int piste = 1; int debut = 0; int duree = 1; QStringList textes; int rang = -1; QChar teinte; };
    enum Geste { AUCUN, DEPLACER, BORD_GAUCHE, BORD_DROIT };
    QVector<Bloc> blocs_;
    int pistes_ = 1;
    int fin_ = 0;              // la dernière image occupée
    double ppi_ = 2.0;         // pixels par image ; Ctrl + molette le change
    int saisi_ = -1;           // le rang de l'objet sous la souris au clic
    int choisi_ = -1;          // le dernier objet touché : son bord est plus épais
    Geste geste_ = AUCUN;
    long tete_ = -1;           // -1 : pas de tête de lecture
    int num_ = 0, den_ = 1;    // la cadence ; 0 : inconnue, la règle compte en images
    bool coupe_ = false;       // 3.106 : l'onglet de la tête coupe
    bool onglet_tenu_ = false; // l'onglet pressé : relâché sans glisser, il coupe ; glissé, il mène la tête
    bool regle_ = false;       // la règle tenue : la tête suit la souris
    bool glisse_ = false;
    bool nommees_ = false;     // 3.91 : la dernière colonne nomme les pistes
    bool colorees_ = false;    // 3.97 : la toute dernière colonne colore les objets
    QMap<int, QString> pistes_donnees_;   // 3.109 : le nom de chaque piste donnée, vide ou non
    int rangees() const { return pistes_ + (pistes_donnees_.isEmpty() ? 1 : 0); }   // sans liste des pistes : une rangée de plus, où déposer
    QMap<int, QString> noms_;  // le nom de chaque piste qui a un objet
    int largeur_noms_ = 44;    // la colonne des pistes : assez large pour leurs noms, 150 pixels au plus
    QPoint depart_, courant_;
    void recalculer();
    int largeur_noms() const { return largeur_noms_; }
    int haut_regle() const { return 26; }
    int haut_piste() const { return 46; }
    int x_de(int image) const { return largeur_noms() + (int)(image * ppi_); }
    int image_de(int x) const { return (int)((x - largeur_noms()) / ppi_ + (x >= largeur_noms() ? 0.5 : -0.5)); }
    int piste_de(int y) const;
    const Bloc *bloc(int rang) const;
    Geste geste_sous(const QPoint &p, int *rang) const;
    int aimanter(int image, int rang) const;
    // ce que le geste en cours propose : la piste, le début et la durée d'arrivée
    void arrivee(int *piste, int *debut, int *duree) const;
};

#endif
