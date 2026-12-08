// GrymoiR : l'atelier, l'onglet « Écrans » (docs/atelier.md, § 5 bis, A4-a) : les écrans du projet, leur
// aperçu (la structure, pas les données), et les propriétés de l'élément choisi. En lecture seule.
#ifndef GRYM_ATELIER_ONGLET_ECRANS_H
#define GRYM_ATELIER_ONGLET_ECRANS_H

#include "reecriture.h"
#include "vue_ecran.h"

#include <functional>

#include <QHash>
#include <QWidget>

// Un élément d'écran, tel que l'arbre le décrit.
struct ElementLu {
    int sorte = 0;           // SorteElement (src/interface.h)
    QString texte;           // libellé, texte fixe, nom de la zone, entité de la liste
    QStringList colonnes;    // liste : titres des colonnes, par défaut ou choisies (« avec »)
    bool colonnes_choisies = false;
    QString type;            // zone : type
    bool facultatif = false, feminin = false;
    bool plusieurs_lignes = false, lecture_seule = false;   // zone (§ 22.6)
    bool principal = false;  // bouton « , principal » (2.14)
    bool destructif = false; // bouton « , destructif » (2.72)
    bool agenda = false;     // liste « , en agenda selon … » (2.74)
    int ligne_de_temps = 0;   // liste « , en ligne de temps » (3.69) ; des drapeaux : 2 les pistes nommées (3.91), 4 les couleurs (3.97), 8 les fondus et 16 leur seconde paire (3.124), 32 le dessin des plans (3.136)
    bool apercu = false;           // l'aperçu (3.76)
    bool a_cote_du_titre = false;   // bouton « , à côté du titre » (2.17)
    bool inverse = false;           // groupe « , en couleur inversée » (2.18)
    bool capitales = false;         // texte « , en petites capitales » (2.20)
    bool tuile = false;      // bouton « , en tuile » (2.15) ; sa description dans indication, son image dans image_tuile
    QString image_tuile;
    QStringList valeurs;     // zone : valeurs permises (§ 22.7)
    QString actif_si, visible_si;   // la condition telle qu'écrite dans le fichier, vide sinon (§ 22.6)
    QString source;          // image calculée : la valeur telle qu'écrite, sans « de » (§ 22.8) ; vide sinon
    QString depart;          // zone : valeur de départ, telle qu'écrite
    QString tri;             // liste : champ du tri, « » sinon
    bool decroissant = false;
    QString ecrit;           // le texte GrymoiR de l'élément, tel qu'il est dans le fichier
    QString evenement_fichier;   // l'événement de l'élément (clic, choix, changement), s'il existe
    QString evenement_ecrit;     // son texte GrymoiR, pour la confirmation d'une suppression
    int evenement_ligne = 0;
    bool place = false;          // élément d'un bloc en position libre (§ 22.9)
    int graphique = 0;           // graphique (§ 22.11) : 1, + 2 en secteurs, + 4 une somme
    bool multiple = false;       // « des genres (genre) » (§ 22.1)
    bool interrupteur = false;   // « en interrupteur » (§ 22.6)
    bool curseur = false;        // « en curseur » (3.141)
    QString pas;                 // son pas, écrit (« 0,05 ») ; vide : aucun
    QString indication;          // « , avec l'indication « … » » (§ 22.6)
    bool recherche = false;      // « , avec recherche » (§ 22.6)
    bool masque = false;         // « , masqué » (§ 22.6)
    QString unite;               // « , avec l'unité « CHF » » (§ 22.6)
    bool unite_devant = false;
    QString borne_min, borne_max;   // « de 1 à 99 », écrites (« 1 », « −2,5 ») ; vides sans borne (§ 22.6)
    QString graphe_cle, graphe_somme;   // telles qu'écrites, « écrit ␝ chemin » ; vide : pas de somme
    int gauche = 0, haut = 0, largeur = 0, hauteur = 0;   // largeur, hauteur : 0 si non dites
};

struct EcranLu {
    QString nom, titre, fichier;   // nom : « des compositeurs » ; fichier : chemin absolu de la déclaration
    int ligne = 0;
    int taille_titre = 0;          // −1 en petit, 1 en grand (§ 22.5)
    QVector<ElementLu> elements;
    // L'apparence du programme qui le déclare (grammaire, § 22.5) : rang de la couleur (−1 : bleue par défaut),
    // chemin absolu du logo (vide sans logo) ; accueil : l'écran que ce programme ouvre lui-même au premier niveau.
    int couleur = -1;
    QString logo;
    bool accueil = false;
    // le thème libre (2.13) : couleur et fond en « #RRGGBB » (vides : non écrits), chemin absolu de la police
    QString couleur_libre, fond, police;
    QString signature;   // chemin absolu de la signature (2.16), vide sinon
    bool sombre = false;  // « Les écrans sont sombres. » (3.85) : l'aperçu se dessine en sombre (atelier 1.46)
    bool avec_partie = false;   // l'écran pose une partie (2.56) : il se modifie dans le code, pas ici
    // conception 7, § 9.4 : le programme qui l'a lu (chemin absolu ; de préférence celui qui déclare ses langues), et les
    // langues que ce programme déclare, le français exclu
    QString programme;
    QVector<int> langues;
    QVector<int> parlees;   // 3.143 : toutes les langues de ce programme, français compris, dans l'ordre écrit
};

