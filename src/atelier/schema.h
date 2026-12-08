// GrymoiR : l'atelier, le schéma des données (docs/atelier.md, A2-a) : les entités du projet, lues dans
// l'arbre des fichiers, et leur dessin. En lecture seule : rien ne s'écrit dans les .grym.
#ifndef GRYM_ATELIER_SCHEMA_H
#define GRYM_ATELIER_SCHEMA_H

#include <QGraphicsView>
#include <QMap>

#include <functional>
#include <QStringList>
#include <QVector>

struct ChampSchema {
    QString nom, type;
    QString depart;   // valeur de départ, telle qu'on l'écrit (« Suisse », « 12,50 »), ou vide
    QStringList valeurs;   // valeurs permises d'un champ texte (grammaire, § 16.15), ou vide
    bool unique = false, facultatif = false, multiple = false, cascade = false, lien = false, feminin = false;
};

struct EntiteSchema {
    QString nom, parent, fichier;   // fichier : chemin absolu de la déclaration
    int ligne = 0;
    bool feminin = false;
    QString pluriel;   // le pluriel déclaré, sinon le nom suivi de « s »
    QStringList aptitudes;
    QVector<ChampSchema> champs;
};

// Les entités déclarées dans les fichiers .grym et .grymc du dossier, sous-dossiers compris, chacune une fois.
// *problemes reçoit les fichiers qui ne s'analysent pas (leurs entités manquent au schéma).
QVector<EntiteSchema> lire_schema(const QString &dossier, QStringList *problemes = nullptr);

// Ce que le prochain lancement de `programme` fera à sa base, sans rien changer (A2-c) : une ligne par
// changement. *refusee reçoit vrai si la base refusera la migration ; le texte dit alors pourquoi.
QString apercu_migration(const QString &programme, bool *refusee);

// Le rang du champ dont la ligne est à la hauteur y d'une boîte du schéma (atelier 1.133), ou −1 : au-dessus de la
// première ligne (le titre), sur la ligne « adopte : … » quand la boîte en a une, ou sous le dernier champ. Les lignes
// commencent à hauteur_titre + 4 et mesurent hauteur_ligne chacune, comme la boîte les dessine.
int champ_a_la_hauteur(qreal y, int hauteur_titre, int hauteur_ligne, bool adopte, int nb_champs);

class QGraphicsScene;
class QMenu;
struct Geste;

class VueSchema : public QGraphicsView {
    Q_OBJECT
public:
    explicit VueSchema(QWidget *parent = nullptr);
    // Dessine les entités ; une entité sans position reçoit une place libre, que positions() rendra.
    void montrer(const QVector<EntiteSchema> &entites, const QMap<QString, QPointF> &positions);
    QMap<QString, QPointF> positions() const;
    int nombre_de_boites() const;
    int nombre_de_liens() const;
    void choisir(const QString &entite);   // sélectionne la boîte, sans rien émettre de plus que « choisie »
    // Atelier 1.133 : le programme principal, dont « Traduire… » lit les langues et écrit le tableau des traductions.
    void programme_traduit(const QString &programme) { programme_ = programme; }
    // Le menu du clic droit sur un champ d'une boîte (à libérer) : « Lier « entité » à », puis « Traduire « Libellé »… » et
    // « Traduire « valeur »… » pour chacune de ses valeurs permises (atelier 1.133), grisés avec une infobulle sans
    // programme principal ou sans « L'application parle … ». `champ` vide : le menu de la boîte seule.
    QMenu *menu_du_champ(const QString &entite, const QString &champ);

signals:
    void deplacee();                                        // une boîte a bougé : la disposition est à garder
    void ouvrir(const QString &fichier, int ligne);          // double-clic : la déclaration dans le code
    void choisie(const QString &entite);                     // la boîte choisie (vide : aucune)
    void lier(const QString &de, const QString &vers);       // Maj+glisser d'une boîte à l'autre, ou menu « Lier à »
    void lien_choisi(const QString &de, const QString &champ, bool supprimer);   // double-clic ou menu sur une flèche
    void geste(const std::function<QString(Geste *)> &faire);   // 1.133 : « Traduire… » enregistré ; la fenêtre l'applique

private:
    void relier();
    void contextMenuEvent(QContextMenuEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    class QGraphicsLineItem *trait = nullptr;   // le lien en train d'être tiré (Maj+glisser)
    QString trait_de;
    QGraphicsScene *scene_;
    bool en_construction = false;   // pendant montrer(), les boîtes qui se placent ne comptent pas comme déplacées
    QVector<EntiteSchema> entites;
    QString programme_;   // le programme principal (1.133), vide s'il n'est pas choisi
};

#endif
