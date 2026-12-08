// GrymoiR : l'atelier, fenêtre principale.
#include "fenetre.h"
#include "recherche.h"
#include "contenu.h"
#include "importation.h"
#include "editeur.h"
#include "fabrication.h"
#include "aide.h"
#include "schema.h"
#include "panneau.h"
#include "lien.h"
#include "onglet_ecrans.h"
#include "theme.h"
#include "secours.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QFile>
#include <QFileDialog>
#include <QPushButton>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QDialog>
#include <QFileInfo>
#include <QDirIterator>
#include <QFileSystemModel>
#include <QHash>
#include <QDir>
#include <QInputDialog>
#include <QLineEdit>
#include <QHeaderView>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextBrowser>
#include <QTimer>
#include <QToolBar>
#include <QSaveFile>
#include <QSettings>
#include <QSplitter>
#include <QStandardPaths>
#include <QLabel>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QStatusBar>
#include <QTreeView>

// Les fichiers du projet (grammaire, § 21) : un programme s'écrit en gras, un fichier de déclarations
// normalement ; le survol dit lequel. La sorte se calcule par l'analyse, et se garde tant que le fichier
// ne change pas sur le disque.
class ModeleProjet : public QFileSystemModel {
public:
    using QFileSystemModel::QFileSystemModel;
    enum Sorte { Inconnue, Programme, Declarations };

    Sorte sorte(const QString &chemin) const {
        const QFileInfo i(chemin);
        const auto c = cache.constFind(chemin);
        if (c != cache.constEnd() && c->first == i.lastModified()) return c->second;
        Sorte s = Inconnue;
        QFile f(chemin);
        if (f.open(QIODevice::ReadOnly)) {
            bool declarations = false;
            const Diagnostic_atelier d = analyser_source(QString::fromUtf8(f.readAll()),
                                                         chemin.endsWith(".grymc", Qt::CaseInsensitive), chemin, &declarations);
            s = !d.message.isEmpty() ? Inconnue : declarations ? Declarations : Programme;
        }
        cache.insert(chemin, qMakePair(i.lastModified(), s));
        return s;
    }

    QVariant data(const QModelIndex &index, int role) const override {
        if ((role == Qt::FontRole || role == Qt::ToolTipRole) && index.isValid() && !isDir(index)) {
            const Sorte s = sorte(filePath(index));
            if (role == Qt::ToolTipRole)
                return s == Programme ? QString("Programme") : s == Declarations ? QString("Fichier de déclarations")
                                                                                 : QString("Contient une erreur");
            QFont f;
            f.setBold(s == Programme);
            f.setItalic(s == Inconnue);
            return f;
        }
        return QFileSystemModel::data(index, role);
    }

private:
    mutable QHash<QString, QPair<QDateTime, Sorte>> cache;
};

