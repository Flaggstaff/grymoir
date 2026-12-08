// GrymoiR : l'atelier, exécution d'un programme dans sa propre fenêtre (docs/atelier.md, § 5, A1).
// grym-atelier --lancer fichier.grym : un processus à part, pour que l'atelier survive à tout ce qui s'y passe.
// La machine tourne dans un fil à elle ; la fenêtre reste vivante pendant un long calcul, et « Arrêter »
// lève l'interruption que la machine consulte à chaque saut arrière et à chaque appel (docs/vm.md, § 6).
#ifndef GRYM_ATELIER_EXECUTION_H
#define GRYM_ATELIER_EXECUTION_H

#include <QTemporaryDir>
#include <QMainWindow>
#include <QPixmap>
#include <QPointer>
#include <QSemaphore>
#include <QThread>
#include <QVector>
#include <QMap>
#include <atomic>

#include "vue_ecran.h"

extern "C" {
#include "interface.h"
}

class QTextBrowser;
class QWidget;
class QPushButton;
class QShortcut;
class QLabel;
class QTimer;
class QResizeEvent;

// Une réponse saisie dans la fenêtre, avant sa validation par la machine.
struct Saisie {
    QString ligne;
    bool vider = false;
    bool fichier = false;
    QByteArray octets;
    QString nom_fichier;
};

// Le fil de la machine. Il ne touche jamais aux contrôles : il émet des signaux, et attend la fenêtre
// sur un sémaphore quand une question se pose.
class Travail : public QThread {
    Q_OBJECT
public:
    std::atomic<int> transcriptions_en_cours{0};   // des zones transcrites en arrière-plan (24 octobre 2026)
    QString amorce;   // « Amorcer la transcription avec t. » (2.80) : lu et écrit dans le fil de la machine seulement
    explicit Travail(const QString &chemin);
    QString chemin_du_programme() const { return chemin; }   // 3.64 : pour le veilleur de l'application
    void run() override;
    // Une application fabriquée par l'atelier : sa base dans le dossier de données du système, pas à côté du
    // programme (docs/atelier.md, § 8). Vide : à côté du programme, comme grym lancer.
    QString base_imposee;
    QString dossier_ecriture;   // une application fabriquée : ses fichiers s'écrivent dans Documents/<Nom> (§ 15.6)

    // Rempli par la fenêtre avant de libérer `reponse` : 0 envoyé, 1 annulé, 2 interrompu.
    int issue = 0;
    bool nouvelle = true;   // première pose de cette question : la fenêtre repart de zéro
    QVector<Saisie> saisies;
    QSemaphore reponse;

