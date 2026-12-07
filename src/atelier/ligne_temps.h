// GrymoiR : l'atelier, la liste en ligne de temps (grammaire 3.69, § 22.31 ; chantier 9, étape H6, 2 décembre 2026) :
// une bande par piste, chaque objet à son début, sur sa durée, en images. Un clic choisit un objet ; le glisser le
// dépose ailleurs (une autre piste, un autre début) et la fenêtre envoie « Quand on déplace … » ; un bord tiré le
// retaille et elle envoie « Quand on retaille … ». Pendant le geste, l'objet s'aimante au début de la ligne de temps et
// aux bords des autres objets ; au lâcher, la règle du programme décide (§ 22.31, « Le programme décide »).
// Les poignées de fondu (grammaire 3.124, atelier 1.118, 6 décembre 2026) : si la liste dit « , les fondus par … », chaque
// objet assez large porte deux poignées rondes, l'entrée à gauche et la sortie à droite ; en tirer une règle son fondu,
// la fenêtre envoie « Quand on fond … » au lâcher ; un double clic le remet à zéro.
// Les images clés (grammaire 3.151, atelier 1.146, 7 décembre 2026) : si la liste dit « , les images clés par … », chaque
// clé d'un objet se dessine en losange au bas de l'objet ; en tirer un le déplace dans l'objet, et la fenêtre envoie
// « Quand on déplace une image clé … » au lâcher.
// Les trois premières colonnes de la liste sont la piste (1 pour la première), le début et la durée ; les suivantes
// s'écrivent dans l'objet.
#ifndef GRYM_ATELIER_LIGNE_TEMPS_H
#define GRYM_ATELIER_LIGNE_TEMPS_H

#include <QColor>
#include <QMap>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QPainter;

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
    // les fondus (grammaire 3.124) : les 2 ou 4 dernières colonnes, après celle des couleurs, sont le fondu d'entrée et
    // le fondu de sortie de chaque objet, en images ; 4 : deux paires, la seconde pour l'objet qui n'a rien dans la première
    void donner_fondus(int colonnes) { fondus_ = colonnes == 4 ? 4 : colonnes == 2 ? 2 : 0; update(); }
    // pour les essais : la place d'une poignée (vide sans fondus, ou sur un objet trop étroit), pendant un geste celle
    // de la valeur en cours ; et le fondu lu dans la liste, en images
    QRect poignee(int rang, bool sortie) const;
    int fondu(int rang, bool sortie) const;
    // le dessin des plans (grammaire 3.136) : les 3 toutes dernières colonnes, après les fondus, sont le chemin du fichier,
    // l'entrée (en images) et la vitesse de chaque objet ; la ligne de temps y dessine vignettes et forme d'onde comme
    // Le Clap, dès que grym-film les a calculées (dessins.h). Il faut la cadence : sans elle, rien ne se dessine. Un chemin
    // relatif part de `dossier` (celui du programme), « ~/ » du dossier de l'utilisateur.
    void donner_dessin(bool oui);
    void donner_dossier(const QString &dossier) { dossier_ = dossier; update(); }
    // pour les essais : ce qui se dessine sur un objet : « image », « vidéo », « vidéo+son », « son » ; « attente » pendant
    // le calcul, « illisible » si rien ne s'en tire, vide s'il n'y a rien à dessiner
    QString dessin(int rang) const;
    // les images clés (grammaire 3.151) : la toute dernière colonne, après le dessin, un texte « 0;45;90 » : les images
    // de chaque clé, depuis le début de l'objet ; chacune un losange qu'on tire dans l'objet
    void donner_cles(bool oui) { cles_ = oui; update(); }
    // pour les essais : les clés d'un objet, rangées, et la place du losange de la k-ième (vide s'il n'y en a pas)
    QList<int> cles_de(int rang) const;
    QRect losange(int rang, int k) const;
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
    void fondre(int rang, const QString &arrivee);     // « entrée|sortie », en images (3.124)
    void deplacer_cle(int rang, const QString &arrivee);   // « départ|arrivée », des images depuis le début de l'objet (3.151)
    void coupe_voulue();                               // l'onglet de la tête cliqué (3.106)
    void tete_voulue(long image);                      // la règle cliquée ou parcourue

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    struct Bloc { int piste = 1; int debut = 0; int duree = 1; QStringList textes; int rang = -1; QChar teinte;
                  int fondu_entree = 0; int fondu_sortie = 0;
                  QString fichier; int entree = 0; double vitesse = 1;   // 3.136 : le dessin
                  QList<int> cles; };                                    // 3.151 : les images clés, rangées
    enum Geste { AUCUN, DEPLACER, BORD_GAUCHE, BORD_DROIT, FONDU_ENTREE, FONDU_SORTIE, CLE };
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
    bool colorees_ = false;    // 3.97 : la colonne de fin qui suit colore les objets
    int fondus_ = 0;           // 3.124 : 0, 2 ou 4 colonnes de fin, après la couleur, pour les fondus
    bool dessin_ = false;      // 3.136 : les 3 dernières colonnes avant celle des clés, le dessin des plans
    bool cles_ = false;        // 3.151 : la toute dernière colonne, les images clés
    mutable int cle_sous_ = -1;   // la clé (son rang parmi celles de l'objet) que geste_sous a trouvée
    int cle_saisie_ = -1;      // celle qu'on tire
    QRect place_losange(const Bloc &b, int image) const;
    int cle_proposee() const;  // où la clé tirée arriverait
    QString dossier_;          // d'où part un chemin relatif
    QString chemin_de(const Bloc &b) const;
    const struct DessinPlan *dessin_de(const Bloc &b) const;   // nullptr : rien à dessiner, ou pas encore
    void dessiner_plan(QPainter &p, const Bloc &b, const QRect &r) const;
    int survol_ = -1;          // le rang de l'objet dont une poignée de fondu est sous la souris, ou -1
    bool survol_sortie_ = false;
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
    // les fondus (3.124) : la place d'une poignée pour un fondu donné ; ce que la poignée tirée propose ; les deux
    // fondus à dessiner, celui du geste en cours compris
    QRect place_poignee(const Bloc &b, bool sortie, int fondu) const;
    int fondu_propose() const;
    void fondus_montres(const Bloc &b, int *entree, int *sortie) const;
};

#endif