Fenetre::Fenetre() {
    editeur = new Editeur;
    modele = new ModeleProjet(this);
    modele->setNameFilters({"*.grym", "*.grymc"});
    modele->setNameFilterDisables(false);   // les autres fichiers disparaissent, au lieu d'être grisés
    arbre = new QTreeView;
    arbre->setModel(modele);
    for (int k = 1; k < 4; k++) arbre->hideColumn(k);
    arbre->header()->hide();
    arbre->setContextMenuPolicy(Qt::CustomContextMenu);   // A5 : renommer, mettre à la corbeille
    connect(arbre, &QTreeView::customContextMenuRequested, this, [this](const QPoint &p) {
        const QModelIndex i = arbre->indexAt(p);
        if (!i.isValid() || !modele->fileInfo(i).isFile()) return;
        arbre->setCurrentIndex(i);
        QMenu m(this);
        m.addAction("Renommer…", this, &Fenetre::renommer_fichier_choisi);
        m.addAction("Mettre à la corbeille…", this, &Fenetre::supprimer_fichier_choisi);
        m.exec(arbre->viewport()->mapToGlobal(p));
    });
    connect(arbre, &QTreeView::activated, this, [this](const QModelIndex &i) {
        if (!modele->isDir(i)) ouvrir_fichier(modele->filePath(i));
    });
    connect(arbre, &QTreeView::clicked, this, [this](const QModelIndex &i) {
        if (!modele->isDir(i)) ouvrir_fichier(modele->filePath(i));
    });

    erreurs = new QListWidget;
    erreurs->setMaximumHeight(90);
    connect(erreurs, &QListWidget::itemActivated, this, [this](QListWidgetItem *i) {
        const int ligne = i->data(Qt::UserRole).toInt();
        const QString autre = i->data(Qt::UserRole + 2).toString();   // l'erreur est dans un autre fichier
        if (!autre.isEmpty() && QFileInfo(autre).absoluteFilePath() != QFileInfo(fichier).absoluteFilePath()) {
            ouvrir_fichier(QFileInfo(autre).absoluteFilePath());
            if (QFileInfo(autre).absoluteFilePath() != QFileInfo(fichier).absoluteFilePath()) return;
        }
        if (ligne > 0) editeur->aller_a(ligne, i->data(Qt::UserRole + 1).toInt());
    });
    connect(erreurs, &QListWidget::itemClicked, erreurs, &QListWidget::itemActivated);

    auto *droite = new QSplitter(Qt::Vertical);
    droite->setObjectName("partage-erreurs");
    // l'éditeur et, dessous, la barre de recherche (Cmd+F), cachée tant qu'on ne cherche pas
    auto *avec_barre = new QWidget;
    auto *pile_editeur = new QVBoxLayout(avec_barre);
    pile_editeur->setContentsMargins(0, 0, 0, 0);
    pile_editeur->setSpacing(0);
    pile_editeur->addWidget(editeur, 1);
    barre_recherche = new BarreRecherche(editeur);
    pile_editeur->addWidget(barre_recherche);
    droite->addWidget(avec_barre);
    droite->addWidget(erreurs);
    droite->setStretchFactor(0, 1);
    auto *centre = new QSplitter;
    centre->setObjectName("partage-projet");
    centre->addWidget(arbre);
    // Deux onglets : le code, et le schéma des données (A2-a), qui se relit chaque fois qu'on l'ouvre
    schema = new VueSchema;
    schema_etat = new QLabel;
    schema_etat->setWordWrap(true);
    panneau = new PanneauEntite;
    auto *barre_donnees = new QToolBar;
    barre_donnees->addAction("Nouvelle entité…", this, &Fenetre::nouvelle_entite);
    action_annuler_geste = barre_donnees->addAction("Annuler le dernier geste", this, &Fenetre::annuler_dernier_geste);
    action_annuler_geste->setEnabled(false);
    // Le contenu de la base : les objets conservés de l'entité choisie, en lecture seule (§ 5 quinquies)
    barre_donnees->addAction("Contenu de la base…", this, [this] {
        if (entite_choisie.isEmpty()) {
            statusBar()->showMessage("Choisis d'abord une entité dans le schéma.", 4000);
            return;
        }
        if (!fichier.isEmpty() && editeur->document()->isModified()) enregistrer();
        const QString cible = programme_a_lancer();   // la base porte le nom du programme (§ 16.5)
        if (cible.isEmpty()) return;
        auto *f = new FenetreContenu(base_du_programme(cible), entite_choisie, lire_schema(projet), this);
        f->setAttribute(Qt::WA_DeleteOnClose);
        f->show();
    })->setToolTip("Les objets conservés de l'entité choisie, en lecture seule");
    // Sauvegarder, restaurer, importer (§ 5 sexies)
    auto base_cible = [this](QString *programme) {
        if (!fichier.isEmpty() && editeur->document()->isModified()) enregistrer();
        *programme = programme_a_lancer();
        return programme->isEmpty() ? QString() : base_du_programme(*programme);
    };
    auto occupe = [this] {
        if (!execution) return false;
        statusBar()->showMessage("Le programme tourne : arrête-le d'abord, la base est à lui.", 5000);
        return true;
    };
    barre_donnees->addAction("Sauvegarder la base", this, [this, base_cible, occupe] {
        QString programme;
        const QString base = base_cible(&programme);
        if (base.isEmpty() || occupe()) return;
        QString copie;
        const QString e = sauvegarder_base(base, QDir(projet).filePath("Sauvegardes"), &copie);
        if (!e.isEmpty()) { QMessageBox::warning(this, "Sauvegarder la base", e); return; }
        statusBar()->showMessage(QString("Base sauvegardée : %1").arg(QDir(projet).relativeFilePath(copie)), 6000);
    })->setToolTip("Une copie datée de la base, dans le dossier « Sauvegardes » du projet");
    barre_donnees->addAction("Restaurer une sauvegarde…", this, [this, base_cible, occupe] {
        QString programme;
        const QString base = base_cible(&programme);
        if (base.isEmpty() || occupe()) return;
        const QString dossier = QDir(projet).filePath("Sauvegardes");
        const QString choix = QFileDialog::getOpenFileName(this, "Restaurer une sauvegarde",
                                                           QFileInfo::exists(dossier) ? dossier : projet, "Bases GrymoiR (*.grymd)");
        if (choix.isEmpty()) return;
        if (QMessageBox::question(this, "Restaurer une sauvegarde",
                                  QString("Remplacer la base de « %1 » par « %2 » ?\n\nLa base actuelle est d'abord "
                                          "sauvegardée dans « Sauvegardes » : tu pourras revenir en arrière.")
                                      .arg(QFileInfo(programme).fileName(), QFileInfo(choix).fileName()))
            != QMessageBox::Yes)
            return;
        QString avant;
        const QString e = restaurer_base(choix, base, dossier, &avant);
        if (!e.isEmpty()) { QMessageBox::warning(this, "Restaurer une sauvegarde", e); return; }
        bool refusee = false;   // la sauvegarde peut dater d'un autre schéma : la migration le dira avant de lancer
        const QString migration = apercu_migration(programme, &refusee);
        QMessageBox::information(this, "Restaurer une sauvegarde",
                                 QString("Base restaurée.%1\n\nAu prochain lancement : %2")
                                     .arg(avant.isEmpty() ? QString() : QString("\nL'ancienne est gardée : « %1 ».").arg(QFileInfo(avant).fileName()),
                                          migration));
    })->setToolTip("Remet une sauvegarde en service ; la base actuelle est sauvegardée d'abord");
    barre_donnees->addAction("Importer un tableau CSV…", this, [this, base_cible] {
        QString programme;
        if (base_cible(&programme).isEmpty()) return;
        const QString csv = QFileDialog::getOpenFileName(this, "Importer un tableau", projet, "Tableaux (*.csv *.txt)");
        if (csv.isEmpty()) return;
        // le programme lit le tableau depuis son dossier (§ 15.5) : un tableau d'ailleurs y est copié
        const QDir dossier = QFileInfo(programme).absoluteDir();
        QString cible = QFileInfo(csv).absoluteFilePath();
        const bool dedans = !dossier.relativeFilePath(cible).startsWith("..");
        if (!dedans) {
            QString nom = QFileInfo(csv).fileName();
            for (int n = 2; QFileInfo::exists(dossier.filePath(nom)); n++)
                nom = QString("%1 (%2).%3").arg(QFileInfo(csv).completeBaseName()).arg(n).arg(QFileInfo(csv).suffix());
            cible = dossier.filePath(nom);
        }
        DialogueImportation d(csv, dossier.relativeFilePath(cible), entite_choisie, lire_schema(projet), this);
        if (d.exec() != QDialog::Accepted || d.code().isEmpty()) return;
        if (!dedans && !QFile::copy(csv, cible)) {
            QMessageBox::warning(this, "Importer un tableau", QString("« %1 » n'a pas pu être copié dans le projet.").arg(csv));
            return;
        }
        const QString code = d.code();
        const auto avant = gestes.size();
        appliquer([=](Geste *g) { return ajouter_importation(projet, programme, code, g); }, entite_choisie);
        if (gestes.size() == avant) {
            if (!dedans) QFile::remove(cible);   // refusé : le message est affiché, la copie repart
            return;
        }
        statusBar()->showMessage(QString("Importation écrite dans « %1 » : elle se fera au prochain lancement.")
                                     .arg(QFileInfo(programme).fileName()), 8000);
    })->setToolTip("Écrit dans le programme la boucle qui conserve les lignes d'un tableau");
    auto *cote_a_cote = new QSplitter;
    cote_a_cote->addWidget(schema);
    cote_a_cote->addWidget(panneau);
    cote_a_cote->setStretchFactor(0, 1);
    cote_a_cote->setSizes({700, 420});
    auto *donnees = new QWidget;
    auto *pile = new QVBoxLayout(donnees);
    pile->setContentsMargins(0, 0, 0, 0);
    pile->addWidget(barre_donnees);
    pile->addWidget(cote_a_cote, 1);
    pile->addWidget(schema_etat);
    connect(schema, &VueSchema::choisie, this, [this](const QString &e) {
        entite_choisie = e;
        montrer_choisie();
    });
    connect(schema, &VueSchema::lier, this, [this](const QString &de, const QString &vers) {
        bool feminin = false, de_feminin = false;
        for (const auto &e : entites_lues) {
            if (e.nom == vers) feminin = e.feminin;
            if (e.nom == de) de_feminin = e.feminin;
        }
        ChampVoulu c;
        if (!demander_lien(this, de, de_feminin, vers, feminin, &c, false)) return;
        appliquer([=](Geste *g) { return ajouter_champ(projet, de, c, g); }, de);
    });
    connect(schema, &VueSchema::lien_choisi, this, [this](const QString &de, const QString &nom, bool supprimer) {
        if (supprimer) {
            appliquer([=](Geste *g) { return supprimer_champ(projet, de, nom, g); }, de);
            return;
        }
        for (const auto &e : entites_lues) {
            if (e.nom != de) continue;
            for (const auto &x : e.champs) {
                if (x.nom != nom) continue;
                ChampVoulu c;
                c.nom = x.nom; c.type = x.type; c.feminin = x.feminin; c.unique = x.unique;
                c.facultatif = x.facultatif; c.plusieurs = x.multiple; c.cascade = x.cascade; c.depart = x.depart;
                c.valeurs = x.valeurs;
                bool feminin = false;
                for (const auto &v : entites_lues) if (v.nom == x.type) feminin = v.feminin;
                if (!demander_lien(this, de, e.feminin, x.type, feminin, &c, true)) return;
                appliquer([=](Geste *g) { return modifier_champ(projet, de, nom, c, g); }, de);
                return;
            }
        }
    });
    connect(schema, &VueSchema::geste, this, [this](const std::function<QString(Geste *)> &faire) {
        appliquer(faire, entite_choisie);   // 1.133 : « Traduire… » d'un champ ; défait par « Annuler le dernier geste »
    });
    connect(panneau, &PanneauEntite::renommer, this, [this](const QString &a, const QString &n) {
        appliquer([=](Geste *g) { return renommer_entite(projet, a, n, g); }, n);
    });
    connect(panneau, &PanneauEntite::supprimer, this, [this](const QString &e) {
        if (QMessageBox::question(this, "Supprimer l'entité", QString("Supprimer « %1 » du code ?").arg(e)) != QMessageBox::Yes) return;
        appliquer([=](Geste *g) { return supprimer_entite(projet, e, g); }, QString());
    });
    connect(panneau, &PanneauEntite::ajouter_champ, this, [this](const QString &e, const ChampVoulu &c) {
        appliquer([=](Geste *g) { return ajouter_champ(projet, e, c, g); }, e);
    });
    connect(panneau, &PanneauEntite::modifier_champ, this, [this](const QString &e, const QString &a, const ChampVoulu &c) {
        appliquer([=](Geste *g) { return modifier_champ(projet, e, a, c, g); }, e);
    });
    connect(panneau, &PanneauEntite::supprimer_champ, this, [this](const QString &e, const QString &n) {
        appliquer([=](Geste *g) { return supprimer_champ(projet, e, n, g); }, e);
    });
    onglets = new QTabWidget;
    // le plan du fichier, à gauche du code (24 octobre 2026) : ses déclarations, un filtre, un clic y mène
    auto *code = new QSplitter(Qt::Horizontal);
    code->setObjectName("partage-plan");
    auto *plan = new PlanDuCode(editeur);
    plan->setMinimumWidth(160);
    code->addWidget(plan);
    code->addWidget(droite);
    code->setStretchFactor(1, 1);
    code->setSizes({240, 900});
    onglets->addTab(code, "Code");
    onglets->addTab(donnees, "Données");
    onglet_ecrans = new OngletEcrans;   // A4 : les écrans du projet, leur aperçu, leurs propriétés
    onglets->addTab(onglet_ecrans, "Écrans");
    connect(onglets, &QTabWidget::currentChanged, this, [this](int k) {
        if (k == 1) rafraichir_schema();
        if (k == 2 && !projet.isEmpty()) {
            if (!fichier.isEmpty() && editeur->document()->isModified()) enregistrer();   // l'aperçu lit les fichiers
            onglet_ecrans->montrer(projet);
        }
    });
    // A4-b : écrire des écrans. Le fichier : celui des écrans existants, sinon le programme principal, sinon le fichier ouvert.
    auto cible_des_ecrans = [this]() {
        const auto e = lire_ecrans(projet);
        if (!e.isEmpty()) return e.first().fichier;
        if (!projet_fichier.programme_principal.isEmpty()) return QDir(projet).absoluteFilePath(projet_fichier.programme_principal);
        return QFileInfo(fichier).absoluteFilePath();
    };
    connect(onglet_ecrans, &OngletEcrans::generer, this, [this, cible_des_ecrans] {
        if (projet.isEmpty()) return;
        QStringList noms;
        for (const auto &e : lire_schema(projet)) noms << e.nom;
        if (noms.isEmpty()) { statusBar()->showMessage("Aucune entité conservée : déclares-en une d'abord.", 5000); return; }
        bool ok = false;
        const QString entite = QInputDialog::getItem(this, "Écran pour une entité", "Entité :", noms, 0, false, &ok);
        if (!ok) return;
        const QString cible = cible_des_ecrans();
        if (cible.isEmpty()) { statusBar()->showMessage("Ouvre d'abord un fichier du projet.", 5000); return; }
        appliquer([=](Geste *g) { return generer_ecran(projet, cible, entite, g); }, entite_choisie);
        if (gestes.isEmpty() || !gestes.last().description.contains(entite)) return;   // refusé : le message est affiché
        // le programme principal ouvre-t-il l'écran d'accueil ? sinon, l'atelier propose de l'écrire (§ 5 bis)
        const QString principal = projet_fichier.programme_principal.isEmpty() ? QString()
                                                                                : QDir(projet).absoluteFilePath(projet_fichier.programme_principal);
        QFile f(principal);
        if (!principal.isEmpty() && f.open(QIODevice::ReadOnly) && !QString::fromUtf8(f.readAll()).contains("Ouvrir l'écran d'accueil")) {
            f.close();
            if (QMessageBox::question(this, "Écran d'accueil",
                                      QString("Écrire « Ouvrir l'écran d'accueil. » à la fin de « %1 » ?").arg(QFileInfo(principal).fileName()))
                == QMessageBox::Yes)
                appliquer([=](Geste *g) { return ajouter_phrase_finale(projet, principal, "Ouvrir l'écran d'accueil.", g); }, entite_choisie);
        }
    });
    connect(onglet_ecrans, &OngletEcrans::ecran_vide, this, [this, cible_des_ecrans] {
        if (projet.isEmpty()) return;
        bool ok = false;
        const QString nom = QInputDialog::getText(this, "Nouvel écran vide", "Nom, après « L'écran » (« de recherche », « des factures ») :",
                                                  QLineEdit::Normal, "de recherche", &ok);
        if (!ok) return;
        // La disposition dès la création : décrite (colonnes et blocs) ou libre, au pixel (grammaire, § 22.9)
        const QStringList dispositions = {"Libre : chaque élément placé au pixel, avec la grille",
                                          "Décrite : les éléments s'empilent, l'écran s'adapte"};
        const QString d = QInputDialog::getItem(this, "Nouvel écran vide", "Disposition :", dispositions, 0, false, &ok);
        if (!ok) return;
        const bool libre = d == dispositions[0];
        const QString cible = cible_des_ecrans();
        appliquer([=](Geste *g) { return nouvel_ecran(projet, cible, nom, g, libre); }, entite_choisie);
    });
    connect(onglet_ecrans, &OngletEcrans::geste, this, [this](const std::function<QString(Geste *)> &faire) {
        appliquer(faire, entite_choisie);   // A4-c : réanalysé, annulé s'il casse, défait par « Annuler le dernier geste »
    });
    connect(onglet_ecrans, &OngletEcrans::ouvrir, this, [this](const QString &f, int ligne) {
        onglets->setCurrentIndex(0);
        ouvrir_fichier(f);
        if (QFileInfo(fichier).absoluteFilePath() == QFileInfo(f).absoluteFilePath()) editeur->aller_a(ligne, 1);
    });
    auto *garder = new QTimer(this);   // la disposition s'écrit quand on cesse de déplacer les boîtes
    garder->setSingleShot(true);
    garder->setInterval(600);
    connect(schema, &VueSchema::deplacee, garder, qOverload<>(&QTimer::start));
    connect(garder, &QTimer::timeout, this, [this] {
        projet_fichier.positions = schema->positions();
        if (!projet_fichier.ecrire()) statusBar()->showMessage("projet.grymatelier n'a pas pu être écrit.", 5000);
    });
    connect(schema, &VueSchema::ouvrir, this, [this](const QString &f, int ligne) {
        onglets->setCurrentIndex(0);
        ouvrir_fichier(f);
        if (QFileInfo(fichier).absoluteFilePath() == QFileInfo(f).absoluteFilePath()) editeur->aller_a(ligne, 1);
    });
    centre->addWidget(onglets);
    centre->setStretchFactor(1, 1);
    centre->setSizes({220, 900});
    setCentralWidget(centre);

    QMenu *menu = menuBar()->addMenu("Fichier");
    QAction *a = menu->addAction("Nouveau projet…", this, &Fenetre::nouveau_projet);
    a->setShortcut(QKeySequence("Ctrl+Shift+N"));
    a = menu->addAction("Nouveau fichier…", this, &Fenetre::nouveau_fichier);
    a->setShortcut(QKeySequence::New);
    a = menu->addAction("Ouvrir un projet…", this, &Fenetre::choisir_projet);
    a->setShortcut(QKeySequence::Open);
    QMenu *recents = menu->addMenu("Projets récents");   // relue à chaque ouverture du menu
    connect(recents, &QMenu::aboutToShow, this, [this, recents] { remplir_recents(recents); });
    remplir_recents(recents);
    // Les exemples qu'embarque l'application installée (GrymoiR.app/Contents/Resources/Exemples) : chacun s'installe
    // dans Documents/GrymoiR s'il y manque, jamais par-dessus une copie existante, puis s'ouvre.
    const QDir exemples(QApplication::applicationDirPath() + "/../Resources/Exemples");
    for (const QString &nom : exemples.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        menu->addAction(QString("Ouvrir l'exemple « %1 »").arg(nom), this, [this, exemples, nom] {
            const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
            QString erreur;
            const QString d = installer_exemple(exemples.filePath(nom), QDir(documents).filePath("GrymoiR"), &erreur);
            if (d.isEmpty()) QMessageBox::warning(this, "Atelier", erreur);
            else ouvrir(d);
        });
    }
    // Les projets du dépôt (projets/), quand l'atelier tourne depuis le dépôt (./atelier) : on les ouvre sur place.
    {
        bool depot_trouve = false;
        const QStringList du_depot = projets_du_depot(QApplication::applicationDirPath(), &depot_trouve);
        if (depot_trouve) {
            QMenu *depot = menu->addMenu("Projets du dépôt");
            for (const QString &chemin : du_depot)
                depot->addAction(QFileInfo(chemin).fileName(), this, [this, chemin] { ouvrir(chemin); })->setStatusTip(chemin);
            if (du_depot.isEmpty()) depot->addAction("(aucun)")->setEnabled(false);
        }
    }
    menu->addSeparator();
    menu->addAction("Renommer le fichier…", this, &Fenetre::renommer_fichier_choisi);
    menu->addAction("Mettre le fichier à la corbeille…", this, &Fenetre::supprimer_fichier_choisi);
    menu->addSeparator();
    a = menu->addAction("Enregistrer", this, [this] { enregistrer(); });
    a->setShortcut(QKeySequence::Save);
    menu->addAction("Fermer le projet", this, &Fenetre::fermer_projet);
    menu->addSeparator();
    a = menu->addAction("Quitter", this, &QWidget::close);
    a->setShortcut(QKeySequence::Quit);
    a->setMenuRole(QAction::QuitRole);

    // Édition (1er novembre 2026) : ce que tout éditeur de code a ; dans les onglets Données et Écrans, Annuler défait le
    // dernier geste (le même que « Annuler le dernier geste » de la barre des données)
    QMenu *edition = menuBar()->addMenu(QString::fromUtf8("Édition"));
    a = edition->addAction(QString::fromUtf8("Annuler"), this, [this] {
        if (onglets->currentIndex() == 0) editeur->undo();
        else annuler_dernier_geste();
    });
    a->setShortcut(QKeySequence::Undo);
    a->setShortcutContext(Qt::WindowShortcut);
    a = edition->addAction(QString::fromUtf8("Rétablir"), this, [this] { if (onglets->currentIndex() == 0) editeur->redo(); });
    a->setShortcut(QKeySequence::Redo);
    edition->addSeparator();
    auto vers_code = [this] { onglets->setCurrentIndex(0); };
    a = edition->addAction(QString::fromUtf8("Chercher…"), this, [this, vers_code] {
        if (fichier.isEmpty()) return;
        vers_code();
        barre_recherche->montrer(false);
    });
    a->setShortcut(QKeySequence::Find);
    a = edition->addAction(QString::fromUtf8("Suivante"), this, [this] { if (!barre_recherche->suivant()) QApplication::beep(); });
    a->setShortcut(QKeySequence::FindNext);
    a = edition->addAction(QString::fromUtf8("Précédente"), this, [this] { if (!barre_recherche->suivant(true)) QApplication::beep(); });
    a->setShortcut(QKeySequence::FindPrevious);
    a = edition->addAction(QString::fromUtf8("Remplacer…"), this, [this, vers_code] {
        if (fichier.isEmpty()) return;
        vers_code();
        barre_recherche->montrer(true);
    });
    a->setShortcut(QKeySequence("Ctrl+Alt+F"));
    a = edition->addAction(QString::fromUtf8("Chercher dans le projet…"), this, &Fenetre::chercher_dans_le_projet);
    a->setShortcut(QKeySequence("Ctrl+Shift+F"));
    a = edition->addAction(QString::fromUtf8("Renommer partout…"), this, &Fenetre::renommer_partout);
    a->setShortcut(QKeySequence("Ctrl+Alt+R"));
    a->setStatusTip(QString::fromUtf8("Un nom dans tout le code du projet ; vérifié dans une copie avant d'écrire ; annulable"));
    edition->addSeparator();
    a = edition->addAction(QString::fromUtf8("Aller à la ligne…"), this, &Fenetre::aller_a_la_ligne);
    a->setShortcut(QKeySequence("Ctrl+L"));
    a = edition->addAction(QString::fromUtf8("Fichier précédent"), this, &Fenetre::fichier_precedent);
    a->setShortcut(QKeySequence("Ctrl+["));
    a = edition->addAction(QString::fromUtf8("Mettre en forme"), this, &Fenetre::mettre_en_forme);
    a->setShortcut(QKeySequence("Ctrl+Shift+I"));
    a->setStatusTip(QString::fromUtf8("La forme canonique du fichier (grym formater) ; Cmd+Z la défait"));
    edition->addSeparator();
    a = edition->addAction(QString::fromUtf8("Agrandir le texte"), this, [this] { taille_du_code(+1); });
    a->setShortcuts({QKeySequence::ZoomIn, QKeySequence("Ctrl+=")});
    a = edition->addAction(QString::fromUtf8("Réduire le texte"), this, [this] { taille_du_code(-1); });
    a->setShortcut(QKeySequence::ZoomOut);
    a = edition->addAction(QString::fromUtf8("Taille normale"), this, [this] { taille_du_code(0); });
    a->setShortcut(QKeySequence("Ctrl+0"));

    QMenu *programme = menuBar()->addMenu("Programme");
    action_lancer = programme->addAction("Lancer", this, &Fenetre::lancer);
    action_lancer->setShortcut(QKeySequence("Ctrl+R"));
    action_arreter = programme->addAction("Arrêter", this, &Fenetre::arreter);
    action_arreter->setShortcut(QKeySequence("Ctrl+."));
    action_arreter->setEnabled(false);
    programme->addSeparator();
    programme->addAction("Choisir le programme principal…", this, &Fenetre::choisir_principal);
    programme->addSeparator();
    // Une application autonome, pour ce système (docs/atelier.md, § 8) : « Nom.dmg » sous macOS, une archive sous Linux
    programme->addAction("Fabriquer l'application…", this, [this] {
        if (projet.isEmpty()) { QMessageBox::information(this, "Atelier", "Ouvre d'abord un projet."); return; }
        if (!enregistrer()) return;
        const QString a_lancer = programme_a_lancer();   // le même programme que « Lancer »
        if (a_lancer.isEmpty()) { QMessageBox::information(this, "Atelier", "Choisis d'abord le programme principal."); return; }
        const QString principal = QDir(projet).relativeFilePath(a_lancer);
        if (!demander_identite()) return;   // nom affiché, version, éditeur : gardés dans projet.grymatelier
        const QString bureau = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
        const QString destination = QFileDialog::getExistingDirectory(this, "Où ranger l'application ?", bureau);
        if (destination.isEmpty()) return;
        statusBar()->showMessage("Fabrication de l'application…");
        QApplication::setOverrideCursor(Qt::WaitCursor);
        QString erreur, remarque;
        const QString paquet = fabriquer_application(projet, principal, destination, &erreur, &remarque);
        QApplication::restoreOverrideCursor();
        statusBar()->clearMessage();
        if (paquet.isEmpty()) QMessageBox::warning(this, "Atelier", erreur);
        else QMessageBox::information(this, "Atelier", QString("Application fabriquée :\n%1%2").arg(paquet, remarque.isEmpty() ? QString() : "\n\n" + remarque));
    });
    // La clé de secours du développeur (base chiffrée, étape 3 ; grammaire, § 16.18)
    programme->addSeparator();
    QMenu *secours = programme->addMenu("Clé de secours");
    secours->addAction("Créer ma clé de secours…", this, [this] { secours_creer_dialogue(this); });
    secours->addAction("Poser la clé de secours dans le projet", this, [this] { secours_poser_dialogue(this, projet); });
    secours->addAction("Rouvrir une base avec la clé de secours…", this, [this] { secours_rouvrir_dialogue(this); });
    QMenu *menu_aide = menuBar()->addMenu("Aide");
    QAction *langage = menu_aide->addAction("Le langage GrymoiR", this, [this] {
        if (!aide) aide = new Aide(this);
        aide->setWindowFlag(Qt::Window);
        // Aide en contexte : le curseur dans le code, sur un mot du langage, ouvre sa section (« Selon » → § 10.5).
        if (editeur->hasFocus()) {
            const QTextCursor c = editeur->textCursor();
            const QString section = section_au_curseur(c.block().text(), c.positionInBlock());
            if (!section.isEmpty()) aide->aller_au_titre(section);
        }
        aide->show();
        aide->raise();
        aide->activateWindow();
    });
    langage->setShortcut(QKeySequence::HelpContents);   // F1 ; Cmd+? sous macOS
    // Le guide pour débuter : une application complète, chapitre par chapitre (docs/guide.md)
    menu_aide->addAction("Premiers pas", this, [this] {
        if (!guide) guide = new Aide(this, ":/documentation/guide.md", "Premiers pas avec GrymoiR");
        guide->setWindowFlag(Qt::Window);
        guide->show();
        guide->raise();
        guide->activateWindow();
    });
    // Les polices et les icônes du thème voyagent avec leur licence (OFL 1.1 ; ISC et MIT) : elles se lisent ici.
    // Shine, l'encodeur MP3 (LGPL 2), y est aussi depuis le 18 novembre 2026 : sa licence demande d'être citée et jointe.
    menu_aide->addAction("Licences des composants", this, [] {
        auto *d = new QTextBrowser;
        d->setAttribute(Qt::WA_DeleteOnClose);
        d->setWindowFlag(Qt::Window);
        d->setWindowTitle("Licences des composants");
        QString t;
        for (const char *f : {":/licences/atkinson/OFL-Next.txt", ":/licences/atkinson/OFL-Mono.txt", ":/licences/lucide/LICENSE", ":/licences/shine/COPYING"}) {
            QFile l(f);
            if (l.open(QIODevice::ReadOnly)) t += QString::fromUtf8(l.readAll()) + "\n\n────────\n\n";
        }
        d->setPlainText("Polices : Atkinson Hyperlegible Next et Mono. Icônes : Lucide.\n\n" + avis_des_licences() + "\n────────\n\n" + t);
        d->resize(640, 720);
        d->show();
    });
    QToolBar *barre = addToolBar("Programme");
    barre->setMovable(false);
    barre->addAction(action_lancer);
    barre->addAction(action_arreter);
    if (QWidget *b = barre->widgetForAction(action_lancer)) b->setProperty("role", "principal");   // feuille du thème

    connect(editeur, &Editeur::diagnostic_change, this, &Fenetre::montrer_diagnostic);
    connect(editeur->document(), &QTextDocument::modificationChanged, this, &Fenetre::mettre_a_jour_titre);
    editeur->setEnabled(false);
    resize(1200, 780);
    if (QSettings().contains("taille du code")) taille_du_code(-100);   // relit la taille retenue, sans la changer
    mettre_a_jour_titre();
}