// Les écrans déclarés dans les fichiers .grym et .grymc du dossier, fichiers utilisés compris, chacun une fois.
// *problemes reçoit les fichiers qui ne s'analysent pas.
QVector<EcranLu> lire_ecrans(const QString &dossier, QStringList *problemes = nullptr);

class QListWidget;
class QTextBrowser;
class QPushButton;
class QScrollArea;
class QLabel;

class OngletEcrans : public QWidget {
    Q_OBJECT
public:
    explicit OngletEcrans(QWidget *parent = nullptr);
    void montrer(const QString &dossier);   // relit le projet ; garde l'écran et l'élément choisis
    void choisir_ecran(const QString &nom);
    void choisir_element(int k);            // −1 : l'écran lui-même
    const QVector<EcranLu> &ecrans() const { return lus; }
    QString proprietes() const;             // le texte du panneau des propriétés (pour les essais)
    QWidget *controle(int k) const { return k >= 0 && k < vue.controles.size() ? vue.controles[k] : nullptr; }
    // A4-d : où tombe un élément lâché au point p d'un contrôle de cette taille (CoteDepot) : le quart gauche ou
    // droit met à côté, la moitié haute au-dessus, la moitié basse en dessous.
    static int cote_de_depot(const QSize &taille, const QPointF &p);
    void deposer(int source, int cible, int cote);   // le geste de déplacement
    // Position libre (docs/atelier.md, § 5 octies) : une valeur ramenée sur la grille de 8 pixels, et le geste qui
    // place l'élément k (pour les essais comme pour la souris).
    static int aimanter(int v) { return qMax(0, (v + 4) / 8 * 8); }
    void placer(int k, int gauche, int haut, int largeur, int hauteur);
    // « Mettre en position libre » : l'écran entier, tel qu'on le voit ; avec k, l'élément k va à `nouveau` (coordonnées
    // de l'aperçu) : c'est le premier geste sur un écran décrit, qui le passe en position libre et place l'élément.
    void liberer(int k = -1, QRect nouveau = QRect());
    QRect rect_vu(int k) const;                      // l'élément ou le bloc k dans l'aperçu ; vide pour une fin de bloc
    QWidget *grille_visible() const;                 // la grille d'alignement, si elle est montrée (essais)
    QWidget *poignee_visible() const;                // la poignée de taille, si elle est montrée (essais)
    QString texte_etat() const;                      // la barre d'état de l'onglet (essais)
    // Où « Ajouter » pose (§ 5 decies) : le bloc qui contient l'élément choisi, ou le bloc choisi lui-même ; pour des
    // onglets, leur page ouverte. −1 : la fin de l'écran.
    int cible_ajout() const;
    // Le menu du clic droit sur l'aperçu, en ce point : les champs des entités du projet, chacun ajouté comme la zone
    // qui lui correspond, là où l'on a cliqué (docs/atelier.md, § 5 terdecies). Appartient à l'appelant.
    // `sur` : l'élément cliqué, que le menu propose d'abord de supprimer ; −1 sur le fond de l'écran.
    class QMenu *menu_des_champs(QPoint global, int sur = -1);
    class QMenu *menu_du_titre();   // le clic droit sur le titre de l'écran : le renommer, le traduire
    int dans_clic = -2;          // le bloc d'un clic droit pour le prochain ajout ; −2 : aucun clic droit
    QPoint ou_clic;
    // Une image choisie n'importe où sur l'ordinateur, entrée dans le projet pour qu'elle parte avec l'application :
    // déjà dans le projet, son chemin relatif ; ailleurs, copiée à la racine du projet, sous un nom libre (« plan-2.png »
    // si « plan.png » est pris par un autre contenu). Rend le chemin relatif, ou vide et *erreur.
    static QString image_dans_le_projet(const QString &dossier, const QString &fichier, QString *erreur);
    int onglet_ouvert(int k) const;                  // l'index de l'onglet ouvert des onglets k, ou −1
    int onglets_de(int k) const;                     // les onglets qui contiennent k (ou dont k est un onglet), ou −1
    int onglet_sous(QPoint global, int sauf) const;  // l'onglet dont l'en-tête est sous la souris, hors du bloc sauf ; −1
    int bloc_libre_sous(QPoint global, QWidget *saisi, QWidget **toile) const;   // le bloc libre visible sous la souris
    // L'onglet dont la page ouverte est sous la souris, si k n'y est pas déjà ; *toile reçoit son bloc libre (ou nullptr).
    int page_sous(QPoint global, int k, QWidget **toile) const;
    bool touche(int t, Qt::KeyboardModifiers m = Qt::NoModifier) { return clavier(t, m); }   // pour les essais

signals:
    void ouvrir(const QString &fichier, int ligne);   // « Voir l'événement », « Voir la déclaration »
    void generer();                                   // « Écran pour une entité… » (A4-b)
    void ecran_vide();                                // « Nouvel écran vide »
    void geste(const std::function<QString(Geste *)> &faire);   // A4-c : une modification, que la fenêtre applique

public:
    QString dernier_refus;   // le dernier geste refusé (2.56), pour les essais

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

public:
    // un geste sur l'écran courant ; refusé, avec un mot, si l'écran pose une partie (2.56)
    void proposer(const std::function<QString(Geste *)> &faire);

protected:

private:
    // « Traduire… » (conception 7, § 9.4) pour le premier de ces textes que la machine traduit ; grisé, avec une infobulle,
    // sans « L'application parle … » ou sans texte à traduire. `zone` (atelier 1.133) : le nom d'une zone, dont le libellé
    // déduit (« Numéro RCC ») vient après les textes écrits.
    void ajouter_traduire(class QMenu *menu, const QStringList &textes, const QString &zone = QString());
    void dessiner();
    void editer();                 // le formulaire de l'élément choisi (A4-c)
    void supprimer();
    void ajouter(int sorte);
    QString dossier;
    QWidget *edition = nullptr;
    int glisse = -1;               // l'élément qu'on commence à glisser, et d'où
    QPoint depart;
    int depot_cible = -1, depot_cote = 0;
    class QFrame *repere = nullptr;   // le trait qui montre où l'élément atterrira
    // un élément en position libre qu'on déplace (ou qu'on agrandit par son coin), sa géométrie de départ
    int libre_k = -1;
    int libre_taille = 0;   // 0 : déplacer ; 1 : la largeur (bord droit) ; 2 : la hauteur (bord bas) ; 3 : les deux (coin)
    bool libre_bouge = false;
    bool libre_decrit = false;            // l'élément saisi est dans un écran décrit : un fantôme le montre, le lâcher convertit
    class QFrame *fantome = nullptr;
    QRect libre_fin;                      // où le fantôme est, au lâcher
    QHash<QString, int> pages_ouvertes;   // « écran#k » → la page ouverte des onglets k, gardée d'un aperçu à l'autre
    class QFrame *guide_v = nullptr, *guide_h = nullptr;   // les traits d'alignement sur un voisin (§ 5 octies)
    // Colle r (position ou taille selon libre_taille) aux bords et centres des voisins à moins de 5 pixels, d'après
    // brut (la position sans aimant) ; montre les traits dans `sur`. Rend vrai si un guide a servi.
    bool aligner(QRect &r, const QRect &brut, const QVector<QRect> &voisins, QWidget *sur);
public:
    QWidget *guide_visible() const;               // un trait d'alignement montré (essais)
private:
    static int bord_sous(QWidget *w, QPoint global);   // ce que saisit la souris en ce point de w (même codage)
    QRect libre_depart;
    QWidget *grille = nullptr;
    class QFrame *poignee = nullptr;   // le coin de l'élément placé choisi : le saisir l'agrandit
    bool clavier(int touche, Qt::KeyboardModifiers m);   // flèches : déplacer ; avec Alt : agrandir (§ 5 octies)
    int element_sous(QObject *o) const;
    QVector<EcranLu> lus;
    int courant = -1, element = -1;
    // § 9.4 (atelier 1.138) : la langue de l'aperçu, que l'on choisit au-dessus de lui ; rien ne s'écrit, l'aperçu montre
    // l'écran comme l'application le montrerait dans cette langue (le catalogue du programme compilé en mémoire)
    class QComboBox *langue_apercu = nullptr;
    class QLabel *langue_apercu_titre = nullptr;
    int langue_vue = 0;   // LANGUE_FRANCAIS
    VueEcran vue;
    QListWidget *liste;
    QScrollArea *centre;
    QTextBrowser *panneau;
    QPushButton *voir_evenement, *voir_declaration;
    QLabel *etat;
};

#endif
