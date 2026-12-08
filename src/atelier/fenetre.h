// GrymoiR : l'atelier, fenêtre principale (docs/atelier.md, jalon A1).
#ifndef GRYM_ATELIER_FENETRE_H
#define GRYM_ATELIER_FENETRE_H

#include <QMainWindow>
#include <QHash>
#include <QRegularExpression>

#include "projet.h"
#include "reecriture.h"
#include "schema.h"

#include <QVector>
#include <functional>

class Editeur;
class QFileSystemModel;
class ModeleProjet;
class QTreeView;
class QListWidget;
class QProcess;
class QAction;
class Aide;
class VueSchema;
class PanneauEntite;
class OngletEcrans;
class QTabWidget;
class QLabel;
class QMenu;
class BarreRecherche;
class RechercheProjet;

class Fenetre : public QMainWindow {
    Q_OBJECT
public:
    Fenetre();
    // Un dossier ouvre le projet ; un fichier ouvre son dossier, puis le fichier.
    void ouvrir(const QString &chemin);

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void choisir_projet();
    void ouvrir_projet(const QString &dossier);
    void ouvrir_fichier(const QString &chemin);
    void nouveau_fichier();   // Fichier > Nouveau fichier… : un fichier vide dans le projet, ouvert aussitôt
    // A5 (docs/atelier.md, § 5 quater) : les projets et leurs fichiers
    void nouveau_projet();
    void fermer_projet();
    void renommer_fichier_choisi();
    void supprimer_fichier_choisi();
    QString fichier_vise() const;          // le fichier choisi dans la liste, sinon celui de l'éditeur
    void remplir_recents(QMenu *menu);
    bool enregistrer();
    bool quitter_fichier();   // faux : l'utilisateur renonce
    void mettre_a_jour_titre();
    void montrer_diagnostic();
    void lancer();
    void arreter();
    void execution_finie();

    QString projet, fichier;
    Editeur *editeur;
    ModeleProjet *modele;
    QTreeView *arbre;
    QListWidget *erreurs;
    QProcess *execution = nullptr;         // le programme lancé, dans son propre processus
    QAction *action_lancer, *action_arreter;
    Aide *aide = nullptr;                  // la grammaire, ouverte au premier F1 (§ 6.5)
    Aide *guide = nullptr;                 // « Premiers pas » (docs/guide.md)
    QString erreur_execution;              // la dernière erreur d'exécution, en clair
    QString erreur_fichier;                // le fichier de cette erreur (le programme, ou un fichier utilisé)
    int erreur_ligne = 0, erreur_colonne = 0;
    QString programme_a_lancer();          // le fichier courant s'il est un programme, sinon (déclarations, aucun fichier ouvert) le programme principal
    bool demander_identite();   // nom, version, éditeur de l'application à fabriquer (§ 8)
    void choisir_principal();
    void rafraichir_schema();              // relit les entités du projet et redessine le schéma (A2-a)
    FichierProjet projet_fichier;          // projet.grymatelier (docs/atelier.md, § 6.1)
    VueSchema *schema;
    QTabWidget *onglets;
    QLabel *schema_etat;
    PanneauEntite *panneau;
    OngletEcrans *onglet_ecrans;           // A4 : l'onglet « Écrans »
    QAction *action_annuler_geste;
    QVector<Geste> gestes;                 // les gestes de l'éditeur de données, du plus ancien au plus récent
    QString entite_choisie;
    QVector<EntiteSchema> entites_lues;   // le schéma à sa dernière lecture
    QStringList types_lus;
    void montrer_choisie();
    // Un geste de l'éditeur de données : enregistre d'abord le code en cours, applique, puis relit tout.
    void appliquer(const std::function<QString(Geste *)> &geste, const QString &choisir_ensuite);
    void nouvelle_entite();
    void annuler_dernier_geste();
    void apres_geste(const QStringList &touches, const QString &choisir_ensuite);
public:
    // Les essais (atelier 1.133) : le schéma des données, le choix du programme principal (sans question s'il n'y en a
    // qu'un), « Annuler le dernier geste »
    VueSchema *vue_schema() const { return schema; }
    void choisir_le_principal() { choisir_principal(); }
    void montrer_les_donnees();   // l'onglet Données, comme un clic sur lui
    void annuler_le_dernier_geste() { annuler_dernier_geste(); }
    // Le menu Édition (1er novembre 2026) : chercher, remplacer, aller à la ligne, mettre en forme, taille du code
    BarreRecherche *barre_recherche = nullptr;
    RechercheProjet *recherche_projet = nullptr;
    void chercher_dans_le_projet();
    void remplacer_dans_le_projet(const QRegularExpression &motif, const QString &par);
    void mettre_en_forme();
    void renommer_partout();      // un nom, dans tout le code du projet, vérifié dans une copie avant d'écrire
    void aller_a_la_ligne();
    void taille_du_code(int pas);   // +1, −1 ; 0 : la taille normale (14)
    void fichier_precedent();       // Cmd+[ : le fichier ouvert juste avant, à la même place
    void aller_dans(const QString &chemin, int ligne, int colonne);   // ouvre (en enregistrant d'abord), puis y va
    void garder_disposition();      // la taille de la fenêtre et des panneaux, d'un lancement à l'autre
    bool reprendre_disposition();   // faux : rien de gardé (premier lancement)
private:
    QHash<QString, int> positions;  // le curseur de chaque fichier quitté, pendant la session
    QStringList historique;         // les fichiers ouverts, du plus ancien au plus récent
};

#endif