void Fenetre::ouvrir(const QString &chemin) {
    const QFileInfo i(chemin);
    if (i.isDir()) {
        ouvrir_projet(i.absoluteFilePath());
    } else if (i.isFile()) {
        ouvrir_projet(i.absolutePath());
        ouvrir_fichier(i.absoluteFilePath());
    } else {
        statusBar()->showMessage(QString("« %1 » introuvable.").arg(chemin), 5000);
    }
}

void Fenetre::nouveau_fichier() {
    if (projet.isEmpty()) {
        QMessageBox::information(this, "Atelier", "Ouvre d'abord un projet : un dossier, où le fichier sera créé.");
        return;
    }
    bool ok = false;
    const QString nom = QInputDialog::getText(this, "Nouveau fichier", "Nom du fichier (sans extension : .grym) :",
                                              QLineEdit::Normal, QString(), &ok);
    if (!ok) return;
    QString erreur;
    const QString chemin = creer_fichier(projet, nom, &erreur);
    if (chemin.isEmpty()) { QMessageBox::warning(this, "Atelier", erreur); return; }
    ouvrir_fichier(chemin);
}

void Fenetre::choisir_projet() {
    QSettings reglages;
    const QString d = QFileDialog::getExistingDirectory(this, "Ouvrir un projet",
                                                        reglages.value("dernier projet").toString());
    if (!d.isEmpty()) ouvrir_projet(d);
}