    // Accès de la fenêtre aux champs, pendant que la machine attend.
    Champ *champs = nullptr;
    size_t n = 0;
    QVector<QString> refus;
    QVector<bool> acceptes;

signals:
    void echec_d_echeance(const QString &texte);   // un échec d'échéance que la base n'avait pas encore montré (3.64)
    void transcrire_zone(int cible, const QByteArray &octets);   // la transcription en arrière-plan (24 octobre 2026)
    void texte(const QString &t);
    void effacer();
    void image(const QByteArray &octets, const QString &description);
    void son(const QByteArray &octets, const QString &nom);   // « Afficher le mémo de v. » (§ 15.7)
    // les images de la fiche, désignées « image:K » ; ses sons, « son:K » (§ 15.7) : nom, puis octets, deux par son
    void fiche(const QString &html, const QList<QByteArray> &images, const QList<QByteArray> &sons);
    void question();
    void langue_dite();   // 3.143 : la langue de session a été dite ou a changé : le chrome de la fenêtre la suit
    // Écrans (grammaire, § 22) : chaque élément en (sorte, texte, colonnes)
    void ecran_ouvert(const QString &titre, const QVector<int> &sortes, const QStringList &textes,
                      const QVector<QStringList> &colonnes);
    void ecran_lignes(int element, const QStringList &cellules, int nb_lignes);
    void ecran_attente();
    void ecran_erreur(const QString &message);
    void ecran_signal(const QString &message);   // « Signaler » (2.71)
    void ecran_annulation(int annuler, int refaire);   // 3.67 : un geste à défaire, à refaire (1, 0) ; -1 : l'écran ne le permet pas
    void ecran_valeurs(const QStringList &valeurs);   // une par élément ; vide pour un élément qui n'est pas une zone
    void ecran_choix(int element, const QStringList &choix);   // les clés d'une zone liée, changées depuis l'ouverture
    void ecran_etats(const QVector<int> &etats);      // un par élément : bit 1 inactif, bit 2 caché (§ 22.6)
    void ecran_image(int element, const QByteArray &octets);   // une image calculée, vide si absente (§ 22.8)
    void ecran_son(int element, const QByteArray &octets, const QString &nom);   // le son d'une zone (son), vide si absent (atelier 1.32)
    void ecran_texte(int element, const QString &texte);       // un texte calculé, relu avant chaque attente (2.24)
    void ecran_erreurs_zones(const QVector<int> &elements, const QStringList &messages);   // les zones en faute (§ 22.6)
    void ecran_ferme();
    // 3.143 : la bascule de langue ; l'écran à cette profondeur (0 : celui du dessus) prend ces textes (retraduire_ecran)
    void ecran_redessine(int profondeur, const QString &titre, const QVector<ElementVue> &elements);
    void journal(const QString &texte);   // 3.143 : ce que la machine dit à l'hôte (machine_journal), une ligne
    void apparence(int couleur, const QByteArray &logo);   // « Les écrans ont … » (grammaire, § 22.5)
    // le thème libre (2.13) : noms, valeurs claires, sombres (vides : celles du thème), le clair imposé, la police
    void theme(const QStringList &noms, const QStringList &clair, const QStringList &sombre, int clair_impose,
               const QByteArray &police);
    void signature(const QByteArray &octets);   // l'image du bandeau (2.16)
    void reponses(const QString &echo);   // les réponses acceptées, recopiées dans le fil comme en console
    void utilise_micro();   // le programme a un champ ou une zone (son) : le micro se demande dès l'ouverture (§ 15.7)
    void document(const QByteArray &octets, const QString &nom);   // « Ouvrir le document … », « Ouvrir x. » (2.25, 2.26)
    void adresse(const QString &url);   // « Ouvrir le lien OneDoc du cabinet. » : une adresse web (2.41)
    void fin(bool ok, const QString &erreur, const QString &annulation);

public:
    // Appelées par la machine, dans ce fil.
    void vider_sortie(Chaine *sortie);
    Issue formulaire(Chaine *sortie, Champ *champs, size_t n, size_t *arret, Validation valider, void *vcontexte);
    Issue attendre_evenement(Chaine *sortie, Evenement *e);
    long minuterie_ms = 0;          // la minuterie de l'écran attendu (3.03, § 22.2), 0 sans
    qint64 minuterie_echeance = 0;  // sa prochaine échéance, en millisecondes depuis l'époque ; comptée depuis la précédente
    Evenement evenement = {EVENEMENT_FERMETURE, 0, 0, nullptr, nullptr, 0, nullptr, 0};   // rempli par la fenêtre avant de libérer `reponse`
    QVector<int> nb_colonnes;                             // de chaque élément de l'écran ouvert
    QStringList types_zones;                              // de chaque élément : le type d'une zone, sinon vide
    QVector<int> facultatives;
    QVector<QStringList> choix_zones;                     // zone liée : les clés, pour un menu
    QVector<int> options_zones;                           // zone : bit 1 sur plusieurs lignes, bit 2 en lecture seule
    QVector<QByteArray> images;                           // image (§ 22.8) : ses octets, sinon vide
    QVector<QVector<int>> places;                         // position libre (§ 22.9) : gauche, haut, largeur, hauteur ; vide sinon
    QVector<int> graphiques;                              // graphique (§ 22.11) : 1, + 2 en secteurs, + 4 une somme ; 0 sinon
    QVector<int> pistes_nommees;                          // ligne de temps : ses drapeaux (3.91, 3.97) ; bouton : sa touche seule, × 256 (3.103)
    int taille_titre = 0;                                 // la taille du titre de l'écran qui s'ouvre (§ 22.5)
    QStringList indications;                              // zone : son indication, vide sinon (§ 22.6)
    QStringList sources;                                  // 3.133 : le texte français d'un élément traduit, vide sinon
    QString titre_source;                                 // 3.133 : le titre français de l'écran qui s'ouvre, la clé du rangement (3.118)
    struct Machine *machine = nullptr;                    // la machine du fil, le temps de run() (pour machine_ecran_titre_source)
    QStringList confirmations;                            // bouton à confirmer : « question ␟ mot », vide sinon (2.65)
    QVector<int> longueurs;                               // zone de texte : « au plus N caractères », 0 sinon (§ 22.6)
    QStringList unites;                                   // zone : « <CHF » devant, « >% » derrière, vide sinon (§ 22.6)
    QStringList curseurs;                                 // zone « en curseur » : « min␟max␟pas » (pas vide : à choisir), vide sinon (3.141)
    QVector<QVector<int>> valeurs_fiche;                  // texte de fiche (§ 22.3) : rang de la valeur, étiquette, lien ; vide sinon
    QVector<int> silences;                                // écoute (2.69) : le silence qui finit un passage, en ms ; 0 sinon
    // les descriptions des écrans du dessous (écrans empilés, § 22.3), rendues à la fermeture de celui du dessus
    struct Description { QVector<int> nb_colonnes; QStringList types_zones; QVector<int> facultatives; QVector<QStringList> choix_zones;
                         QVector<int> options_zones; QVector<QByteArray> images; QVector<QVector<int>> places;
                         QVector<int> graphiques; QVector<int> pistes_nommees; };
    QVector<Description> dessous;
    size_t colonnes_de(size_t element) const { return element < (size_t)nb_colonnes.size() ? (size_t)nb_colonnes[(int)element] : 0; }

private:
    QString chemin;
};