void Fenetre::ouvrir_projet(const QString &dossier) {
    // un groupe (« projets/Praxis ») ne s'ouvre pas comme un projet : on lançait et fabriquait alors le programme d'une seule
    // de ses versions, quelle que soit celle qu'on regardait (24 octobre 2026) ; on choisit la version
    const QStringList versions = projets_du_groupe(dossier);
    if (!versions.isEmpty()) {
        QStringList noms;
        for (const QString &v : versions) noms << QFileInfo(v).fileName();
        if (!qEnvironmentVariableIsEmpty("GRYMOIR_ESSAIS")) { ouvrir_projet(versions.first()); return; }
        bool ok = false;
        const QString choix = QInputDialog::getItem(this, QString::fromUtf8("Ouvrir"),
                                                    QString::fromUtf8("« %1 » regroupe plusieurs projets : lequel ouvrir ?")
                                                        .arg(QFileInfo(dossier).fileName()),
                                                    noms, 0, false, &ok);
        if (ok) ouvrir_projet(versions.at(noms.indexOf(choix)));
        return;
    }
    if (!quitter_fichier()) return;
    // les gestes d'un autre projet ne s'annulent pas d'ici : ils réécriraient ses fichiers en silence
    gestes.clear();
    action_annuler_geste->setEnabled(false);
    action_annuler_geste->setToolTip(QString());
    projet = dossier;
    fichier.clear();
    editeur->charger(QString(), false);
    editeur->setEnabled(false);
    erreurs->clear();
    arbre->setRootIndex(modele->setRootPath(dossier));
    arbre->show();
    QSettings reglages;
    reglages.setValue("dernier projet", dossier);
    reglages.setValue("projets récents", recents_avec(reglages.value("projets récents").toStringList(), dossier));
    projet_fichier.lire(dossier);
    // le programme principal quittait autrefois les réglages de la machine : il déménage dans le projet
    const QString ancien = reglages.value("programme principal/" + QFileInfo(dossier).absoluteFilePath()).toString();
    if (projet_fichier.programme_principal.isEmpty() && !ancien.isEmpty() && QFileInfo::exists(ancien)) {
        projet_fichier.programme_principal = QDir(dossier).relativeFilePath(ancien);
        projet_fichier.ecrire();
    }
    // 1.133 : jamais le programme principal du projet d'avant, même si l'onglet Données ne se relit pas maintenant
    schema->programme_traduit(projet_fichier.programme_principal.isEmpty() ? QString()
                                                                           : QDir(dossier).absoluteFilePath(projet_fichier.programme_principal));
    if (onglets->currentIndex() == 1) rafraichir_schema();
    mettre_a_jour_titre();
}