// grym-atelier veiller programme [--base f] [--ecriture d] [--un-tour] (3.64, grammaire § 23.9) : le veilleur de
// l'application, sans fenêtre (QCoreApplication), avec ce que l'atelier sait faire sans écran : envoyer sur internet,
// envoyer un courriel, transcrire, séparer les voix, alléger un son. Les chemins sont ceux de la ligne de commande, tels
// quels. Rend le code de sortie.
int veiller_application(const char *programme, const char *base, const char *ecriture, bool un_tour);

// Une touche seule d'un bouton (grammaire 3.94) : voir execution.cpp
class ToucheSeule : public QObject {
public:
    ToucheSeule(char touche, QPushButton *bouton);
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    char touche_;
    QPointer<QPushButton> bouton_;
};

class Execution : public QMainWindow {
    Q_OBJECT
public:
    class Arrangement *arrangement_des_boutons() const { return arrangement; }   // pour les essais
    void transcrire_dans(int cible, const QByteArray &octets);   // la transcription en arrière-plan (24 octobre 2026)
    explicit Execution(const QString &chemin);
    void placer_base(const QString &chemin) { travail.base_imposee = chemin; }   // avant demarrer()
    void placer_ecriture(const QString &dossier) { travail.dossier_ecriture = dossier; }   // avant demarrer()
    // Une application fabriquée : la fenêtre prend la taille de chaque écran qui n'en recouvre aucun (la connexion, puis
    // l'accueil), sans dépasser l'écran de l'ordinateur, et se centre ; plus grand, il défile. Avant demarrer().
    void ajuster_au_premier_ecran() { ajuster_fenetre = true; }
    // Une application fabriquée (3.64, grammaire § 23.9) : dès que son programme attend (un écran, une question), elle
    // lance son veilleur, son propre exécutable sans fenêtre (« veiller »), qui joue les échéances, y compris celles qui
    // envoient ou transcrivent ; elle l'arrête en se fermant. Avant demarrer(). Jamais dans l'atelier : un programme
    // qu'on essaie n'envoie pas de courriel dans le dos de qui l'écrit.
    void activer_veilleur() { veilleur_voulu = true; }
    ~Execution() override;
    void demarrer();
    void demander_micro();

protected:
    void closeEvent(QCloseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    bool micro_signale = false;   // le refus du micro dit une fois par lancement
    QTemporaryDir documents;      // les PDF montrés (2.25), le temps de la fenêtre
    int nb_documents = 0;
    void poser();
    void envoyer(int issue);
    void arreter();
    void terminer(bool ok, const QString &erreur, const QString &annulation);
    void ecrire(const QString &t, bool erreur = false);
    // Ce qui se voit (docs/atelier.md, § 8) : un écran ouvert occupe toute la fenêtre ; le fil et la zone des questions
    // n'apparaissent que pour une question, à la fin du programme, ou sur demande (Ctrl+J, « le fil d'exécution »).
    void ranger();
    bool console = false;
    QWidget *bas = nullptr;

    Travail travail;
    QTextBrowser *fil;
    class QSplitter *partage;
    QWidget *zone;
    QPushButton *bouton_envoyer, *bouton_annuler, *bouton_arreter;
    QLabel *etat;
    QVector<QWidget *> controles;   // un par champ
    QVector<QWidget *> videurs;     // case « vider », ou nullptr
    QVector<Saisie> fichiers_choisis;
    // L'écran ouvert (§ 22) : au-dessus du fil ; ses listes et ses boutons, par élément
    void montrer_ecran(const QString &titre, const QVector<int> &sortes, const QStringList &textes,
                       const QVector<QStringList> &colonnes);
    QVector<QWidget *> zones;              // zone de saisie de chaque élément, ou nullptr
    QVector<QWidget *> controles_ecran;    // ce qui montre chaque élément (libellé compris pour une zone), ou nullptr
    QVector<int> etats_recus;              // les derniers états de chaque élément (§ 22.6), bit ETAT_MODIFIE compris (2.67)
    bool saisie_en_suspens() const;        // une zone tapée que la machine n'a pas encore reçue (2.67)
    void fermer_par_echap();               // Échap : le bouton « Fermer » de l'écran, comme un clic (2.67)
    void annuler_geste();                  // 3.67 : défaire, refaire le dernier geste de l'écran qui attend
    void refaire_geste();
    QString texte_zone(int k) const;
    QVector<long> lignes_choisies;         // envoyées avec chaque événement (§ 22.2)
    QByteArray texte_envoye;
    void envoyer_evenement(SorteEvenement sorte, int element, int ligne);
    void effacer_erreurs_zones();
    QByteArray octets_envoyes;   // le fichier choisi dans une zone de fichier, gardé jusqu'à l'événement suivant
    bool fichier_envoye = false;
    QWidget *vue_ecran = nullptr;   // l'écran montré : sa zone de défilement, qui contient le cadre centré
    bool ajuster_fenetre = false;
    bool veilleur_voulu = false, veilleur_lance = false;
    class QProcess *veilleur = nullptr;   // le veilleur de l'application (macOS, Linux) ; sous Windows : veilleur_fils_lancer
    void lancer_veilleur();
    void arreter_veilleur();
    // les écrans du dessous, masqués tant qu'un écran les recouvre (§ 22.3)
    struct EcranMontre { QWidget *vue; QLabel *erreur; QVector<class QTableWidget *> tables; QVector<QPushButton *> boutons;
                         QVector<QWidget *> zones; QString titre; QVector<QWidget *> controles; };
    QVector<EcranMontre> recouverts;
    QPixmap logo;   // « … et le logo « … ». » (§ 22.5) : grand sur l'écran du dessous, petit sur les autres
    QPixmap signature;   // « … et la signature « … ». » (2.16) : en bandeau sur chaque écran ; le logo devient l'icône seule
    QLabel *erreur_ecran = nullptr;
    QLabel *signal_ecran = nullptr;   // « Signaler » (2.71) : posé au pied de la fenêtre, effacé après quelques secondes
    QTimer *signal_minuterie = nullptr;
    void placer_signal();
    // atelier 1.94 : un geste qui dure plus d'une demi-seconde se voit ; « Un instant… » et une barre, au pied de la fenêtre
    QWidget *occupe = nullptr;
    class Arrangement *arrangement = nullptr;   // le mode « Arranger » (3.118, atelier 1.112), né au premier écran dessiné
    QTimer *occupe_minuterie = nullptr;
    void placer_occupe();
    QVector<class QTableWidget *> tables;
    QVector<QPushButton *> boutons_ecran;
    bool attente_ecran = false;
    QShortcut *raccourci_annuler = nullptr, *raccourci_refaire = nullptr;   // 3.67, § 22.30
    // Un clic arrivé pendant qu'une zone envoyait sa valeur (le bouton prend le focus, la zone le perd et part la
    // première) : gardé, et envoyé dès que l'écran attend de nouveau, s'il est toujours le même (21 octobre 2026)
    int clic_en_attente = -1;
    // les changements de zone arrivés pendant que la machine travaillait (un menu choisi pendant un passage capté) :
    // gardés dans l'ordre, ils partent quand elle attend ; ils se perdaient en silence (3 novembre 2026)
    struct ChangementGarde { int element; QByteArray texte; QWidget *ecran; QPointer<QWidget> menu; };   // menu : le choix de langue, s'il en est un
    QVector<ChangementGarde> changements_en_attente;
    // Un clic : d'abord la valeur d'une zone encore modifiée (sous macOS, un bouton ne prend pas le focus : la zone
    // n'envoie rien d'elle-même), puis le clic, quand l'écran attend de nouveau (21 octobre 2026)
    void cliquer(int k);
    // 3.143 : le choix de langue k change pour `code` : une zone tapée part d'abord (comme avant un clic), puis le choix ;
    // la langue en cours, choisie de nouveau, ne fait rien (point 5)
    void changer_langue(int k, const QString &code);
    void remettre_menu_langue(QWidget *menu);
    QPointer<QWidget> focus_a_rendre;   // le contrôle qui avait le focus avant la bascule, rendu quand l'écran attend
    // un bouton « à confirmer » (2.65) : la question dans une fenêtre, Annuler d'abord ; le clic part si on confirme,
    // et, avec un mot à taper, le bouton ne s'active qu'une fois le mot écrit
    void confirmer(int k, QWidget *bouton, const QString &question, const QString &mot, bool par_la_croix = false);
    QWidget *ecran_du_clic = nullptr;
    bool attente = false, fini = false, fermer_a_la_fin = false;
    bool ecran_vu = false;
    int clic_apres_transcription = -1;       // un clic arrivé pendant une transcription : il part après elle
    QMap<int, QString> transcrits_a_envoyer; // les textes prêts pendant que la machine travaillait
    int reduction = 0;   // la fenêtre, réduite de ces pixels de chaque côté sous un écran qui recouvre l'accueil   // un écran s'est montré : à la fin, la fenêtre se ferme (24 octobre 2026)
    int images = 0;
    // Les sons du fil (§ 15.7) : « son:K » dans le texte, joués par un lecteur caché ; nom et octets
    // Les passages captés par les écoutes (2.69), dans l'ordre : chacun part quand son écran attend, et seulement
    // celui-là ; un écran recouvert garde les siens jusqu'à son retour, un écran fermé les perd.
    // La source : le bandeau de l'écoute ; son écran est celui de vue_ecran ou d'un écran recouvert qui le contient.
    struct Capture { QPointer<QWidget> source; int element; QByteArray wav; QString nom; };
    QList<Capture> captures;
    void envoyer_capture();
    long ligne_capture = -1;   // la ligne de l'écoute d'entité qui a capté (2.70), le temps d'envoyer l'événement
    void ecoutes_du_cadre(QWidget *cadre, int element, const QStringList &noms);
    QVector<QPair<QString, QByteArray>> sons_du_fil;
    class LecteurSon *lecteur_fil = nullptr;
    int son_joue = -1;
    void jouer_son_du_fil(int k);
    int lien_son(const QString &nom, const QByteArray &octets);   // range le son, rend son rang
};

// « La base est chiffrée. » (2.37) : demande le mot de passe dans une fenêtre, depuis n'importe quel fil ; une copie à
// libérer, ou NULL si l'utilisateur renonce. Pour machine_demande_mot_de_passe.
char *atelier_demander_mot_de_passe(void *contexte, int nouveau);

#endif