void Fenetre::ouvrir_fichier(const QString &chemin) {
    if (chemin == fichier || !quitter_fichier()) return;
    QFile f(chemin);
    if (!f.open(QIODevice::ReadOnly)) {
        QMessageBox::warning(this, "Atelier", QString("« %1 » ne s'ouvre pas.").arg(chemin));
        return;
    }
    const QByteArray octets = f.readAll();
    QString texte = QString::fromUtf8(octets);
    if (texte.toUtf8() != octets) {   // le cœur refuserait aussi : les sources sont en UTF-8 (charte, art. 3)
        QMessageBox::warning(this, "Atelier", QString("« %1 » n'est pas en UTF-8.").arg(QFileInfo(chemin).fileName()));
        return;
    }
    if (!fichier.isEmpty()) positions[QFileInfo(fichier).absoluteFilePath()] = editeur->textCursor().position();
    fichier = chemin;
    const QString absolu = QFileInfo(chemin).absoluteFilePath();
    historique.removeAll(absolu);
    historique << absolu;
    editeur->setEnabled(true);
    editeur->charger(texte, chemin.endsWith(".grymc", Qt::CaseInsensitive), chemin);
    if (positions.contains(absolu)) {   // revenu dans un fichier : le curseur où on l'avait laissé
        QTextCursor c = editeur->textCursor();
        c.setPosition(qMin(positions.value(absolu), (int)editeur->document()->characterCount() - 1));
        editeur->setTextCursor(c);
        editeur->centerCursor();
    }
    if (barre_recherche) barre_recherche->hide();
    arbre->setCurrentIndex(modele->index(chemin));
    mettre_a_jour_titre();
}

bool Fenetre::enregistrer() {
    if (fichier.isEmpty()) return true;
    QSaveFile f(fichier);   // écrit à côté, puis remplace : une panne ne laisse jamais un fichier à moitié écrit
    if (!f.open(QIODevice::WriteOnly) || f.write(editeur->toPlainText().toUtf8()) < 0 || !f.commit()) {
        QMessageBox::warning(this, "Atelier", QString("« %1 » n'a pas pu être enregistré.").arg(fichier));
        return false;
    }
    editeur->document()->setModified(false);
    statusBar()->showMessage("Enregistré.", 2000);
    return true;
}

bool Fenetre::quitter_fichier() {
    if (fichier.isEmpty() || !editeur->document()->isModified()) return true;
    const auto r = QMessageBox::question(this, "Atelier",
                                         QString("« %1 » a changé. L'enregistrer ?").arg(QFileInfo(fichier).fileName()),
                                         QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (r == QMessageBox::Save) return enregistrer();
    return r == QMessageBox::Discard;
}

void Fenetre::closeEvent(QCloseEvent *e) {
    if (!quitter_fichier()) {
        e->ignore();
        return;
    }
    garder_disposition();
    if (execution) {   // l'atelier ne laisse pas un programme orphelin : il l'arrête, qui annule
        disconnect(execution, nullptr, this, nullptr);
        execution->terminate();
        if (!execution->waitForFinished(5000)) execution->kill();
    }
    e->accept();
}

void Fenetre::mettre_a_jour_titre() {
    QString t = "GrymoiR";
    if (!projet.isEmpty()) t = QFileInfo(projet).fileName() + " – " + t;
    if (!fichier.isEmpty()) t = QFileInfo(fichier).fileName() + (editeur->document()->isModified() ? " •" : "") + " – " + t;
    setWindowTitle(t);
}

void Fenetre::montrer_diagnostic() {
    erreurs->clear();
    if (fichier.isEmpty()) return;
    auto ajouter = [this](const QString &texte, int ligne, int colonne, bool rouge, const QString &autre = QString()) {
        auto *i = new QListWidgetItem(texte, erreurs);
        i->setData(Qt::UserRole, ligne);
        i->setData(Qt::UserRole + 1, colonne);
        i->setData(Qt::UserRole + 2, autre);
        if (rouge) i->setForeground(Theme::courant().couleur("danger"));
    };
    const auto &d = editeur->diagnostic();
    if (d.message.isEmpty()) ajouter("Aucune erreur.", 0, 0, false);
    else if (d.ligne > 0) ajouter(QString("Ligne %1, colonne %2 : %3").arg(d.ligne).arg(d.colonne).arg(d.message), d.ligne, d.colonne, true);
    else ajouter(d.message, 0, 0, true);
    // les suivantes (1er novembre 2026) : en couleur ordinaire, car corriger la première peut les faire disparaître
    for (const auto &e : d.suivantes)
        ajouter(QString::fromUtf8("Puis, ligne %1, colonne %2 : %3").arg(e.ligne).arg(e.colonne).arg(e.message), e.ligne, e.colonne, false);
    if (!d.suivantes.isEmpty()) {
        erreurs->setMaximumHeight(qMin(90 + 18 * (int)d.suivantes.size(), 220));
        auto *i = new QListWidgetItem(QString::fromUtf8("Les erreurs après la première peuvent en être la suite : corrige d'abord la première."), erreurs);
        i->setFlags(Qt::ItemIsEnabled);
        i->setForeground(Theme::courant().couleur("texte-2"));
    } else erreurs->setMaximumHeight(90);
    if (!erreur_execution.isEmpty()) {
        const bool ici = erreur_fichier.isEmpty()
                      || QFileInfo(erreur_fichier).absoluteFilePath() == QFileInfo(fichier).absoluteFilePath();
        const QString ou = ici ? QString() : QString("« %1 », ").arg(QDir(projet).relativeFilePath(erreur_fichier));
        ajouter(erreur_ligne > 0 ? QString("Exécution, %1ligne %2, colonne %3 : %4").arg(ou).arg(erreur_ligne).arg(erreur_colonne).arg(erreur_execution)
                                 : QString("Exécution : %1").arg(erreur_execution),
                erreur_ligne, erreur_colonne, true, ici ? QString() : erreur_fichier);
    }
}

void Fenetre::lancer() {
    if (execution) return;
    if (projet.isEmpty() && fichier.isEmpty()) {   // l'atelier vide : rien à lancer, et il le dit
        statusBar()->showMessage("Ouvre d'abord un projet.", 4000);
        return;
    }
    if (!fichier.isEmpty()) {   // au démarrage, le projet est rouvert sans fichier : on lance alors le programme principal
        if (editeur->document()->isModified() && !enregistrer()) return;   // on lance ce qui est sur le disque
        const auto &d = editeur->diagnostic();
        if (!d.message.isEmpty()) {   // inutile de lancer : l'erreur est déjà connue
            if (d.ligne > 0) editeur->aller_a(d.ligne, d.colonne);
            statusBar()->showMessage("Corrige d'abord l'erreur signalée.", 4000);
            return;
        }
    }
    const QString cible = programme_a_lancer();   // un fichier de déclarations lance le programme principal (§ 21)
    if (cible.isEmpty()) return;
    {   // A2-c : une migration que la base refusera se dit avant de lancer, pas au milieu
        bool refusee = false;
        const QString a = apercu_migration(cible, &refusee);
        if (refusee) {
            QMessageBox::warning(this, "Migration refusée",
                                 QString("Le lancement de « %1 » serait refusé : la base détruirait des données, et "
                                         "elle restera telle quelle.\n\n%2").arg(QFileInfo(cible).fileName(), a));
            return;
        }
    }
    erreur_execution.clear();
    erreur_fichier.clear();
    erreur_ligne = erreur_colonne = 0;
    montrer_diagnostic();
    execution = new QProcess(this);
    execution->setProgram(QCoreApplication::applicationFilePath());
    execution->setArguments({"--lancer", cible});
    execution->setWorkingDirectory(QFileInfo(cible).absolutePath());
    execution->setProcessChannelMode(QProcess::SeparateChannels);
    connect(execution, &QProcess::finished, this, &Fenetre::execution_finie);
    connect(execution, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) execution_finie();
    });
    execution->start();
    action_lancer->setEnabled(false);
    action_arreter->setEnabled(true);
    statusBar()->showMessage(QString("« %1 » tourne.").arg(QFileInfo(cible).fileName()));
}

QString Fenetre::programme_a_lancer() {
    if (!fichier.isEmpty() && !editeur->declarations()) return QFileInfo(fichier).absoluteFilePath();
    auto retenu = [this] {
        return projet_fichier.programme_principal.isEmpty() ? QString()
                                                            : QDir(projet).absoluteFilePath(projet_fichier.programme_principal);
    };
    if (!retenu().isEmpty() && QFileInfo::exists(retenu()) && modele->sorte(retenu()) == ModeleProjet::Programme) return retenu();
    choisir_principal();
    return QFileInfo::exists(retenu()) ? retenu() : QString();
}

// Les programmes du projet ; un seul est retenu sans question, plusieurs font demander, une fois.
// L'identité de l'application, avant de la fabriquer (docs/atelier.md, § 8) : le nom que verra le client, la version,
// l'éditeur ; préremplie, gardée dans projet.grymatelier pour la fois suivante et pour la fabrication par GitHub.
bool Fenetre::demander_identite() {
    const Identite id = identite_du_projet(projet);
    QDialog d(this);
    d.setWindowTitle("Fabriquer l'application");
    auto *f = new QFormLayout(&d);
    auto *nom = new QLineEdit(id.nom), *version = new QLineEdit(id.version), *editeur = new QLineEdit(id.editeur);
    editeur->setPlaceholderText("ton nom, ou celui de ton entreprise (facultatif)");
    f->addRow("Nom de l'application", nom);
    f->addRow("Version", version);
    f->addRow(QString::fromUtf8("Éditeur"), editeur);
    auto *boutons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    boutons->button(QDialogButtonBox::Ok)->setText("Continuer");
    connect(boutons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    connect(boutons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    f->addRow(boutons);
    for (;;) {
        if (d.exec() != QDialog::Accepted) return false;
        const QString erreur = identite_refusee(nom->text(), version->text());
        if (erreur.isEmpty()) break;
        QMessageBox::warning(this, "Fabriquer l'application", erreur);
    }
    projet_fichier.nom_application = nom->text().trimmed() == QFileInfo(projet).fileName() ? QString() : nom->text().trimmed();
    projet_fichier.version = version->text().trimmed();
    projet_fichier.editeur = editeur->text().trimmed();
    if (!projet_fichier.ecrire()) statusBar()->showMessage("projet.grymatelier n'a pas pu être écrit.", 5000);
    return true;
}

void Fenetre::choisir_principal() {
    if (projet.isEmpty()) return;
    QStringList programmes;
    QDirIterator it(projet, {"*.grym", "*.grymc"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString c = QFileInfo(it.next()).absoluteFilePath();
        if (modele->sorte(c) == ModeleProjet::Programme) programmes << QDir(projet).relativeFilePath(c);
    }
    programmes.sort(Qt::CaseInsensitive);
    if (programmes.isEmpty()) {
        statusBar()->showMessage("Aucun programme dans le projet : ses fichiers ne contiennent que des déclarations.", 6000);
        return;
    }
    QString choix = programmes.first();
    if (programmes.size() > 1) {
        bool ok = false;
        choix = QInputDialog::getItem(this, "Programme principal", "Programme à lancer :", programmes, 0, false, &ok);
        if (!ok) return;
    }
    projet_fichier.programme_principal = choix;   // dans projet.grymatelier : une information du projet
    // 1.133 : « Traduire… » de l'onglet Données lit ce programme dès maintenant ; l'onglet ouvert se relit (sa migration)
    schema->programme_traduit(QDir(projet).absoluteFilePath(choix));
    if (onglets->currentIndex() == 1) rafraichir_schema();
    if (!projet_fichier.ecrire()) statusBar()->showMessage("projet.grymatelier n'a pas pu être écrit.", 5000);
    else statusBar()->showMessage(QString("Programme principal : « %1 ».").arg(choix), 4000);
}

void Fenetre::arreter() {
    if (!execution) return;
    // Demande polie : la machine s'arrête et annule (SIGTERM ; sous Windows, la fenêtre reçoit la fermeture).
    execution->terminate();
    QProcess *p = execution;
    QTimer::singleShot(5000, p, [p] {   // un programme qui ne répond plus du tout : SQLite annulera à la réouverture
        if (p->state() != QProcess::NotRunning) p->kill();
    });
}

void Fenetre::execution_finie() {
    if (!execution) return;
    // La ligne d'erreur de la machine, au format de grym lancer : « fichier:ligne:colonne : erreur : message ».
    const QString sortie = QString::fromUtf8(execution->readAllStandardError());
    static const QRegularExpression forme("^(.*):(\\d+):(\\d+) : erreur : (.*)$", QRegularExpression::MultilineOption);
    static const QRegularExpression sans_position("^.* : erreur : (.*)$", QRegularExpression::MultilineOption);
    const auto m = forme.match(sortie);
    if (m.hasMatch()) {
        erreur_fichier = m.captured(1);
        erreur_ligne = m.captured(2).toInt();
        erreur_colonne = m.captured(3).toInt();
        erreur_execution = m.captured(4);
    } else if (const auto m2 = sans_position.match(sortie); m2.hasMatch()) {
        erreur_execution = m2.captured(1);
    } else if (execution->error() == QProcess::FailedToStart) {
        erreur_execution = "le programme n'a pas pu démarrer.";
    }
    execution->deleteLater();
    execution = nullptr;
    action_lancer->setEnabled(true);
    action_arreter->setEnabled(false);
    statusBar()->showMessage(erreur_execution.isEmpty() ? "Exécution terminée." : "Exécution terminée sur une erreur.", 5000);
    montrer_diagnostic();
}

void Fenetre::rafraichir_schema() {
    if (projet.isEmpty()) return;
    QStringList problemes;
    const QVector<EntiteSchema> entites = lire_schema(projet, &problemes);
    const QString garder = entite_choisie;
    // 1.133 : « Traduire… » d'un champ lit et écrit pour le programme principal
    schema->programme_traduit(projet_fichier.programme_principal.isEmpty() ? QString()
                                                                           : QDir(projet).absoluteFilePath(projet_fichier.programme_principal));
    schema->montrer(entites, projet_fichier.positions);
    schema->choisir(garder);
    entite_choisie = garder;
    entites_lues = entites;
    types_lus = QStringList({"texte", "nombre", "nombre entier", "vrai ou faux", "date", "année", "heure", "fichier", "image", "son",
                             "courriel", "téléphone", "adresse web", "mot de passe", "secret", "vidéo"});
    for (const auto &e : entites) types_lus << e.nom;
    montrer_choisie();
    // une entité nouvelle vient de recevoir sa place : on la garde, pour qu'elle ne bouge plus
    const auto positions = schema->positions();
    if (positions != projet_fichier.positions) {
        projet_fichier.positions = positions;
        projet_fichier.ecrire();
    }
    QString t = entites.isEmpty() ? QString("Aucune entité conservée dans ce projet.")
                                  : QString("%1 entité%2. Glisse les boîtes pour les ranger ; double-clic : la déclaration.")
                                        .arg(entites.size()).arg(entites.size() > 1 ? "s" : "");
    if (!problemes.isEmpty())
        t += "\nNon lus, car ils contiennent une erreur : " + problemes.join(", ") + ".";
    // A2-c : ce que le prochain lancement du programme principal fera à sa base
    const QString principal = projet_fichier.programme_principal.isEmpty() ? QString()
                                                                          : QDir(projet).absoluteFilePath(projet_fichier.programme_principal);
    if (execution) {
        t += "\nLa base : un programme tourne ; l'aperçu attendra la fin.";
    } else if (!principal.isEmpty() && QFileInfo::exists(principal) && !entites.isEmpty()) {
        bool refusee = false;
        const QString a = apercu_migration(principal, &refusee);
        t = t.toHtmlEscaped().replace("\n", "<br>");
        t += QString("<br><b>La base de « %1 »</b> : ").arg(QFileInfo(principal).fileName().toHtmlEscaped());
        t += refusee ? "<span style='color:" + Theme::courant().hex("danger") + "'>le prochain lancement sera refusé, et la base restera telle quelle. "
                           + a.toHtmlEscaped() + "</span>"
                     : a.toHtmlEscaped().replace("\n", "<br>");
    }
    schema_etat->setText(t);
}

void Fenetre::appliquer(const std::function<QString(Geste *)> &geste, const QString &choisir_ensuite) {
    if (projet.isEmpty()) return;
    if (!fichier.isEmpty() && editeur->document()->isModified() && !enregistrer()) return;   // le code d'abord sur le disque
    Geste g;
    const QString erreur = geste(&g);
    if (!erreur.isEmpty()) {
        schema_etat->setText("<span style='color:" + Theme::courant().hex("danger") + "'>" + erreur.toHtmlEscaped() + "</span>");
        rafraichir_schema();
        schema_etat->setText("<span style='color:" + Theme::courant().hex("danger") + "'>" + erreur.toHtmlEscaped() + "</span>");
        return;
    }
    gestes.push_back(g);
    action_annuler_geste->setEnabled(true);
    action_annuler_geste->setToolTip("Annuler : " + g.description);
    apres_geste(g.avant.keys(), choisir_ensuite);
    statusBar()->showMessage(g.description + " : fait.", 4000);
}

void Fenetre::apres_geste(const QStringList &touches, const QString &choisir_ensuite) {
    // le fichier ouvert dans l'éditeur a peut-être changé sur le disque : on le relit
    const QString ouvert = QFileInfo(fichier).absoluteFilePath();
    if (!fichier.isEmpty() && touches.contains(ouvert)) {
        const int ligne = editeur->textCursor().blockNumber() + 1;
        QFile f(ouvert);
        if (f.open(QIODevice::ReadOnly)) editeur->charger(QString::fromUtf8(f.readAll()), ouvert.endsWith(".grymc"), ouvert);
        editeur->aller_a(ligne, 1);
    }
    entite_choisie = choisir_ensuite;
    rafraichir_schema();
    if (onglets->currentIndex() == 2) onglet_ecrans->montrer(projet);   // l'aperçu suit le code (A4)
}

void Fenetre::nouvelle_entite() {
    if (projet.isEmpty()) return;
    bool ok = false;
    const QString nom = QInputDialog::getText(this, "Nouvelle entité", "Nom (au singulier) :", QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || nom.isEmpty()) return;
    const QString genre = QInputDialog::getItem(this, "Nouvelle entité", QString("« %1 » est :").arg(nom),
                                                {"masculin (un " + nom + ")", "féminin (une " + nom + ")"}, 0, false, &ok);
    if (!ok) return;
    // Le fichier des données : celui qui déclare le plus d'entités ; à défaut, le programme principal, puis le fichier ouvert.
    QMap<QString, int> compte;
    for (const auto &e : lire_schema(projet)) compte[e.fichier]++;
    QString cible;
    for (auto i = compte.constBegin(); i != compte.constEnd(); ++i)
        if (cible.isEmpty() || i.value() > compte.value(cible)) cible = i.key();
    if (cible.isEmpty() && !projet_fichier.programme_principal.isEmpty()) cible = QDir(projet).absoluteFilePath(projet_fichier.programme_principal);
    if (cible.isEmpty()) cible = QFileInfo(fichier).absoluteFilePath();
    if (cible.isEmpty()) {
        schema_etat->setText("Ouvre d'abord un fichier du projet : c'est là que l'entité sera déclarée.");
        return;
    }
    const bool feminin = genre.startsWith("féminin");
    appliquer([=](Geste *g) { return ajouter_entite(projet, cible, nom, feminin, g); }, nom);
}

void Fenetre::annuler_dernier_geste() {
    if (gestes.isEmpty()) return;
    if (!fichier.isEmpty() && editeur->document()->isModified() && !enregistrer()) return;
    const Geste g = gestes.takeLast();
    const QString erreur = annuler_geste(g);
    for (const auto &r : g.renommes) {   // un fichier renommé, ouvert dans l'éditeur, reprend son ancien nom
        if (QFileInfo(fichier).absoluteFilePath() != r.second) continue;
        fichier = r.first;
        QFile f(fichier);
        if (f.open(QIODevice::ReadOnly)) editeur->charger(QString::fromUtf8(f.readAll()), fichier.endsWith(".grymc"), fichier);
    }
    if (!g.renommes.isEmpty()) { projet_fichier.lire(projet); mettre_a_jour_titre(); }
    action_annuler_geste->setEnabled(!gestes.isEmpty());
    action_annuler_geste->setToolTip(gestes.isEmpty() ? QString() : "Annuler : " + gestes.last().description);
    apres_geste(g.avant.keys(), entite_choisie);
    statusBar()->showMessage(erreur.isEmpty() ? "Annulé : " + g.description + "." : erreur, 5000);
}

void Fenetre::montrer_les_donnees() { onglets->setCurrentIndex(1); }

void Fenetre::montrer_choisie() {
    const EntiteSchema *choisie = nullptr;
    for (const auto &e : entites_lues)
        if (e.nom == entite_choisie) choisie = &e;
    panneau->montrer(choisie, types_lus);
}

// --- A5 : les projets et leurs fichiers (docs/atelier.md, § 5 quater) ---

void Fenetre::remplir_recents(QMenu *menu) {
    menu->clear();
    const QStringList l = QSettings().value("projets récents").toStringList();
    for (const QString &d : l) {
        QAction *a = menu->addAction(QFileInfo(d).fileName(), this, [this, d] {
            if (QFileInfo(d).isDir()) { ouvrir_projet(d); return; }
            QSettings r;   // disparu ou déplacé : on le dit, et il quitte la liste
            QStringList reste = r.value("projets récents").toStringList();
            reste.removeAll(d);
            r.setValue("projets récents", reste);
            QMessageBox::information(this, "Atelier", QString("« %1 » n'existe plus à cet endroit : il quitte la liste.").arg(d));
        });
        a->setToolTip(d);
        a->setStatusTip(d);
    }
    if (l.isEmpty()) menu->addAction("(aucun)")->setEnabled(false);
}

void Fenetre::nouveau_projet() {
    bool ok = false;
    const QString nom = QInputDialog::getText(this, "Nouveau projet", "Nom du projet :", QLineEdit::Normal, QString(), &ok);
    if (!ok) return;
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    const QString parent = QFileDialog::getExistingDirectory(this, "Où créer le projet ?", QDir(documents).filePath("GrymoiR"));
    if (parent.isEmpty()) return;
    QString erreur;
    const QString d = creer_projet(parent, nom, &erreur);
    if (d.isEmpty()) { QMessageBox::warning(this, "Atelier", erreur); return; }
    ouvrir_projet(d);
    if (projet == d && !projet_fichier.programme_principal.isEmpty()) ouvrir_fichier(QDir(d).filePath(projet_fichier.programme_principal));
}

void Fenetre::fermer_projet() {
    if (projet.isEmpty() || !quitter_fichier()) return;
    gestes.clear();
    action_annuler_geste->setEnabled(false);
    projet.clear();
    fichier.clear();
    projet_fichier = FichierProjet();
    editeur->charger(QString(), false);
    editeur->setEnabled(false);
    erreurs->clear();
    arbre->setRootIndex(modele->setRootPath(QString()));
    arbre->setRootIndex(QModelIndex());
    arbre->hide();
    QSettings().remove("dernier projet");   // au prochain démarrage, l'atelier s'ouvre vide
    rafraichir_schema();
    mettre_a_jour_titre();
}

QString Fenetre::fichier_vise() const {
    const QModelIndex i = arbre->currentIndex();
    if (i.isValid() && arbre->isVisible()) {
        const QString c = modele->filePath(i);
        if (QFileInfo(c).isFile() && (c.endsWith(".grym") || c.endsWith(".grymc"))) return c;
    }
    return fichier;
}

void Fenetre::renommer_fichier_choisi() {
    const QString cible = fichier_vise();
    if (projet.isEmpty() || cible.isEmpty()) {
        statusBar()->showMessage("Choisis d'abord un fichier dans la liste du projet.", 5000);
        return;
    }
    if (!fichier.isEmpty() && editeur->document()->isModified() && !enregistrer()) return;   // le code d'abord sur le disque
    const QFileInfo i(cible);
    bool ok = false;
    const QString nom = QInputDialog::getText(this, "Renommer le fichier",
                                              QString("Nouveau nom de « %1 » (l'extension reste) :").arg(i.fileName()),
                                              QLineEdit::Normal, i.completeBaseName(), &ok);
    if (!ok) return;
    Geste g;
    QString arrivee;
    const QString erreur = ::renommer_fichier(projet, cible, nom, &g, &arrivee);
    if (!erreur.isEmpty()) {
        if (erreur != "Rien à changer.") QMessageBox::warning(this, "Atelier", erreur);
        return;
    }
    if (QFileInfo(fichier).absoluteFilePath() == i.absoluteFilePath()) {   // le fichier ouvert suit son nouveau nom
        fichier = arrivee;
        QFile f(fichier);
        if (f.open(QIODevice::ReadOnly)) editeur->charger(QString::fromUtf8(f.readAll()), fichier.endsWith(".grymc"), fichier);
    }
    projet_fichier.lire(projet);
    gestes.push_back(g);
    action_annuler_geste->setEnabled(true);
    action_annuler_geste->setToolTip("Annuler : " + g.description);
    apres_geste(g.avant.keys(), entite_choisie);
    mettre_a_jour_titre();
    const int suivis = g.avant.size() - (g.avant.contains(FichierProjet::chemin(projet)) ? 1 : 0);
    statusBar()->showMessage(g.description + (suivis ? QString(" : fait, %1 phrase(s) « Utiliser » suivent.").arg(suivis)
                                                      : QString(" : fait.")), 6000);
}

void Fenetre::supprimer_fichier_choisi() {
    const QString cible = fichier_vise();
    if (projet.isEmpty() || cible.isEmpty()) {
        statusBar()->showMessage("Choisis d'abord un fichier dans la liste du projet.", 5000);
        return;
    }
    const QFileInfo i(cible);
    if (QMessageBox::question(this, "Atelier", QString("Mettre « %1 » à la corbeille ?").arg(i.fileName()))
        != QMessageBox::Yes) return;
    if (QFileInfo(fichier).absoluteFilePath() == i.absoluteFilePath()) {   // ouvert : ce qui n'est pas enregistré se perdrait
        if (!quitter_fichier()) return;
    }
    QString avis;
    const QString erreur = ::supprimer_fichier(projet, cible, &avis);
    if (!erreur.isEmpty()) { QMessageBox::warning(this, "Atelier", erreur); return; }
    if (QFileInfo(fichier).absoluteFilePath() == i.absoluteFilePath()) {
        fichier.clear();
        editeur->charger(QString(), false);
        editeur->setEnabled(false);
        erreurs->clear();
    }
    projet_fichier.lire(projet);
    rafraichir_schema();
    mettre_a_jour_titre();
    statusBar()->showMessage(avis, 8000);
}

// --- Édition (1er novembre 2026) ---

void Fenetre::aller_dans(const QString &chemin, int ligne, int colonne) {
    const QString absolu = QFileInfo(chemin).absoluteFilePath();
    if (absolu != QFileInfo(fichier).absoluteFilePath()) {
        // aller ailleurs n'est pas quitter son travail : on enregistre sans demander, comme avant un geste
        if (!fichier.isEmpty() && editeur->document()->isModified() && !enregistrer()) return;
        ouvrir_fichier(absolu);
        if (absolu != QFileInfo(fichier).absoluteFilePath()) return;
    }
    onglets->setCurrentIndex(0);
    QTextBlock b = editeur->document()->findBlockByNumber(ligne - 1);
    if (!b.isValid()) return;
    if (!b.isVisible()) editeur->deplier_tout();
    QTextCursor c(b);
    c.setPosition(b.position() + qMin(qMax(colonne - 1, 0), (int)b.length() - 1));
    editeur->setTextCursor(c);
    editeur->centerCursor();
    editeur->setFocus();
}

void Fenetre::chercher_dans_le_projet() {
    if (projet.isEmpty()) return;
    if (!recherche_projet || recherche_projet->property("projet").toString() != projet) {
        delete recherche_projet;
        recherche_projet = new RechercheProjet(projet, [this] {
            QMap<QString, QString> m;   // le fichier ouvert et modifié : ce qu'on voit, pas ce qui est sur le disque
            if (!fichier.isEmpty() && editeur->document()->isModified())
                m.insert(QFileInfo(fichier).absoluteFilePath(), editeur->toPlainText());
            return m;
        }, this);
        recherche_projet->setProperty("projet", projet);
        connect(recherche_projet, &RechercheProjet::aller, this, &Fenetre::aller_dans);
        connect(recherche_projet, &RechercheProjet::remplacer_tout, this, &Fenetre::remplacer_dans_le_projet);
    }
    const QString choisi = editeur->textCursor().selectedText();
    if (!choisi.isEmpty() && !choisi.contains(QChar(0x2029))) recherche_projet->cherche()->setText(choisi);
    recherche_projet->show();
    recherche_projet->raise();
    recherche_projet->activateWindow();
    recherche_projet->cherche()->setFocus();
    recherche_projet->cherche()->selectAll();
    if (!recherche_projet->cherche()->text().isEmpty()) recherche_projet->chercher_maintenant();
}

void Fenetre::remplacer_dans_le_projet(const QRegularExpression &motif, const QString &par) {
    if (!fichier.isEmpty() && editeur->document()->isModified() && !enregistrer()) return;
    QMap<QString, QString> nouveaux;
    QMap<QString, QByteArray> anciens;
    int total = 0;
    QStringList detail;
    for (const QString &f : fichiers_du_projet(projet)) {
        QFile d(f);
        if (!d.open(QIODevice::ReadOnly)) continue;
        const QByteArray octets = d.readAll();
        QString t = QString::fromUtf8(octets);
        int n = 0;
        t = remplacer_litteralement(t, motif, par, &n);
        if (!n) continue;
        anciens.insert(f, octets);
        nouveaux.insert(f, t);
        total += n;
        detail << QString::fromUtf8("%1 : %2").arg(QDir(projet).relativeFilePath(f)).arg(n);
    }
    if (!total) return;
    QWidget *parent = recherche_projet && recherche_projet->isVisible() ? static_cast<QWidget *>(recherche_projet) : this;
    const auto r = QMessageBox::question(parent, QString::fromUtf8("Tout remplacer"),
        QString::fromUtf8("Remplacer %1 occurrence%2 dans %3 fichier%4 ?\n\n%5\n\n"
                          "« Annuler le dernier geste » (Cmd+Z dans les onglets Données et Écrans) les remet.")
            .arg(total).arg(total > 1 ? "s" : "").arg(nouveaux.size()).arg(nouveaux.size() > 1 ? "s" : "")
            .arg(detail.join("\n")),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (r != QMessageBox::Yes) return;
    Geste g;
    g.description = QString::fromUtf8("Remplacer dans le projet (%1)").arg(total);
    g.avant = anciens;
    QStringList touches;
    for (auto it = nouveaux.constBegin(); it != nouveaux.constEnd(); ++it) {
        QSaveFile s(it.key());
        if (!s.open(QIODevice::WriteOnly) || s.write(it.value().toUtf8()) < 0 || !s.commit()) {
            QMessageBox::warning(this, "Atelier", QString::fromUtf8("« %1 » n'a pas pu être écrit ; les autres l'ont été.").arg(it.key()));
            continue;
        }
        touches << it.key();
    }
    gestes.append(g);
    action_annuler_geste->setEnabled(true);
    action_annuler_geste->setToolTip(QString::fromUtf8("Annuler : ") + g.description);
    apres_geste(touches, entite_choisie);
    statusBar()->showMessage(QString::fromUtf8("%1 remplacement%2.").arg(total).arg(total > 1 ? "s" : ""), 5000);
}

void Fenetre::mettre_en_forme() {
    if (fichier.isEmpty()) return;
    const bool compacte = fichier.endsWith(".grymc", Qt::CaseInsensitive);
    QString erreur;
    const QString canon = forme_canonique(editeur->toPlainText(), compacte, fichier, &erreur);
    if (canon.isNull()) {
        statusBar()->showMessage(QString::fromUtf8("Pas de mise en forme : ") + erreur, 6000);
        return;
    }
    if (canon == editeur->toPlainText()) { statusBar()->showMessage(QString::fromUtf8("Déjà en forme."), 3000); return; }
    const int ligne = editeur->textCursor().blockNumber() + 1;
    QTextCursor c(editeur->document());
    c.beginEditBlock();   // un seul Cmd+Z la défait
    c.select(QTextCursor::Document);
    c.insertText(canon);
    c.endEditBlock();
    editeur->aller_a(ligne, 1);
    statusBar()->showMessage(QString::fromUtf8("Mis en forme."), 3000);
}

void Fenetre::aller_a_la_ligne() {
    if (fichier.isEmpty()) return;
    bool ok = false;
    const int n = editeur->document()->blockCount();
    const int l = QInputDialog::getInt(this, QString::fromUtf8("Aller à la ligne"), QString::fromUtf8("Ligne (1 à %1) :").arg(n),
                                       editeur->textCursor().blockNumber() + 1, 1, n, 1, &ok);
    if (ok) aller_dans(fichier, l, 1);
}

void Fenetre::taille_du_code(int pas) {
    QSettings r;
    int t = r.value("taille du code", 14).toInt();
    if (pas == 0) t = 14;
    else if (pas > -100) t = qBound(9, t + pas, 32);
    r.setValue("taille du code", t);
    editeur->setFont(Theme::courant().police_code(t));
}

void Fenetre::fichier_precedent() {
    const QString ici = QFileInfo(fichier).absoluteFilePath();
    for (int k = historique.size() - 1; k >= 0; k--) {
        const QString f = historique.at(k);
        if (f == ici || !QFileInfo::exists(f)) continue;
        if (!fichier.isEmpty() && editeur->document()->isModified() && !enregistrer()) return;
        ouvrir_fichier(f);
        return;
    }
    QApplication::beep();
}

void Fenetre::garder_disposition() {
    QSettings r;
    r.setValue("fenêtre/géométrie", saveGeometry());
    for (QSplitter *s : findChildren<QSplitter *>())
        if (s->objectName().startsWith("partage-")) r.setValue("fenêtre/" + s->objectName(), s->saveState());
}

bool Fenetre::reprendre_disposition() {
    QSettings r;
    for (QSplitter *s : findChildren<QSplitter *>())
        if (s->objectName().startsWith("partage-") && r.contains("fenêtre/" + s->objectName()))
            s->restoreState(r.value("fenêtre/" + s->objectName()).toByteArray());
    return r.contains("fenêtre/géométrie") && restoreGeometry(r.value("fenêtre/géométrie").toByteArray());
}

// Renommer partout (1er novembre 2026) : un nom dans tout le code, sans risque. Refusé si le projet a déjà une erreur ; le
// nom et son pluriel régulier changent hors des textes et des remarques ; une entité ou un champ conservé reçoit
// « anciennement », pour que la base suive ; tout est essayé dans une copie du projet, et rien ne s'écrit si un fichier ne
// s'analyse plus ; puis un geste, qui s'annule.
void Fenetre::renommer_partout() {
    if (projet.isEmpty()) return;
    if (!fichier.isEmpty() && editeur->document()->isModified() && !enregistrer()) return;
    QTextCursor c = editeur->textCursor();
    if (!c.hasSelection()) c.select(QTextCursor::WordUnderCursor);
    const QString propose = c.selectedText().trimmed();
    bool ok = false;
    const QString ancien = QInputDialog::getText(this, QString::fromUtf8("Renommer partout"), QString::fromUtf8("Le nom à changer :"),
                                                 QLineEdit::Normal, propose, &ok).trimmed();
    if (!ok || ancien.isEmpty()) return;
    const QString nouveau = QInputDialog::getText(this, QString::fromUtf8("Renommer partout"),
                                                  QString::fromUtf8("« %1 » devient :").arg(ancien), QLineEdit::Normal, ancien, &ok).trimmed();
    if (!ok || nouveau.isEmpty() || nouveau.compare(ancien, Qt::CaseInsensitive) == 0) return;
    const QString avant = premiere_erreur_du_projet(projet);
    if (!avant.isEmpty()) {
        QMessageBox::warning(this, QString::fromUtf8("Renommer partout"),
                             QString::fromUtf8("Le projet a déjà une erreur : corrige-la d'abord, pour qu'on sache que le renommage n'en "
                                               "ajoute pas.\n\n%1").arg(avant));
        return;
    }
    QMap<QString, QString> nouveaux;
    QMap<QString, QByteArray> anciens;
    QStringList detail;
    int total = 0;
    for (const QString &f : fichiers_du_projet(projet)) {
        if (f.endsWith(".grymc")) continue;   // la forme compacte n'a pas de pluriels ni de remarques à éviter : à la main
        QFile d(f);
        if (!d.open(QIODevice::ReadOnly)) continue;
        const QByteArray octets = d.readAll();
        int n = 0;
        const QString t = renommer_dans_code(QString::fromUtf8(octets), ancien, nouveau, &n);
        if (!n) continue;
        nouveaux.insert(f, t);
        anciens.insert(f, octets);
        total += n;
        detail << QString::fromUtf8("%1 : %2").arg(QDir(projet).relativeFilePath(f)).arg(n);
    }
    if (!total) {
        statusBar()->showMessage(QString::fromUtf8("« %1 » n'apparaît nulle part dans le code.").arg(ancien), 5000);
        return;
    }
    const QString apres = verifier_dans_une_copie(projet, nouveaux);
    if (!apres.isEmpty()) {
        QMessageBox::warning(this, QString::fromUtf8("Renommer partout"),
                             QString::fromUtf8("Rien n'a été changé : avec « %1 », le projet ne s'analyserait plus.\n\n%2\n\n"
                                               "Un nom d'un autre genre, ou qui s'élide autrement (le → l'), change aussi les articles : "
                                               "renomme alors à la main, avec « Chercher dans le projet ».").arg(nouveau, apres));
        return;
    }
    const auto r = QMessageBox::question(this, QString::fromUtf8("Renommer partout"),
        QString::fromUtf8("« %1 » devient « %2 » : %3 mot%4 dans %5 fichier%6, vérifié dans une copie du projet.\n\n%7\n\n"
                          "Les textes entre guillemets et les remarques ne changent pas. Une entité ou un champ conservé reçoit "
                          "« anciennement » : ses données suivent. « Annuler le dernier geste » remet tout.")
            .arg(ancien, nouveau).arg(total).arg(total > 1 ? "s" : "").arg(nouveaux.size()).arg(nouveaux.size() > 1 ? "s" : "")
            .arg(detail.join("\n")),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (r != QMessageBox::Yes) return;
    Geste g;
    g.description = QString::fromUtf8("Renommer « %1 » en « %2 »").arg(ancien, nouveau);
    g.avant = anciens;
    QStringList touches;
    for (auto it = nouveaux.constBegin(); it != nouveaux.constEnd(); ++it) {
        QSaveFile s(it.key());
        if (s.open(QIODevice::WriteOnly) && s.write(it.value().toUtf8()) >= 0 && s.commit()) touches << it.key();
    }
    gestes.append(g);
    action_annuler_geste->setEnabled(true);
    action_annuler_geste->setToolTip(QString::fromUtf8("Annuler : ") + g.description);
    apres_geste(touches, entite_choisie);
    statusBar()->showMessage(g.description + QString::fromUtf8(" : fait."), 5000);
}
